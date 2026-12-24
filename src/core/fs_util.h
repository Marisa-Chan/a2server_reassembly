#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

inline std::string FsNormalizePath(const char* path) {
    if (path == nullptr) {
        return "";
    }
    std::string out(path);
#ifndef _WIN32
    std::replace(out.begin(), out.end(), '\\', '/');
#endif
    return out;
}

inline std::string FsNormalizePath(const std::string& path) {
    return FsNormalizePath(path.c_str());
}

// On POSIX, normalizes '\' -> '/' and resolves path components case-insensitively
// against the filesystem when an exact-case match does not exist (preserving
// requested leaf names for not-yet-created files/directories). On Windows, returns
// the path unchanged.
std::string FsResolvePath(const char* path);

inline std::string FsResolvePath(const std::string& path) {
    return FsResolvePath(path.c_str());
}

inline bool FsIsAbsolutePath(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    if (path[0] == '\\' || path[0] == '/') {
        return true;
    }
    return path.size() >= 2 && path[1] == ':';
}

inline std::string FsJoinPath(const std::string& base, const std::string& child) {
    const std::string norm_child = FsNormalizePath(child);
    if (norm_child.empty()) {
        return FsNormalizePath(base);
    }
    if (base.empty() || FsIsAbsolutePath(norm_child)) {
        return norm_child;
    }
    return (std::filesystem::path(FsNormalizePath(base)) / std::filesystem::path(norm_child))
        .lexically_normal()
        .string();
}

inline std::string FsParentPath(const std::string& path) {
    if (path.empty()) {
        return "";
    }
    return std::filesystem::path(FsNormalizePath(path)).parent_path().string();
}

inline std::string FsFilename(const std::string& path) {
    if (path.empty()) {
        return "";
    }
    return std::filesystem::path(FsNormalizePath(path)).filename().string();
}

inline std::string FsStem(const std::string& path) {
    if (path.empty()) {
        return "";
    }
    return std::filesystem::path(FsNormalizePath(path)).stem().string();
}

inline std::string FsNormalizeDirectoryPath(const std::string& path) {
    if (path.empty()) {
        return "";
    }
    std::error_code ec;
    const std::string norm = FsNormalizePath(path);
    std::filesystem::path p = std::filesystem::absolute(std::filesystem::path(norm), ec);
    if (ec) {
        p = std::filesystem::path(norm);
    }
    std::string out = p.lexically_normal().string();
    while (out.size() > 3 && (out.back() == '\\' || out.back() == '/')) {
        out.pop_back();
    }
    return out;
}

inline bool FsExists(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::path(FsResolvePath(path)), ec) && !ec;
}

inline bool FsIsDirectory(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    return std::filesystem::is_directory(std::filesystem::path(FsResolvePath(path)), ec) && !ec;
}

inline bool FsIsRegularFile(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::status(std::filesystem::path(FsResolvePath(path)), ec);
    return !ec && std::filesystem::exists(st) && !std::filesystem::is_directory(st);
}

inline bool FsCreateDirectory(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(FsResolvePath(path)), ec);
    return !ec;
}

inline bool FsCreateParentDirectories(const std::string& file_path) {
    if (file_path.empty()) {
        return true;
    }
    const std::filesystem::path parent = std::filesystem::path(FsResolvePath(file_path)).parent_path();
    if (parent.empty()) {
        return true;
    }
    std::error_code ec;
    std::filesystem::create_directories(parent, ec);
    return !ec;
}

inline bool FsRemoveFile(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    return std::filesystem::remove(std::filesystem::path(FsResolvePath(path)), ec) && !ec;
}

inline bool FsReplaceFile(const char* src, const char* dst) {
    if (src == nullptr || dst == nullptr) {
        return false;
    }
    std::error_code ec;
    const std::string resolved_src = FsResolvePath(src);
    const std::string resolved_dst = FsResolvePath(dst);
    std::filesystem::remove(std::filesystem::path(resolved_dst), ec);
    ec.clear();
    std::filesystem::rename(std::filesystem::path(resolved_src), std::filesystem::path(resolved_dst), ec);
    return !ec;
}

inline std::string FsGetCurrentDir() {
    std::error_code ec;
    const std::filesystem::path p = std::filesystem::current_path(ec);
    return ec ? std::string() : p.string();
}

inline bool FsGetCurrentDir(char* buf, size_t buf_size) {
    if (buf == nullptr || buf_size == 0) {
        return false;
    }
    const std::string dir = FsGetCurrentDir();
    if (dir.empty()) {
        buf[0] = '\0';
        return false;
    }
    std::strncpy(buf, dir.c_str(), buf_size - 1);
    buf[buf_size - 1] = '\0';
    return true;
}

inline bool FsSetCurrentDir(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    std::filesystem::current_path(std::filesystem::path(FsResolvePath(path)), ec);
    return !ec;
}

inline std::string FsGetTempDir() {
    std::error_code ec;
    const std::filesystem::path p = std::filesystem::temp_directory_path(ec);
    std::string dir = ec ? std::string() : p.string();
    if (!dir.empty() && dir.back() != '\\' && dir.back() != '/') {
        dir.push_back(static_cast<char>(std::filesystem::path::preferred_separator));
    }
    return dir;
}

inline bool FsGetTempDir(char* buf, size_t buf_size) {
    if (buf == nullptr || buf_size == 0) {
        return false;
    }
    const std::string dir = FsGetTempDir();
    std::strncpy(buf, dir.c_str(), buf_size - 1);
    buf[buf_size - 1] = '\0';
    return !dir.empty();
}

std::string FsGetExePath();
std::string FsGetExeDirectory();

extern int32_t g_PathLower;
void pathStrCpy(const char* src, char* dst); // 4e5fd9 (client: 4eb509)
