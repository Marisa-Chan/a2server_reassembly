#include "resource.h"
#include "core/fs_util.h"
#include "core/platform_compat.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <new>
#include <string>
#include <stdio.h>
#include <string.h>
#include <stdexcept>
#include "file.h"
#ifndef A2EDITOR
#include "director.h"
#include "patch/tangar_log.h"
#endif
#ifdef A2CLIENT
#include "patch/client_config.h"
#endif

//6a6a20
Resources Resources::ResFiles;

//6a6a60
thread_local FatEntry* ResBase::g_lastDstRoot = nullptr;


// 4e6de0 (client: 4ec310)
uint16_t Resources::GetPathType(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return 0;
    }
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::status(std::filesystem::path(FsResolvePath(path)), ec);
    if (ec || !std::filesystem::exists(st)) {
        return 0;
    }
    if (std::filesystem::is_directory(st)) {
        return 2;
    }
    return 1;
}

// 4e5e06 (client: 4eb336)
Resources::Resources() {

#ifdef A2TANGAR_HAT
    // Tangar a2mgr DllMain_Init + BASE_setCurrentDirectory1 (client 486534, 5A4988):
    // pin the process working directory to the executable directory before search_paths[0]
    // is captured during static initialization.
    const std::string exe_dir = FsGetExeDirectory();
    if (!exe_dir.empty()) {
        FsSetCurrentDir(exe_dir.c_str());
    }
#endif

    const std::string cwd = FsGetCurrentDir();
    this->AddPath(cwd.c_str());
}

Resources::Resources(Resources* fallback_res)
    : fallback(fallback_res) {
}

Resources& Resources::Active() {
#ifndef A2EDITOR
    if (g_Director != nullptr && g_Director->resources != nullptr) {
        return *g_Director->resources;
    }
#endif
    return Resources::ResFiles;
}

// 4e5e9f (client: 4eb3cf)
Resources::~Resources() {

    for (uint32_t i = 0; i < IntSize(this->res_files); i++) {
        if (this->res_files[i] != nullptr) {
            delete static_cast<ResFile*>(this->res_files[i]);
        }
    }

    for (uint32_t i = 0; i < IntSize(this->files); i++) {
        if (this->files[i] != nullptr) {
            delete this->files[i];
        }
    }
}

// 4e6273 (client: 4eb7a3)
void Resources::AddPath(const char* path) {
    if (GetPathType(path) != 2) {
        #ifndef A2EDITOR
        log_format("Ignoring resource path: %s\n", path);
        #endif
        return;
    }

    char buf[1024];
    pathStrCpy(path, buf);

    this->search_paths.push_back(buf);
}

// 4e605a (client: 4eb58a)
void Resources::AddResFile(const char* path) {
    char buf[1024];
    pathStrCpy(path, buf);

    for (int32_t i = 0; i < IntSize(this->search_paths); i++) {
        try {
            const std::string pbuf = FsJoinPath(this->search_paths[i], buf);
            this->res_files.push_back(new ResFile(pbuf.c_str()));
            return;
        } catch (const FileException&) {
        }
    }

    throw FileException(FileException::kFileNotFound);
}

bool Resources::TryAddResFile(const char* path) {
    char buf[1024];
    pathStrCpy(path, buf);

    const std::string stem_str = FsStem(buf);
    const std::string fname = FsFilename(buf);
    const bool has_ext = fname.find('.') != std::string::npos;
    char stem[16];
    std::strncpy(stem, stem_str.c_str(), sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';

    for (int32_t i = 0; i < IntSize(this->res_files); i++) {
        if (this->res_files[i] != nullptr && _stricmp(this->res_files[i]->root.name, stem) == 0) {
            return true;
        }
    }

    for (int32_t i = 0; i < IntSize(this->search_paths); i++) {
        const std::string pbuf = FsJoinPath(this->search_paths[i], buf);
        const std::string check_buf = has_ext ? pbuf : (pbuf + ".res");
        if (!FsIsRegularFile(check_buf.c_str())) {
            continue;
        }

        try {
            this->res_files.push_back(new ResFile(pbuf.c_str()));
            return true;
        } catch (const std::exception&) {
        }
    }

    return false;
}

bool Resources::TryAddResFilePath(const char* file_path, const char* root_name_override) {
    if (file_path == nullptr || file_path[0] == '\0') {
        return false;
    }

    char buf[1024];
    pathStrCpy(file_path, buf);

    const std::string fname = FsFilename(buf);
    const bool has_ext = fname.find('.') != std::string::npos;
    const std::string check_buf = has_ext ? std::string(buf) : (std::string(buf) + ".res");
    if (!FsIsRegularFile(check_buf.c_str())) {
        return false;
    }

    char target_root[16];
    if (root_name_override != nullptr && root_name_override[0] != '\0') {
        std::strncpy(target_root, root_name_override, sizeof(target_root) - 1);
        target_root[sizeof(target_root) - 1] = '\0';
    } else {
        const std::string stem_str = FsStem(buf);
        std::strncpy(target_root, stem_str.c_str(), sizeof(target_root) - 1);
        target_root[sizeof(target_root) - 1] = '\0';
    }

    for (int32_t i = 0; i < IntSize(this->res_files); i++) {
        if (this->res_files[i] != nullptr && _stricmp(this->res_files[i]->root.name, target_root) == 0) {
            return true;
        }
    }

    try {
        ResFile* rf = new ResFile(check_buf.c_str());
        if (root_name_override != nullptr && root_name_override[0] != '\0') {
            rf->root.SetName(target_root);
        }
        this->res_files.push_back(rf);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}




// 4e6242 (client: 4eb772)
void Resources::StaticAddPath(const char* path) {
    char buf[1024];
    pathStrCpy(path, buf);
    ResFiles.AddPath(buf);
}

// 4e6211 (client: 4eb741)
void Resources::StaticAddResFile(const char* path) {
#ifdef A2CLIENT
    // Unpacked assets under data\ take precedence (see GetFatInfo), while any
    // .res archives present on disk are mounted as a fallback layer.
    char buf[1024];
    pathStrCpy(path, buf);
    ResFiles.TryAddResFile(buf);
#else
    char buf[1024];
    pathStrCpy(path, buf);
    ResFiles.AddResFile(buf);
#endif
}

bool Resources::TryStaticAddResFile(const char* path) {
    char buf[1024];
    pathStrCpy(path, buf);
    return ResFiles.TryAddResFile(buf);
}


#if defined(A2CLIENT) || defined(A2EDITOR)
// RES_loadFile hook (client 4EBEDA / rom2me.dll): before the regular archive lookup, try
// the loose-file overrides "data\patch\<file>" then "data\<file>" for files
// inside the known archive prefixes (TestMap in the manager).
static bool TangarTestMapPath(const char* file);
#endif

#ifdef A2CLIENT
static bool ShouldUseA1Override(const char* path) {
    std::string norm = path;
    for (char& ch : norm) {
        if (ch == '\\') {
            ch = '/';
        } else {
            ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
        }
    }
    auto starts_with = [&](const char* prefix) -> bool {
        return norm.compare(0, strlen(prefix), prefix) == 0;
    };

    if (starts_with("graphics/cursors/")) {
        return tangar_cfg::IsA1Cursors();
    }
    if (starts_with("graphics/terrain/")) {
        return tangar_cfg::IsA1Terrain();
    }
    if (norm == "graphics/projectiles/healing/sprites.16a" ||
        norm == "graphics/interface/spell_heal.bmp") {
        return tangar_cfg::IsA1Heal();
    }
    if (norm == "graphics/interface/lm.256" ||
        norm == "graphics/interface/scrlbars.256" ||
        norm == "graphics/interface/radiob.256") {
        return tangar_cfg::IsA1Windows();
    }
    if (starts_with("graphics/interface/") ||
        starts_with("locale/ru/graphics/chrgen/") ||
        starts_with("locale/en/graphics/chrgen/") ||
        starts_with("main/graphics/chrgen/")) {
        return tangar_cfg::IsA1Interface();
    }
    if (starts_with("locale/ru/graphics/mainmenu/") ||
        starts_with("locale/en/graphics/mainmenu/") ||
        starts_with("main/graphics/mainmenu/")) {
        return tangar_cfg::IsA1Menu();
    }
    if (starts_with("sfx/")) {
        return tangar_cfg::IsA1Sfx();
    }
    if (norm == "music/menu.wav" || norm == "music/chrgen.wav") {
        return tangar_cfg::IsA1MusicIntro();
    }
    if (starts_with("music/")) {
        return tangar_cfg::GetA1MusicMode() == tangar_cfg::A1MusicMode::kA1;
    }
    if (norm == "locale/ru/tunes.txt" || norm == "locale/en/tunes.txt" || norm == "main/text/tunes.txt") {
        return tangar_cfg::GetA1MusicMode() == tangar_cfg::A1MusicMode::kA1;
    }
    return false;
}
#endif

// 4e646d (client: 4eb99d)
FatInfo* Resources::GetFatInfo(const char* fpath) {
    std::unique_lock<std::recursive_mutex> lock(this->io_mutex);
    char buf[1024];
    pathStrCpy(fpath, buf);

#if defined(A2CLIENT) || defined(A2EDITOR)
    if (!TangarTestMapPath(buf)) {
        char dbuf[1024];
        FatInfo* inf = nullptr;
#ifdef A2CLIENT
        // Virtual path "music\a1\<track>" used by mix music mode -> data\a1\music\<track>
        if (_strnicmp(buf, "music\\a1\\", 9) == 0 || _strnicmp(buf, "music/a1/", 9) == 0) {
            snprintf(dbuf, sizeof(dbuf), "data\\a1\\music\\%s", buf + 9);
            inf = this->GetFatInfo(dbuf);
            if (inf != nullptr) {
                return inf;
            }
        }
        if (ShouldUseA1Override(buf)) {
            snprintf(dbuf, sizeof(dbuf), "data\\a1\\%s", buf);
            inf = this->GetFatInfo(dbuf);
            if (inf != nullptr) {
                return inf;
            }
        }
        // Localized speech ("speech\...") -> data\locale\<lang>\speech\... then speech_<lang>.res
        if (_strnicmp(buf, "speech\\", 7) == 0 || _strnicmp(buf, "speech/", 7) == 0) {
            const char* lang = tangar_cfg::z_russian ? "ru" : "en";
            snprintf(dbuf, sizeof(dbuf), "data\\locale\\%s\\speech\\%s", lang, buf + 7);
            inf = this->GetFatInfo(dbuf);
            if (inf != nullptr) {
                return inf;
            }
            snprintf(dbuf, sizeof(dbuf), "speech_%s\\%s", lang, buf + 7);
            inf = this->GetFatInfo(dbuf);
            if (inf != nullptr) {
                return inf;
            }
        }
        // Localized / original SFX ("sfx\..."):
        // Prioritize data\locale\<lang>\sfx\... (for character voices), then sfx_<lang>.res,
        // then sfx.res over unpacked data\sfx\... so original retail sfx.res / sfx_{en,ru}.res
        // override the bundled Russian character voices in data\sfx\.
        if (_strnicmp(buf, "sfx\\", 4) == 0 || _strnicmp(buf, "sfx/", 4) == 0) {
            const char* lang = tangar_cfg::z_russian ? "ru" : "en";
            const bool is_char_voice = (_strnicmp(buf + 4, "characters\\", 11) == 0 || _strnicmp(buf + 4, "characters/", 11) == 0);
            if (is_char_voice) {
                snprintf(dbuf, sizeof(dbuf), "data\\locale\\%s\\sfx\\%s", lang, buf + 4);
                inf = this->GetFatInfo(dbuf);
                if (inf != nullptr) {
                    return inf;
                }
            }
            auto find_in_res = [this](const char* path) -> FatInfo* {
                for (uint32_t i = 0; i < IntSize(this->res_files); i++) {
                    FatInfo* rinf = this->res_files[i]->GetFatInfo(path);
                    if (rinf != nullptr) {
                        if (rinf != FATINFO_T1) {
                            rinf->owner = this;
                            return rinf;
                        }
                        break;
                    }
                }
                return nullptr;
            };
            char lang_root[16];
            snprintf(lang_root, sizeof(lang_root), "sfx_%s", lang);
            bool has_lang_sfx = false;
            for (uint32_t i = 0; i < IntSize(this->res_files); i++) {
                if (this->res_files[i] != nullptr && _stricmp(this->res_files[i]->root.name, lang_root) == 0) {
                    has_lang_sfx = true;
                    break;
                }
            }
            if (has_lang_sfx) {
                snprintf(dbuf, sizeof(dbuf), "%s\\%s", lang_root, buf + 4);
                inf = find_in_res(dbuf);
                if (inf != nullptr) {
                    return inf;
                }
            }
            // Fall back to generic sfx.res unless a language-specific sfx_<lang>.res is mounted
            // for character voices (prevents Russian sfx.res clips from leaking into EN).
            if (!has_lang_sfx || !is_char_voice) {
                inf = find_in_res(buf);
                if (inf != nullptr) {
                    return inf;
                }
            }
            // Prevent unpacked Russian voice clips in data\sfx\characters\ from leaking into
            // English when EN has fewer clip variants (e.g. move\3.wav, knight\move\1.wav).
            // Flat combat grunts (<name>\easy.wav, hard.wav, dead.wav) still fall through.
            if (is_char_voice && !tangar_cfg::z_russian) {
                const char* sub = buf + 15;
                const char* sep1 = strpbrk(sub, "\\/");
                if (sep1 != nullptr && strpbrk(sep1 + 1, "\\/") != nullptr) {
                    return nullptr;
                }
            }
        }
#endif
        snprintf(dbuf, sizeof(dbuf), "data\\patch\\%s", buf);
        inf = this->GetFatInfo(dbuf);
        if (inf != nullptr) {
            return inf;
        }
        snprintf(dbuf, sizeof(dbuf), "data\\%s", buf);
        inf = this->GetFatInfo(dbuf);
        if (inf != nullptr) {
            return inf;
        }
    }
#endif

    for (uint32_t i = 0; i < IntSize(this->res_files); i++) {
        FatInfo* inf = this->res_files[i]->GetFatInfo(buf);
        if (inf != nullptr) {
            if (inf != FATINFO_T1) {
                inf->owner = this;
                return inf;
            }
            break;
        }
    }

#if defined(A2CLIENT) || defined(A2EDITOR)
    for (uint32_t i = 0; i < IntSize(this->search_paths); i++) {
        const std::string dbuf = FsJoinPath(this->search_paths[i], buf);

#ifdef _WIN32
        // Open loose data/* files with FILE_SHARE_DELETE so in-use streaming
        // assets (such as music tracks) can be displaced/updated while playing.
        HANDLE hfile = ::CreateFileA(
            dbuf.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (hfile == INVALID_HANDLE_VALUE) {
            uint32_t err = ::GetLastError();
            FileException::Cause cause = FileException::FromWin32Error(err);
            if (cause != FileException::kFileNotFound && cause != FileException::kBadPath) {
                throw FileException(cause, static_cast<int32_t>(err), dbuf.c_str());
            }
        } else {
            int fd = _open_osfhandle(reinterpret_cast<intptr_t>(hfile), _O_RDONLY | _O_BINARY);
            FILE* fp = (fd != -1) ? _fdopen(fd, "rb") : nullptr;
            if (fp == nullptr) {
                if (fd != -1) {
                    _close(fd);
                } else {
                    ::CloseHandle(hfile);
                }
                continue;
            }
            BinaryFile* cfile = DiskFile::AttachFp(fp, dbuf.c_str());
            this->files.push_back(cfile);
            FatInfo* inf = new FatInfo();
            inf->file = cfile;
            inf->offset = 0;
            inf->size = static_cast<uint32_t>(cfile->GetLength());
            inf->owner = this;
            return inf;
        }
#else
        const std::string resolved = FsResolvePath(dbuf);
        FILE* fp = std::fopen(resolved.c_str(), "rb");
        if (fp == nullptr) {
            int err = errno;
            FileException::Cause cause = FileException::FromErrno(err);
            if (cause != FileException::kFileNotFound && cause != FileException::kBadPath) {
                throw FileException(cause, err, dbuf.c_str());
            }
        } else {
            BinaryFile* cfile = DiskFile::AttachFp(fp, resolved.c_str());
            this->files.push_back(cfile);
            FatInfo* inf = new FatInfo();
            inf->file = cfile;
            inf->offset = 0;
            inf->size = static_cast<uint32_t>(cfile->GetLength());
            inf->owner = this;
            return inf;
        }
#endif
    }

#ifdef A2CLIENT
    // If a localized asset (locale\<lang>\...) wasn't found in unpacked data\ or locale.res,
    // fall back to main_<lang>.res first (e.g. main_en.res / main_ru.res), then retail
    // main.res / patch.res (main\graphics\..., patch\patch.txt, or main\text\...).
    if (_strnicmp(buf, "locale\\ru\\", 10) == 0 || _strnicmp(buf, "locale\\en\\", 10) == 0 ||
        _strnicmp(buf, "locale/ru/", 10) == 0 || _strnicmp(buf, "locale/en/", 10) == 0) {
        const char* lang = (_strnicmp(buf + 7, "ru", 2) == 0) ? "ru" : "en";
        const char* rest = buf + 10;
        char fallback[1024];
        if (_strnicmp(rest, "graphics\\", 9) == 0 || _strnicmp(rest, "graphics/", 9) == 0) {
            snprintf(fallback, sizeof(fallback), "main_%s\\%s", lang, rest);
            FatInfo* inf = this->GetFatInfo(fallback);
            if (inf != nullptr) {
                return inf;
            }
            snprintf(fallback, sizeof(fallback), "main\\%s", rest);
        } else if (_stricmp(rest, "patch.txt") == 0) {
            snprintf(fallback, sizeof(fallback), "patch\\patch.txt");
        } else {
            snprintf(fallback, sizeof(fallback), "main_%s\\text\\%s", lang, rest);
            FatInfo* inf = this->GetFatInfo(fallback);
            if (inf != nullptr) {
                return inf;
            }
            snprintf(fallback, sizeof(fallback), "main\\text\\%s", rest);
        }
        FatInfo* inf = this->GetFatInfo(fallback);
        if (inf != nullptr) {
            return inf;
        }
    }

    // Downloaded campaign mission maps ("Scenario\<name>.alm") are saved under
    // maps\campaign_a2_<name>.alm by FILE_CHUNK; fall back to it if the client lacks
    // scenario.res.
    if (_strnicmp(buf, "scenario\\", 9) == 0 || _strnicmp(buf, "scenario/", 9) == 0) {
        char fallback[1024];
        snprintf(fallback, sizeof(fallback), "maps\\campaign_a2_%s", buf + 9);
        FatInfo* inf = this->GetFatInfo(fallback);
        if (inf != nullptr) {
            return inf;
        }
    }
#endif

    if (this->fallback != nullptr) {
        Resources* fb = this->fallback;
        lock.unlock();
        return fb->GetFatInfo(fpath);
    }

    return nullptr;
#else
    DiskFile* cfile = new DiskFile();
    for (uint32_t i = 0; i < IntSize(this->search_paths); i++) {
        const std::string dbuf = FsJoinPath(this->search_paths[i], buf);

        FileException::Cause cause = FileException::kNone;
        if (!cfile->Open(dbuf.c_str(), BinaryFile::kRead, &cause)) {
            if (cause != FileException::kFileNotFound && cause != FileException::kBadPath) {
                delete cfile;
                throw FileException(cause, -1, dbuf.c_str());
            }
        } else {
            this->files.push_back(cfile);
            FatInfo* inf = new FatInfo();
            inf->file = cfile;
            inf->offset = 0;
            inf->size = static_cast<uint32_t>(cfile->GetLength());
            inf->owner = this;
            return inf;
        }
    }

    delete cfile;

    if (this->fallback != nullptr) {
        Resources* fb = this->fallback;
        lock.unlock();
        return fb->GetFatInfo(fpath);
    }

    return nullptr;
#endif
}

uint32_t Resources::ReadAt(BinaryFile* fil, int64_t offset, void* lpBuf, uint32_t toRead) {
    std::lock_guard<std::recursive_mutex> lock(this->io_mutex);
    fil->Seek(offset, BinaryFile::kBegin);
    if (toRead == 0) {
        return 0;
    }
    return fil->Read(lpBuf, toRead);
}

// 4e6763 (client: 4ebc93)
void Resources::CloseFile(BinaryFile* fil) {
    if (fil == nullptr) {
        return;
    }
    {
        std::lock_guard<std::recursive_mutex> lock(this->io_mutex);
        for (int i = 0; i < IntSize(this->files); i++) {
            if (this->files[i] == fil) {
                delete fil;
                VecRemoveAt(this->files, i);
                return;
            }
        }
    }
    if (this->fallback != nullptr) {
        this->fallback->CloseFile(fil);
    }
}

// 4e6409 (client: 4eb939)
void Resources::MarkFileSubstituted(const char* fname) {
    for (int i = 0; i < IntSize(this->res_files); i++) {
        FatEntry *fat = this->res_files[i]->FindEntry(fname);
        if (fat) {
            fat->flags.is_substituted = 1;
            break;
        }
    }
}

void Resources::MarkSubstitutedFilesFrom(const char* fname) {
    const std::string resolved = FsResolvePath(fname);
    FILE* f = fopen(resolved.c_str(), "r");
    if (!f) {
        return;
    }

    char bufline[256];
    while (fgets(bufline, 255, f) && isprint(bufline[0])) {
        char* pc = strchr(bufline, '\n');
        if (pc) {
            *pc = 0;
        }

        pc = strchr(bufline, '\r');
        if (pc) {
            *pc = 0;
        }

        this->MarkFileSubstituted(bufline);
    }
    fclose(f);
}

// 4e632d (client: 4eb85d)
void Resources::MarkSubstitutedFiles(const char* fname) {
    ResFiles.MarkSubstitutedFilesFrom(fname);
}




// 4e5950 (client: 4eae80)
ResFile::ResFile(const char* fpath) {
    this->modify_fat = nullptr;

    char buf[1024];
    strcpy(buf, fpath);

    char* fname = buf;
    for (char* p = buf; *p != '\0'; p++) {
        if (*p == '\\' || *p == '/') {
            fname = p + 1;
        }
    }

    if (strrchr(fname, '.') == NULL) {
        strcat(buf, ".res");
    }

    this->memory_size = 0;
    this->file = nullptr;
    this->fat_data = nullptr;
    this->modify_fat = nullptr;
    this->content_size = 0;

    try {
        this->file = new DiskFile(buf, this->memory_size | BinaryFile::kShareDenyNone);

        char* pext = strrchr(fname, '.');
        *pext = 0;

        this->root.SetName(fname);

        *pext = '.';

        this->file->Read(&this->root.magic, 4);

        if (this->root.magic != RES_ARCHIVE_MAGIC) {
            throw FileException(FileException::kGeneric);
        }

        this->file->Read(&this->root.offset, 4);
        this->file->Read(&this->root.size, 4);
        this->file->Read(&this->root.flags, 4);
        this->file->Read(&this->fat_offset, 4);
        this->file->Read(&this->fat_size, 4);

        if ((this->memory_size & 0xf) == 0) {
            this->memory_size = 0;
        } else {
            this->memory_size = 1;
        }

        if (this->memory_size == 0) {
            this->size = this->fat_size;
            this->fat_data = (FatEntry*)malloc(this->size * sizeof(FatEntry));

            if (this->fat_data == nullptr) {
                throw std::bad_alloc();
            }
        } else {
            this->size = this->fat_size + 10000 + (this->fat_size / 4);
            this->fat_data = (FatEntry*)malloc(this->size * sizeof(FatEntry));

            if (this->fat_data == nullptr) {
                throw std::bad_alloc();
            }
        }

        if (this->root.flags.fat_inline == 0) {
            this->file->Seek(this->fat_offset, 0);
        }

        this->file->Read(this->fat_data, this->fat_size << 5);
    } catch (...) {
        if (this->fat_data != nullptr) {
            free(this->fat_data);
            this->fat_data = nullptr;
        }
        if (this->file != nullptr) {
            delete this->file;
            this->file = nullptr;
        }
        throw;
    }
}

// 4e5d0b (client: 4eb23b)
ResFile::~ResFile() {
    if (this->fat_data) {
        free(this->fat_data);
    }

    if (this->file) {
        delete this->file;
    }
}


// 4e84c0 (client: 4ed9f0)
RegFile::RegFile() {
    this->modify_fat = nullptr;
    this->fat_offset = 0x20;

    this->pdata = (uint8_t *)malloc(this->fat_offset);

    if (this->pdata == nullptr) {
        throw std::bad_alloc();
    }

    this->memory_size = 0;
    this->size = 4;

    this->fat_data = (FatEntry *)malloc(this->size * sizeof(FatEntry));

    if (this->fat_data == nullptr) {
        free(this->pdata);
        this->pdata = nullptr;
        throw std::bad_alloc();
    }

    this->fat_size = 0;
    this->root.SetName("");
    this->root.magic = RES_ARCHIVE_MAGIC;
    this->root.offset = 0;
    this->root.size = 0;
    this->root.flags = FatEntryFlags::FLAG_DIRECTORY;
    this->content_size = 0;
}


// 4e8585 (client: 4edab5)
RegFile::RegFile(const char* fpath) {

    this->modify_fat = nullptr;

    ResArchiveFile *cfile = new ResArchiveFile();

    FileException::Cause cause = FileException::kNone;
    if (!cfile->Open(fpath, BinaryFile::kRead, &cause)) {
        delete cfile;

        char buf[256];
        sprintf(buf, " Could`t create registry file :%d", static_cast<int>(cause));
        throw std::runtime_error(buf);
    }

    const char* pdot = strchr(fpath, '.');
    const char* pcur = pdot;

    while (pcur != fpath && *pcur != '\\' && *pcur != '/') {
        pcur--;
    }

    if (pcur != fpath) {
        pcur++;
    }

    int32_t cpylen = static_cast<int32_t>(pdot - pcur);
    if (cpylen > 15) {
        cpylen = 15;
    }

    memcpy(this->root.name, pcur, cpylen);
    memset(this->root.name + cpylen, 0, 15 - cpylen);

    this->file = nullptr;
    this->fat_data = nullptr;
    this->pdata = nullptr;

    try {
        this->ReadFromFile(cfile);
    } catch (...) {
        delete cfile;
        if (this->fat_data != nullptr) {
            free(this->fat_data);
            this->fat_data = nullptr;
        }
        if (this->pdata != nullptr) {
            free(this->pdata);
            this->pdata = nullptr;
        }
        throw;
    }

    delete cfile;
}

// 4e9989 (client: 4eeeb9)
RegFile::~RegFile() {
    if (this->fat_data) {
        free(this->fat_data);
    }

    if (this->pdata) {
        free(this->pdata);
    }
}




// 4eca9e (client: 4f1f4e)
FatEntry* ResBase::Find(FatEntry* node, const char* fname) {
    if (!node) {
        return nullptr;
    }

    FatEntry* searchBase = this->fat_data + node->offset;

    if (node->flags.is_sorted != 0 && node->size != 0) {
        FatEntry tmp;
        tmp.SetName(fname);
        return (FatEntry*)bsearch(&tmp, searchBase, node->size, sizeof(FatEntry), FatEntry::NameCompare);
    }

    for (int i = 0; i < node->size; i++) {
        if (_strnicmp(fname, searchBase[i].name, 15) == 0) {
            return &searchBase[i];
        }
    }

    return nullptr;
}


// 4ecb78 (client: 4f2028)
FatEntry* ResBase::FindNext(FatEntry* node, const char** fpath) {

    // 10.02.2026
    // fix for const char use
    char buf[256];
    int buflen = 0;

    const char* pchar = *fpath;
    while (*pchar != '\\' && *pchar != '/' && *pchar != 0) {
        buf[buflen] = *pchar;
        buflen++;

        pchar++;
    }

    buf[buflen] = 0;

    FatEntry *node_find = this->Find(node, buf);

    if (*pchar == 0) {
        *fpath = pchar;
    } else {
        *fpath = pchar + 1;
    }

    return node_find;
}

// 4ec956 (client: 4f1e06)
FatEntry* ResBase::TracePath(const char* fpath) {
    const char* start = fpath;
    char* pchar = this->root.name;
    for (; *fpath != '\\' && *fpath != '/' && *fpath != 0 && *pchar != 0; fpath++, pchar++) {
        if (*fpath != *pchar) {
            return nullptr;
        }
    }

    if (fpath != start && (*pchar != 0 || (*fpath != '\\' && *fpath != '/' && *fpath != 0))) {
        return nullptr;
    }

    if (*fpath != 0) {
        fpath++;
    }

    FatEntry* node = &this->root;

    while (true) {
        if (*fpath == 0) {
            return node;
        }

        if (node == nullptr) {
            break;
        }

        if ((node->flags & FatEntryFlags::DIR_OR_DELETED_MASK) != FatEntryFlags::FLAG_DIRECTORY) {
            return nullptr;
        }

        node = this->FindNext(node, &fpath);
    }
    return nullptr;
}

// 4ec8f4 (client: 4f1da4)
void ResBase::GrowFat() {

    if (this->fat_size + 1 >= this->size) {
        this->size += 1 + (this->size / 4);
        this->fat_data = (FatEntry*)realloc(this->fat_data, this->size * sizeof(FatEntry));
        if (this->fat_data == nullptr) {
            throw std::bad_alloc();
        }
    }
}

// 4ecc05 (client: 4f20b5)
void ResBase::AccumulateSize(FatEntry* node) {
    thread_local int s_FatWalkAbort = 0;

    if ((node->flags & FatEntryFlags::DIR_OR_DELETED_MASK) == 0) {
        node->flags.is_deleted = 1;

        int8_t tmp = node->flags.value_type;
        if (tmp != FatEntryFlags::TYPE_INT && tmp != FatEntryFlags::TYPE_DOUBLE) {
            this->content_size += node->size;
        }
    } else if ((node->flags & FatEntryFlags::DIR_OR_DELETED_MASK) == FatEntryFlags::FLAG_DIRECTORY) {
        node->flags.is_deleted = 1;

        uint32_t cnt = 0;
        while (cnt < node->size) {
            this->AccumulateSize(this->fat_data + node->offset + cnt);

            if (s_FatWalkAbort) {
                break;
            }

            cnt++;
        }
    }
}

// 4ec553 (client: 4f1a03)
void ResBase::CopyFatExcluding(FatEntry* newFat, int* pCount, const FatEntry* srcFat, const FatEntry* srcRoot, FatEntry* node, FatEntry* dstRoot) {

    int32_t newSize = 0;
    int32_t fatOffset = *pCount;

    if (srcRoot == node) {
        fatOffset = this->fat_size - node->size;
        g_lastDstRoot = dstRoot;
    }

    const uint32_t srcOffset = srcRoot->offset;

    dstRoot->offset = fatOffset;
    dstRoot->SetName(srcRoot->name);
    dstRoot->flags = srcRoot->flags & (~FatEntryFlags::FLAG_SORTED);
    dstRoot->magic = srcRoot->magic;

    for (uint32_t i = 0; i < srcRoot->size; i++) {
        if ((srcFat[srcOffset + i].flags & FatEntryFlags::DIR_OR_DELETED_MASK) == 0) {
            newFat[fatOffset] = srcFat[srcOffset + i];

            fatOffset++;
            newSize++;
        }
    }

    for (uint32_t i = 0; i < srcRoot->size; i++) {
        if ((srcFat[srcOffset + i].flags & FatEntryFlags::DIR_OR_DELETED_MASK) == FatEntryFlags::FLAG_DIRECTORY) {
            newSize++;
        }
    }

    if (srcRoot != node) {
        *pCount += newSize;
    }

    for (uint32_t i = 0; i < srcRoot->size; i++) {
        if ((srcFat[srcOffset + i].flags & FatEntryFlags::DIR_OR_DELETED_MASK) == FatEntryFlags::FLAG_DIRECTORY) {
            this->CopyFatExcluding(newFat, pCount, srcFat, srcFat + srcOffset + i, node, newFat + fatOffset);
            fatOffset++;
        }
    }

    dstRoot->size = newSize;
}

// 4ec438 (client: 4f18e8)
FatEntry* ResBase::RemoveEntry(FatEntry* node) {
    if (node == this->modify_fat) {
        return node;
    }

    FatEntry *newFat = (FatEntry*)malloc(this->size * sizeof(FatEntry));

    if (newFat == nullptr) {
        throw std::bad_alloc();
        return nullptr;
    }

    int exactSize = 0;
    int aproxSize = this->fat_size - node->size;

    this->CopyFatExcluding(newFat, &exactSize, this->fat_data, &this->root, node, &this->root);

    if (aproxSize != exactSize) {
        for (uint32_t i = 0; i < g_lastDstRoot->size; i++) {
            newFat[exactSize + i] = newFat[aproxSize + i];
        }
    }

    g_lastDstRoot->offset = exactSize;

    exactSize += g_lastDstRoot->size;

    this->fat_size = exactSize;
    free(this->fat_data);

    this->fat_data = newFat;

    this->modify_fat = node;

    return g_lastDstRoot;
}



// 4ec7e0 (client: 4f1c90)
FatEntry* ResBase::AppendEntry(FatEntry** pOldNode, const char* fname) {
    FatEntry* oldFat = this->fat_data; // save old pointer

    this->GrowFat();

    if (*pOldNode != &this->root) {
        *pOldNode = this->fat_data + (*pOldNode - oldFat);
    }

    FatEntry *fndNode = this->Find(*pOldNode, fname);
    if (fndNode != nullptr) {
        this->AccumulateSize(fndNode);
    }

    this->fat_size++;

    FatEntry *node = this->fat_data + (*pOldNode)->offset + (*pOldNode)->size;

    (*pOldNode)->size++;
    (*pOldNode)->flags.is_sorted = 0;

    node->SetName(fname);
    node->magic = 0;
    return node;
}


// 4ec736 (client: 4f1be6)
void ResBase::SortTree(FatEntry* root) {
    for (uint32_t i = 0; i < root->size; i++) {
        if ((this->fat_data[root->offset + i].flags & FatEntryFlags::DIR_OR_DELETED_MASK) == FatEntryFlags::FLAG_DIRECTORY) {
            this->SortTree(this->fat_data + root->offset + i);
        }
    }
    if (root->size != 0) {
        qsort(this->fat_data + root->offset, root->size, sizeof(FatEntry), FatEntry::NameCompare);
        root->flags.is_sorted = 1;
    }
}

// 4e8396 (client: 4ed8c6)
void ResBase::WriteToFile(BinaryFile* cfile, int32_t offset) {
    this->SortTree(&this->root);

    if (offset != -1) {
        cfile->Seek(offset, 0);
    }

    cfile->Write(&this->root.magic, 4);
    cfile->Write(&this->root.offset, 4);
    cfile->Write(&this->root.size, 4);
    cfile->Write(&this->root.flags, 4);
    cfile->Write(&this->fat_size, 4);
    cfile->Write(&this->content_size, 4);
    cfile->Write(this->fat_data, this->fat_size * sizeof(FatEntry));
    cfile->Write(&this->memory_size, 4);
    cfile->Write(this->pdata, this->memory_size);
}

// 4e819c (client: 4ed6cc)
void ResBase::ReadFromFile(BinaryFile* cfile, int32_t offset) {
    if (offset != -1) {
        cfile->Seek(offset, 0);
    }

    cfile->Read(&this->root.magic, 4);

    if (this->root.magic != RES_ARCHIVE_MAGIC) {
        throw std::runtime_error("bad signature");
    }

    cfile->Read(&this->root.offset, 4);
    cfile->Read(&this->root.size, 4);
    cfile->Read(&this->root.flags, 4);
    cfile->Read(&this->fat_size, 4);
    cfile->Read(&this->content_size, 4);

    if (this->fat_data == nullptr) {
        this->fat_data = (FatEntry*)malloc(this->fat_size * sizeof(FatEntry));
    } else {
        if (this->fat_size == 0) {
            this->fat_data = (FatEntry*)realloc(this->fat_data, 1 * sizeof(FatEntry));
        } else {
            this->fat_data = (FatEntry*)realloc(this->fat_data, this->fat_size * sizeof(FatEntry));
        }
    }

    if (this->fat_data == nullptr) {
        throw std::bad_alloc();
        return;
    }

    cfile->Read(this->fat_data, this->fat_size * sizeof(FatEntry));

    this->size = this->fat_size;

    cfile->Read(&this->memory_size, 4);

    this->fat_offset = this->memory_size;

    if (this->pdata == nullptr) {
        this->pdata = (uint8_t *)malloc(this->memory_size);
    } else {
        if (this->memory_size == 0) {
            this->pdata = (uint8_t*)realloc(this->pdata, 1);
        } else {
            this->pdata = (uint8_t*)realloc(this->pdata, this->memory_size);
        }
    }

    if (this->pdata == nullptr) {
        throw std::bad_alloc();
        return;
    }

    if (this->memory_size != 0) {
        cfile->Read(this->pdata, this->memory_size);
    }
}

// 4ec8c6 (client: 4f1d76)
FatEntry* ResBase::CreateEntry(const char* fpath, const char* fname) {
    FatEntry* pathNode = this->TracePath(fpath);
    return this->AppendEntry(&pathNode, fname);
}

// 4ea183 (client: 4ef6b3)
FatEntry* ResBase::RecreateEntry(const char* fpath, const char* fname) {
    FatEntry *pathNode = this->TracePath(fpath);
    if (pathNode == nullptr) {
        return nullptr;
    }

    this->RemoveEntry(pathNode);

    FatEntry* node = this->CreateEntry(fpath, fname);
    node->offset = this->fat_size;
    node->size = 0;
    node->flags = FatEntryFlags::FLAG_DIRECTORY;
    return node;
}

// 4eca16 (client: 4f1ec6)
FatEntry* ResBase::RequireFileEntry(const char* fpath) {
    FatEntry* node = this->TracePath(fpath);
    if (node == nullptr) {
        throw FileException(FileException::kFileNotFound);
    }

    if ((node->flags & FatEntryFlags::DIR_OR_DELETED_MASK) == 0) {
        throw FileException(FileException::kBadPath);
    }

    return node;
}

// 4eca63 (client: 4f1f13)
FatEntry* ResBase::FindEntry(const char* fpath) {
    FatEntry* node = this->TracePath(fpath);

    if (node != nullptr && (node->flags & (FatEntryFlags::FLAG_DELETED | FatEntryFlags::FLAG_SORTED)) != 0) {
        return nullptr;
    }

    return node;
}

// 4e5d55 (client: 4eb285)
FatInfo* ResBase::GetFatInfo(const char* fpath) {
    FatEntry* node = this->FindEntry(fpath);
    if (node == nullptr) {
        return nullptr;
    }

    if (node->flags.is_substituted != 0) {
        return FATINFO_T1;
    }

    FatInfo *info = new FatInfo();
    info->file = this->file;
    info->offset = node->offset;
    info->size = node->size;

    return info;
}


// 4ea2d2 (client: 4ef802)
int ResBase::GetSizedString(const char* fpath, const char* fname, const char* defval, char* out, uint32_t sz) {
    if (sz == 0) {
        return 0;
    }

    FatEntry *nodepath = this->Find(&this->root, fpath);
    FatEntry *node = this->Find(nodepath, fname);

    if (node == nullptr) {
        uint32_t copylen = strlen(defval);
        if (copylen >= sz) {
            copylen = sz - 1;
        }
        memcpy(out, defval, copylen);
        out[copylen] = '\0';
        return copylen;
    }

    char buf[64];

    int ntype = node->flags.value_type;
    switch (ntype) {
    case FatEntryFlags::TYPE_STRING: {
        uint32_t copylen = (sz - 1 < node->size) ? (sz - 1) : node->size;
        memcpy(out, (char *)this->pdata + node->offset, copylen);
        out[copylen] = '\0';
        break;
    }

    case FatEntryFlags::TYPE_INT:
        snprintf(buf, sizeof(buf), "%d", (int32_t)node->offset);
        strncpy(out, buf, sz - 1);
        out[sz - 1] = '\0';
        break;

    case FatEntryFlags::TYPE_DOUBLE:
        snprintf(buf, sizeof(buf), "%d", (int32_t)node->offset);
        strncpy(out, buf, sz - 1);
        out[sz - 1] = '\0';
        break;

    case FatEntryFlags::TYPE_INT_ARRAY: {
        out[0] = '\0';
        char *pout = out;
        for (uint32_t i = 0; i < node->size / 4; i++) {
            snprintf(buf, sizeof(buf), "%d%s", *((int32_t *)(this->pdata + node->offset) + i),
                (i < (node->size / 4) - 1) ? "," : "");

            uint32_t ln = strlen(buf);
            if (sz < (uint32_t)(pout - out) + ln + 2) {
                break;
            }

            memcpy(pout, buf, ln + 1);
            pout += ln;
        }
    }
        break;

    case FatEntryFlags::TYPE_STRING_ARRAY:
        if (sz >= 2 && node->size >= 4) {
            uint32_t copylen = (sz - 2 < node->size - 4) ? (sz - 2) : (node->size - 4);
            memcpy(out, (uint8_t *)this->pdata + 4 + node->offset, copylen);
            out[copylen] = '\0';
            out[sz - 2] = '\0';
            out[sz - 1] = '\0';
        } else {
            out[0] = '\0';
        }
        break;

    case FatEntryFlags::TYPE_DOUBLE_ARRAY: {
        out[0] = '\0';
        char *pout = out;
        for (uint32_t i = 0; i < node->size / 8; i++) {
            snprintf(buf, sizeof(buf), "%g%s", *((double*)(this->pdata + node->offset) + i),
                (i < (node->size / 8) - 1) ? "," : "");

            uint32_t ln = strlen(buf);
            if (sz < (uint32_t)(pout - out) + (ln + 2)) {
                break;
            }
            memcpy(pout, buf, ln + 1);
            pout += ln;
        }
    }
        break;

    default:
        throw std::runtime_error("UNKNOWN TYPE. CANT CONVERT");
        break;
    }

    return strlen(out);
}


// 4e99c4 (client: 4eeef4)
void ResBase::RebuildFat() {
    this->modify_fat = nullptr;
    this->content_size = 0;

    this->RemoveEntry(&this->root);

    FatEntry** pnodes = new FatEntry*[this->fat_size + 1]();

    if (pnodes == nullptr) {
        throw std::bad_alloc();
        return;
    }

    FatEntry tmp;
    tmp.size = 0;
    tmp.offset = 0;

    pnodes[0] = &tmp;

    uint32_t idx = 0;
    uint32_t n = 1;
    for ( idx = 0; idx < this->fat_size; idx++) {
        if ((this->fat_data[idx].flags & FatEntryFlags::DIR_OR_DELETED_MASK) == 0) {
            int tp = this->fat_data[idx].flags.value_type;
            if (tp != FatEntryFlags::TYPE_INT && tp != FatEntryFlags::TYPE_DOUBLE) {
                pnodes[n] = this->fat_data + idx;
                n++;
            }
        }
    }

    if (n > 1) {
        qsort(pnodes, n, sizeof(FatEntry *), FatEntry::SortCompare);

        for (idx = 0; idx < n - 1; idx++) {
            uint32_t of = pnodes[idx + 1]->offset - (pnodes[idx]->offset + pnodes[idx]->size);
            if (of != 0) {
                FatEntry* nd = pnodes[idx + 1];
                memmove(this->pdata + nd->offset - of, this->pdata + nd->offset, nd->size);
                nd->offset -= of;
            }
        }
    }

    this->memory_size = pnodes[idx]->offset + pnodes[idx]->size;
    this->content_size = 0;

    delete[] pnodes;
}

uint32_t ResBase::AllocData(uint32_t size) {
    if (this->fat_offset <= this->memory_size + size) {
        if (this->memory_size / 8 < this->content_size) {
            this->RebuildFat();
        }
        if (this->fat_offset <= this->memory_size + size) {
            this->fat_offset += size + (this->fat_offset / 8);
            this->pdata = (uint8_t*)realloc(this->pdata, this->fat_offset);

            if (this->pdata == nullptr) {
                throw std::bad_alloc();
            }
        }
    }
    uint32_t off = this->memory_size;
    this->memory_size += size;
    return off;
}

void ResBase::AllocNodeData(FatEntry*& node, const char* fpath, const char* fname, uint32_t size) {
    node->size = 0;
    FatEntry* oldFat = this->fat_data;
    uint32_t offset = this->AllocData(size);
    if (this->fat_data != oldFat) {
        node = this->Find(this->Find(&this->root, fpath), fname);
    }
    node->size = size;
    node->offset = offset;
}

// 4ea73d (client: 4efc6d)
void ResBase::SetString(const char* fpath, const char* fname, const char* str) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        if (nodePath == nullptr) {
            nodePath = this->RecreateEntry(this->root.name, fpath);
        }

        node = this->RemoveEntry(nodePath);
        node = this->AppendEntry(&node, fname);
        node->flags = FatEntryFlags::MakeValue(FatEntryFlags::TYPE_STRING);
        node->offset = this->memory_size;
        this->AllocNodeData(node, fpath, fname, 0);
    }

    if (node->flags.value_type != FatEntryFlags::TYPE_STRING) {
        throw std::runtime_error("not a string associated with specified key");
    }

    uint32_t ln = static_cast<uint32_t>(strlen(str) + 1);
    if (node->size < ln) {
        this->content_size += node->size;
        this->AllocNodeData(node, fpath, fname, ln);
    } else {
        this->content_size += (node->size - ln);
    }

    strcpy((char *)this->pdata + node->offset, str);
}


// 4ea928 (client: 4efe58)
void ResBase::SetInt(const char* fpath, const char* fname, int32_t val) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        if (nodePath == nullptr) {
            nodePath = this->RecreateEntry(this->root.name, fpath);
        }

        node = this->RemoveEntry(nodePath);
        node = this->AppendEntry(&node, fname);
        node->flags = FatEntryFlags::MakeValue(FatEntryFlags::TYPE_INT);
        node->size = 0;
        node->offset = val;
    } else {
        if (node->flags.value_type != FatEntryFlags::TYPE_INT) {
            throw std::runtime_error("not an int associated with specified key");
        }
        node->offset = val;
    }
}

// 4eaa8b (client: 4effbb)
void ResBase::SetDouble(const char* fpath, const char* fname, double val) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        if (nodePath == nullptr) {
            nodePath = this->RecreateEntry(this->root.name, fpath);
        }

        node = this->RemoveEntry(nodePath);
        node = this->AppendEntry(&node, fname);
        node->flags = FatEntryFlags::MakeValue(FatEntryFlags::TYPE_DOUBLE);
        //node->size = 0;
        *(double *)&node->offset = val;
    } else {
        if (node->flags.value_type != FatEntryFlags::TYPE_DOUBLE) {
            throw std::runtime_error("not an double associated with specified key");

        //node->size = 0;
        }
        *(double*)&node->offset = val;
    }
}


// 4eb2a3 (client: 4f07d3)
void ResBase::SetInt8Array(const char* fpath, const char* fname, std::vector<uint8_t>& array) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        if (nodePath == nullptr) {
            nodePath = this->RecreateEntry(this->root.name, fpath);
        }

        node = this->RemoveEntry(nodePath);
        node = this->AppendEntry(&node, fname);
        node->flags = FatEntryFlags::MakeValue(FatEntryFlags::TYPE_INT_ARRAY);
        node->offset = this->memory_size;
        this->AllocNodeData(node, fpath, fname, 0);
    }

    if (node->flags.value_type != FatEntryFlags::TYPE_INT_ARRAY) {
        throw std::runtime_error("not an int array associated with specified key");
    }

    uint32_t ln = IntSize(array) * 4;
    if (node->size < ln) {
        this->content_size += node->size;
        this->AllocNodeData(node, fpath, fname, ln);
    } else {
        this->content_size += node->size - ln;
    }

    for (uint32_t i = 0; i < IntSize(array); i++) {
        *(uint32_t*)(this->pdata + node->offset + i * 4) = array[i];
    }
}


// 4eb43a (client: 4f096a)
void ResBase::SetInt16Array(const char* fpath, const char* fname, std::vector<uint16_t>& array) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        if (nodePath == nullptr) {
            nodePath = this->RecreateEntry(this->root.name, fpath);
        }

        node = this->RemoveEntry(nodePath);
        node = this->AppendEntry(&node, fname);
        node->flags = FatEntryFlags::MakeValue(FatEntryFlags::TYPE_INT_ARRAY);
        node->offset = this->memory_size;
        this->AllocNodeData(node, fpath, fname, 0);
    }

    if (node->flags.value_type != FatEntryFlags::TYPE_INT_ARRAY) {
        throw std::runtime_error("not an int array associated with specified key");
    }

    uint32_t ln = IntSize(array) * 4;
    if (node->size < ln) {
        this->content_size += node->size;
        this->AllocNodeData(node, fpath, fname, ln);
    } else {
        this->content_size += node->size - ln;
    }

    for (uint32_t i = 0; i < IntSize(array); i++) {
        *(uint32_t*)(this->pdata + node->offset + i * 4) = array[i];
    }
}


// 4eb5d2 (client: 4f0b02)
void ResBase::SetInt32Array(const char* fpath, const char* fname, std::vector<uint32_t>& array) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        if (nodePath == nullptr) {
            nodePath = this->RecreateEntry(this->root.name, fpath);
        }

        node = this->RemoveEntry(nodePath);
        node = this->AppendEntry(&node, fname);
        node->flags = FatEntryFlags::MakeValue(FatEntryFlags::TYPE_INT_ARRAY);
        node->offset = this->memory_size;
        this->AllocNodeData(node, fpath, fname, 0);
    }

    if (node->flags.value_type != FatEntryFlags::TYPE_INT_ARRAY) {
        throw std::runtime_error("not an int array associated with specified key");
    }

    uint32_t ln = IntSize(array) * 4;
    if (node->size < ln) {
        this->content_size += node->size;
        this->AllocNodeData(node, fpath, fname, ln);
    } else {
        this->content_size += node->size - ln;
    }

    for (uint32_t i = 0; i < IntSize(array); i++) {
        *(uint32_t*)(this->pdata + node->offset + i * 4) = array[i];
    }
}


// 4ea69d (client: 4efbcd)
std::string ResBase::GetValueString(const char* fpath, const char* fname, const char* defval) {

    char buf[0x800];
    this->GetSizedString(fpath, fname, defval, buf, 0x800);
    return buf;
}

// 4ea8af (client: 4efddf)
int32_t ResBase::GetInt(const char* fpath, const char* fname, int32_t defval) {

    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        return defval;
    }

    if (node->flags.value_type != FatEntryFlags::TYPE_INT) {
        throw std::runtime_error("not an int associated with specified key");
    }

    return node->offset;
}

// 4eaa06 (client: 4eff36)
double ResBase::GetDouble(const char* fpath, const char* fname, double defval) {

    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        return defval;
    }

    if (node->flags.value_type != FatEntryFlags::TYPE_DOUBLE) {
        throw std::runtime_error("not an double associated with specified key");
    }

    return *(double *)&node->offset;
}

// 4eab6b (client: 4f009b)
int ResBase::GetAllNodeNames(char* pbuf, int bufsz) {
    if (bufsz <= 0) {
        return 0;
    }
    int out_len = 0;
    for (uint32_t i = 0; i < this->root.size; i++) {
        const char* name = this->fat_data[this->root.offset + i].name;
        int ln = strlen(name);
        int remaining = bufsz - out_len - 1; // keep 1 byte for final terminator
        if (ln + 1 <= remaining) {
            ln++;
        } else {
            ln = remaining;
        }

        if (ln <= 1) {
            *pbuf = 0;
            return out_len;
        }

        memcpy(pbuf, name, ln - 1);
        pbuf[ln - 1] = 0;
        pbuf += ln;
        out_len += ln;
    }
    *pbuf = 0;
    return out_len;
}


// 4eaca7 (client: 4f01d7)
int ResBase::GetInt8Array(const char* fpath, const char* fname, std::vector<uint8_t>* array) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        return 0;
    }

    int tp = node->flags.value_type;
    if (tp == FatEntryFlags::TYPE_INT_ARRAY) {
        array->resize(node->size / 4);
        for (int i = 0; i < node->size / 4; i++) {
            (*array)[i] = *(int32_t*)(this->pdata + node->offset + i * 4);
        }

        return 1;
    }

    if (tp == FatEntryFlags::TYPE_INT) {
        array->resize(1);
        (*array)[0] = node->offset;
        return 1;
    }

    throw std::runtime_error("not an int array associated with specified key");
    return 0;
}

// 4ead9d (client: 4f02cd)
int ResBase::GetInt16Array(const char* fpath, const char* fname, std::vector<uint16_t>* array) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        return 0;
    }

    int tp = node->flags.value_type;
    if (tp == FatEntryFlags::TYPE_INT_ARRAY) {
        array->resize(node->size / 4);
        for (int i = 0; i < node->size / 4; i++) {
            (*array)[i] = *(int32_t*)(this->pdata + node->offset + i * 4);
        }

        return 1;
    }

    if (tp == FatEntryFlags::TYPE_INT) {
        array->resize(1);
        (*array)[0] = (uint8_t)node->offset;
        return 1;
    }

    throw std::runtime_error("not an int array associated with specified key");
    return 0;
}

// 4eae99 (client: 4f03c9)
int ResBase::GetInt32Array(const char* fpath, const char* fname, std::vector<uint32_t>* array) {
    //same as 4eafb6?
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        return 0;
    }

    int tp = node->flags.value_type;
    if (tp == FatEntryFlags::TYPE_INT_ARRAY) {
        array->resize(node->size / 4);
        for (int i = 0; i < node->size / 4; i++) {
            (*array)[i] = *(uint32_t*)(this->pdata + node->offset + i * 4);
        }

        return 1;
    }

    if (tp == FatEntryFlags::TYPE_INT) {
        array->resize(1);
        (*array)[0] = (uint8_t)node->offset;
        return 1;
    }

    if (tp == FatEntryFlags::TYPE_STRING && node->size <= 1) {
        array->clear();
        return 1;
    }

    throw std::runtime_error("not an int array associated with specified key");
    return 0;
}

// 4eafb6 (client: 4f04e6)
int ResBase::GetInt32Array(const char* fpath, const char* fname, std::vector<int32_t>* array) {
    //same as 4eae99?
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        return 0;
    }

    int tp = node->flags.value_type;
    if (tp == FatEntryFlags::TYPE_INT_ARRAY) {
        array->resize(node->size / 4);
        for (int i = 0; i < node->size / 4; i++) {
            (*array)[i] = *(int32_t*)(this->pdata + node->offset + i * 4);
        }

        return 1;
    }

    if (tp == FatEntryFlags::TYPE_INT) {
        array->resize(1);
        (*array)[0] = (uint8_t)node->offset;
        return 1;
    }

    if (tp == FatEntryFlags::TYPE_STRING && node->size <= 1) {
        array->clear();
        return 1;
    }

    throw std::runtime_error("not an int array associated with specified key");
    return 0;
}


// 4eb0d3 (client: 4f0603)
int ResBase::GetStringArray(const char* fpath, const char* fname, std::vector<std::string>* array) {
    FatEntry* nodePath = this->Find(&this->root, fpath);
    FatEntry* node = this->Find(nodePath, fname);

    if (node == nullptr) {
        return 0;
    }

    int tp = node->flags.value_type;

    if (tp != FatEntryFlags::TYPE_STRING_ARRAY && tp != FatEntryFlags::TYPE_STRING) {
        throw std::runtime_error("not an string array associated with specified key");
        return 0;
    }

    int32_t count = 0;
    char* dat = (char *)this->pdata + node->offset;
    char* datstart = dat;
    if (tp == FatEntryFlags::TYPE_STRING) {
        array->resize(1);
        count = 1;
    } else {
        count = *(int32_t*)(dat);
        dat += 4;
        array->resize(count);
    }

    int i = 0;
    // Patch-only safety: never index past the element count. The retail loop is bounded by the
    // data size alone (4eb192) and writes past the array when a node holds more strings than
    // its count says.
    for (; i < count; i++) {
        if ((dat - datstart) >= node->size) {
            break;
        }

        (*array)[i] = dat;
        int ln = strlen(dat);
        dat += ln + 1;

    }

    return 1;
}





// 4e6f30 (client: 4ec460)
void FatEntry::SetName(const char* resname) {
    size_t sVar1;
    int local_8;

    if (resname != this->name) {
        size_t len = strlen(resname);
        if (len > 15) {
            this->flags.name_truncated = 1;
        }

        if (len + 1 > 15) {
            len = 15;
        }

        this->name[len] = 0;
        strncpy(this->name, resname, len);
    }
}

// 4ecd2a (client: 4f21da)
int FatEntry::NameCompare(const void* key, const void* datum) {
    return strcmp(((FatEntry*)key)->name, ((FatEntry*)datum)->name);
}

// 4eccd1 (client: 4f2181)
int FatEntry::SortCompare(const void* a, const void* b) {
    const FatEntry *_a = *(const FatEntry**)a;
    const FatEntry *_b = *(const FatEntry**)b;
    if (_b->offset < _a->offset) {
        return 1;
    } else if (_a->offset == _b->offset) {
        if (_b->size < _a->size) {
            return 1;
        } else {
            return 0;
        }
    } else {
        return -1;
    }
}
#if defined(A2CLIENT) || defined(A2EDITOR)
// TestMap from a2mgr resource_control.cpp: paths inside the archive
// namespaces are loaded unchanged; everything else may be overridden on disk
static bool TangarTestMapPath(const char* file)
{
    std::string filename = file;
    for (char& ch : filename) {
        if (ch == 0x5C) { // backslash
            ch = '/';
        }
    }
    for (char& ch : filename) {
        ch = (char)tolower((unsigned char)ch);
    }
    static const char* prefixes[] = {
        "graphics/", "locale/", "main/", "movies/", "music/",
        "patch/", "scenario/", "sfx/", "speech/", "video/", "world/",
    };
    for (const char* prefix : prefixes) {
        if (filename.find(prefix) == 0) {
            return false;
        }
    }
    return true;
}
#endif
