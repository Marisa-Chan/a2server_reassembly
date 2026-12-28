// Tangar GitHub HTTPS auto-updater & startup bootstrap window.
// Syncs allods2.exe (Windows x86 only) and data/* against https://github.com/igroglaz/a2
// over HTTPS (WinINet on Windows, libcurl on Linux).
// Split out of patch/hat_client.cpp.

#include "hat_client.h"

#ifdef A2TANGAR_HAT

#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#else
#include <curl/curl.h>
#include <SDL3/SDL.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "core/charset.h"
#include "core/fs_util.h"
#include "core/platform_compat.h"
#include "core/sha1.h"
#include "core/sync_event.h"
#include "core/time_util.h"

#include "client_config.h"
#include "tangar_log.h"
#include "../cli.h"
#include "../director.h"
#include "../game_app.h"
#include "../gfx.h"
#include "../gfx_render_pipeline.h"
#include "../main_window.h"
#include "../mouse.h"
#include "../vis_core.h"

#ifndef _WIN32
extern int a2_argc;
extern const char** a2_argv;
#endif

namespace tangar_client {

// ------------------------------------------------------------------- GitHub Auto-Updater
// Syncs allods2.exe (Windows x86 only) and data/* against https://github.com/igroglaz/a2
// over HTTPS (WinINet on Windows, libcurl on Linux).
// Downloads are staged into data/.update_stage/ across a parallel connection pool; in-use
// files on Windows (allods2.exe, streaming music opened with FILE_SHARE_DELETE) are displaced
// into data/.update_old/ and cleaned up on startup.

#ifdef _WIN32
#ifndef INTERNET_OPTION_HTTP_DECODING
#define INTERNET_OPTION_HTTP_DECODING 65
#endif
#endif

namespace {

// The upstream GitHub repo currently ships a 32-bit Windows binary (allods2.exe).
// Omit binary self-updates on Linux and Windows x64 so we only sync data/ there.
#if defined(_WIN32) && !defined(_M_X64) && !defined(__x86_64__) && !defined(_M_ARM64) && !defined(__aarch64__)
constexpr bool kUpdateBinary = true;
#else
constexpr bool kUpdateBinary = false;
#endif

constexpr const char* kGitHubApiHost = "api.github.com";
constexpr const char* kGitHubRawHost = "raw.githubusercontent.com";
constexpr const char* kGitHubOwnerRepo = "igroglaz/a2";
constexpr const char* kGitHubBranch = "main";
constexpr const char* kUpdaterCachePath = "data/.autoupdate";
constexpr const char* kUpdaterStageDir = "data/.update_stage";
constexpr const char* kUpdaterOldDir = "data/.update_old";
constexpr const char* kUpdaterUserAgent = "Allods2-Tangar-Updater/1.0";
constexpr size_t kDownloadPoolSize = 8;

struct UpdaterProgress {
    double dltotal = 0.0;
    double dlnow = 0.0;
    uint32_t last_ticks = 0;
    uint32_t speed = 0;
    uint64_t window_bytes = 0;
    std::string speed_string = "N/A";
    std::string filename;
    int32_t ftotal = 0;
    int32_t fnow = 0;
};

struct RemoteTreeEntry {
    std::string path;
    std::string sha;
    int64_t size = -1;
};

struct CachedFileEntry {
    uint64_t size = 0;
    uint64_t mtime = 0;
    std::string sha;
};

struct UpdateCache {
    std::string commit_sha;
    std::unordered_map<std::string, CachedFileEntry> files;
};

std::mutex g_updater_mutex;
UpdaterProgress g_updater_progress;
std::vector<std::string> g_updater_completed_files;
std::atomic<bool> g_updater_abort{false};
#ifdef _WIN32
std::atomic<uint32_t> g_displaced_seq{0};
#endif

const char* GetUpdaterPatchLine(int32_t idx, const char* fallback) {
    if (txt_patch.GetCount() > idx) {
        const char* line = txt_patch.GetLine(idx);
        if (line != nullptr && line[0] != '\0') {
            return line;
        }
    }
    return fallback;
}

std::string FormatSpeed(uint64_t bytes_per_sec) {
    if (bytes_per_sec == 0) {
        return "N/A";
    }
    char buf[64];
    if (bytes_per_sec > 1048576ull) {
        snprintf(buf, sizeof(buf), "%.2f MB/s", static_cast<double>(bytes_per_sec) / 1048576.0);
    } else if (bytes_per_sec > 1024ull) {
        snprintf(buf, sizeof(buf), "%.2f KB/s", static_cast<double>(bytes_per_sec) / 1024.0);
    } else {
        snprintf(buf, sizeof(buf), "%llu B/s", static_cast<unsigned long long>(bytes_per_sec));
    }
    return buf;
}

bool NormalizeSha40(const std::string& in, std::string* out) {
    if (in.size() != 40) {
        return false;
    }
    std::string res;
    res.resize(40);
    for (size_t i = 0; i < 40; i++) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        if (c >= '0' && c <= '9') {
            res[i] = static_cast<char>(c);
        } else if (c >= 'a' && c <= 'f') {
            res[i] = static_cast<char>(c);
        } else if (c >= 'A' && c <= 'F') {
            res[i] = static_cast<char>(c - 'A' + 'a');
        } else {
            return false;
        }
    }
    *out = std::move(res);
    return true;
}

// Computes Git's blob object SHA-1: SHA1("blob <filesize>\0" + raw_bytes).
bool ComputeGitBlobSha1File(const char* path, std::string* out_hex) {
#ifdef _WIN32
    HANDLE hf = CreateFileA(
        path,
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER file_size_li = {};
    if (!GetFileSizeEx(hf, &file_size_li) || file_size_li.QuadPart < 0) {
        CloseHandle(hf);
        return false;
    }
    uint64_t file_size = static_cast<uint64_t>(file_size_li.QuadPart);

    sha1::Context ctx;
    sha1::Init(&ctx);

    char hdr[64];
    int hdr_len = snprintf(hdr, sizeof(hdr), "blob %llu", static_cast<unsigned long long>(file_size));
    if (hdr_len <= 0 || static_cast<size_t>(hdr_len) >= sizeof(hdr)) {
        CloseHandle(hf);
        return false;
    }
    sha1::Update(&ctx, hdr, static_cast<size_t>(hdr_len) + 1);

    std::vector<uint8_t> buf(65536);
    uint64_t total_read = 0;
    bool ok = true;
    while (total_read < file_size) {
        DWORD to_read = static_cast<DWORD>(
            (file_size - total_read) < buf.size() ? (file_size - total_read) : buf.size());
        DWORD got = 0;
        if (!ReadFile(hf, buf.data(), to_read, &got, nullptr) || got == 0) {
            ok = false;
            break;
        }
        sha1::Update(&ctx, buf.data(), got);
        total_read += got;
    }
    CloseHandle(hf);
#else
    FILE* fp = fopen(path, "rb");
    if (fp == nullptr) {
        return false;
    }

    struct stat st = {};
    if (fstat(fileno(fp), &st) != 0 || st.st_size < 0 || !S_ISREG(st.st_mode)) {
        fclose(fp);
        return false;
    }
    uint64_t file_size = static_cast<uint64_t>(st.st_size);

    sha1::Context ctx;
    sha1::Init(&ctx);

    char hdr[64];
    int hdr_len = snprintf(hdr, sizeof(hdr), "blob %llu", static_cast<unsigned long long>(file_size));
    if (hdr_len <= 0 || static_cast<size_t>(hdr_len) >= sizeof(hdr)) {
        fclose(fp);
        return false;
    }
    sha1::Update(&ctx, hdr, static_cast<size_t>(hdr_len) + 1);

    std::vector<uint8_t> buf(65536);
    uint64_t total_read = 0;
    bool ok = true;
    while (total_read < file_size) {
        size_t to_read = (file_size - total_read) < buf.size()
            ? static_cast<size_t>(file_size - total_read)
            : buf.size();
        size_t got = fread(buf.data(), 1, to_read, fp);
        if (got == 0) {
            ok = false;
            break;
        }
        sha1::Update(&ctx, buf.data(), got);
        total_read += got;
    }
    fclose(fp);
#endif

    if (!ok || total_read != file_size) {
        return false;
    }

    uint8_t digest[20] = {};
    sha1::Finish(&ctx, digest);
    *out_hex = sha1::ToHexString(digest);
    return true;
}

bool GetFileStat(const char* path, uint64_t* size_out, uint64_t* mtime_out) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
        return false;
    }
    if ((fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return false;
    }
    *size_out = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
    *mtime_out = (static_cast<uint64_t>(fad.ftLastWriteTime.dwHighDateTime) << 32)
               | fad.ftLastWriteTime.dwLowDateTime;
    return true;
#else
    struct stat st = {};
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        return false;
    }
    *size_out = static_cast<uint64_t>(st.st_size);
    *mtime_out = static_cast<uint64_t>(st.st_mtim.tv_sec) * 1000000000ull
               + static_cast<uint64_t>(st.st_mtim.tv_nsec);
    return true;
#endif
}

bool IsExistingDirectory(const std::string& path) {
    return FsIsDirectory(path.c_str());
}

bool EnsureDirectoryRecursive(const std::string& raw_dir) {
    if (raw_dir.empty() || FsIsDirectory(raw_dir.c_str())) {
        return true;
    }
    return FsCreateDirectory(raw_dir.c_str());
}

std::string ParentDirOf(const std::string& path) {
    return FsParentPath(path);
}

void ClearReadOnlyAttribute(const char* path) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY) != 0) {
        SetFileAttributesA(path, attr & ~FILE_ATTRIBUTE_READONLY);
    }
#else
    (void)path;
#endif
}

bool ForceDeleteFile(const char* path) {
#ifdef _WIN32
    ClearReadOnlyAttribute(path);
    if (DeleteFileA(path)) {
        return true;
    }
    DWORD err = GetLastError();
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND;
#else
    if (unlink(path) == 0) {
        return true;
    }
    return errno == ENOENT;
#endif
}

void RemoveDirectoryRecursive(const std::string& dir_path) {
    if (!IsExistingDirectory(dir_path)) {
        return;
    }
#ifdef _WIN32
    std::string pattern = dir_path + "/*";
    WIN32_FIND_DATAA ffd = {};
    HANDLE hfind = FindFirstFileA(pattern.c_str(), &ffd);
    if (hfind != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(ffd.cFileName, ".") == 0 || strcmp(ffd.cFileName, "..") == 0) {
                continue;
            }
            std::string child = dir_path + "/" + ffd.cFileName;
            if ((ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                RemoveDirectoryRecursive(child);
            } else {
                ForceDeleteFile(child.c_str());
            }
        } while (FindNextFileA(hfind, &ffd));
        FindClose(hfind);
    }
    RemoveDirectoryA(dir_path.c_str());
#else
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::path(dir_path), ec);
#endif
}

void PruneEmptyDataDirs(const std::string& file_path) {
    std::string dir = ParentDirOf(file_path);
    while (dir.size() > 4 && dir.compare(0, 5, "data/") == 0) {
        std::error_code ec;
        if (!std::filesystem::remove(std::filesystem::path(dir), ec) || ec) {
            break;
        }
        dir = ParentDirOf(dir);
    }
}

bool IsSafeRepoPath(const std::string& path) {
    if (path.empty() || path.size() >= 220) {
        return false;
    }
    if (path.front() == '/' || path.back() == '/') {
        return false;
    }
    for (char ch : path) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c < 0x20u || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            return false;
        }
    }

    size_t pos = 0;
    while (pos < path.size()) {
        size_t slash = path.find('/', pos);
        std::string seg = (slash == std::string::npos) ? path.substr(pos) : path.substr(pos, slash - pos);
        if (seg.empty() || seg == "." || seg == ".." || seg.back() == '.' || seg.back() == ' ') {
            return false;
        }
        pos = (slash == std::string::npos) ? path.size() : slash + 1;
    }
    return true;
}

bool IsInternalUpdaterPath(const std::string& path) {
    return _strnicmp(path.c_str(), "data/.autoupdate", 16) == 0
        || _strnicmp(path.c_str(), "data/.update_stage", 18) == 0
        || _strnicmp(path.c_str(), "data/.update_old", 16) == 0;
}

bool IsManagedRepoPath(const std::string& path) {
    if (!IsSafeRepoPath(path)) {
        return false;
    }
    if (_stricmp(path.c_str(), "allods2.cfg") == 0) {
        return true;
    }
    if (path == "allods2.exe") {
        return kUpdateBinary;
    }
    if (path.compare(0, 5, "data/") == 0 && !IsInternalUpdaterPath(path)) {
        return true;
    }
    return false;
}

bool HasExistingUserConfig() {
    return FsExists("settings.conf") || FsExists("allods2.cfg");
}

std::string PercentEncodeRepoPath(const std::string& path) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(path.size() + 16);
    for (char ch : path) {
        unsigned char c = static_cast<unsigned char>(ch);
        bool unreserved = (c >= 'A' && c <= 'Z')
                       || (c >= 'a' && c <= 'z')
                       || (c >= '0' && c <= '9')
                       || ch == '-' || ch == '.' || ch == '_' || ch == '~' || ch == '/';
        if (unreserved) {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0Fu]);
            out.push_back(kHex[c & 0x0Fu]);
        }
    }
    return out;
}

bool ReadWholeFileBinary(const char* path, std::string* out) {
    FILE* fp = fopen(path, "rb");
    if (fp == nullptr) {
        return false;
    }
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len < 0 || len > 32 * 1024 * 1024) {
        fclose(fp);
        return false;
    }
    out->resize(static_cast<size_t>(len));
    size_t got = len > 0 ? fread(&(*out)[0], 1, static_cast<size_t>(len), fp) : 0;
    fclose(fp);
    out->resize(got);
    return true;
}

bool WriteAtomicStateFile(const char* dst_path, const std::string& content) {
    std::string dir = ParentDirOf(dst_path);
    if (!dir.empty() && !EnsureDirectoryRecursive(dir)) {
        return false;
    }
    std::string tmp_path = std::string(dst_path) + ".tmp";
    FILE* fp = fopen(tmp_path.c_str(), "wb");
    if (fp == nullptr) {
        return false;
    }
    bool ok = content.empty() || (fwrite(content.data(), 1, content.size(), fp) == content.size());
    fflush(fp);
    fclose(fp);
    if (!ok) {
        ForceDeleteFile(tmp_path.c_str());
        return false;
    }
#ifdef _WIN32
    ClearReadOnlyAttribute(dst_path);
    if (!MoveFileExA(tmp_path.c_str(), dst_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        ForceDeleteFile(tmp_path.c_str());
        return false;
    }
#else
    if (rename(tmp_path.c_str(), dst_path) != 0) {
        ForceDeleteFile(tmp_path.c_str());
        return false;
    }
#endif
    return true;
}

void LoadUpdateCache(UpdateCache* cache) {
    cache->commit_sha.clear();
    cache->files.clear();

    std::string text;
    if (!ReadWholeFileBinary(kUpdaterCachePath, &text)) {
        return;
    }

    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::string::npos) ? text.size() : nl + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (line.compare(0, 7, "commit ") == 0) {
            std::string sha;
            if (NormalizeSha40(line.substr(7), &sha)) {
                cache->commit_sha = sha;
            }
            continue;
        }

        const char* p = line.c_str();
        char* end1 = nullptr;
        unsigned long long sz = strtoull(p, &end1, 10);
        if (end1 == p || *end1 != ' ') {
            continue;
        }
        const char* p2 = end1 + 1;
        char* end2 = nullptr;
        unsigned long long mt = strtoull(p2, &end2, 10);
        if (end2 == p2 || *end2 != ' ') {
            continue;
        }
        size_t sha_off = static_cast<size_t>(end2 - p) + 1;
        if (sha_off + 41 > line.size() || line[sha_off + 40] != ' ') {
            continue;
        }
        std::string sha;
        if (!NormalizeSha40(line.substr(sha_off, 40), &sha)) {
            continue;
        }
        std::string fpath = line.substr(sha_off + 41);
        if (!IsManagedRepoPath(fpath) || _stricmp(fpath.c_str(), "allods2.cfg") == 0) {
            continue;
        }

        CachedFileEntry entry;
        entry.size = static_cast<uint64_t>(sz);
        entry.mtime = static_cast<uint64_t>(mt);
        entry.sha = std::move(sha);
        cache->files[std::move(fpath)] = std::move(entry);
    }
}

void SaveUpdateCache(const UpdateCache& cache) {
    std::string out;
    out.reserve(cache.files.size() * 96 + 64);
    if (!cache.commit_sha.empty()) {
        out += "commit ";
        out += cache.commit_sha;
        out += "\n";
    }
    for (const auto& kv : cache.files) {
        char num_buf[64];
        snprintf(
            num_buf,
            sizeof(num_buf),
            "%llu %llu ",
            static_cast<unsigned long long>(kv.second.size),
            static_cast<unsigned long long>(kv.second.mtime));
        out += num_buf;
        out += kv.second.sha;
        out += ' ';
        out += kv.first;
        out += '\n';
    }
    WriteAtomicStateFile(kUpdaterCachePath, out);
}

// ------------------------------------------------------------ Generic In-Use File Installer

// Installs a verified staged file at `stage_path` onto `dst_path`, handling any
// in-use target file generically:
//   - Windows: direct atomic MoveFileExA, or displace into data/.update_old/ (works for
//     running .exe/.dll and open data/* files opened with FILE_SHARE_DELETE).
//   - POSIX: atomic rename() (open file descriptors keep their inode alive), with a
//     same-directory copy+rename fallback on EXDEV.
bool InstallStagedFile(const std::string& stage_path, const std::string& dst_path) {
    std::string dst_dir = ParentDirOf(dst_path);
    if (!dst_dir.empty() && !EnsureDirectoryRecursive(dst_dir)) {
        return false;
    }

#ifdef _WIN32
    ClearReadOnlyAttribute(dst_path.c_str());
    if (MoveFileExA(stage_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        return true;
    }

    EnsureDirectoryRecursive(kUpdaterOldDir);
    char old_name[64];
    snprintf(
        old_name,
        sizeof(old_name),
        "%s/displaced_%lu_%u.old",
        kUpdaterOldDir,
        static_cast<unsigned long>(GetCurrentProcessId()),
        static_cast<unsigned int>(++g_displaced_seq));
    std::string displaced_path = old_name;

    ForceDeleteFile(displaced_path.c_str());
    bool displaced = (MoveFileExA(dst_path.c_str(), displaced_path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE);
    if (!displaced && GetLastError() == ERROR_NOT_SAME_DEVICE) {
        displaced_path = dst_path + ".old";
        ForceDeleteFile(displaced_path.c_str());
        displaced = (MoveFileExA(dst_path.c_str(), displaced_path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE);
    }

    if (displaced) {
        if (MoveFileExA(stage_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            // Try immediate cleanup; if still held open, CleanupOldUpdateFiles() removes it on startup.
            ForceDeleteFile(displaced_path.c_str());
            return true;
        }
        // Roll back displacement so the live file never goes missing.
        MoveFileExA(displaced_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }

    return false;
#else
    if (rename(stage_path.c_str(), dst_path.c_str()) == 0) {
        return true;
    }
    if (errno != EXDEV) {
        return false;
    }

    std::string tmp_dst = dst_path + ".update_tmp";
    std::error_code ec;
    std::filesystem::copy_file(
        std::filesystem::path(stage_path),
        std::filesystem::path(tmp_dst),
        std::filesystem::copy_options::overwrite_existing,
        ec);
    if (ec) {
        unlink(tmp_dst.c_str());
        return false;
    }
    if (rename(tmp_dst.c_str(), dst_path.c_str()) != 0) {
        unlink(tmp_dst.c_str());
        return false;
    }
    unlink(stage_path.c_str());
    return true;
#endif
}

// Installs a default config file only if no user config exists yet, never overwriting.
bool InstallConfigIfAbsent(const std::string& stage_path, const char* dst_path) {
    if (HasExistingUserConfig()) {
        return false;
    }
#ifdef _WIN32
    return MoveFileExA(stage_path.c_str(), dst_path, 0) != FALSE;
#else
    if (link(stage_path.c_str(), dst_path) == 0) {
        unlink(stage_path.c_str());
        return true;
    }
    if (errno == EEXIST) {
        return false;
    }
    // Fallback for filesystems without hard links (e.g. FAT/exFAT/vboxsf).
    if (!HasExistingUserConfig() && InstallStagedFile(stage_path, dst_path)) {
        return true;
    }
    return false;
#endif
}

void SpawnRestartAndExit(const char* exe_path) {
    if (exe_path == nullptr || exe_path[0] == '\0') {
        log_format("[autoupdate] Cannot restart client: executable path is unknown\n");
        return;
    }

#ifdef _WIN32
    std::string newcmd = GetCommandLineA();
    if (!g_Cli.has_delay) {
        newcmd += " -delay 4000";
    }
    std::vector<char> cmd_buf(newcmd.begin(), newcmd.end());
    cmd_buf.push_back('\0');

    STARTUPINFOA si = {};
    PROCESS_INFORMATION pi = {};
    si.cb = sizeof(si);

    if (CreateProcessA(
            exe_path,
            cmd_buf.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_DEFAULT_ERROR_MODE,
            nullptr,
            nullptr,
            &si,
            &pi)) {
        if (pi.hThread != nullptr) {
            CloseHandle(pi.hThread);
        }
        if (pi.hProcess != nullptr) {
            CloseHandle(pi.hProcess);
        }
        g_Director->config.ExitingCleanly = true;
        TerminateProcess(GetCurrentProcess(), 0);
        ExitProcess(0);
    }
#else
    std::vector<std::string> args;
    args.push_back(exe_path);
    for (int i = 1; i < ::a2_argc && ::a2_argv != nullptr; ++i) {
        if (::a2_argv[i] != nullptr) {
            args.push_back(::a2_argv[i]);
        }
    }
    if (!g_Cli.has_delay) {
        args.push_back("-delay");
        args.push_back("4000");
    }
    std::vector<char*> exec_argv;
    exec_argv.reserve(args.size() + 1);
    for (std::string& arg : args) {
        exec_argv.push_back(arg.data());
    }
    exec_argv.push_back(nullptr);

    pid_t pid = fork();
    if (pid == 0) {
        execv(exe_path, exec_argv.data());
        _exit(127);
    }
    if (pid > 0) {
        if (g_Director != nullptr) {
            g_Director->config.ExitingCleanly = true;
        }
        _exit(0);
    }
#endif
}

bool IsDataBootstrapped() {
    if (!IsExistingDirectory("data")) {
        return false;
    }
    return IsExistingDirectory("data/main")
        || IsExistingDirectory("data/world")
        || IsExistingDirectory("data/graphics");
}

// ------------------------------------------------------------ Minimal RFC 8259 JSON Cursor

struct JsonCursor {
    const char* s = nullptr;
    size_t len = 0;
    size_t pos = 0;

    void SkipWs() {
        while (pos < len) {
            char c = s[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                pos++;
            } else {
                break;
            }
        }
    }

    bool Consume(char expected) {
        SkipWs();
        if (pos < len && s[pos] == expected) {
            pos++;
            return true;
        }
        return false;
    }

    static bool ParseHex4(const char* p, uint32_t* out) {
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) {
            unsigned char c = static_cast<unsigned char>(p[i]);
            v <<= 4;
            if (c >= '0' && c <= '9') {
                v |= (c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= (c - 'a' + 10u);
            } else if (c >= 'A' && c <= 'F') {
                v |= (c - 'A' + 10u);
            } else {
                return false;
            }
        }
        *out = v;
        return true;
    }

    static void AppendUtf8(uint32_t cp, std::string* out) {
        if (cp <= 0x10FFFFu) {
            charset_detail::AppendUtf8Codepoint(out, cp);
        }
    }

    bool ParseString(std::string* out) {
        SkipWs();
        if (pos >= len || s[pos] != '"') {
            return false;
        }
        pos++;
        out->clear();
        while (pos < len) {
            char c = s[pos++];
            if (c == '"') {
                return true;
            }
            if (c == '\\') {
                if (pos >= len) {
                    return false;
                }
                char esc = s[pos++];
                switch (esc) {
                case '"': out->push_back('"'); break;
                case '\\': out->push_back('\\'); break;
                case '/': out->push_back('/'); break;
                case 'b': out->push_back('\b'); break;
                case 'f': out->push_back('\f'); break;
                case 'n': out->push_back('\n'); break;
                case 'r': out->push_back('\r'); break;
                case 't': out->push_back('\t'); break;
                case 'u': {
                    if (pos + 4 > len) {
                        return false;
                    }
                    uint32_t cp = 0;
                    if (!ParseHex4(s + pos, &cp)) {
                        return false;
                    }
                    pos += 4;
                    if (cp >= 0xD800u && cp <= 0xDBFFu && pos + 6 <= len && s[pos] == '\\' && s[pos + 1] == 'u') {
                        uint32_t low = 0;
                        if (ParseHex4(s + pos + 2, &low) && low >= 0xDC00u && low <= 0xDFFFu) {
                            pos += 6;
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        }
                    }
                    AppendUtf8(cp, out);
                    break;
                }
                default:
                    return false;
                }
            } else {
                out->push_back(c);
            }
        }
        return false;
    }

    bool ParseInt64(int64_t* out) {
        SkipWs();
        if (pos >= len) {
            return false;
        }
        const char* start = s + pos;
        char* end = nullptr;
        long long val = strtoll(start, &end, 10);
        if (end == start) {
            return false;
        }
        pos = static_cast<size_t>(end - s);
        *out = static_cast<int64_t>(val);
        return true;
    }

    bool ParseBool(bool* out) {
        SkipWs();
        if (pos + 4 <= len && memcmp(s + pos, "true", 4) == 0) {
            pos += 4;
            *out = true;
            return true;
        }
        if (pos + 5 <= len && memcmp(s + pos, "false", 5) == 0) {
            pos += 5;
            *out = false;
            return true;
        }
        return false;
    }

    bool SkipValue(int depth = 0) {
        if (depth > 64) {
            return false;
        }
        SkipWs();
        if (pos >= len) {
            return false;
        }
        char c = s[pos];
        if (c == '"') {
            std::string dummy;
            return ParseString(&dummy);
        }
        if (c == '{') {
            pos++;
            if (Consume('}')) {
                return true;
            }
            while (true) {
                std::string k;
                if (!ParseString(&k) || !Consume(':') || !SkipValue(depth + 1)) {
                    return false;
                }
                if (Consume('}')) {
                    return true;
                }
                if (!Consume(',')) {
                    return false;
                }
            }
        }
        if (c == '[') {
            pos++;
            if (Consume(']')) {
                return true;
            }
            while (true) {
                if (!SkipValue(depth + 1)) {
                    return false;
                }
                if (Consume(']')) {
                    return true;
                }
                if (!Consume(',')) {
                    return false;
                }
            }
        }
        if (pos + 4 <= len && (memcmp(s + pos, "true", 4) == 0 || memcmp(s + pos, "null", 4) == 0)) {
            pos += 4;
            return true;
        }
        if (pos + 5 <= len && memcmp(s + pos, "false", 5) == 0) {
            pos += 5;
            return true;
        }
        size_t start = pos;
        if (s[pos] == '-') {
            pos++;
        }
        while (pos < len) {
            char nc = s[pos];
            if ((nc >= '0' && nc <= '9') || nc == '.' || nc == 'e' || nc == 'E' || nc == '+' || nc == '-') {
                pos++;
            } else {
                break;
            }
        }
        return pos > start;
    }
};

bool ParseCommitShaResponse(const std::string& body, std::string* sha_out) {
    size_t first = body.find_first_not_of(" \t\r\n");
    if (first != std::string::npos) {
        size_t last = body.find_last_not_of(" \t\r\n");
        std::string trimmed = body.substr(first, last - first + 1);
        if (NormalizeSha40(trimmed, sha_out)) {
            return true;
        }
    }

    JsonCursor cur{body.data(), body.size(), 0};
    if (!cur.Consume('{')) {
        return false;
    }
    if (cur.Consume('}')) {
        return false;
    }
    bool found = false;
    while (true) {
        std::string key;
        if (!cur.ParseString(&key) || !cur.Consume(':')) {
            return false;
        }
        if (key == "sha") {
            std::string raw_sha;
            if (!cur.ParseString(&raw_sha) || !NormalizeSha40(raw_sha, sha_out)) {
                return false;
            }
            found = true;
        } else {
            if (!cur.SkipValue()) {
                return false;
            }
        }
        if (cur.Consume('}')) {
            break;
        }
        if (!cur.Consume(',')) {
            return false;
        }
    }
    return found;
}

bool ParseGitTreeResponse(const std::string& body, std::vector<RemoteTreeEntry>* entries_out, bool* truncated_out) {
    entries_out->clear();
    *truncated_out = false;

    JsonCursor cur{body.data(), body.size(), 0};
    if (!cur.Consume('{')) {
        return false;
    }
    if (cur.Consume('}')) {
        return false;
    }

    bool saw_tree = false;
    while (true) {
        std::string key;
        if (!cur.ParseString(&key) || !cur.Consume(':')) {
            return false;
        }
        if (key == "truncated") {
            bool trunc = false;
            if (!cur.ParseBool(&trunc)) {
                return false;
            }
            *truncated_out = trunc;
        } else if (key == "tree") {
            saw_tree = true;
            if (!cur.Consume('[')) {
                return false;
            }
            if (!cur.Consume(']')) {
                while (true) {
                    if (!cur.Consume('{')) {
                        return false;
                    }
                    std::string item_path;
                    std::string item_sha;
                    std::string item_type = "blob";
                    int64_t item_size = -1;
                    if (!cur.Consume('}')) {
                        while (true) {
                            std::string ikey;
                            if (!cur.ParseString(&ikey) || !cur.Consume(':')) {
                                return false;
                            }
                            if (ikey == "path") {
                                if (!cur.ParseString(&item_path)) {
                                    return false;
                                }
                            } else if (ikey == "sha") {
                                if (!cur.ParseString(&item_sha)) {
                                    return false;
                                }
                            } else if (ikey == "type") {
                                if (!cur.ParseString(&item_type)) {
                                    return false;
                                }
                            } else if (ikey == "size") {
                                cur.SkipWs();
                                if (cur.pos + 4 <= cur.len && memcmp(cur.s + cur.pos, "null", 4) == 0) {
                                    cur.pos += 4;
                                } else if (!cur.ParseInt64(&item_size)) {
                                    return false;
                                }
                            } else {
                                if (!cur.SkipValue()) {
                                    return false;
                                }
                            }
                            if (cur.Consume('}')) {
                                break;
                            }
                            if (!cur.Consume(',')) {
                                return false;
                            }
                        }
                    }

                    std::string norm_sha;
                    if (item_type == "blob" && !item_path.empty() && NormalizeSha40(item_sha, &norm_sha)) {
                        if (IsManagedRepoPath(item_path)) {
                            RemoteTreeEntry entry;
                            entry.path = std::move(item_path);
                            entry.sha = std::move(norm_sha);
                            entry.size = item_size;
                            entries_out->push_back(std::move(entry));
                        }
                    }

                    if (cur.Consume(']')) {
                        break;
                    }
                    if (!cur.Consume(',')) {
                        return false;
                    }
                }
            }
        } else {
            if (!cur.SkipValue()) {
                return false;
            }
        }

        if (cur.Consume('}')) {
            break;
        }
        if (!cur.Consume(',')) {
            return false;
        }
    }
    return saw_tree;
}

// ------------------------------------------------------------ HTTPS Transport & Parallel Pool

struct HttpTextResult {
    bool net_ok = false;
    uint32_t status = 0;
    uint32_t net_err = 0;
    std::string body;
};

enum class StageOutcome {
    Ok,
    UnreachableOrHttpErr,
    IntegrityOrDiskErr,
    Aborted,
};

#ifdef _WIN32

struct UpdaterNetSession {
    HINTERNET session = nullptr;
    HINTERNET api_conn = nullptr;
    bool gzip_supported = false;
    uint32_t init_err = 0;

    bool Init() {
        DWORD max_conns = static_cast<DWORD>(kDownloadPoolSize);
        InternetSetOptionA(nullptr, INTERNET_OPTION_MAX_CONNS_PER_SERVER, &max_conns, sizeof(max_conns));
        InternetSetOptionA(nullptr, INTERNET_OPTION_MAX_CONNS_PER_1_0_SERVER, &max_conns, sizeof(max_conns));

        this->session = InternetOpenA(kUpdaterUserAgent, INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
        if (this->session == nullptr) {
            this->init_err = static_cast<uint32_t>(GetLastError());
            return false;
        }

        InternetSetOptionA(this->session, INTERNET_OPTION_MAX_CONNS_PER_SERVER, &max_conns, sizeof(max_conns));
        InternetSetOptionA(this->session, INTERNET_OPTION_MAX_CONNS_PER_1_0_SERVER, &max_conns, sizeof(max_conns));

        DWORD connect_timeout = 10000;
        DWORD send_timeout = 10000;
        DWORD recv_timeout = 20000;
        InternetSetOptionA(this->session, INTERNET_OPTION_CONNECT_TIMEOUT, &connect_timeout, sizeof(connect_timeout));
        InternetSetOptionA(this->session, INTERNET_OPTION_SEND_TIMEOUT, &send_timeout, sizeof(send_timeout));
        InternetSetOptionA(this->session, INTERNET_OPTION_RECEIVE_TIMEOUT, &recv_timeout, sizeof(recv_timeout));

        BOOL http_decoding = TRUE;
        this->gzip_supported = (InternetSetOptionA(
            this->session,
            INTERNET_OPTION_HTTP_DECODING,
            &http_decoding,
            sizeof(http_decoding)) != FALSE);
        return true;
    }

    HINTERNET GetApiConn() {
        if (this->api_conn == nullptr) {
            this->api_conn = InternetConnectA(
                this->session,
                kGitHubApiHost,
                INTERNET_DEFAULT_HTTPS_PORT,
                nullptr,
                nullptr,
                INTERNET_SERVICE_HTTP,
                0,
                0);
        }
        return this->api_conn;
    }

    HINTERNET OpenRawConn() const {
        return InternetConnectA(
            this->session,
            kGitHubRawHost,
            INTERNET_DEFAULT_HTTPS_PORT,
            nullptr,
            nullptr,
            INTERNET_SERVICE_HTTP,
            0,
            0);
    }

    ~UpdaterNetSession() {
        if (this->api_conn != nullptr) {
            InternetCloseHandle(this->api_conn);
        }
        if (this->session != nullptr) {
            InternetCloseHandle(this->session);
        }
    }
};

HttpTextResult FetchGitHubApi(UpdaterNetSession* net, const char* path, const char* if_none_match_sha) {
    HttpTextResult res;
    HINTERNET conn = net->GetApiConn();
    if (conn == nullptr) {
        res.net_err = static_cast<uint32_t>(GetLastError());
        return res;
    }

    DWORD flags = INTERNET_FLAG_SECURE
                | INTERNET_FLAG_RELOAD
                | INTERNET_FLAG_NO_CACHE_WRITE
                | INTERNET_FLAG_PRAGMA_NOCACHE
                | INTERNET_FLAG_KEEP_CONNECTION
                | INTERNET_FLAG_NO_UI;

    HINTERNET req = HttpOpenRequestA(conn, "GET", path, nullptr, nullptr, nullptr, flags, 0);
    if (req == nullptr) {
        res.net_err = static_cast<uint32_t>(GetLastError());
        return res;
    }

    std::string headers = "Accept: application/vnd.github+json\r\n";
    if (net->gzip_supported) {
        headers += "Accept-Encoding: gzip, deflate\r\n";
    }
    if (if_none_match_sha != nullptr && if_none_match_sha[0] != '\0') {
        headers += "If-None-Match: \"";
        headers += if_none_match_sha;
        headers += "\"\r\n";
    }

    if (!HttpSendRequestA(req, headers.c_str(), static_cast<DWORD>(headers.size()), nullptr, 0)) {
        res.net_err = static_cast<uint32_t>(GetLastError());
        InternetCloseHandle(req);
        return res;
    }

    DWORD status = 0;
    DWORD status_len = sizeof(status);
    if (!HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &status_len, nullptr)) {
        res.net_err = static_cast<uint32_t>(GetLastError());
        InternetCloseHandle(req);
        return res;
    }
    res.status = static_cast<uint32_t>(status);

    char buf[32768];
    while (!g_updater_abort.load()) {
        DWORD got = 0;
        if (!InternetReadFile(req, buf, sizeof(buf), &got)) {
            res.net_err = static_cast<uint32_t>(GetLastError());
            InternetCloseHandle(req);
            res.body.clear();
            return res;
        }
        if (got == 0) {
            break;
        }
        res.body.append(buf, got);
    }

    InternetCloseHandle(req);
    if (!g_updater_abort.load()) {
        res.net_ok = true;
    }
    return res;
}

#else // !_WIN32 (libcurl)

std::once_flag g_curl_init_once;
CURLcode g_curl_init_rc = CURLE_OK;

struct UpdaterNetSession {
    CURL* api_handle = nullptr;
    uint32_t init_err = 0;

    bool Init() {
        std::call_once(g_curl_init_once, []() {
            g_curl_init_rc = curl_global_init(CURL_GLOBAL_DEFAULT);
        });
        if (g_curl_init_rc != CURLE_OK) {
            this->init_err = static_cast<uint32_t>(g_curl_init_rc);
            return false;
        }
        this->api_handle = curl_easy_init();
        if (this->api_handle == nullptr) {
            this->init_err = static_cast<uint32_t>(CURLE_OUT_OF_MEMORY);
            return false;
        }
        return true;
    }

    ~UpdaterNetSession() {
        if (this->api_handle != nullptr) {
            curl_easy_cleanup(this->api_handle);
        }
    }
};

size_t CurlWriteStringCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    if (g_updater_abort.load()) {
        return 0;
    }
    size_t bytes = size * nmemb;
    std::string* dst = static_cast<std::string*>(userdata);
    dst->append(ptr, bytes);
    return bytes;
}

int CurlAbortProgressCallback(void* /*clientp*/, curl_off_t /*dltotal*/, curl_off_t /*dlnow*/,
                              curl_off_t /*ultotal*/, curl_off_t /*ulnow*/) {
    return g_updater_abort.load() ? 1 : 0;
}

HttpTextResult FetchGitHubApi(UpdaterNetSession* net, const char* path, const char* if_none_match_sha) {
    HttpTextResult res;
    CURL* curl = net->api_handle;
    if (curl == nullptr) {
        res.net_err = static_cast<uint32_t>(CURLE_FAILED_INIT);
        return res;
    }

    curl_easy_reset(curl);

    std::string url = std::string("https://") + kGitHubApiHost + path;
    curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Accept: application/vnd.github+json");
    if (if_none_match_sha != nullptr && if_none_match_sha[0] != '\0') {
        std::string inm = std::string("If-None-Match: \"") + if_none_match_sha + "\"";
        headers = curl_slist_append(headers, inm.c_str());
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, kUpdaterUserAgent);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlWriteStringCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, CurlAbortProgressCallback);

    CURLcode rc = curl_easy_perform(curl);
    curl_slist_free_all(headers);

    if (g_updater_abort.load()) {
        res.body.clear();
        return res;
    }
    if (rc != CURLE_OK) {
        res.net_err = static_cast<uint32_t>(rc);
        res.body.clear();
        return res;
    }

    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    res.status = static_cast<uint32_t>(http_code);
    res.net_ok = true;
    return res;
}

#endif // _WIN32

struct DownloadPoolContext {
    UpdaterNetSession* net = nullptr;
    std::string commit_sha;
    const std::vector<RemoteTreeEntry>* files = nullptr;
    double total_batch_bytes = 0.0;

    std::atomic<size_t> next_index{0};
    std::atomic<int32_t> files_completed{0};
    std::atomic<size_t> net_downloaded_files{0};
    std::atomic<bool> stop_pool{false};

    std::mutex err_mutex;
    StageOutcome failure_outcome = StageOutcome::Ok;
};

void AddProgressBytes(DownloadPoolContext* ctx, double delta_bytes, uint64_t net_bytes, const std::string* active_name) {
    std::lock_guard<std::mutex> lock(g_updater_mutex);
    g_updater_progress.dlnow += delta_bytes;
    if (g_updater_progress.dlnow < 0.0) {
        g_updater_progress.dlnow = 0.0;
    }
    if (net_bytes > 0) {
        g_updater_progress.window_bytes += net_bytes;
        uint32_t now = GetTicksMs();
        uint32_t elapsed = now - g_updater_progress.last_ticks;
        if (elapsed >= 500u || g_updater_progress.speed == 0) {
            uint64_t bps = elapsed > 0
                ? (g_updater_progress.window_bytes * 1000ull / elapsed)
                : g_updater_progress.window_bytes;
            if (elapsed >= 500u) {
                g_updater_progress.speed = static_cast<uint32_t>(bps > 0xFFFFFFFFull ? 0xFFFFFFFFull : bps);
                g_updater_progress.window_bytes = 0;
                g_updater_progress.last_ticks = now;
            }
            uint64_t eff_bps = (g_updater_progress.speed != 0) ? g_updater_progress.speed : bps;
            g_updater_progress.speed_string = FormatSpeed(eff_bps);
        }
    }
    if (active_name != nullptr && !active_name->empty()) {
        g_updater_progress.filename = *active_name;
    }
    if (ctx->total_batch_bytes <= 0.0) {
        g_updater_progress.dltotal = static_cast<double>(ctx->files->size());
        g_updater_progress.dlnow = static_cast<double>(ctx->files_completed.load());
    }
}

void RecordCompletedFile(DownloadPoolContext* ctx, const std::string& path) {
    int32_t done = ++ctx->files_completed;
    std::lock_guard<std::mutex> lock(g_updater_mutex);
    g_updater_progress.fnow = done;
    g_updater_completed_files.push_back(path);
    if (g_updater_progress.filename.empty()) {
        g_updater_progress.filename = path;
    }
    if (ctx->total_batch_bytes <= 0.0) {
        g_updater_progress.dlnow = static_cast<double>(done);
    }
}

#ifdef _WIN32

StageOutcome StageSingleFile(DownloadPoolContext* ctx, HINTERNET* raw_conn_slot, const RemoteTreeEntry& entry) {
    std::string stage_path = std::string(kUpdaterStageDir) + "/" + entry.path;

    // Reuse an already-staged file from a prior interrupted update if its Git blob SHA-1 matches.
    uint64_t existing_size = 0;
    uint64_t existing_mtime = 0;
    if (GetFileStat(stage_path.c_str(), &existing_size, &existing_mtime)
        && (entry.size < 0 || existing_size == static_cast<uint64_t>(entry.size))) {
        std::string existing_sha;
        if (ComputeGitBlobSha1File(stage_path.c_str(), &existing_sha) && existing_sha == entry.sha) {
            if (ctx->total_batch_bytes > 0.0) {
                AddProgressBytes(ctx, static_cast<double>(existing_size), 0, &entry.path);
            }
            RecordCompletedFile(ctx, entry.path);
            return StageOutcome::Ok;
        }
    }

    std::string url_path = std::string("/") + kGitHubOwnerRepo + "/" + ctx->commit_sha + "/"
                         + PercentEncodeRepoPath(entry.path);
    std::string part_path = stage_path + ".part";

    StageOutcome last_err = StageOutcome::UnreachableOrHttpErr;

    for (int attempt = 0; attempt < 3; attempt++) {
        if (g_updater_abort.load()) {
            return StageOutcome::Aborted;
        }
        if (ctx->stop_pool.load()) {
            return last_err;
        }
        if (attempt > 0) {
            if (*raw_conn_slot != nullptr) {
                InternetCloseHandle(*raw_conn_slot);
                *raw_conn_slot = nullptr;
            }
            SleepMs(static_cast<uint32_t>(150 * attempt));
        }

        if (*raw_conn_slot == nullptr) {
            *raw_conn_slot = ctx->net->OpenRawConn();
            if (*raw_conn_slot == nullptr) {
                last_err = StageOutcome::UnreachableOrHttpErr;
                continue;
            }
        }

        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            if (g_updater_progress.filename.empty()) {
                g_updater_progress.filename = entry.path;
            }
        }

        DWORD flags = INTERNET_FLAG_SECURE
                    | INTERNET_FLAG_RELOAD
                    | INTERNET_FLAG_NO_CACHE_WRITE
                    | INTERNET_FLAG_PRAGMA_NOCACHE
                    | INTERNET_FLAG_KEEP_CONNECTION
                    | INTERNET_FLAG_NO_UI;

        HINTERNET req = HttpOpenRequestA(*raw_conn_slot, "GET", url_path.c_str(), nullptr, nullptr, nullptr, flags, 0);
        if (req == nullptr) {
            last_err = StageOutcome::UnreachableOrHttpErr;
            continue;
        }

        if (!HttpSendRequestA(req, nullptr, 0, nullptr, 0)) {
            InternetCloseHandle(req);
            if (g_updater_abort.load()) {
                return StageOutcome::Aborted;
            }
            last_err = StageOutcome::UnreachableOrHttpErr;
            continue;
        }

        DWORD status = 0;
        DWORD status_len = sizeof(status);
        if (!HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &status_len, nullptr)
            || status != 200) {
            InternetCloseHandle(req);
            last_err = StageOutcome::UnreachableOrHttpErr;
            if (status == 404 || status == 403 || status == 429) {
                break;
            }
            continue;
        }

        ClearReadOnlyAttribute(part_path.c_str());
        HANDLE out_file = CreateFileA(
            part_path.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (out_file == INVALID_HANDLE_VALUE) {
            InternetCloseHandle(req);
            return StageOutcome::IntegrityOrDiskErr;
        }

        uint8_t buf[32768];
        double attempt_bytes = 0.0;
        bool net_read_ok = true;
        bool disk_write_ok = true;

        while (!g_updater_abort.load() && !ctx->stop_pool.load()) {
            DWORD got = 0;
            if (!InternetReadFile(req, buf, sizeof(buf), &got)) {
                net_read_ok = false;
                break;
            }
            if (got == 0) {
                break;
            }
            DWORD written = 0;
            if (!WriteFile(out_file, buf, got, &written, nullptr) || written != got) {
                disk_write_ok = false;
                break;
            }
            attempt_bytes += static_cast<double>(got);
            if (ctx->total_batch_bytes > 0.0) {
                AddProgressBytes(ctx, static_cast<double>(got), got, &entry.path);
            } else {
                AddProgressBytes(ctx, 0.0, got, &entry.path);
            }
        }

        CloseHandle(out_file);
        InternetCloseHandle(req);

        if (g_updater_abort.load()) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::Aborted;
        }
        if (ctx->stop_pool.load()) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::Aborted;
        }
        if (!disk_write_ok) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::IntegrityOrDiskErr;
        }
        if (!net_read_ok) {
            ForceDeleteFile(part_path.c_str());
            if (ctx->total_batch_bytes > 0.0 && attempt_bytes > 0.0) {
                AddProgressBytes(ctx, -attempt_bytes, 0, nullptr);
            }
            last_err = StageOutcome::UnreachableOrHttpErr;
            continue;
        }

        std::string actual_sha;
        if (!ComputeGitBlobSha1File(part_path.c_str(), &actual_sha) || actual_sha != entry.sha) {
            log_format(
                "Auto-update: SHA-1 mismatch for %s (expected %s, got %s)\n",
                entry.path.c_str(),
                entry.sha.c_str(),
                actual_sha.c_str());
            ForceDeleteFile(part_path.c_str());
            if (ctx->total_batch_bytes > 0.0 && attempt_bytes > 0.0) {
                AddProgressBytes(ctx, -attempt_bytes, 0, nullptr);
            }
            last_err = StageOutcome::IntegrityOrDiskErr;
            continue;
        }

        ClearReadOnlyAttribute(stage_path.c_str());
        if (!MoveFileExA(part_path.c_str(), stage_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::IntegrityOrDiskErr;
        }

        ++ctx->net_downloaded_files;
        RecordCompletedFile(ctx, entry.path);
        return StageOutcome::Ok;
    }

    return last_err;
}

void DownloadWorkerProc(DownloadPoolContext* ctx) {
    HINTERNET raw_conn = nullptr;

    const size_t total = ctx->files->size();
    while (!g_updater_abort.load() && !ctx->stop_pool.load()) {
        size_t idx = ctx->next_index.fetch_add(1);
        if (idx >= total) {
            break;
        }

        StageOutcome outcome = StageSingleFile(ctx, &raw_conn, (*ctx->files)[idx]);
        if (outcome != StageOutcome::Ok) {
            bool expected = false;
            if (ctx->stop_pool.compare_exchange_strong(expected, true)) {
                std::lock_guard<std::mutex> lock(ctx->err_mutex);
                ctx->failure_outcome = outcome;
            }
            break;
        }
    }

    if (raw_conn != nullptr) {
        InternetCloseHandle(raw_conn);
    }
}

#else // !_WIN32 (libcurl)

struct CurlFileDownloadState {
    DownloadPoolContext* ctx = nullptr;
    CURL* curl = nullptr;
    const std::string* entry_path = nullptr;
    const std::string* part_path = nullptr;
    FILE* out_file = nullptr;
    double attempt_bytes = 0.0;
    bool file_created = false;
    bool disk_write_err = false;
    bool bad_status = false;
    long http_code = 0;
};

size_t CurlWriteFileCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    CurlFileDownloadState* st = static_cast<CurlFileDownloadState*>(userdata);
    if (g_updater_abort.load() || st->ctx->stop_pool.load()) {
        return 0;
    }

    if (!st->file_created) {
        curl_easy_getinfo(st->curl, CURLINFO_RESPONSE_CODE, &st->http_code);
        if (st->http_code != 200) {
            st->bad_status = true;
            return 0;
        }
        st->out_file = fopen(st->part_path->c_str(), "wb");
        if (st->out_file == nullptr) {
            st->disk_write_err = true;
            return 0;
        }
        st->file_created = true;
    }

    size_t bytes = size * nmemb;
    if (bytes > 0) {
        if (fwrite(ptr, 1, bytes, st->out_file) != bytes) {
            st->disk_write_err = true;
            return 0;
        }
        st->attempt_bytes += static_cast<double>(bytes);
        if (st->ctx->total_batch_bytes > 0.0) {
            AddProgressBytes(st->ctx, static_cast<double>(bytes), bytes, st->entry_path);
        } else {
            AddProgressBytes(st->ctx, 0.0, bytes, st->entry_path);
        }
    }
    return bytes;
}

int CurlWorkerProgressCallback(void* clientp, curl_off_t /*dltotal*/, curl_off_t /*dlnow*/,
                               curl_off_t /*ultotal*/, curl_off_t /*ulnow*/) {
    DownloadPoolContext* ctx = static_cast<DownloadPoolContext*>(clientp);
    return (g_updater_abort.load() || ctx->stop_pool.load()) ? 1 : 0;
}

StageOutcome StageSingleFile(DownloadPoolContext* ctx, CURL** curl_slot, const RemoteTreeEntry& entry) {
    std::string stage_path = std::string(kUpdaterStageDir) + "/" + entry.path;

    // Reuse an already-staged file from a prior interrupted update if its Git blob SHA-1 matches.
    uint64_t existing_size = 0;
    uint64_t existing_mtime = 0;
    if (GetFileStat(stage_path.c_str(), &existing_size, &existing_mtime)
        && (entry.size < 0 || existing_size == static_cast<uint64_t>(entry.size))) {
        std::string existing_sha;
        if (ComputeGitBlobSha1File(stage_path.c_str(), &existing_sha) && existing_sha == entry.sha) {
            if (ctx->total_batch_bytes > 0.0) {
                AddProgressBytes(ctx, static_cast<double>(existing_size), 0, &entry.path);
            }
            RecordCompletedFile(ctx, entry.path);
            return StageOutcome::Ok;
        }
    }

    std::string full_url = std::string("https://") + kGitHubRawHost + "/" + kGitHubOwnerRepo
                         + "/" + ctx->commit_sha + "/" + PercentEncodeRepoPath(entry.path);
    std::string part_path = stage_path + ".part";

    StageOutcome last_err = StageOutcome::UnreachableOrHttpErr;

    for (int attempt = 0; attempt < 3; attempt++) {
        if (g_updater_abort.load()) {
            return StageOutcome::Aborted;
        }
        if (ctx->stop_pool.load()) {
            return last_err;
        }
        if (attempt > 0) {
            if (*curl_slot != nullptr) {
                curl_easy_cleanup(*curl_slot);
                *curl_slot = nullptr;
            }
            SleepMs(static_cast<uint32_t>(150 * attempt));
        }

        if (*curl_slot == nullptr) {
            *curl_slot = curl_easy_init();
            if (*curl_slot == nullptr) {
                last_err = StageOutcome::UnreachableOrHttpErr;
                continue;
            }
        }

        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            if (g_updater_progress.filename.empty()) {
                g_updater_progress.filename = entry.path;
            }
        }

        CURL* curl = *curl_slot;
        curl_easy_reset(curl);

        CurlFileDownloadState dl_state;
        dl_state.ctx = ctx;
        dl_state.curl = curl;
        dl_state.entry_path = &entry.path;
        dl_state.part_path = &part_path;

        curl_easy_setopt(curl, CURLOPT_URL, full_url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, kUpdaterUserAgent);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlWriteFileCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &dl_state);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, CurlWorkerProgressCallback);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, ctx);

        CURLcode rc = curl_easy_perform(curl);
        if (dl_state.out_file != nullptr) {
            fclose(dl_state.out_file);
            dl_state.out_file = nullptr;
        }

        if (g_updater_abort.load() || ctx->stop_pool.load()) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::Aborted;
        }
        if (dl_state.disk_write_err) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::IntegrityOrDiskErr;
        }

        long http_code = dl_state.http_code;
        if (http_code == 0) {
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
        }
        if (dl_state.bad_status || (rc == CURLE_OK && http_code != 200)) {
            ForceDeleteFile(part_path.c_str());
            if (ctx->total_batch_bytes > 0.0 && dl_state.attempt_bytes > 0.0) {
                AddProgressBytes(ctx, -dl_state.attempt_bytes, 0, nullptr);
            }
            last_err = StageOutcome::UnreachableOrHttpErr;
            if (http_code == 404 || http_code == 403 || http_code == 429) {
                break;
            }
            continue;
        }
        if (rc != CURLE_OK) {
            ForceDeleteFile(part_path.c_str());
            if (ctx->total_batch_bytes > 0.0 && dl_state.attempt_bytes > 0.0) {
                AddProgressBytes(ctx, -dl_state.attempt_bytes, 0, nullptr);
            }
            last_err = StageOutcome::UnreachableOrHttpErr;
            continue;
        }

        // Handle 0-byte files where CurlWriteFileCallback was never invoked.
        if (!dl_state.file_created) {
            FILE* empty_fp = fopen(part_path.c_str(), "wb");
            if (empty_fp == nullptr) {
                return StageOutcome::IntegrityOrDiskErr;
            }
            fclose(empty_fp);
        }

        std::string actual_sha;
        if (!ComputeGitBlobSha1File(part_path.c_str(), &actual_sha) || actual_sha != entry.sha) {
            log_format(
                "Auto-update: SHA-1 mismatch for %s (expected %s, got %s)\n",
                entry.path.c_str(),
                entry.sha.c_str(),
                actual_sha.c_str());
            ForceDeleteFile(part_path.c_str());
            if (ctx->total_batch_bytes > 0.0 && dl_state.attempt_bytes > 0.0) {
                AddProgressBytes(ctx, -dl_state.attempt_bytes, 0, nullptr);
            }
            last_err = StageOutcome::IntegrityOrDiskErr;
            continue;
        }

        if (rename(part_path.c_str(), stage_path.c_str()) != 0) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::IntegrityOrDiskErr;
        }

        ++ctx->net_downloaded_files;
        RecordCompletedFile(ctx, entry.path);
        return StageOutcome::Ok;
    }

    return last_err;
}

void DownloadWorkerProc(DownloadPoolContext* ctx) {
    CURL* curl = nullptr;

    const size_t total = ctx->files->size();
    while (!g_updater_abort.load() && !ctx->stop_pool.load()) {
        size_t idx = ctx->next_index.fetch_add(1);
        if (idx >= total) {
            break;
        }

        StageOutcome outcome = StageSingleFile(ctx, &curl, (*ctx->files)[idx]);
        if (outcome != StageOutcome::Ok) {
            bool expected = false;
            if (ctx->stop_pool.compare_exchange_strong(expected, true)) {
                std::lock_guard<std::mutex> lock(ctx->err_mutex);
                ctx->failure_outcome = outcome;
            }
            break;
        }
    }

    if (curl != nullptr) {
        curl_easy_cleanup(curl);
    }
}

#endif // _WIN32

struct UpdaterThreadParams {
    bool bootstrap_mode = false;
    int32_t result = 0;
};

void UpdaterThreadProc(UpdaterThreadParams* params) {
    const bool bootstrap_mode = params->bootstrap_mode;
    const int32_t pass_through_rc = bootstrap_mode ? 0 : 1;

    std::string exe_path = FsGetExePath();
    if (kUpdateBinary && exe_path.empty()) {
        params->result = pass_through_rc;
        return;
    }

    if (!kUpdateBinary) {
        log_format("[autoupdate] Binary update is disabled on this platform/architecture; updating data/ only\n");
    }

    uint32_t check_start_ms = GetTicksMs();

    UpdateCache cache;
    LoadUpdateCache(&cache);

    bool can_short_circuit = !bootstrap_mode
        && !cache.commit_sha.empty()
        && IsDataBootstrapped()
        && HasExistingUserConfig();
    if (kUpdateBinary && can_short_circuit) {
        auto exe_it = cache.files.find("allods2.exe");
        uint64_t cur_exe_size = 0;
        uint64_t cur_exe_mtime = 0;
        if (exe_it == cache.files.end()
            || !GetFileStat(exe_path.c_str(), &cur_exe_size, &cur_exe_mtime)
            || cur_exe_size != exe_it->second.size
            || cur_exe_mtime != exe_it->second.mtime) {
            log_format("[autoupdate] Local executable differs from cached stat, disabling short-circuit\n");
            can_short_circuit = false;
        }
    }

    log_format(
        "[autoupdate] Checking for version (mode=%s, local_version=%s, cached_files=%zu, short_circuit=%d)\n",
        bootstrap_mode ? "bootstrap" : "hat",
        cache.commit_sha.empty() ? "<none>" : cache.commit_sha.c_str(),
        cache.files.size(),
        can_short_circuit ? 1 : 0);

    UpdaterNetSession net;
    if (!net.Init()) {
        log_format("[autoupdate] HTTPS backend init failed (err=%u), skipping\n", net.init_err);
        params->result = pass_through_rc;
        return;
    }

    std::string commits_url = std::string("/repos/") + kGitHubOwnerRepo + "/commits/" + kGitHubBranch;
    HttpTextResult commit_res = FetchGitHubApi(
        &net,
        commits_url.c_str(),
        can_short_circuit ? cache.commit_sha.c_str() : nullptr);

    if (g_updater_abort.load()) {
        log_format("[autoupdate] Aborted during version check\n");
        params->result = 0;
        return;
    }

    if (!commit_res.net_ok) {
        log_format(
            "[autoupdate] GitHub unreachable on version check (err=%u), skipping\n",
            commit_res.net_err);
        params->result = pass_through_rc;
        return;
    }

    if (commit_res.status == 304 && can_short_circuit) {
        if (IsExistingDirectory(kUpdaterStageDir)) {
            RemoveDirectoryRecursive(kUpdaterStageDir);
        }
        uint32_t elapsed_ms = GetTicksMs() - check_start_ms;
        log_format(
            "[autoupdate] Got 304 Not Modified, local version %s is up to date (%u ms)\n",
            cache.commit_sha.c_str(),
            elapsed_ms);
        params->result = 1;
        return;
    }

    if (commit_res.status != 200) {
        log_format(
            "[autoupdate] Version check returned HTTP %u, skipping\n",
            commit_res.status);
        params->result = pass_through_rc;
        return;
    }

    std::string remote_commit_sha;
    if (!ParseCommitShaResponse(commit_res.body, &remote_commit_sha)) {
        log_format("[autoupdate] Failed to parse commit SHA JSON (%zu bytes), skipping\n", commit_res.body.size());
        params->result = pass_through_rc;
        return;
    }

    log_format(
        "[autoupdate] Got version %s, local version %s\n",
        remote_commit_sha.c_str(),
        cache.commit_sha.empty() ? "<none>" : cache.commit_sha.c_str());

    if (can_short_circuit && remote_commit_sha == cache.commit_sha) {
        if (IsExistingDirectory(kUpdaterStageDir)) {
            RemoveDirectoryRecursive(kUpdaterStageDir);
        }
        uint32_t elapsed_ms = GetTicksMs() - check_start_ms;
        log_format("[autoupdate] Up to date at %s (%u ms)\n", remote_commit_sha.c_str(), elapsed_ms);
        params->result = 1;
        return;
    }

    log_format("[autoupdate] Fetching file tree for %s\n", remote_commit_sha.c_str());
    std::string tree_url = std::string("/repos/") + kGitHubOwnerRepo + "/git/trees/"
                         + remote_commit_sha + "?recursive=1";
    HttpTextResult tree_res = FetchGitHubApi(&net, tree_url.c_str(), nullptr);
    if (g_updater_abort.load()) {
        log_format("[autoupdate] Aborted during tree fetch\n");
        params->result = 0;
        return;
    }
    if (!tree_res.net_ok || tree_res.status != 200) {
        log_format(
            "[autoupdate] Tree fetch failed (net_ok=%d, status=%u, err=%u), skipping\n",
            tree_res.net_ok ? 1 : 0,
            tree_res.status,
            tree_res.net_err);
        params->result = pass_through_rc;
        return;
    }

    std::vector<RemoteTreeEntry> remote_entries;
    bool tree_truncated = false;
    if (!ParseGitTreeResponse(tree_res.body, &remote_entries, &tree_truncated) || remote_entries.empty()) {
        log_format("[autoupdate] Failed to parse tree JSON (%zu bytes), skipping\n", tree_res.body.size());
        params->result = pass_through_rc;
        return;
    }
    if (tree_truncated) {
        log_format("[autoupdate] Warning: GitHub tree response reported truncated=true\n");
    }

    UpdateCache next_cache;
    std::unordered_set<std::string> remote_paths;
    remote_paths.reserve(remote_entries.size());

    std::vector<RemoteTreeEntry> files_to_download;
    uint64_t total_known_bytes = 0;
    bool all_sizes_known = true;

    for (size_t i = 0; i < remote_entries.size(); i++) {
        if (g_updater_abort.load()) {
            params->result = 0;
            return;
        }

        const RemoteTreeEntry& item = remote_entries[i];
        if (_stricmp(item.path.c_str(), "allods2.cfg") == 0) {
            if (!HasExistingUserConfig()) {
                if (item.size >= 0) {
                    total_known_bytes += static_cast<uint64_t>(item.size);
                } else {
                    all_sizes_known = false;
                }
                files_to_download.push_back(item);
            }
            continue;
        }
        remote_paths.insert(item.path);

        const char* disk_path = (item.path == "allods2.exe") ? exe_path.c_str() : item.path.c_str();

        uint64_t disk_size = 0;
        uint64_t disk_mtime = 0;
        bool exists = GetFileStat(disk_path, &disk_size, &disk_mtime);

        bool matches = false;
        if (exists && (item.size < 0 || disk_size == static_cast<uint64_t>(item.size))) {
            auto cit = cache.files.find(item.path);
            if (cit != cache.files.end() && cit->second.size == disk_size && cit->second.mtime == disk_mtime) {
                if (cit->second.sha == item.sha) {
                    next_cache.files[item.path] = cit->second;
                    matches = true;
                }
            } else {
                std::string local_sha;
                if (ComputeGitBlobSha1File(disk_path, &local_sha) && local_sha == item.sha) {
                    CachedFileEntry cfe;
                    cfe.size = disk_size;
                    cfe.mtime = disk_mtime;
                    cfe.sha = std::move(local_sha);
                    next_cache.files[item.path] = std::move(cfe);
                    matches = true;
                }
            }
        }

        if (!matches) {
            if (item.size >= 0) {
                total_known_bytes += static_cast<uint64_t>(item.size);
            } else {
                all_sizes_known = false;
            }
            files_to_download.push_back(item);
        }
    }

    std::vector<std::string> files_to_delete;
    for (const auto& kv : cache.files) {
        if (kv.first.compare(0, 5, "data/") == 0
            && !IsInternalUpdaterPath(kv.first)
            && remote_paths.find(kv.first) == remote_paths.end()) {
            if (FsExists(kv.first.c_str())) {
                files_to_delete.push_back(kv.first);
            }
        }
    }

    if (files_to_download.empty() && files_to_delete.empty()) {
        next_cache.commit_sha = remote_commit_sha;
        SaveUpdateCache(next_cache);
        if (IsExistingDirectory(kUpdaterStageDir)) {
            RemoveDirectoryRecursive(kUpdaterStageDir);
        }
        uint32_t elapsed_ms = GetTicksMs() - check_start_ms;
        log_format(
            "[autoupdate] Verified %zu managed files: all match %s (%u ms)\n",
            remote_entries.size(),
            remote_commit_sha.c_str(),
            elapsed_ms);
        params->result = 1;
        return;
    }

    log_format(
        "[autoupdate] Diff against %s: %zu to download, %zu to delete (out of %zu managed files)\n",
        remote_commit_sha.c_str(),
        files_to_download.size(),
        files_to_delete.size(),
        remote_entries.size());
    size_t preview_count = files_to_download.size() < 15 ? files_to_download.size() : 15;
    for (size_t i = 0; i < preview_count; i++) {
        log_format("[autoupdate]   queued download: %s\n", files_to_download[i].path.c_str());
    }
    if (files_to_download.size() > preview_count) {
        log_format("[autoupdate]   ... and %zu more file(s)\n", files_to_download.size() - preview_count);
    }
    for (size_t i = 0; i < files_to_delete.size() && i < 15; i++) {
        log_format("[autoupdate]   queued delete: %s\n", files_to_delete[i].c_str());
    }

    // Stage all downloads into data/.update_stage/ before touching any live game files.
    if (!files_to_download.empty()) {
        if (!EnsureDirectoryRecursive(kUpdaterStageDir)) {
            params->result = 0;
            return;
        }

        std::unordered_set<std::string> stage_dirs;
        for (size_t i = 0; i < files_to_download.size(); i++) {
            std::string sdir = ParentDirOf(std::string(kUpdaterStageDir) + "/" + files_to_download[i].path);
            if (!sdir.empty()) {
                stage_dirs.insert(std::move(sdir));
            }
        }
        for (const std::string& sdir : stage_dirs) {
            if (!EnsureDirectoryRecursive(sdir)) {
                params->result = 0;
                return;
            }
        }

        double batch_bytes = (all_sizes_known && total_known_bytes > 0)
            ? static_cast<double>(total_known_bytes)
            : 0.0;
        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            g_updater_progress = UpdaterProgress();
            g_updater_progress.last_ticks = GetTicksMs();
            g_updater_progress.ftotal = IntSize(files_to_download);
            g_updater_progress.fnow = 0;
            g_updater_progress.dltotal = batch_bytes > 0.0
                ? batch_bytes
                : static_cast<double>(files_to_download.size());
            g_updater_progress.filename = files_to_download[0].path;
        }

        DownloadPoolContext pool_ctx;
        pool_ctx.net = &net;
        pool_ctx.commit_sha = remote_commit_sha;
        pool_ctx.files = &files_to_download;
        pool_ctx.total_batch_bytes = batch_bytes;

        size_t worker_count = files_to_download.size() < kDownloadPoolSize
            ? files_to_download.size()
            : kDownloadPoolSize;

        std::vector<std::thread> workers;
        workers.reserve(worker_count);
        for (size_t w = 0; w < worker_count; w++) {
            try {
                workers.emplace_back(DownloadWorkerProc, &pool_ctx);
            } catch (const std::system_error&) {
            }
        }

        if (workers.empty()) {
            DownloadWorkerProc(&pool_ctx);
        } else {
            for (std::thread& th : workers) {
                th.join();
            }
        }

        if (g_updater_abort.load()) {
            params->result = 0;
            return;
        }

        if (pool_ctx.failure_outcome != StageOutcome::Ok) {
            {
                std::lock_guard<std::mutex> lock(g_updater_mutex);
                g_updater_progress.filename.clear();
            }
            if (!bootstrap_mode
                && pool_ctx.failure_outcome == StageOutcome::UnreachableOrHttpErr
                && pool_ctx.net_downloaded_files.load() == 0) {
                log_format("[autoupdate] raw.githubusercontent.com unreachable, skipping update\n");
                params->result = 1;
                return;
            }
            log_format(
                "[autoupdate] Staging failed (outcome=%d, downloaded=%zu/%zu; staged progress kept in %s)\n",
                static_cast<int>(pool_ctx.failure_outcome),
                pool_ctx.net_downloaded_files.load(),
                files_to_download.size(),
                kUpdaterStageDir);
            params->result = 0;
            return;
        }
    }

    // Commit phase: every download is verified in data/.update_stage/. Install all staged
    // files into place (displacing any FILE_SHARE_DELETE in-use targets automatically).
    bool any_file_modified = false;
    bool exe_updated = false;

    for (size_t i = 0; i < files_to_download.size(); i++) {
        const RemoteTreeEntry& item = files_to_download[i];
        std::string stage_path = std::string(kUpdaterStageDir) + "/" + item.path;
        if (_stricmp(item.path.c_str(), "allods2.cfg") == 0) {
            // Never overwrite an existing allods2.cfg.
            if (InstallConfigIfAbsent(stage_path, "allods2.cfg")) {
                any_file_modified = true;
            } else {
                ForceDeleteFile(stage_path.c_str());
            }
            continue;
        }
        std::string dst_path = (item.path == "allods2.exe") ? exe_path : item.path;

        if (!InstallStagedFile(stage_path, dst_path)) {
            log_format("[autoupdate] Failed to install staged file %s\n", dst_path.c_str());
            for (const auto& old_kv : cache.files) {
                if (next_cache.files.find(old_kv.first) == next_cache.files.end()) {
                    next_cache.files[old_kv.first] = old_kv.second;
                }
            }
            SaveUpdateCache(next_cache);
            params->result = 0;
            return;
        }

        any_file_modified = true;
        if (item.path == "allods2.exe") {
            exe_updated = true;
        }
        uint64_t new_size = 0;
        uint64_t new_mtime = 0;
        if (GetFileStat(dst_path.c_str(), &new_size, &new_mtime)) {
            CachedFileEntry cfe;
            cfe.size = new_size;
            cfe.mtime = new_mtime;
            cfe.sha = item.sha;
            next_cache.files[item.path] = std::move(cfe);
        }
    }

    for (size_t i = 0; i < files_to_delete.size(); i++) {
        const std::string& del_path = files_to_delete[i];
        if (ForceDeleteFile(del_path.c_str())) {
            any_file_modified = true;
            PruneEmptyDataDirs(del_path);
        }
    }

    next_cache.commit_sha = remote_commit_sha;
    SaveUpdateCache(next_cache);
    RemoveDirectoryRecursive(kUpdaterStageDir);

    // During startup bootstrap, data/ hasn't been opened yet, so we only need a self-restart
    // if allods2.exe itself was updated.
    bool need_restart = bootstrap_mode ? exe_updated : any_file_modified;

    if (need_restart) {
        log_format("[autoupdate] Applied version %s, restarting client\n", remote_commit_sha.c_str());
        SpawnRestartAndExit(exe_path.c_str());
    }

    log_format("[autoupdate] Applied version %s, continuing startup\n", remote_commit_sha.c_str());
    params->result = 1;
}

// ------------------------------------------------------------ Startup Bootstrap Window

#ifdef _WIN32

struct BootstrapWindowState {
    int dpi = 96;
    bool user_cancelled = false;
};

LRESULT CALLBACK BootstrapUpdaterWndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    BootstrapWindowState* st = reinterpret_cast<BootstrapWindowState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE: {
        CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lparam);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcA(hwnd, msg, wparam, lparam);
    }
    case WM_CLOSE:
        if (st != nullptr) {
            st->user_cancelled = true;
        }
        g_updater_abort.store(true);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rc;
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        HDC mem_dc = CreateCompatibleDC(hdc);
        HBITMAP mem_bmp = CreateCompatibleBitmap(hdc, w, h);
        HGDIOBJ old_bmp = SelectObject(mem_dc, mem_bmp);

        HBRUSH bg_brush = CreateSolidBrush(RGB(0x29, 0x12, 0x29));
        FillRect(mem_dc, &rc, bg_brush);
        DeleteObject(bg_brush);

        UpdaterProgress snap;
        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            snap = g_updater_progress;
        }

        int dpi = (st != nullptr) ? st->dpi : 96;
        auto sc = [dpi](int px) { return MulDiv(px, dpi, 96); };

        SetBkMode(mem_dc, TRANSPARENT);
        int pad_x = sc(20);

        SetTextColor(mem_dc, RGB(0xb9, 0x9f, 0x49));
        RECT title_rc = { pad_x, sc(16), w - pad_x, sc(42) };
        const char* title_str = snap.ftotal > 0
            ? "Downloading game files from GitHub..."
            : "Checking GitHub for game files...";
        DrawTextA(mem_dc, title_str, -1, &title_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SetTextColor(mem_dc, RGB(200, 200, 200));
        RECT file_rc = { pad_x, sc(46), w - pad_x, sc(68) };
        std::string file_text = snap.filename.empty() ? "Connecting to github.com/igroglaz/a2..." : snap.filename;
        DrawTextA(mem_dc, file_text.c_str(), -1, &file_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);

        RECT bar_rc = { pad_x, sc(74), w - pad_x, sc(96) };
        HBRUSH track_brush = CreateSolidBrush(RGB(0x14, 0x06, 0x14));
        FillRect(mem_dc, &bar_rc, track_brush);
        DeleteObject(track_brush);

        uint32_t pct = 0;
        if (snap.ftotal > 0) {
            pct = snap.dltotal > 0.0
                ? static_cast<uint32_t>(snap.dlnow * 100.0 / snap.dltotal)
                : 0u;
            if (pct > 100u) {
                pct = 100u;
            }
        }

        int inner_w = (bar_rc.right - bar_rc.left - 2);
        int fill_w = static_cast<int>(static_cast<int64_t>(inner_w) * pct / 100);
        if (fill_w > 0) {
            RECT fill_rc = { bar_rc.left + 1, bar_rc.top + 1, bar_rc.left + 1 + fill_w, bar_rc.bottom - 1 };
            HBRUSH fill_brush = CreateSolidBrush(RGB(0xb9, 0x9f, 0x49));
            FillRect(mem_dc, &fill_rc, fill_brush);
            DeleteObject(fill_brush);
        }

        HBRUSH border_brush = CreateSolidBrush(RGB(75, 80, 94));
        FrameRect(mem_dc, &bar_rc, border_brush);
        DeleteObject(border_brush);

        if (snap.ftotal > 0) {
            char status_buf[128];
            snprintf(
                status_buf,
                sizeof(status_buf),
                "%u%% (%s)  -  %d / %d files",
                pct,
                snap.speed_string.c_str(),
                snap.fnow,
                snap.ftotal);
            SetTextColor(mem_dc, RGB(200, 200, 200));
            RECT stat_rc = { pad_x, sc(102), w - pad_x, sc(124) };
            DrawTextA(mem_dc, status_buf, -1, &stat_rc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        BitBlt(hdc, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
        SelectObject(mem_dc, old_bmp);
        DeleteObject(mem_bmp);
        DeleteDC(mem_dc);

        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        return DefWindowProcA(hwnd, msg, wparam, lparam);
    }
}

#endif // _WIN32

} // namespace

void CleanupOldUpdateFiles() {
    std::string exe_path = FsGetExePath();
    if (!exe_path.empty()) {
        ForceDeleteFile((exe_path + ".old").c_str());
        ForceDeleteFile((exe_path + ".tmp").c_str());
    }
    if (IsExistingDirectory(kUpdaterOldDir)) {
        RemoveDirectoryRecursive(kUpdaterOldDir);
    }
}

bool EnsureDataBootstrapped() {
    if (IsDataBootstrapped()) {
        log_format("[autoupdate] Startup check: data/ directory present, skipping bootstrap\n");
        return true;
    }

    log_format("[autoupdate] Startup check: data/ directory missing, running initial bootstrap download\n");

    {
        std::lock_guard<std::mutex> lock(g_updater_mutex);
        g_updater_progress = UpdaterProgress();
        g_updater_completed_files.clear();
    }
    g_updater_abort.store(false);

#ifdef _WIN32
    HINSTANCE hinst = GetModuleHandleA(nullptr);
    static bool class_registered = false;
    if (!class_registered) {
        WNDCLASSEXA wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = BootstrapUpdaterWndProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconA(hinst, MAKEINTRESOURCEA(109));
        if (wc.hIcon == nullptr) {
            wc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
        }
        wc.hIconSm = wc.hIcon;
        wc.lpszClassName = "Allods2BootstrapUpdaterWnd";
        RegisterClassExA(&wc);
        class_registered = true;
    }

    BootstrapWindowState win_state;
    HDC screen_dc = GetDC(nullptr);
    if (screen_dc != nullptr) {
        int dpi = GetDeviceCaps(screen_dc, LOGPIXELSX);
        if (dpi > 0) {
            win_state.dpi = dpi;
        }
        ReleaseDC(nullptr, screen_dc);
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT win_rc = {
        0,
        0,
        MulDiv(460, win_state.dpi, 96),
        MulDiv(140, win_state.dpi, 96),
    };
    AdjustWindowRect(&win_rc, style, FALSE);
    int win_w = win_rc.right - win_rc.left;
    int win_h = win_rc.bottom - win_rc.top;
    int pos_x = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    int pos_y = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;

    HWND hwnd = CreateWindowExA(
        0,
        "Allods2BootstrapUpdaterWnd",
        "Rage of Mages II - Auto-Updater",
        style | WS_VISIBLE,
        pos_x,
        pos_y,
        win_w,
        win_h,
        nullptr,
        nullptr,
        hinst,
        &win_state);

    if (hwnd != nullptr) {
        UpdateWindow(hwnd);
    }

    UpdaterThreadParams params;
    params.bootstrap_mode = true;
    params.result = 0;

    SyncEvent updater_done(true, false);
    std::thread thread;
    try {
        thread = std::thread([&]() {
            UpdaterThreadProc(&params);
            updater_done.Set();
        });
    } catch (const std::system_error&) {
        if (hwnd != nullptr) {
            DestroyWindow(hwnd);
        }
        return false;
    }

    bool quit_posted = false;
    while (!updater_done.WaitFor(16)) {
        if (hwnd != nullptr) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }

        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE) != 0) {
            if (msg.message == WM_QUIT) {
                quit_posted = true;
                win_state.user_cancelled = true;
                g_updater_abort.store(true);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (win_state.user_cancelled) {
            break;
        }
    }

    thread.join();

    bool ok = !win_state.user_cancelled && !quit_posted && params.result == 1 && IsDataBootstrapped();
    if (!ok && !win_state.user_cancelled && !quit_posted) {
        MessageBoxA(
            hwnd,
            "Failed to download game files from GitHub.\nPlease check your internet connection and try again.",
            "Rage of Mages II - Auto-Updater",
            MB_OK | MB_ICONERROR);
    }

    if (hwnd != nullptr) {
        DestroyWindow(hwnd);
    }

    return ok;
#else
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        SDL_CreateWindowAndRenderer("Rage of Mages II - Auto-Updater", 460, 140, 0, &win, &ren);
    }

    UpdaterThreadParams params;
    params.bootstrap_mode = true;
    params.result = 0;

    SyncEvent updater_done(true, false);
    std::thread thread;
    try {
        thread = std::thread([&]() {
            UpdaterThreadProc(&params);
            updater_done.Set();
        });
    } catch (const std::system_error&) {
        if (ren != nullptr) {
            SDL_DestroyRenderer(ren);
        }
        if (win != nullptr) {
            SDL_DestroyWindow(win);
        }
        return false;
    }

    bool user_cancelled = false;
    while (!updater_done.WaitFor(16)) {
        if (win != nullptr) {
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    user_cancelled = true;
                    g_updater_abort.store(true);
                    break;
                }
            }
            if (user_cancelled) {
                break;
            }
        }

        if (ren != nullptr) {
            UpdaterProgress snap;
            {
                std::lock_guard<std::mutex> lock(g_updater_mutex);
                snap = g_updater_progress;
            }

            SDL_SetRenderDrawColor(ren, 0x29, 0x12, 0x29, 0xFF);
            SDL_RenderClear(ren);

            const char* title_str = snap.ftotal > 0
                ? "Downloading game files from GitHub..."
                : "Checking GitHub for game files...";
            SDL_SetRenderDrawColor(ren, 0xB9, 0x9F, 0x49, 0xFF);
            SDL_RenderDebugText(ren, 20.0f, 20.0f, title_str);

            std::string file_text = snap.filename.empty()
                ? "Connecting to github.com/igroglaz/a2..."
                : snap.filename;
            if (file_text.size() > 52) {
                file_text = "..." + file_text.substr(file_text.size() - 49);
            }
            SDL_SetRenderDrawColor(ren, 200, 200, 200, 255);
            SDL_RenderDebugText(ren, 20.0f, 48.0f, file_text.c_str());

            SDL_FRect bar_rc = { 20.0f, 74.0f, 420.0f, 22.0f };
            SDL_SetRenderDrawColor(ren, 0x14, 0x06, 0x14, 0xFF);
            SDL_RenderFillRect(ren, &bar_rc);

            uint32_t pct = 0;
            if (snap.ftotal > 0) {
                pct = snap.dltotal > 0.0
                    ? static_cast<uint32_t>(snap.dlnow * 100.0 / snap.dltotal)
                    : 0u;
                if (pct > 100u) {
                    pct = 100u;
                }
            }

            float fill_w = 418.0f * static_cast<float>(pct) / 100.0f;
            if (fill_w > 0.0f) {
                SDL_FRect fill_rc = { 21.0f, 75.0f, fill_w, 20.0f };
                SDL_SetRenderDrawColor(ren, 0xB9, 0x9F, 0x49, 0xFF);
                SDL_RenderFillRect(ren, &fill_rc);
            }

            SDL_SetRenderDrawColor(ren, 75, 80, 94, 255);
            SDL_RenderRect(ren, &bar_rc);

            if (snap.ftotal > 0) {
                char status_buf[128];
                snprintf(
                    status_buf,
                    sizeof(status_buf),
                    "%u%% (%s)  -  %d / %d files",
                    pct,
                    snap.speed_string.c_str(),
                    snap.fnow,
                    snap.ftotal);
                SDL_SetRenderDrawColor(ren, 200, 200, 200, 255);
                SDL_RenderDebugText(ren, 20.0f, 108.0f, status_buf);
            }

            SDL_RenderPresent(ren);
        }
    }

    thread.join();

    bool ok = !user_cancelled && params.result == 1 && IsDataBootstrapped();
    if (!ok && !user_cancelled) {
        SDL_ShowSimpleMessageBox(
            SDL_MESSAGEBOX_ERROR,
            "Rage of Mages II - Auto-Updater",
            "Failed to download game files from GitHub.\nPlease check your internet connection and try again.",
            win);
    }

    if (ren != nullptr) {
        SDL_DestroyRenderer(ren);
    }
    if (win != nullptr) {
        SDL_DestroyWindow(win);
    }

    return ok;
#endif
}

// client: 4949cd (NETPROTO_loginToHat updater stage)
bool RunAutoUpdater(MainWindow* wnd) {
    {
        std::lock_guard<std::mutex> lock(g_updater_mutex);
        g_updater_progress = UpdaterProgress();
        g_updater_completed_files.clear();
    }
    g_updater_abort.store(false);

    if (g_font1 != nullptr) {
        // GPU/CPU-паритет: экран "checking for updates" через render-пайплайн
        // (RenderScope(Gui)) — на GPU попадает в GUI-FBO, на CPU — в back surface.
        {
            Rect saved_clip;
            GetClipRect(&saved_clip);
            Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
            SetClipRect(full_clip);
            {
                RenderScope scope(RenderLayer::Gui);
                FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);
                g_font1->DrawTextWithShadow(
                    g_ScreenSize.right / 2,
                    g_ScreenSize.bottom / 2,
                    GetUpdaterPatchLine(227, "Checking for updates..."),
                    CGameFont::ALIGN_HCENTER,
                    clrsh_ShockingBlack,
                    0);
            }
            SetClipRect(saved_clip);
        }
        FlushScreen();
        PresentFrameIfDirty(true);
    }

    UpdaterThreadParams params;
    params.bootstrap_mode = false;
    params.result = 0;
    SyncEvent updater_done(true, false);
    std::thread thread;
    try {
        thread = std::thread([&]() {
            UpdaterThreadProc(&params);
            updater_done.Set();
        });
    } catch (const std::system_error&) {
        return true;
    }

    bool quit_requested = false;

    while (!updater_done.WaitFor(8)) {
        UpdaterProgress snapshot;
        std::vector<std::string> completed_snapshot;
        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            snapshot = g_updater_progress;
            int32_t max_tail = (g_ScreenSize.bottom / 2 / 16) + 2;
            if (max_tail < 4) {
                max_tail = 4;
            }
            size_t total_comp = g_updater_completed_files.size();
            size_t start_idx = total_comp > static_cast<size_t>(max_tail)
                ? (total_comp - static_cast<size_t>(max_tail))
                : 0;
            completed_snapshot.assign(
                g_updater_completed_files.begin() + static_cast<ptrdiff_t>(start_idx),
                g_updater_completed_files.end());
        }

        if (!snapshot.filename.empty() && g_font1 != nullptr) {
            int32_t wd = g_ScreenSize.right;
            int32_t ht = g_ScreenSize.bottom;
            int32_t lines = ht / 2 / 16 + 1;
            int32_t lines_px = lines * 16;
            int32_t startx = wd / 2 - wd / 4;
            int32_t y = ht / 2 - lines_px / 2 - 16;

            const char* header_str = GetUpdaterPatchLine(234, "Updating game files...");
            const char* file_label = GetUpdaterPatchLine(235, "file");
            std::string file_prefix = std::string(file_label) + ":";

            // GPU/CPU-паритет: список обновления файлов через render-пайплайн
            // (RenderScope(Gui)) — на GPU попадает в GUI-FBO, на CPU — в back surface.
            {
                Rect saved_clip;
                GetClipRect(&saved_clip);
                Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
                SetClipRect(full_clip);
                {
                    RenderScope scope(RenderLayer::Gui);
                    FillRectColorSimple(0, 0, wd, ht, 0);
                    g_font1->DrawTextWithShadow(wd / 2, y, header_str, CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 0);
                    y += 16;

                    int32_t total_old = IntSize(completed_snapshot);
                    int32_t first_old = total_old - (lines - 2);
                    for (int32_t i = first_old; i < total_old; i++) {
                        if (i < 0) {
                            continue;
                        }
                        std::string full_line = file_prefix + " " + completed_snapshot[static_cast<size_t>(i)];
                        if (g_font1->GetStrWidth(full_line.c_str()) >= wd / 2) {
                            g_font1->DrawTextWithShadow(wd / 2, y, full_line.c_str(), CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 0);
                        } else {
                            g_font1->DrawTextWithShadow(startx, y, file_prefix.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_TechBlack, 0);
                            g_font1->DrawTextWithShadow(wd - startx, y, completed_snapshot[static_cast<size_t>(i)].c_str(), CGameFont::ALIGN_RIGHT, clrsh_TechBlack, 0);
                        }
                        y += 16;
                    }

                    std::string cur_line = file_prefix + " " + snapshot.filename;
                    if (g_font1->GetStrWidth(cur_line.c_str()) >= wd / 2) {
                        g_font1->DrawTextWithShadow(wd / 2, y, cur_line.c_str(), CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 0);
                    } else {
                        g_font1->DrawTextWithShadow(startx, y, file_prefix.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 0);
                        g_font1->DrawTextWithShadow(wd - startx, y, snapshot.filename.c_str(), CGameFont::ALIGN_RIGHT, clrsh_ShockingBlack, 0);
                    }
                    y += 16;

                    uint32_t complete = snapshot.dltotal > 0.0
                        ? static_cast<uint32_t>(snapshot.dlnow * 100.0 / snapshot.dltotal)
                        : 100u;
                    if (complete > 100u) {
                        complete = 100u;
                    }
                    char status_line[128];
                    snprintf(
                        status_line,
                        sizeof(status_line),
                        "%u%% (%s), %d/%d",
                        complete,
                        snapshot.speed_string.c_str(),
                        snapshot.fnow,
                        snapshot.ftotal);
                    g_font1->DrawTextWithShadow(wd - startx, y, status_line, CGameFont::ALIGN_RIGHT, clrsh_ShockingBlack, 0);
                }
                SetClipRect(saved_clip);
            }
            FlushScreen();
        }

        g_mousept.Update();
        PresentFrameIfDirty(false);

        for (;;) {
            PumpEventResult res = PumpOneAppEvent();
            if (res == PumpEventResult::kQuit || (wnd != nullptr && wnd->IsDestroyed())) {
                quit_requested = true;
                g_updater_abort.store(true);
                break;
            }
            if (res == PumpEventResult::kNone) {
                break;
            }
        }
        if (quit_requested) {
            break;
        }
    }

    thread.join();

    if (quit_requested) {
        return false;
    }

    if (params.result != 1) {
        if (wnd != nullptr) {
            wnd->ModalScreen(new VisMessageBoxWithList(
                1,
                64,
                100,
                380,
                594,
                GetUpdaterPatchLine(216, "Failed to download updates."),
                nullptr,
                0));
        }
        return false;
    }

    return true;
}


} // namespace tangar_client

#endif // A2TANGAR_HAT
