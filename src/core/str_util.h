#ifndef CORE_STR_UTIL_H
#define CORE_STR_UTIL_H

#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>

namespace detail {

inline const char* FormatArg(const std::string& s) {
    return s.c_str();
}

#ifdef _AFX
inline const char* FormatArg(const CString& s) {
    return static_cast<const char*>(s);
}
#endif

template <size_t N>
inline const char* FormatArg(const char (&val)[N]) {
    return val;
}

template <typename T>
inline typename std::decay<T>::type FormatArg(const T& val) {
    return val;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
inline std::string FormatPrintf(const char* fmt, ...) {
    if (fmt == nullptr) {
        return std::string();
    }
    va_list args;
    va_start(args, fmt);
    va_list args_copy;
    va_copy(args_copy, args);
    const int needed = std::vsnprintf(nullptr, 0, fmt, args_copy);
    va_end(args_copy);

    if (needed <= 0) {
        va_end(args);
        return std::string();
    }

    std::string out(static_cast<size_t>(needed), '\0');
    std::vsnprintf(&out[0], static_cast<size_t>(needed) + 1, fmt, args);
    va_end(args);
    return out;
}

} // namespace detail

template <typename... Args>
inline std::string StrFormat(const char* fmt, const Args&... args) {
    return detail::FormatPrintf(fmt, detail::FormatArg(args)...);
}

inline std::string StrFromCStr(const char* p) {
    return (p != nullptr) ? std::string(p) : std::string();
}

inline int32_t StrFind(const std::string& s, char ch, int32_t start = 0) {
    if (start < 0 || static_cast<size_t>(start) > s.size()) {
        return -1;
    }
    const size_t pos = s.find(ch, static_cast<size_t>(start));
    return (pos == std::string::npos) ? -1 : static_cast<int32_t>(pos);
}

inline int32_t StrFind(const std::string& s, const char* sub, int32_t start = 0) {
    if (sub == nullptr || start < 0 || static_cast<size_t>(start) > s.size()) {
        return -1;
    }
    const size_t pos = s.find(sub, static_cast<size_t>(start));
    return (pos == std::string::npos) ? -1 : static_cast<int32_t>(pos);
}

inline int32_t StrFind(const std::string& s, const std::string& sub, int32_t start = 0) {
    if (start < 0 || static_cast<size_t>(start) > s.size()) {
        return -1;
    }
    const size_t pos = s.find(sub, static_cast<size_t>(start));
    return (pos == std::string::npos) ? -1 : static_cast<int32_t>(pos);
}

inline int32_t StrReverseFind(const std::string& s, char ch) {
    const size_t pos = s.rfind(ch);
    return (pos == std::string::npos) ? -1 : static_cast<int32_t>(pos);
}

inline std::string StrLeft(const std::string& s, int32_t count) {
    if (count <= 0) {
        return std::string();
    }
    const size_t n = static_cast<size_t>(count);
    return (n >= s.size()) ? s : s.substr(0, n);
}

inline std::string StrRight(const std::string& s, int32_t count) {
    if (count <= 0) {
        return std::string();
    }
    const size_t n = static_cast<size_t>(count);
    return (n >= s.size()) ? s : s.substr(s.size() - n);
}

inline std::string StrMid(const std::string& s, int32_t first) {
    if (first <= 0) {
        return s;
    }
    const size_t start = static_cast<size_t>(first);
    if (start >= s.size()) {
        return std::string();
    }
    return s.substr(start);
}

inline std::string StrMid(const std::string& s, int32_t first, int32_t count) {
    if (count <= 0) {
        return std::string();
    }
    if (first < 0) {
        first = 0;
    }
    const size_t start = static_cast<size_t>(first);
    if (start >= s.size()) {
        return std::string();
    }
    const size_t max_len = s.size() - start;
    const size_t n = static_cast<size_t>(count);
    return s.substr(start, (n < max_len) ? n : max_len);
}

inline void StrTrimLeft(std::string& s) {
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])) != 0) {
        ++i;
    }
    if (i > 0) {
        s.erase(0, i);
    }
}

inline void StrTrimLeft(std::string& s, char ch) {
    size_t i = 0;
    while (i < s.size() && s[i] == ch) {
        ++i;
    }
    if (i > 0) {
        s.erase(0, i);
    }
}

inline void StrTrimLeft(std::string& s, const char* chars) {
    if (chars == nullptr || *chars == '\0') {
        return;
    }
    const size_t pos = s.find_first_not_of(chars);
    if (pos == std::string::npos) {
        s.clear();
    } else if (pos > 0) {
        s.erase(0, pos);
    }
}

inline void StrTrimRight(std::string& s) {
    size_t end = s.size();
    while (end > 0 && std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) {
        --end;
    }
    s.resize(end);
}

inline void StrTrimRight(std::string& s, char ch) {
    size_t end = s.size();
    while (end > 0 && s[end - 1] == ch) {
        --end;
    }
    s.resize(end);
}

inline void StrTrimRight(std::string& s, const char* chars) {
    if (chars == nullptr || *chars == '\0') {
        return;
    }
    const size_t pos = s.find_last_not_of(chars);
    if (pos == std::string::npos) {
        s.clear();
    } else {
        s.resize(pos + 1);
    }
}

inline void StrTrim(std::string& s) {
    StrTrimLeft(s);
    StrTrimRight(s);
}

inline void StrTrim(std::string& s, char ch) {
    StrTrimLeft(s, ch);
    StrTrimRight(s, ch);
}

inline void StrTrim(std::string& s, const char* chars) {
    StrTrimLeft(s, chars);
    StrTrimRight(s, chars);
}

inline void StrMakeLower(std::string& s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
}

inline void StrMakeUpper(std::string& s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
}

inline int32_t StrCompareNoCase(const std::string& a, const char* b) {
    const unsigned char* pa = reinterpret_cast<const unsigned char*>(a.c_str());
    const unsigned char* pb = reinterpret_cast<const unsigned char*>(b != nullptr ? b : "");
    while (*pa != 0 && *pb != 0) {
        const int ca = std::tolower(*pa);
        const int cb = std::tolower(*pb);
        if (ca != cb) {
            return ca - cb;
        }
        ++pa;
        ++pb;
    }
    return std::tolower(*pa) - std::tolower(*pb);
}

inline int32_t StrCompareNoCase(const std::string& a, const std::string& b) {
    return StrCompareNoCase(a, b.c_str());
}

inline int32_t StrReplace(std::string& s, char old_ch, char new_ch) {
    int32_t count = 0;
    for (char& c : s) {
        if (c == old_ch) {
            c = new_ch;
            ++count;
        }
    }
    return count;
}

inline int32_t StrReplace(std::string& s, const char* old_str, const char* new_str) {
    if (old_str == nullptr || *old_str == '\0') {
        return 0;
    }
    const size_t old_len = std::strlen(old_str);
    const char* rep = (new_str != nullptr) ? new_str : "";
    const size_t new_len = std::strlen(rep);
    int32_t count = 0;
    size_t pos = 0;
    while ((pos = s.find(old_str, pos)) != std::string::npos) {
        s.replace(pos, old_len, rep, new_len);
        pos += new_len;
        ++count;
    }
    return count;
}

inline std::string StrSpanIncluding(const std::string& s, const char* charset) {
    if (charset == nullptr || *charset == '\0') {
        return std::string();
    }
    const size_t pos = s.find_first_not_of(charset);
    return (pos == std::string::npos) ? s : s.substr(0, pos);
}

#endif
