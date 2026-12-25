#pragma once

#include <cstdint>
#include <string>

namespace char_tags {

constexpr int32_t kMaxCircle = 7;

inline bool IsIronManName(const std::string& name) {
    return !name.empty() && name[0] == '@';
}

inline bool IsLegendName(const std::string& name) {
    return !name.empty() && name[0] == '_';
}

inline bool IsPureName(const std::string& name) {
    return !name.empty() && name[0] == '!';
}

inline bool IsSoloName(const std::string& name) {
    return IsIronManName(name) || IsLegendName(name) || IsPureName(name);
}

inline int32_t CircleFromName(const std::string& name) {
    if (name.empty()) {
        return 0;
    }

    char maybe_circle = name[0];
    if (IsSoloName(name)) {
        if (name.size() < 2) {
            return 0;
        }
        maybe_circle = name[1];
    }

    if (maybe_circle >= '1' && maybe_circle <= static_cast<char>('0' + kMaxCircle)) {
        return static_cast<int32_t>(maybe_circle - '0');
    }

    return 0;
}

} // namespace char_tags
