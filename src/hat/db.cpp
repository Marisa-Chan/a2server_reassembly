#include "db.h"

#include <cstdio>
#include <inttypes.h>

#include "utils.h"

#ifndef PRId64
#define PRId64 "lld"
#endif

namespace db {

int32_t Result::GetInt(const std::string& field) const {
    std::string str = this->GetString(field);
    if (str.empty() || !CheckInt(str)) {
        return -1;
    }
    return static_cast<int32_t>(StrToInt(str));
}

int64_t Result::GetInt64(const std::string& field) const {
    std::string str = this->GetString(field);
    if (str.empty() || !CheckInt(str)) {
        return -1;
    }

    int64_t retval = -1;
    sscanf(str.c_str(), "%" PRId64, &retval);
    return retval;
}

std::string Database::FormatBlob(const uint8_t* data, size_t size) const {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(size * 2 + 3);
    out += "X'";
    for (size_t i = 0; i < size; ++i) {
        out += hex[(data[i] >> 4) & 0x0F];
        out += hex[data[i] & 0x0F];
    }
    out += "'";
    return out;
}

} // namespace db
