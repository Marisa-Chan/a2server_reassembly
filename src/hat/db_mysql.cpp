#include "db_mysql.h"

#include <winsock2.h>
#include <mysql.h>

#include <cstring>

#include "config.h"
#include "utils.h"

namespace db {

namespace {

class MySqlResult : public Result {
public:
    explicit MySqlResult(MYSQL_RES* res)
        : res(res),
          fields(res ? mysql_fetch_fields(res) : nullptr),
          num_fields(res ? mysql_num_fields(res) : 0),
          num_rows(res ? static_cast<int>(mysql_num_rows(res)) : 0),
          current_row(nullptr),
          current_lengths(nullptr) {
    }

    ~MySqlResult() override {
        if (this->res) {
            mysql_free_result(this->res);
        }
    }

    int NumRows() const override {
        return this->num_rows;
    }

    bool NextRow() override {
        if (!this->res) {
            return false;
        }
        this->current_row = mysql_fetch_row(this->res);
        if (!this->current_row) {
            this->current_lengths = nullptr;
            return false;
        }
        this->current_lengths = mysql_fetch_lengths(this->res);
        return true;
    }

    std::string GetString(const std::string& field) const override {
        if (!this->current_row || !this->current_lengths || !this->fields) {
            return "";
        }
        for (unsigned long i = 0; i < this->num_fields; ++i) {
            if (this->fields[i].name == field) {
                if (!this->current_row[i]) {
                    return "";
                }
                return std::string(this->current_row[i], this->current_lengths[i]);
            }
        }
        return "";
    }

private:
    MYSQL_RES* res;
    MYSQL_FIELD* fields;
    unsigned long num_fields;
    int num_rows;
    MYSQL_ROW current_row;
    unsigned long* current_lengths;
};

} // namespace

struct MySqlDatabase::Impl {
    MySqlConfig config;
    MYSQL connection{};
    bool open = false;
    int affected_rows = 0;
    std::string last_error;
};

MySqlDatabase::MySqlDatabase(MySqlConfig config)
    : impl(std::make_unique<Impl>()) {
    this->impl->config = std::move(config);
}

MySqlDatabase::~MySqlDatabase() {
    this->Close();
}

bool MySqlDatabase::Open() {
    if (this->impl->open) {
        return true;
    }

    MYSQL* s = mysql_init(&this->impl->connection);
    if (!s) {
        this->impl->last_error = mysql_error(&this->impl->connection);
        Printf(LOG_FatalError, "[DB] Unable to establish connection to MySQL server (at %s:%u).\n",
               this->impl->config.host.c_str(), this->impl->config.port);
        Printf(LOG_FatalError, "[DB] The error reported was: %s\n", this->impl->last_error.c_str());
        return false;
    }

    my_bool reconnect = true;
    mysql_options(&this->impl->connection, MYSQL_OPT_RECONNECT, &reconnect);

    s = mysql_real_connect(
        &this->impl->connection,
        this->impl->config.host.c_str(),
        this->impl->config.user.c_str(),
        this->impl->config.password.c_str(),
        this->impl->config.database.c_str(),
        this->impl->config.port,
        nullptr,
        0
    );

    if (!s) {
        this->impl->last_error = mysql_error(&this->impl->connection);
        Printf(LOG_FatalError, "[DB] Unable to establish connection to MySQL server (at %s:%u).\n",
               this->impl->config.host.c_str(), this->impl->config.port);
        Printf(LOG_FatalError, "[DB] The error reported was: %s\n", this->impl->last_error.c_str());
        mysql_close(&this->impl->connection);
        return false;
    }

    this->impl->open = true;
    this->impl->last_error.clear();
    return true;
}

void MySqlDatabase::Close() {
    if (!this->impl || !this->impl->open) {
        return;
    }
    mysql_close(&this->impl->connection);
    this->impl->open = false;
}

bool MySqlDatabase::IsOpen() const {
    return this->impl && this->impl->open;
}

std::string MySqlDatabase::LastError() const {
    if (!this->impl) {
        return "";
    }
    if (this->impl->open) {
        const char* err = mysql_error(&this->impl->connection);
        if (err && err[0] != '\0') {
            return std::string(err);
        }
    }
    return this->impl->last_error;
}

bool MySqlDatabase::Execute(const std::string& query) {
    if (!this->impl->open) {
        return false;
    }

    mysql_query(&this->impl->connection, "SET NAMES 'cp866'");
    int rc = mysql_real_query(&this->impl->connection, query.data(), static_cast<unsigned long>(query.length()));
    if (rc != 0) {
        this->impl->last_error = mysql_error(&this->impl->connection);
        if (Config::ReportDatabaseErrors) {
            Printf(LOG_Error, "[DB] Error: %s\n", this->impl->last_error.c_str());
        }
        return false;
    }

    this->impl->last_error.clear();
    this->impl->affected_rows = static_cast<int>(mysql_affected_rows(&this->impl->connection));
    return true;
}

std::unique_ptr<Result> MySqlDatabase::Query(const std::string& query) {
    if (!this->Execute(query)) {
        return nullptr;
    }

    MYSQL_RES* res = mysql_store_result(&this->impl->connection);
    if (!res) {
        this->impl->last_error = mysql_error(&this->impl->connection);
        return nullptr;
    }

    return std::make_unique<MySqlResult>(res);
}

int MySqlDatabase::AffectedRows() const {
    if (!this->impl->open) {
        return 0;
    }
    return this->impl->affected_rows;
}

std::string MySqlDatabase::Escape(const std::string& str) const {
    std::string trimmed = Trim(str);
    std::string output;
    output.reserve(trimmed.size());
    for (char ch : trimmed) {
        if (ch == '\\') {
            output += "\\\\";
        } else if (ch == '\'') {
            output += "\\'";
        } else {
            output += ch;
        }
    }
    return output;
}

bool MySqlDatabase::CreateTableCheckpoint() {
    const std::string create_table_checkpoint = R"(
        CREATE TABLE IF NOT EXISTS `checkpoint` (
            `id` BIGINT(1) NOT NULL AUTO_INCREMENT,
            `body` TINYINT(1) UNSIGNED NOT NULL,
            `reaction` TINYINT(1) UNSIGNED NOT NULL,
            `mind` TINYINT(1) UNSIGNED NOT NULL,
            `spirit` TINYINT(1) UNSIGNED NOT NULL,
            `monsters_kills` INT(1) UNSIGNED NOT NULL,
            `players_kills` INT(1) UNSIGNED NOT NULL,
            `frags` INT(1) UNSIGNED NOT NULL,
            `deaths` INT(1) UNSIGNED NOT NULL,
            `exp_fire_blade` INT(1) UNSIGNED NOT NULL,
            `exp_water_axe` INT(1) UNSIGNED NOT NULL,
            `exp_air_bludgeon` INT(1) UNSIGNED NOT NULL,
            `exp_earth_pike` INT(1) UNSIGNED NOT NULL,
            `exp_astral_shooting` INT(1) UNSIGNED NOT NULL,
            `dress` LONGTEXT CHARACTER SET cp866 COLLATE cp866_bin NOT NULL,
            `bag` LONGTEXT CHARACTER SET cp866 COLLATE cp866_bin NOT NULL,
            `collected_treasures` BIGINT UNSIGNED NOT NULL DEFAULT 0,
            UNIQUE(`id`)
        );
    )";
    if (!this->Execute(create_table_checkpoint)) {
        Printf(LOG_Silent, "[DB] Warning: table `checkpoint` not created: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool MySqlDatabase::CreateTableTreasure() {
    const std::string create_table_treasure = R"(
        CREATE TABLE IF NOT EXISTS treasure (
            server_id INT(1) NOT NULL COMMENT 'Server ID, 1--10',
            character_id BIGINT(1) NOT NULL COMMENT 'Character ID, same as characters.id',
            treasure_points INT(1) NOT NULL COMMENT 'Amount of treasure points',
            INDEX treasure_id_index (server_id, character_id)
        );
    )";
    if (!this->Execute(create_table_treasure)) {
        Printf(LOG_Silent, "[DB] Warning: table `treasure` not created: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool MySqlDatabase::CreateTables() {
    const std::string query_table_logins = "CREATE TABLE IF NOT EXISTS `logins` ( \
        `name` VARCHAR(256) NOT NULL, \
        `banned` TINYINT(1) NOT NULL, \
        `banned_date` BIGINT(1) UNSIGNED NOT NULL, \
        `banned_unbandate` BIGINT(1) UNSIGNED NOT NULL, \
        `banned_reason` TEXT CHARACTER SET cp866 COLLATE cp866_bin NOT NULL, \
        `muted` TINYINT(1) NOT NULL, \
        `muted_date` BIGINT(1) UNSIGNED NOT NULL, \
        `muted_unmutedate` BIGINT(1) UNSIGNED NOT NULL, \
        `muted_reason` TEXT CHARACTER SET cp866 COLLATE cp866_bin NOT NULL, \
        `locked` TINYINT(1) NOT NULL, \
        `locked_id1` INT(1) UNSIGNED NOT NULL, \
        `locked_id2` INT(1) UNSIGNED NOT NULL, \
        `locked_srvid` INT(1) NOT NULL, \
        `id` BIGINT(1) NOT NULL AUTO_INCREMENT, \
        `password` VARCHAR(256) NOT NULL, \
        `ip_filter` TEXT NOT NULL, \
        `locked_hat` INT(1) UNSIGNED NOT NULL, \
        `discordName` VARCHAR(255) DEFAULT NULL, \
        `discordUserId` VARCHAR(255) DEFAULT NULL, \
        `discordRole` VARCHAR(1020) DEFAULT NULL, \
        `changes` TINYINT(4) NOT NULL DEFAULT '0', \
        `allow_mage` TINYINT(1) NOT NULL DEFAULT '0', \
        `allow_female` TINYINT(1) NOT NULL DEFAULT '-1', \
        `alias_nickname` VARCHAR(50) DEFAULT NULL, \
        UNIQUE(`id`))";

    const std::string query_table_characters = "CREATE TABLE IF NOT EXISTS `characters` ( \
        `id` BIGINT(1) NOT NULL AUTO_INCREMENT, \
        `login_id` BIGINT(1) NOT NULL, \
        `id1` INT(1) UNSIGNED NOT NULL, \
        `id2` INT(1) UNSIGNED NOT NULL, \
        `hat_id` INT(1) UNSIGNED NOT NULL, \
        `unknown_value_1` TINYINT(1) UNSIGNED NOT NULL, \
        `unknown_value_2` TINYINT(1) UNSIGNED NOT NULL, \
        `unknown_value_3` TINYINT(1) UNSIGNED NOT NULL, \
        `nick` VARCHAR(32) CHARACTER SET cp866 COLLATE cp866_bin NOT NULL, \
        `clan` VARCHAR(32) CHARACTER SET cp866 COLLATE cp866_bin NOT NULL, \
        `picture` TINYINT(1) UNSIGNED NOT NULL, \
        `body` TINYINT(1) UNSIGNED NOT NULL, \
        `reaction` TINYINT(1) UNSIGNED NOT NULL, \
        `mind` TINYINT(1) UNSIGNED NOT NULL, \
        `spirit` TINYINT(1) UNSIGNED NOT NULL, \
        `class` TINYINT(1) UNSIGNED NOT NULL, \
        `mainskill` TINYINT(1) UNSIGNED NOT NULL, \
        `flags` TINYINT(1) UNSIGNED NOT NULL, \
        `color` TINYINT(1) UNSIGNED NOT NULL, \
        `monsters_kills` INT(1) UNSIGNED NOT NULL, \
        `players_kills` INT(1) UNSIGNED NOT NULL, \
        `frags` INT(1) UNSIGNED NOT NULL, \
        `deaths` INT(1) UNSIGNED NOT NULL, \
        `money` INT(1) UNSIGNED NOT NULL, \
        `spells` INT(1) UNSIGNED NOT NULL, \
        `active_spell` INT(1) UNSIGNED NOT NULL, \
        `exp_fire_blade` INT(1) UNSIGNED NOT NULL, \
        `exp_water_axe` INT(1) UNSIGNED NOT NULL, \
        `exp_air_bludgeon` INT(1) UNSIGNED NOT NULL, \
        `exp_earth_pike` INT(1) UNSIGNED NOT NULL, \
        `exp_astral_shooting` INT(1) UNSIGNED NOT NULL, \
        `bag` LONGTEXT CHARACTER SET cp866 COLLATE cp866_bin NOT NULL, \
        `dress` LONGTEXT CHARACTER SET cp866 COLLATE cp866_bin NOT NULL, \
        `sec_55555555` MEDIUMBLOB NOT NULL, \
        `sec_40A40A40` MEDIUMBLOB NOT NULL, \
        `retarded` INT(1) UNSIGNED NOT NULL, \
        `deleted` INT(1) UNSIGNED NOT NULL, \
        `clantag` VARCHAR(16) CHARACTER SET cp866 COLLATE cp866_bin NOT NULL, \
        `ascended` INT(1) UNSIGNED NOT NULL, \
        `reclassed` TINYINT(1) NOT NULL DEFAULT 0, \
        `completed_circles` TINYINT UNSIGNED NOT NULL DEFAULT 0, \
        `collected_treasures` BIGINT UNSIGNED NOT NULL DEFAULT 0, \
        `points` INT(1) UNSIGNED NOT NULL, \
        UNIQUE(`id`))";

    const std::string query_table_authlog = "CREATE TABLE IF NOT EXISTS `authlog` ( \
        `id` BIGINT(1) NOT NULL AUTO_INCREMENT, \
        `login_name` VARCHAR(256) NOT NULL, \
        `ip` VARCHAR(16) NOT NULL, \
        `uuid` VARCHAR(64) NOT NULL, \
        `date` TIMESTAMP NOT NULL, \
        UNIQUE(`id`))";

    bool ok = true;
    if (!this->Execute(query_table_logins)) {
        Printf(LOG_Silent, "[DB] Warning: table `logins` not created!\n");
        ok = false;
    }
    if (!this->Execute(query_table_characters)) {
        Printf(LOG_Silent, "[DB] Warning: table `characters` not created!\n");
        ok = false;
    }
    if (!this->Execute(query_table_authlog)) {
        Printf(LOG_Silent, "[DB] Warning: table `authlog` not created!\n");
        ok = false;
    }

    const std::string create_table_shelf = R"(
        CREATE TABLE IF NOT EXISTS shelf (
            login_id BIGINT(1) NOT NULL COMMENT 'Player login ID, same as in logins',
            server_id INT(1) NOT NULL COMMENT 'Server ID, 1--7',
            cabinet INT(1) NOT NULL COMMENT 'Cabinet, 0 for regular characters, 1 for solo, 2 for solo-hardcore',
            mutex INT(1) COMMENT 'Used to detect concurrent modification. Always read this field for updates and increment by 1 when updating the row.',
            items LONGTEXT COMMENT 'Shelved items, in DB format for CItemList',
            money BIGINT(1) COMMENT 'Shelved money',
            INDEX shelf_id_index (login_id, server_id, cabinet)
        );
    )";
    if (!this->Execute(create_table_shelf)) {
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

bool MySqlDatabase::UpdateVersion1() {
    const std::string query_check = R"(
        SELECT COLUMN_NAME
        FROM INFORMATION_SCHEMA.COLUMNS
        WHERE TABLE_SCHEMA = ')" + this->impl->config.database + R"('
            AND TABLE_NAME = 'shelf'
            AND COLUMN_NAME = 'cabinet';
    )";

    auto result = this->Query(query_check);
    if (!result) {
        Printf(LOG_Warning, "[DB] Warning: failed to check if shelf table needs to be updated to v1: %s\n", this->LastError().c_str());
        return false;
    }

    if (result->NumRows() != 0) {
        return true;
    }

    Printf(LOG_Info, "[DB]: updating shelf table to v1\n");

    bool ok = true;
    if (!this->Execute("ALTER TABLE shelf ADD COLUMN cabinet INT(1) NOT NULL COMMENT 'Cabinet, 0 for regular characters, 1 for solo, 2 for solo-hardcore'")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: add column: %s\n", this->LastError().c_str());
        ok = false;
    }

    if (!this->Execute("UPDATE shelf SET cabinet = IF(server_id < 0, 1, 0), server_id = ABS(server_id)")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: update: %s\n", this->LastError().c_str());
        ok = false;
    }

    if (!this->Execute("ALTER TABLE shelf DROP INDEX shelf_id_index")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: drop index: %s\n", this->LastError().c_str());
        ok = false;
    }

    if (!this->Execute("ALTER TABLE shelf ADD INDEX shelf_id_index (login_id, server_id, cabinet)")) {
        Printf(LOG_Warning, "[DB] Warning: failed to update shelf table to v1: add index: %s\n", this->LastError().c_str());
        ok = false;
    }

    return ok;
}

bool MySqlDatabase::UpdateAllowFemale() {
    if (!this->Execute("ALTER TABLE `logins` ADD COLUMN `allow_female` TINYINT(1) NOT NULL DEFAULT -1;")) {
        Printf(LOG_Warning, "[DB] Warning: failed to add `allow_female` column: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool MySqlDatabase::UpdateReclassed() {
    if (!this->Execute("ALTER TABLE `characters` ADD COLUMN `reclassed` TINYINT(1) NOT NULL DEFAULT 0;")) {
        Printf(LOG_Warning, "[DB] Warning: failed to add `reclassed` column: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool MySqlDatabase::UpdateSigil() {
    const char* sql = R"(
        CREATE TABLE IF NOT EXISTS sigil (
            sigil_id INT NOT NULL AUTO_INCREMENT,
            character_id BIGINT NOT NULL,
            PRIMARY KEY (sigil_id),
            INDEX character_index (character_id)
        );
    )";
    if (!this->Execute(sql)) {
        Printf(LOG_Warning, "[DB] Warning: failed to create `sigil` table: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool MySqlDatabase::HasColumn(const std::string& table, const std::string& column) {
    const std::string query = Format(
        "SELECT COLUMN_NAME FROM INFORMATION_SCHEMA.COLUMNS "
        "WHERE TABLE_SCHEMA = '%s' AND TABLE_NAME = '%s' AND COLUMN_NAME = '%s';",
        this->Escape(this->impl->config.database).c_str(),
        this->Escape(table).c_str(),
        this->Escape(column).c_str());
    auto result = this->Query(query);
    return result && result->NumRows() != 0;
}

bool MySqlDatabase::UpdateCheckpoint() {
    if (this->HasColumn("checkpoint", "bag")) {
        return true;
    }
    if (!this->Execute("ALTER TABLE `checkpoint` ADD COLUMN `bag` LONGTEXT CHARACTER SET cp866 COLLATE cp866_bin NOT NULL;")) {
        Printf(LOG_Warning, "[DB] Warning: failed to add `bag` column to `checkpoint`: %s\n", this->LastError().c_str());
        return false;
    }
    return true;
}

bool MySqlDatabase::UpdateCirclesAndTreasures(bool* added_character_columns) {
    return this->UpdateCirclesAndTreasuresColumns("TINYINT UNSIGNED", "BIGINT UNSIGNED", added_character_columns);
}

bool MySqlDatabase::UpdateCampaign() {
    bool ok = true;
    if (!this->HasColumn("characters", "campaign_id")) {
        if (!this->Execute("ALTER TABLE `characters` ADD COLUMN `campaign_id` INT UNSIGNED NOT NULL DEFAULT 0;")) {
            Printf(LOG_Warning, "[DB] Warning: failed to add `campaign_id` column to `characters`: %s\n", this->LastError().c_str());
            ok = false;
        }
    }
    const char* sql = R"(
        CREATE TABLE IF NOT EXISTS `campaigns` (
            `id` INT UNSIGNED NOT NULL AUTO_INCREMENT,
            `server_id` INT NOT NULL,
            `status` INT NOT NULL DEFAULT 0,
            `current_town_id` INT NOT NULL DEFAULT 1,
            `owner_login` VARCHAR(64) NOT NULL DEFAULT '',
            `last_activity_at` BIGINT NOT NULL DEFAULT 0,
            `scenario_blob` MEDIUMBLOB NOT NULL,
            `created_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
            `updated_at` TIMESTAMP NULL DEFAULT NULL,
            PRIMARY KEY (`id`),
            INDEX `campaigns_server_status_index` (`server_id`, `status`)
        );
    )";
    if (!this->Execute(sql)) {
        Printf(LOG_Warning, "[DB] Warning: failed to create `campaigns` table: %s\n", this->LastError().c_str());
        ok = false;
    }
    if (!this->HasColumn("campaigns", "owner_login")) {
        if (!this->Execute("ALTER TABLE `campaigns` ADD COLUMN `owner_login` VARCHAR(64) NOT NULL DEFAULT '';")) {
            Printf(LOG_Warning, "[DB] Warning: failed to add `owner_login` column to `campaigns`: %s\n", this->LastError().c_str());
            ok = false;
        }
    }
    if (!this->HasColumn("campaigns", "last_activity_at")) {
        if (!this->Execute("ALTER TABLE `campaigns` ADD COLUMN `last_activity_at` BIGINT NOT NULL DEFAULT 0;")) {
            Printf(LOG_Warning, "[DB] Warning: failed to add `last_activity_at` column to `campaigns`: %s\n", this->LastError().c_str());
            ok = false;
        }
    }
    return ok;
}

bool MySqlDatabase::RenameTable(const std::string& from, const std::string& to) {
    return this->Execute(Format("RENAME TABLE `%s` TO `%s`", from.c_str(), to.c_str()));
}

} // namespace db
