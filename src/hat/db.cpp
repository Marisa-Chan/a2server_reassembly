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

bool Database::UpdateCirclesAndTreasuresColumns(const char* circles_type,
                                                const char* treasures_type,
                                                bool* added_character_columns) {
    bool added = false;
    bool ok = true;
    auto add_col = [&](const char* table, const char* col, const char* col_type, bool track_added) {
        if (this->HasColumn(table, col)) {
            return;
        }
        std::string sql = Format("ALTER TABLE `%s` ADD COLUMN `%s` %s NOT NULL DEFAULT 0;", table, col, col_type);
        if (!this->Execute(sql)) {
            Printf(LOG_Warning, "[DB] Warning: failed to add `%s` column to `%s`: %s\n",
                   col, table, this->LastError().c_str());
            ok = false;
        } else if (track_added) {
            added = true;
        }
    };

    add_col("characters", "completed_circles", circles_type, true);
    add_col("characters", "collected_treasures", treasures_type, true);
    add_col("checkpoint", "collected_treasures", treasures_type, false);

    if (added_character_columns != nullptr) {
        *added_character_columns = added;
    }
    return ok;
}

} // namespace db
