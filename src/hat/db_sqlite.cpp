#include "db_sqlite.h"

#include <sqlite3.h>

#include <ctime>
#include <filesystem>
#include <vector>

#include "config.h"
#include "core/fs_util.h"
#include "utils.h"

namespace db {

namespace {

void SqliteNowFunc(sqlite3_context* ctx, int /*argc*/, sqlite3_value** /*argv*/) {
    std::time_t now = std::time(nullptr);
    std::tm utc_tm{};
#ifdef _WIN32
    gmtime_s(&utc_tm, &now);
#else
    gmtime_r(&now, &utc_tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &utc_tm);
    sqlite3_result_text(ctx, buf, -1, SQLITE_TRANSIENT);
}

void SqliteLowerCp866Func(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
    if (argc != 1 || sqlite3_value_type(argv[0]) == SQLITE_NULL) {
        sqlite3_result_null(ctx);
        return;
    }

    const unsigned char* text = sqlite3_value_text(argv[0]);
    int len = sqlite3_value_bytes(argv[0]);
    if (!text || len <= 0) {
        sqlite3_result_text(ctx, "", 0, SQLITE_STATIC);
        return;
    }

    std::string out(static_cast<size_t>(len), '\0');
    for (int i = 0; i < len; ++i) {
        unsigned char c = text[i];
        if (c >= 0x41 && c <= 0x5A) {
            c += 0x20; // ASCII A-Z -> a-z
        } else if (c >= 0x80 && c <= 0x8F) {
            c += 0x20; // CP866 А-П -> а-п
        } else if (c >= 0x90 && c <= 0x9F) {
            c += 0x50; // CP866 Р-Я -> р-я
        } else if (c == 0xF0 || c == 0xF2 || c == 0xF4 || c == 0xF6) {
            c += 0x01; // CP866 Ё, Є, Ї, Ў -> ё, є, ї, ў
        }
        out[static_cast<size_t>(i)] = static_cast<char>(c);
    }

    sqlite3_result_text(ctx, out.data(), len, SQLITE_TRANSIENT);
}

class SqliteResult : public Result {
public:
    SqliteResult(std::vector<std::string> columns, std::vector<std::vector<std::string>> rows)
        : columns(std::move(columns)), rows(std::move(rows)), row_index(-1) {
    }

    int NumRows() const override {
        return static_cast<int>(this->rows.size());
    }

    bool NextRow() override {
        if (this->row_index + 1 >= static_cast<int>(this->rows.size())) {
            return false;
        }
        ++this->row_index;
        return true;
    }

    std::string GetString(const std::string& field) const override {
        if (this->row_index < 0 || this->row_index >= static_cast<int>(this->rows.size())) {
            return "";
        }
        for (size_t i = 0; i < this->columns.size(); ++i) {
            if (this->columns[i] == field) {
                return this->rows[this->row_index][i];
            }
        }
        return "";
    }

private:
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
    int row_index;
};

} // namespace

struct SqliteDatabase::Impl {
    std::string path;
    sqlite3* db = nullptr;
    int affected_rows = 0;
    std::string last_error;
};

SqliteDatabase::SqliteDatabase(std::string path)
    : impl(std::make_unique<Impl>()) {
    this->impl->path = std::move(path);
}

SqliteDatabase::~SqliteDatabase() {
    this->Close();
}

bool SqliteDatabase::Open() {
    if (this->impl->db) {
        return true;
    }

    std::string open_path = this->impl->path;
    if (open_path != ":memory:") {
        open_path = FsResolvePath(open_path);
        FsCreateParentDirectories(open_path);
    }

    int rc = sqlite3_open(open_path.c_str(), &this->impl->db);
    if (rc != SQLITE_OK) {
        this->impl->last_error = this->impl->db ? sqlite3_errmsg(this->impl->db) : sqlite3_errstr(rc);
        Printf(LOG_FatalError, "[DB] Unable to open SQLite database (%s): %s\n",
               this->impl->path.c_str(), this->impl->last_error.c_str());
        if (this->impl->db) {
            sqlite3_close(this->impl->db);
            this->impl->db = nullptr;
        }
        return false;
    }

    sqlite3_busy_timeout(this->impl->db, 5000);

    if (this->impl->path != ":memory:") {
        this->Execute("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");
    }

    sqlite3_create_function(this->impl->db, "NOW", 0, SQLITE_UTF8, nullptr, SqliteNowFunc, nullptr, nullptr);
    sqlite3_create_function(this->impl->db, "LOWER", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, SqliteLowerCp866Func, nullptr, nullptr);

    this->impl->last_error.clear();
    return true;
}

void SqliteDatabase::Close() {
    if (!this->impl || !this->impl->db) {
        return;
    }
    sqlite3_close(this->impl->db);
    this->impl->db = nullptr;
}

bool SqliteDatabase::IsOpen() const {
    return this->impl && this->impl->db != nullptr;
}

std::string SqliteDatabase::LastError() const {
    if (!this->impl) {
        return "";
    }
    return this->impl->last_error;
}

bool SqliteDatabase::Execute(const std::string& query) {
    if (!this->impl->db) {
        return false;
    }

    char* err_msg = nullptr;
    int rc = sqlite3_exec(this->impl->db, query.c_str(), nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK) {
        this->impl->last_error = err_msg ? err_msg : sqlite3_errmsg(this->impl->db);
        if (err_msg) {
            sqlite3_free(err_msg);
        }
        if (Config::ReportDatabaseErrors) {
            Printf(LOG_Error, "[DB] Error: %s\n", this->impl->last_error.c_str());
        }
        return false;
    }

    this->impl->last_error.clear();
    this->impl->affected_rows = sqlite3_changes(this->impl->db);
    return true;
}

std::unique_ptr<Result> SqliteDatabase::Query(const std::string& query) {
    if (!this->impl->db) {
        return nullptr;
    }

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(this->impl->db, query.data(), static_cast<int>(query.size()), &stmt, nullptr);
    if (rc != SQLITE_OK) {
        this->impl->last_error = sqlite3_errmsg(this->impl->db);
        if (Config::ReportDatabaseErrors) {
            Printf(LOG_Error, "[DB] Error: %s\n", this->impl->last_error.c_str());
        }
        return nullptr;
    }

    int col_count = sqlite3_column_count(stmt);
    std::vector<std::string> columns;
    columns.reserve(col_count);
    for (int i = 0; i < col_count; ++i) {
        const char* name = sqlite3_column_name(stmt, i);
        columns.emplace_back(name ? name : "");
    }

    std::vector<std::vector<std::string>> rows;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        std::vector<std::string> row;
        row.reserve(col_count);
        for (int i = 0; i < col_count; ++i) {
            int col_type = sqlite3_column_type(stmt, i);
            if (col_type == SQLITE_NULL) {
                row.emplace_back();
            } else if (col_type == SQLITE_BLOB) {
                const void* blob = sqlite3_column_blob(stmt, i);
                int len = sqlite3_column_bytes(stmt, i);
                if (blob && len > 0) {
                    row.emplace_back(static_cast<const char*>(blob), static_cast<size_t>(len));
                } else {
                    row.emplace_back();
                }
            } else {
                const unsigned char* text = sqlite3_column_text(stmt, i);
                int len = sqlite3_column_bytes(stmt, i);
                if (text && len > 0) {
                    row.emplace_back(reinterpret_cast<const char*>(text), static_cast<size_t>(len));
                } else {
                    row.emplace_back();
                }
            }
        }
        rows.push_back(std::move(row));
    }

    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE) {
        this->impl->last_error = sqlite3_errmsg(this->impl->db);
        if (Config::ReportDatabaseErrors) {
            Printf(LOG_Error, "[DB] Error: %s\n", this->impl->last_error.c_str());
        }
        return nullptr;
    }

    this->impl->last_error.clear();
    return std::make_unique<SqliteResult>(std::move(columns), std::move(rows));
}

int SqliteDatabase::AffectedRows() const {
    if (!this->impl->db) {
        return 0;
    }
    return this->impl->affected_rows;
}

std::string SqliteDatabase::Escape(const std::string& str) const {
    std::string trimmed = Trim(str);
    std::string output;
    output.reserve(trimmed.size());
    for (char ch : trimmed) {
        if (ch == '\'') {
            output += "''";
        } else {
            output += ch;
        }
    }
    return output;
}

bool SqliteDatabase::HasColumn(const std::string& table, const std::string& column) {
    auto res = this->Query(Format("PRAGMA table_info(`%s`);", table.c_str()));
    if (!res) {
        return false;
    }
    while (res->NextRow()) {
        if (res->GetString("name") == column) {
            return true;
        }
    }
    return false;
}

bool SqliteDatabase::CreateTableCheckpoint() {
    const std::string sql = R"(
        CREATE TABLE IF NOT EXISTS `checkpoint` (
            `id` INTEGER PRIMARY KEY AUTOINCREMENT,
            `body` INTEGER NOT NULL DEFAULT 0,
            `reaction` INTEGER NOT NULL DEFAULT 0,
            `mind` INTEGER NOT NULL DEFAULT 0,
            `spirit` INTEGER NOT NULL DEFAULT 0,
            `monsters_kills` INTEGER NOT NULL DEFAULT 0,
            `players_kills` INTEGER NOT NULL DEFAULT 0,
            `frags` INTEGER NOT NULL DEFAULT 0,
            `deaths` INTEGER NOT NULL DEFAULT 0,
            `exp_fire_blade` INTEGER NOT NULL DEFAULT 0,
            `exp_water_axe` INTEGER NOT NULL DEFAULT 0,
            `exp_air_bludgeon` INTEGER NOT NULL DEFAULT 0,
            `exp_earth_pike` INTEGER NOT NULL DEFAULT 0,
            `exp_astral_shooting` INTEGER NOT NULL DEFAULT 0,
            `dress` TEXT NOT NULL DEFAULT '',
            `bag` TEXT NOT NULL DEFAULT '',
            `collected_treasures` INTEGER NOT NULL DEFAULT 0
        );
    )";
    if (!this->Execute(sql)) {
        Printf(LOG_Silent, "[DB] Warning: table `checkpoint` not created: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool SqliteDatabase::CreateTableTreasure() {
    const std::string sql = R"(
        CREATE TABLE IF NOT EXISTS `treasure` (
            `server_id` INTEGER NOT NULL,
            `character_id` INTEGER NOT NULL,
            `treasure_points` INTEGER NOT NULL
        );
        CREATE INDEX IF NOT EXISTS `treasure_id_index` ON `treasure` (`server_id`, `character_id`);
    )";
    if (!this->Execute(sql)) {
        Printf(LOG_Silent, "[DB] Warning: table `treasure` not created: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool SqliteDatabase::CreateTables() {
    const std::string query_table_logins = R"(
        CREATE TABLE IF NOT EXISTS `logins` (
            `id` INTEGER PRIMARY KEY AUTOINCREMENT,
            `name` TEXT NOT NULL,
            `banned` INTEGER NOT NULL DEFAULT 0,
            `banned_date` INTEGER NOT NULL DEFAULT 0,
            `banned_unbandate` INTEGER NOT NULL DEFAULT 0,
            `banned_reason` TEXT NOT NULL DEFAULT '',
            `muted` INTEGER NOT NULL DEFAULT 0,
            `muted_date` INTEGER NOT NULL DEFAULT 0,
            `muted_unmutedate` INTEGER NOT NULL DEFAULT 0,
            `muted_reason` TEXT NOT NULL DEFAULT '',
            `locked` INTEGER NOT NULL DEFAULT 0,
            `locked_id1` INTEGER NOT NULL DEFAULT 0,
            `locked_id2` INTEGER NOT NULL DEFAULT 0,
            `locked_srvid` INTEGER NOT NULL DEFAULT 0,
            `password` TEXT NOT NULL DEFAULT '',
            `ip_filter` TEXT NOT NULL DEFAULT '',
            `locked_hat` INTEGER NOT NULL DEFAULT 0,
            `discordName` TEXT DEFAULT NULL,
            `discordUserId` TEXT DEFAULT NULL,
            `discordRole` TEXT DEFAULT NULL,
            `changes` INTEGER NOT NULL DEFAULT 0,
            `allow_mage` INTEGER NOT NULL DEFAULT 0,
            `allow_female` INTEGER NOT NULL DEFAULT -1,
            `alias_nickname` TEXT DEFAULT NULL
        );
    )";

    const std::string query_table_characters = R"(
        CREATE TABLE IF NOT EXISTS `characters` (
            `id` INTEGER PRIMARY KEY AUTOINCREMENT,
            `login_id` INTEGER NOT NULL,
            `id1` INTEGER NOT NULL DEFAULT 0,
            `id2` INTEGER NOT NULL DEFAULT 0,
            `hat_id` INTEGER NOT NULL DEFAULT 0,
            `unknown_value_1` INTEGER NOT NULL DEFAULT 0,
            `unknown_value_2` INTEGER NOT NULL DEFAULT 0,
            `unknown_value_3` INTEGER NOT NULL DEFAULT 0,
            `nick` TEXT NOT NULL DEFAULT '',
            `clan` TEXT NOT NULL DEFAULT '',
            `picture` INTEGER NOT NULL DEFAULT 0,
            `body` INTEGER NOT NULL DEFAULT 0,
            `reaction` INTEGER NOT NULL DEFAULT 0,
            `mind` INTEGER NOT NULL DEFAULT 0,
            `spirit` INTEGER NOT NULL DEFAULT 0,
            `class` INTEGER NOT NULL DEFAULT 0,
            `mainskill` INTEGER NOT NULL DEFAULT 0,
            `flags` INTEGER NOT NULL DEFAULT 0,
            `color` INTEGER NOT NULL DEFAULT 0,
            `monsters_kills` INTEGER NOT NULL DEFAULT 0,
            `players_kills` INTEGER NOT NULL DEFAULT 0,
            `frags` INTEGER NOT NULL DEFAULT 0,
            `deaths` INTEGER NOT NULL DEFAULT 0,
            `money` INTEGER NOT NULL DEFAULT 0,
            `spells` INTEGER NOT NULL DEFAULT 0,
            `active_spell` INTEGER NOT NULL DEFAULT 0,
            `exp_fire_blade` INTEGER NOT NULL DEFAULT 0,
            `exp_water_axe` INTEGER NOT NULL DEFAULT 0,
            `exp_air_bludgeon` INTEGER NOT NULL DEFAULT 0,
            `exp_earth_pike` INTEGER NOT NULL DEFAULT 0,
            `exp_astral_shooting` INTEGER NOT NULL DEFAULT 0,
            `bag` TEXT NOT NULL DEFAULT '',
            `dress` TEXT NOT NULL DEFAULT '',
            `sec_55555555` BLOB NOT NULL DEFAULT X'',
            `sec_40A40A40` BLOB NOT NULL DEFAULT X'',
            `retarded` INTEGER NOT NULL DEFAULT 0,
            `deleted` INTEGER NOT NULL DEFAULT 0,
            `clantag` TEXT NOT NULL DEFAULT '',
            `ascended` INTEGER NOT NULL DEFAULT 0,
            `reclassed` INTEGER NOT NULL DEFAULT 0,
            `completed_circles` INTEGER NOT NULL DEFAULT 0,
            `collected_treasures` INTEGER NOT NULL DEFAULT 0,
            `points` INTEGER NOT NULL DEFAULT 0,
            `campaign_id` INTEGER NOT NULL DEFAULT 0
        );
    )";

    const std::string query_table_authlog = R"(
        CREATE TABLE IF NOT EXISTS `authlog` (
            `id` INTEGER PRIMARY KEY AUTOINCREMENT,
            `login_name` TEXT NOT NULL,
            `ip` TEXT NOT NULL,
            `uuid` TEXT NOT NULL,
            `date` TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
        );
    )";

    const std::string query_table_shelf = R"(
        CREATE TABLE IF NOT EXISTS `shelf` (
            `login_id` INTEGER NOT NULL,
            `server_id` INTEGER NOT NULL,
            `cabinet` INTEGER NOT NULL DEFAULT 0,
            `mutex` INTEGER DEFAULT 0,
            `items` TEXT DEFAULT '',
            `money` INTEGER DEFAULT 0
        );
        CREATE INDEX IF NOT EXISTS `shelf_id_index` ON `shelf` (`login_id`, `server_id`, `cabinet`);
    )";

    bool ok = true;
    if (!this->Execute(query_table_logins)) {
        Printf(LOG_Silent, "[DB] Warning: table `logins` not created: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->Execute(query_table_characters)) {
        Printf(LOG_Silent, "[DB] Warning: table `characters` not created: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->Execute(query_table_authlog)) {
        Printf(LOG_Silent, "[DB] Warning: table `authlog` not created: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->Execute(query_table_shelf)) {
        Printf(LOG_Silent, "[DB] Warning: table `shelf` not created: %s\n", this->LastError().c_str());
        ok = false;
    }

    if (!this->CreateTableCheckpoint()) {
        ok = false;
    }
    if (!this->CreateTableTreasure()) {
        ok = false;
    }
    if (!this->UpdateSigil()) {
        ok = false;
    }
    if (!this->UpdateCampaign()) {
        ok = false;
    }

    return ok;
}

bool SqliteDatabase::UpdateVersion1() {
    if (this->HasColumn("shelf", "cabinet")) {
        return true;
    }

    Printf(LOG_Info, "[DB]: updating shelf table to v1\n");

    bool ok = true;
    if (!this->Execute("ALTER TABLE `shelf` ADD COLUMN `cabinet` INTEGER NOT NULL DEFAULT 0;")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: add column: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->Execute("UPDATE `shelf` SET `cabinet` = CASE WHEN `server_id` < 0 THEN 1 ELSE 0 END, `server_id` = ABS(`server_id`);")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: update: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->Execute("DROP INDEX IF EXISTS `shelf_id_index`;")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: drop index: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->Execute("CREATE INDEX IF NOT EXISTS `shelf_id_index` ON `shelf` (`login_id`, `server_id`, `cabinet`);")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: add index: %s\n", this->LastError().c_str());
        ok = false;
    }
    return ok;
}

bool SqliteDatabase::UpdateAllowFemale() {
    if (this->HasColumn("logins", "allow_female")) {
        return true;
    }
    if (!this->Execute("ALTER TABLE `logins` ADD COLUMN `allow_female` INTEGER NOT NULL DEFAULT -1;")) {
        Printf(LOG_Warning, "[DB] Warning: failed to add `allow_female` column: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool SqliteDatabase::UpdateReclassed() {
    if (this->HasColumn("characters", "reclassed")) {
        return true;
    }
    if (!this->Execute("ALTER TABLE `characters` ADD COLUMN `reclassed` INTEGER NOT NULL DEFAULT 0;")) {
        Printf(LOG_Warning, "[DB] Warning: failed to add `reclassed` column: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool SqliteDatabase::UpdateSigil() {
    const std::string sql = R"(
        CREATE TABLE IF NOT EXISTS `sigil` (
            `sigil_id` INTEGER PRIMARY KEY AUTOINCREMENT,
            `character_id` INTEGER NOT NULL
        );
        CREATE INDEX IF NOT EXISTS `character_index` ON `sigil` (`character_id`);
    )";
    if (!this->Execute(sql)) {
        Printf(LOG_Warning, "[DB] Warning: failed to create `sigil` table: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool SqliteDatabase::UpdateCheckpoint() {
    if (this->HasColumn("checkpoint", "bag")) {
        return true;
    }
    if (!this->Execute("ALTER TABLE `checkpoint` ADD COLUMN `bag` TEXT NOT NULL DEFAULT '';")) {
        Printf(LOG_Warning, "[DB] Warning: failed to add `bag` column to `checkpoint`: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool SqliteDatabase::UpdateCirclesAndTreasures(bool* added_character_columns) {
    return this->UpdateCirclesAndTreasuresColumns("INTEGER", "INTEGER", added_character_columns);
}

bool SqliteDatabase::UpdateCampaign() {
    bool ok = true;
    if (!this->HasColumn("characters", "campaign_id")) {
        if (!this->Execute("ALTER TABLE `characters` ADD COLUMN `campaign_id` INTEGER NOT NULL DEFAULT 0;")) {
            Printf(LOG_Warning, "[DB] Warning: failed to add `campaign_id` column to `characters`: %s\n", this->LastError().c_str());
            ok = false;
        }
    }
    const std::string sql = R"(
        CREATE TABLE IF NOT EXISTS `campaigns` (
            `id` INTEGER PRIMARY KEY AUTOINCREMENT,
            `server_id` INTEGER NOT NULL,
            `status` INTEGER NOT NULL DEFAULT 0,
            `current_town_id` INTEGER NOT NULL DEFAULT 1,
            `owner_login` TEXT NOT NULL DEFAULT '',
            `last_activity_at` INTEGER NOT NULL DEFAULT 0,
            `scenario_blob` BLOB NOT NULL DEFAULT X'',
            `created_at` TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
            `updated_at` TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
        );
        CREATE INDEX IF NOT EXISTS `campaigns_server_status_index` ON `campaigns` (`server_id`, `status`);
    )";
    if (!this->Execute(sql)) {
        Printf(LOG_Warning, "[DB] Warning: failed to create `campaigns` table: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->HasColumn("campaigns", "owner_login")) {
        if (!this->Execute("ALTER TABLE `campaigns` ADD COLUMN `owner_login` TEXT NOT NULL DEFAULT '';")) {
            Printf(LOG_Warning, "[DB] Warning: failed to add `owner_login` column to `campaigns`: %s\n", this->LastError().c_str());
            ok = false;
        }
    }
    if (!this->HasColumn("campaigns", "last_activity_at")) {
        if (!this->Execute("ALTER TABLE `campaigns` ADD COLUMN `last_activity_at` INTEGER NOT NULL DEFAULT 0;")) {
            Printf(LOG_Warning, "[DB] Warning: failed to add `last_activity_at` column to `campaigns`: %s\n", this->LastError().c_str());
            ok = false;
        }
    }
    return ok;
}

bool SqliteDatabase::RenameTable(const std::string& from, const std::string& to) {
    return this->Execute(Format("ALTER TABLE `%s` RENAME TO `%s`;", from.c_str(), to.c_str()));
}

} // namespace db
