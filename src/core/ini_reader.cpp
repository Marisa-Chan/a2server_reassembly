#include "core/ini_reader.h"

#include "core/fs_util.h"
#include "core/parse_util.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace ini_reader {

namespace {

std::string MakeVisitKey(const std::string& path, bool canonicalize) {
    if (!canonicalize) {
        return path;
    }
    std::error_code ec;
    std::string norm = std::filesystem::absolute(std::filesystem::path(path), ec)
        .lexically_normal().string();
    return ToLower(norm);
}

int32_t ReadFileInternal(const std::string& filename,
                         const Callbacks& cb,
                         std::vector<std::string>* visited,
                         bool is_root) {
    if (is_root && cb.record_root_in_visited) {
        std::string root_key = MakeVisitKey(filename, cb.canonicalize_visited);
        if (std::find(visited->begin(), visited->end(), root_key) == visited->end()) {
            visited->push_back(root_key);
        }
    }

    std::ifstream f_cfg(FsResolvePath(filename).c_str(), std::ios::in);
    if (!f_cfg.is_open()) {
        return -1;
    }

    std::string line;
    std::string section = "root";
    int32_t line_no = 0;
    bool first_line = true;

    while (std::getline(f_cfg, line)) {
        ++line_no;
        if (first_line) {
            first_line = false;
            if (line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
        }

        StripComments(&line);
        line = Trim(line);
        if (line.empty()) {
            continue;
        }

        if (line[0] == '!') {
            if (line.size() >= 9 && ToLower(line.substr(0, 9)) == "!include ") {
                std::string inc_raw = Trim(line.substr(9));
                std::string inc;
                if (!Unquote(inc_raw, &inc, false)) {
                    inc = inc_raw;
                }
                if (cb.on_before_include) {
                    cb.on_before_include(filename, inc, line_no);
                }
                if (!inc.empty()) {
                    std::string resolved_inc = cb.resolve_include
                        ? cb.resolve_include(filename, inc)
                        : inc;
                    std::string key = MakeVisitKey(resolved_inc, cb.canonicalize_visited);
                    if (std::find(visited->begin(), visited->end(), key) == visited->end()) {
                        visited->push_back(key);
                        int32_t err = ReadFileInternal(resolved_inc, cb, visited, false);
                        if (err != 0 && cb.on_include_error) {
                            cb.on_include_error(resolved_inc, err);
                        }
                    } else if (cb.on_include_cycle) {
                        cb.on_include_cycle(filename, resolved_inc, line_no);
                    }
                }
            }
            continue;
        }

        if (line[0] == '[') {
            size_t close_pos = line.find(']');
            if (close_pos == std::string::npos) {
                if (cb.strict_brackets) {
                    return line_no;
                }
                continue;
            }
            std::string next_section = ToLower(Trim(line.substr(1, close_pos - 1)));
            if (cb.on_section && !cb.on_section(next_section, line_no)) {
                return line_no;
            }
            section = std::move(next_section);
            continue;
        }

        if (cb.is_raw_section && cb.is_raw_section(section)) {
            if (cb.on_raw_line && !cb.on_raw_line(filename, section, line, line_no)) {
                return line_no;
            }
            continue;
        }

        std::string key;
        std::string value;
        size_t eq_pos = line.find('=');
        if (eq_pos != std::string::npos) {
            key = ToLower(Trim(line.substr(0, eq_pos)));
            value = Trim(line.substr(eq_pos + 1));
        } else {
            if (cb.require_equals) {
                continue;
            }
            key = ToLower(Trim(line));
            value.clear();
        }

        std::string unquoted;
        if (!Unquote(value, &unquoted, cb.strict_quotes)) {
            return line_no;
        }
        value = std::move(unquoted);

        if (cb.on_entry && !cb.on_entry(filename, section, key, value, line, line_no)) {
            return line_no;
        }
    }

    return 0;
}

} // namespace

void StripComments(std::string* line) {
    bool in_quotes = false;
    for (size_t i = 0; i < line->length(); ++i) {
        char c = (*line)[i];
        if (c == '"') {
            in_quotes = !in_quotes;
        }
        if (in_quotes) {
            continue;
        }
        if (c == '#' || c == ';' ||
            (c == '/' && i + 1 < line->length() && (*line)[i + 1] == '/')) {
            line->erase(i);
            break;
        }
    }
}

bool Unquote(const std::string& raw, std::string* out, bool strict) {
    if (!raw.empty() && raw.front() == '"') {
        if (raw.size() < 2 || raw.back() != '"') {
            if (strict) {
                return false;
            }
            *out = raw;
            return true;
        }
        *out = raw.substr(1, raw.size() - 2);
        return true;
    }
    *out = raw;
    return true;
}

std::string ResolveRelativePath(const std::string& current_file,
                                const std::string& rel_path,
                                const std::string& fallback_dir) {
    const std::string norm_rel = FsNormalizePath(rel_path);
    if (norm_rel.empty() || FsIsAbsolutePath(norm_rel)) {
        return norm_rel;
    }
    if (!current_file.empty()) {
        const std::string cur_dir = FsParentPath(FsNormalizeDirectoryPath(current_file));
        if (!cur_dir.empty()) {
            const std::string cand = FsJoinPath(cur_dir, norm_rel);
            if (FsExists(cand.c_str())) {
                return cand;
            }
        }
    }
    if (fallback_dir.empty()) {
        return norm_rel;
    }
    return FsJoinPath(fallback_dir, norm_rel);
}

bool ParseHostPort(const std::string& value,
                   uint16_t default_port,
                   std::string* host_out,
                   uint16_t* port_out) {
    std::vector<std::string> parts = Explode(value, ":");
    if (parts.empty() || parts.size() > 2) {
        return false;
    }
    std::string host = Trim(parts[0]);
    if (host.empty()) {
        return false;
    }
    uint32_t port = default_port;
    if (parts.size() == 2) {
        std::string port_str = Trim(parts[1]);
        if (!CheckInt(port_str)) {
            return false;
        }
        uint32_t parsed = StrToUInt(port_str);
        if (parsed == 0 || parsed > 65535) {
            return false;
        }
        port = parsed;
    }
    *host_out = host;
    *port_out = static_cast<uint16_t>(port);
    return true;
}

int32_t ReadFile(const std::string& filename,
                 const Callbacks& cb,
                 std::vector<std::string>* visited) {
    std::vector<std::string> local_visited;
    std::vector<std::string>* vis = visited != nullptr ? visited : &local_visited;
    return ReadFileInternal(filename, cb, vis, true);
}

} // namespace ini_reader
