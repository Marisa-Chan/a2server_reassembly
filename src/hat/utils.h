#ifndef UTILS_HPP_INCLUDED
#define UTILS_HPP_INCLUDED

#include <functional>
#include <string>
#include <vector>

#include <dirent.h>
#include <cstdlib>

#include "core/parse_util.h"

#define LOG_Silent          0
#define LOG_FatalError      1
#define LOG_Error           2
#define LOG_Hacking         3
#define LOG_Warning         4
#define LOG_Info            5
#define LOG_Trivial         6

inline unsigned long StrToInt(const std::string& what) {
    return StrToUInt(what);
}

// file related
bool FileExists(const std::string& file);

// directory search
struct DirectoryEntry
{
    std::string name;
};

class Directory
{
public:
    Directory();
    ~Directory();

    bool Open(const std::string& what);
    bool Read(DirectoryEntry& where);
    void Close();

protected:
    DIR* directory;
};

using HatLogCallback = std::function<void(unsigned long level, const std::string& formatted_line)>;
void SetHatLogCallback(HatLogCallback cb, bool echo_stdout = true);

namespace hat_detail {
void PrintfC(unsigned long level, const char* format, ...);
void PrintfTC(unsigned long level, const char* format, ...);
}

template <typename... Args>
inline void Printf(unsigned long level, const char* format, Args&&... args) {
    hat_detail::PrintfC(level, format, std::forward<Args>(args)...);
}

template <typename... Args>
inline void Printf(unsigned long level, const std::string& format, Args&&... args) {
    hat_detail::PrintfC(level, format.c_str(), std::forward<Args>(args)...);
}

template <typename... Args>
inline void PrintfT(unsigned long level, const char* format, Args&&... args) {
    hat_detail::PrintfTC(level, format, std::forward<Args>(args)...);
}

template <typename... Args>
inline void PrintfT(unsigned long level, const std::string& format, Args&&... args) {
    hat_detail::PrintfTC(level, format.c_str(), std::forward<Args>(args)...);
}

#endif // UTILS_HPP_INCLUDED
