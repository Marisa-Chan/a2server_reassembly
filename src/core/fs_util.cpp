#include "core/fs_util.h"

#include <cctype>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

#ifndef _WIN32
bool AsciiEqualIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        if (std::tolower(ca) != std::tolower(cb)) {
            return false;
        }
    }
    return true;
}
#endif

} // namespace

std::string FsResolvePath(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return "";
    }
#ifdef _WIN32
    return std::string(path);
#else
    namespace fs = std::filesystem;

    const std::string norm = FsNormalizePath(path);
    std::error_code ec;
    if (fs::exists(fs::path(norm), ec) && !ec) {
        return norm;
    }

    const fs::path target = fs::path(norm).lexically_normal();
    fs::path cur = target.root_path();
    bool existing_prefix = true;

    for (const fs::path& part : target.relative_path()) {
        const std::string comp = part.string();
        if (comp.empty() || comp == ".") {
            continue;
        }
        if (comp == "..") {
            cur /= part;
            continue;
        }

        const fs::path candidate = cur.empty() ? fs::path(comp) : (cur / comp);
        if (!existing_prefix) {
            cur = candidate;
            continue;
        }

        ec.clear();
        if (fs::exists(candidate, ec) && !ec) {
            cur = candidate;
            continue;
        }

        const fs::path search_dir = cur.empty() ? fs::path(".") : cur;
        ec.clear();
        fs::directory_iterator dir_it(search_dir, ec);
        bool matched = false;
        if (!ec) {
            for (const fs::directory_entry& entry : dir_it) {
                const std::string entry_name = entry.path().filename().string();
                if (AsciiEqualIgnoreCase(entry_name, comp)) {
                    cur = cur.empty() ? fs::path(entry_name) : (cur / entry_name);
                    matched = true;
                    break;
                }
            }
        }

        if (!matched) {
            cur = candidate;
            existing_prefix = false;
        }
    }

    return cur.empty() ? norm : cur.string();
#endif
}

std::string FsGetExePath() {
#ifdef _WIN32
    char module_fn[MAX_PATH] = {};
    if (::GetModuleFileNameA(nullptr, module_fn, MAX_PATH - 1) == 0) {
        return "";
    }
    return std::filesystem::path(module_fn).lexically_normal().string();
#else
    char module_fn[4096] = {};
    ssize_t len = ::readlink("/proc/self/exe", module_fn, sizeof(module_fn) - 1);
    if (len <= 0) {
        return "";
    }
    module_fn[len] = '\0';
    return std::filesystem::path(module_fn).lexically_normal().string();
#endif
}

std::string FsGetExeDirectory() {
    const std::string exe_path = FsGetExePath();
    if (exe_path.empty()) {
        return "";
    }
    return std::filesystem::path(exe_path).parent_path().string();
}

int32_t g_PathLower = 1;

// 4e5fd9 (client: 4eb509)
void pathStrCpy(const char* src, char* dst) {
    if (g_PathLower) {
        for (const char* a = src; *a != 0; a++, dst++) {
            *dst = static_cast<char>(std::tolower(static_cast<unsigned char>(*a)));
        }
        *dst = 0;
    } else {
        std::strcpy(dst, src);
    }
}
