#include "core/parse_util.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>

std::vector<std::string> Explode(const std::string& what, const std::string& separator) {
    std::string curstr;
    std::vector<std::string> retval;
    for (size_t i = 0; i < what.length(); i++) {
        if (what.find(separator, i) == i) {
            retval.push_back(curstr);
            curstr.assign("");
            i += separator.length() - 1;
            continue;
        }
        curstr += what[i];
    }
    retval.push_back(curstr);
    return retval;
}

std::string TrimLeft(const std::string& what, bool (callback)(char)) {
    std::string ret = what;
    for (std::string::iterator it = ret.begin(); it != ret.end(); ++it) {
        if (callback(*it)) {
            continue;
        }
        ret.erase(ret.begin(), it);
        return ret;
    }
    return "";
}

std::string TrimRight(const std::string& what, bool (callback)(char)) {
    std::string ret = what;
    for (std::string::reverse_iterator it = ret.rbegin(); it != ret.rend(); ++it) {
        if (callback(*it)) {
            continue;
        }
        ret.erase(it.base(), ret.end());
        return ret;
    }
    return "";
}

std::string Trim(const std::string& what, bool (callback)(char)) {
    return TrimRight(TrimLeft(what, callback), callback);
}

bool IsWhitespace(char what) {
    switch (static_cast<unsigned char>(what)) {
        case ' ':
        case '\r':
        case '\n':
        case '\t':
        case 0xFF:
            return true;
        default:
            return false;
    }
}

std::string ToLower(const std::string& what) {
    std::string ret = what;
    for (char& ch : ret) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return ret;
}

std::string ToUpper(const std::string& what) {
    std::string ret = what;
    for (char& ch : ret) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return ret;
}

uint32_t StrToUInt(const std::string& what) {
    uint32_t retval = 0;
    sscanf(what.c_str(), "%u", &retval);
    return retval;
}

uint32_t HexToInt(const std::string& what) {
    uint32_t retval = 0;
    sscanf(what.c_str(), "%X", &retval);
    return retval;
}

bool CheckHex(const std::string& what) {
    for (size_t i = 0; i < what.length(); i++) {
        if ((what[i] < 0x30 || 0x39 < what[i]) &&
            !(what[i] >= 'A' && what[i] <= 'F') &&
            !(what[i] >= 'a' && what[i] <= 'f')) {
            return false;
        }
    }
    return true;
}

float StrToFloat(const std::string& what) {
    float retval = 0.0f;
    sscanf(what.c_str(), "%f", &retval);
    return retval;
}

bool CheckInt(const std::string& what) {
    for (size_t i = 0; i < what.length(); i++) {
        if (what[i] < 0x30 || 0x39 < what[i]) {
            return false;
        }
    }
    return true;
}

bool CheckBool(const std::string& what) {
    std::string wh2 = ToLower(Trim(what));
    return wh2 == "true" || wh2 == "false" || wh2 == "yes" || wh2 == "no" ||
           wh2 == "y" || wh2 == "n" || wh2 == "0" || wh2 == "1";
}

bool StrToBool(const std::string& what) {
    std::string cr = Trim(ToLower(what));
    return cr == "yes" || cr == "true" || cr == "1" || cr == "y";
}

bool CheckIP(std::string addr) {
    std::vector<std::string> addr2 = Explode(addr, ".");
    if (!(addr2.size() == 4 && CheckInt(addr2[0]) && CheckInt(addr2[1]) &&
          CheckInt(addr2[2]) && CheckInt(addr2[3]))) {
        return false;
    }
    uint32_t oct[4];
    oct[0] = StrToUInt(addr2[0]);
    oct[1] = StrToUInt(addr2[1]);
    oct[2] = StrToUInt(addr2[2]);
    oct[3] = StrToUInt(addr2[3]);
    if (oct[0] > 255 || oct[1] > 255 || oct[2] > 255 || oct[3] > 255) {
        return false;
    }
    return true;
}

bool CheckFloat(const std::string& what) {
    for (size_t i = 0; i < what.length(); i++) {
        if ((what[i] < 0x30 || 0x39 < what[i]) && what[i] != '.') {
            return false;
        }
    }
    return true;
}

bool ParseDurationSeconds(const std::string& raw, uint32_t default_unit_seconds, uint32_t* out_seconds) {
    if (out_seconds == nullptr) {
        return false;
    }

    std::string s = Trim(raw);
    if (s.empty()) {
        return false;
    }

    size_t i = 0;
    const size_t n = s.size();
    double total = 0.0;
    int32_t part_count = 0;
    bool had_bare_number = false;

    while (i < n) {
        while (i < n && IsWhitespace(s[i])) {
            ++i;
        }
        if (i >= n) {
            break;
        }

        if (had_bare_number) {
            return false;
        }

        double value = 0.0;
        double frac_scale = 0.1;
        bool seen_digit = false;
        bool seen_dot = false;
        while (i < n) {
            char c = s[i];
            if (c >= '0' && c <= '9') {
                seen_digit = true;
                int32_t digit = c - '0';
                if (!seen_dot) {
                    value = value * 10.0 + static_cast<double>(digit);
                } else {
                    value += static_cast<double>(digit) * frac_scale;
                    frac_scale *= 0.1;
                }
                if (value > 1e12) {
                    return false;
                }
                ++i;
            } else if (c == '.' && !seen_dot) {
                seen_dot = true;
                ++i;
            } else {
                break;
            }
        }

        if (!seen_digit) {
            return false;
        }

        while (i < n && IsWhitespace(s[i])) {
            ++i;
        }

        double multiplier = 0.0;
        if (i < n && std::isalpha(static_cast<unsigned char>(s[i]))) {
            char unit = static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
            ++i;
            if (i < n && std::isalpha(static_cast<unsigned char>(s[i]))) {
                return false;
            }
            if (unit == 'h') {
                multiplier = 3600.0;
            } else if (unit == 'm') {
                multiplier = 60.0;
            } else if (unit == 's') {
                multiplier = 1.0;
            } else {
                return false;
            }
        } else {
            if (part_count > 0 || i < n) {
                return false;
            }
            multiplier = static_cast<double>(default_unit_seconds);
            had_bare_number = true;
        }

        total += value * multiplier;
        if (total > static_cast<double>(0x7FFFFFFEu)) {
            return false;
        }
        ++part_count;
    }

    if (part_count == 0) {
        return false;
    }

    int64_t rounded = std::llround(total);
    if (rounded < 0 || rounded > 0x7FFFFFFE) {
        return false;
    }

    *out_seconds = static_cast<uint32_t>(rounded);
    return true;
}

void tokenize(std::string const& str, const char delim, std::vector<std::string>& out) {
    std::stringstream ss(str);
    std::string s;
    while (std::getline(ss, s, delim)) {
        out.push_back(s);
    }
}

std::string FixSlashes(const std::string& filename) {
    std::string ret = filename;
    for (char& ch : ret) {
        if (ch == '\\') {
            ch = '/';
        }
    }
    return ret;
}

std::string Basename(const std::string& filename) {
    std::string ret = FixSlashes(filename);
    size_t where = ret.find_last_of('/');
    if (where == std::string::npos) {
        return ret;
    }
    ret.erase(0, where + 1);
    return ret;
}

std::string TruncateSlashes(const std::string& filename) {
    std::string ret = filename;
    char lastchar = 0;
    for (std::string::iterator it = ret.begin(); it != ret.end(); ++it) {
        char thischar = *it;
        if ((thischar == '/' || thischar == '\\') &&
            (lastchar == '/' || lastchar == '\\')) {
            it = ret.erase(it);
            --it;
        }
        lastchar = thischar;
    }
    return ret;
}
