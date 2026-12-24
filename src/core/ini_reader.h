#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ini_reader {

// Strips unquoted `#`, `;`, and `//` comments in-place.
void StripComments(std::string* line);

// Unquotes a `"..."` string. Returns false if `strict` is true and the string
// starts with `"` without a matching closing `"`.
bool Unquote(const std::string& raw, std::string* out, bool strict = true);

// Resolves `rel_path` relative to `current_file`'s directory if it exists there,
// otherwise falls back to `FsJoinPath(fallback_dir, rel_path)`.
std::string ResolveRelativePath(const std::string& current_file,
                                const std::string& rel_path,
                                const std::string& fallback_dir);

// Parses `host` or `host:port` into `host_out` and `port_out`.
bool ParseHostPort(const std::string& value,
                   uint16_t default_port,
                   std::string* host_out,
                   uint16_t* port_out);

struct Callbacks {
    std::function<std::string(const std::string& current_file, const std::string& inc_path)> resolve_include;
    std::function<void(const std::string& current_file, const std::string& inc_path, int32_t line_no)> on_before_include;
    std::function<void(const std::string& current_file, const std::string& inc_path, int32_t line_no)> on_include_cycle;
    std::function<void(const std::string& inc_path, int32_t err)> on_include_error;
    std::function<bool(const std::string& section, int32_t line_no)> on_section;
    std::function<bool(const std::string& section)> is_raw_section;
    std::function<bool(const std::string& current_file,
                       const std::string& section,
                       const std::string& raw_line,
                       int32_t line_no)> on_raw_line;
    std::function<bool(const std::string& current_file,
                       const std::string& section,
                       const std::string& key,
                       const std::string& value,
                       const std::string& raw_line,
                       int32_t line_no)> on_entry;

    bool strict_brackets = true;
    bool strict_quotes = true;
    bool require_equals = false;
    bool canonicalize_visited = false;
    bool record_root_in_visited = false;
};

// Reads an INI file (handling UTF-8 BOM, quote-aware comments, `[section]`,
// `!include`, and `key = value` entries).
// Returns 0 on success, -1 if `filename` could not be opened, or the 1-based
// line number of the first syntax/callback error.
int32_t ReadFile(const std::string& filename,
                 const Callbacks& cb,
                 std::vector<std::string>* visited = nullptr);

} // namespace ini_reader
