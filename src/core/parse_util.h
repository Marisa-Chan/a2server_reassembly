#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace detail {
std::string FormatC(const char* format, ...);
}

template <typename... Args>
inline std::string Format(const char* format, Args&&... args) {
    return detail::FormatC(format, std::forward<Args>(args)...);
}

template <typename... Args>
inline std::string Format(const std::string& format, Args&&... args) {
    return detail::FormatC(format.c_str(), std::forward<Args>(args)...);
}
std::vector<std::string> Explode(const std::string& what, const std::string& separator);
bool IsWhitespace(char what);
std::string TrimLeft(const std::string& what, bool (callback)(char) = IsWhitespace);
std::string TrimRight(const std::string& what, bool (callback)(char) = IsWhitespace);
std::string Trim(const std::string& what, bool (callback)(char) = IsWhitespace);
std::string ToLower(const std::string& what);
std::string ToUpper(const std::string& what);
uint32_t StrToUInt(const std::string& what);
uint32_t HexToInt(const std::string& what);
float StrToFloat(const std::string& what);
bool StrToBool(const std::string& what);
bool CheckInt(const std::string& what);
bool CheckHex(const std::string& what);
bool CheckBool(const std::string& what);
bool CheckFloat(const std::string& what);
bool CheckIP(std::string addr);
void tokenize(std::string const& str, const char delim, std::vector<std::string>& out);
std::string FixSlashes(const std::string& filename);
std::string Basename(const std::string& filename);
std::string TruncateSlashes(const std::string& filename);
