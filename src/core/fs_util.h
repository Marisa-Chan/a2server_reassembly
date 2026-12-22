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

inline bool FsExists(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::path(FsNormalizePath(path)), ec) && !ec;
}

inline bool FsIsDirectory(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    return std::filesystem::is_directory(std::filesystem::path(FsNormalizePath(path)), ec) && !ec;
}

inline bool FsIsRegularFile(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::status(std::filesystem::path(FsNormalizePath(path)), ec);
    return !ec && std::filesystem::exists(st) && !std::filesystem::is_directory(st);
}

inline bool FsCreateDirectory(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(FsNormalizePath(path)), ec);
    return !ec;
}

inline bool FsRemoveFile(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    std::error_code ec;
    return std::filesystem::remove(std::filesystem::path(FsNormalizePath(path)), ec) && !ec;
}

inline bool FsReplaceFile(const char* src, const char* dst) {
    if (src == nullptr || dst == nullptr) {
        return false;
    }
    std::error_code ec;
    const std::string norm_src = FsNormalizePath(src);
    const std::string norm_dst = FsNormalizePath(dst);
    std::filesystem::remove(std::filesystem::path(norm_dst), ec);
    ec.clear();
    std::filesystem::rename(std::filesystem::path(norm_src), std::filesystem::path(norm_dst), ec);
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
    std::filesystem::current_path(std::filesystem::path(FsNormalizePath(path)), ec);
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
