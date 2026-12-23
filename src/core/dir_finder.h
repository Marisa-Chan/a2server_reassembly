#pragma once

#include <cctype>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "core/datetime.h"
#include "core/fs_util.h"

struct DirEntry {
    std::string path;
    std::string filename;
    bool is_directory = false;
    std::filesystem::file_time_type last_write_time{};
};

inline bool GlobMatchCaseInsensitive(const std::string& pattern, const std::string& text) {
    // Win32 FindFirstFile convention: "*." matches filenames without an extension.
    if (pattern == "*.") {
        const size_t dot = text.find('.');
        return dot == std::string::npos || dot == text.size() - 1;
    }

    size_t pi = 0;
    size_t ti = 0;
    size_t star_p = std::string::npos;
    size_t star_t = 0;

    while (ti < text.size()) {
        if (pi < pattern.size() &&
            (pattern[pi] == '?' ||
             std::tolower(static_cast<unsigned char>(pattern[pi])) ==
                 std::tolower(static_cast<unsigned char>(text[ti])))) {
            ++pi;
            ++ti;
        } else if (pi < pattern.size() && pattern[pi] == '*') {
            star_p = pi++;
            star_t = ti;
        } else if (star_p != std::string::npos) {
            pi = star_p + 1;
            ti = ++star_t;
        } else {
            return false;
        }
    }

    while (pi < pattern.size() && pattern[pi] == '*') {
        ++pi;
    }

    return pi == pattern.size();
}

inline std::vector<DirEntry> FindMatchingFiles(const std::string& raw_pattern) {
    namespace fs = std::filesystem;
    const std::string pattern = FsNormalizePath(raw_pattern);
    std::vector<DirEntry> result;
    std::error_code ec;

    const bool has_wildcard = pattern.find('*') != std::string::npos ||
                              pattern.find('?') != std::string::npos;
    if (!has_wildcard) {
        const fs::path p(FsResolvePath(pattern));
        const fs::file_status st = fs::status(p, ec);
        if (!ec && fs::exists(st)) {
            DirEntry entry;
            entry.path = p.string();
            entry.filename = p.filename().string();
            entry.is_directory = fs::is_directory(st);
            entry.last_write_time = fs::last_write_time(p, ec);
            result.push_back(std::move(entry));
        }
        return result;
    }

    const fs::path pattern_path(pattern);
    const fs::path dir_path = pattern_path.has_parent_path()
        ? fs::path(FsResolvePath(pattern_path.parent_path().string()))
        : fs::path(".");
    const std::string mask = pattern_path.filename().string();

    fs::directory_iterator it(dir_path, ec);
    if (ec) {
        return result;
    }

    for (const auto& de : it) {
        const std::string fname = de.path().filename().string();
        if (!GlobMatchCaseInsensitive(mask, fname)) {
            continue;
        }

        std::error_code item_ec;
        DirEntry entry;
        entry.path = de.path().string();
        entry.filename = fname;
        entry.is_directory = de.is_directory(item_ec);
        entry.last_write_time = de.last_write_time(item_ec);
        result.push_back(std::move(entry));
    }

    return result;
}

inline DateTime FileTimeToDateTime(std::filesystem::file_time_type ftime) {
    using namespace std::chrono;
    const auto sctp = time_point_cast<system_clock::duration>(
        ftime - std::filesystem::file_time_type::clock::now() + system_clock::now());
    return DateTime(system_clock::to_time_t(sctp));
}
