#include "sql.h"

#include <algorithm>
#include <cinttypes>
#include <iostream>

#include "CCharacter.h"
#include "circle.h"
#include "client.h"
#include "config.h"
#include "core/treasures.h"
#ifdef A2_ENABLE_MYSQL
#include "db_mysql.h"
#endif
#include "db_sqlite.h"
#include "login.h"
#include "shelf.h"
#include "utils.h"

namespace SQL {

std::unique_ptr<db::Database> ActiveDatabase;

} // namespace SQL

namespace {

bool IsSelectQuery(const std::string& query) {
    size_t pos = query.find_first_not_of(" \t\r\n");
    if (pos == std::string::npos) {
        return false;
    }
    std::string prefix = ToLower(query.substr(pos, 6));
    return prefix == "select" || prefix == "pragma";
}

} // namespace

void SQL_SetDatabase(std::unique_ptr<db::Database> database) {
    if (SQL::ActiveDatabase) {
        SQL::ActiveDatabase->Close();
    }
    SQL::ActiveDatabase = std::move(database);
}

db::Database* SQL_GetDatabase() {
    return SQL::ActiveDatabase.get();
}

std::string SQL_Error() {
    if (!SQL::ActiveDatabase) {
        return "";
    }
    return SQL::ActiveDatabase->LastError();
}

bool SQL_Init() {
    std::string db_type = ToLower(Trim(Config::SqlType));
    std::unique_ptr<db::Database> database;

    const bool is_sqlite = (db_type == "sqlite" || db_type == "sqlite3");
    if (is_sqlite) {
        database = std::make_unique<db::SqliteDatabase>(Config::SqlDatabase);
    } else if (db_type.empty() || db_type == "mysql") {
#ifdef A2_ENABLE_MYSQL
        db::MySqlConfig cfg{
            .host = Config::SqlAddress,
            .port = Config::SqlPort,
            .user = Config::SqlLogin,
            .password = Config::SqlPassword,
            .database = Config::SqlDatabase,
        };
        database = std::make_unique<db::MySqlDatabase>(std::move(cfg));
#else
        Printf(LOG_FatalError, "[DB] MySQL support is not enabled in this build; set Type = \"sqlite\" in redhat.cfg.\n");
        return false;
#endif
    } else {
        Printf(LOG_FatalError, "[DB] Unknown SQL driver type: '%s'\n", Config::SqlType.c_str());
        return false;
    }

    if (!database->Open()) {
        return false;
    }

    if (is_sqlite && !database->CreateTables()) {
        Printf(LOG_FatalError, "[DB] Failed to initialize SQLite tables.\n");
        database->Close();
        return false;
    }

    SQL::ActiveDatabase = std::move(database);
    return true;
}

void SQL_Close() {
    if (!SQL::ActiveDatabase) {
        return;
    }
    SQL::ActiveDatabase->Close();
    SQL::ActiveDatabase.reset();
}

bool SQL_CheckConnected() {
    return SQL::ActiveDatabase && SQL::ActiveDatabase->IsOpen();
}

void SQL_DropTables() {
    if (!SQL_CheckConnected()) {
        return;
    }

    const std::string query_table_logins = "DROP TABLE `logins`";
    const std::string query_table_characters = "DROP TABLE `characters`";
    const std::string query_table_shelf = "DROP TABLE `shelf`";

    Printf(LOG_Silent, "[DB] Warning: this action COULD NOT BE UNDONE!\n");
    PrintfT(LOG_Silent, "[DB] Query: \"%s\". Type \"yes\" to continue: ", query_table_logins.c_str());
    std::string in;
    std::cin >> in;
    in = ToLower(in);
    if (in == "y" || in == "ye" || (in.find("yes") == 0)) {
        if (!SQL::ActiveDatabase->Execute(query_table_logins)) {
            Printf(LOG_Silent, "[DB] Warning: table `logins` NOT deleted.\n");
        }
    } else {
        Printf(LOG_Silent, "[DB] Table `logins` NOT deleted.\n");
    }

    PrintfT(LOG_Silent, "[DB] Query: \"%s\". Type \"yes\" to continue: ", query_table_characters.c_str());
    std::cin >> in;
    in = ToLower(in);
    if (in == "y" || in == "ye" || (in.find("yes") == 0)) {
        if (!SQL::ActiveDatabase->Execute(query_table_characters)) {
            Printf(LOG_Silent, "[DB] Warning: table `characters` NOT deleted.\n");
        }
    } else {
        Printf(LOG_Silent, "[DB] Table `characters` NOT deleted.\n");
    }

    PrintfT(LOG_Silent, "[DB] Query: \"%s\". Type \"yes\" to continue: ", query_table_shelf.c_str());
    std::cin >> in;
    in = ToLower(in);
    if (in == "y" || in == "yes") {
        if (!SQL::ActiveDatabase->Execute(query_table_shelf)) {
            Printf(LOG_Silent, "[DB] Warning: failed to delete table `shelf`: %s\n", SQL_Error().c_str());
        }
    } else {
        Printf(LOG_Silent, "[DB] Table `shelf` NOT deleted.\n");
    }
}

void SQL_CreateTableCheckpoint() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->CreateTableCheckpoint();
}

void SQL_FixShelves() {
    SimpleSQL cabinet1{"SELECT login_id, server_id FROM shelf WHERE cabinet = 1;"};
    if (!cabinet1) {
        return;
    }

    while (cabinet1.result->NextRow()) {
        uint32_t login_id = cabinet1.result->GetInt("login_id");
        uint32_t shelf_number = cabinet1.result->GetInt("server_id");

        CCharacter chr;
        chr.Nick = "@nick";
        chr.LoginID = login_id;

        int32_t mutex = 0;
        std::string items;
        int64_t money = 0;
        bool shelf_exists = false;

        if (!shelf::PickFromShelf(chr, shelf_number, &mutex, &items, &money, shelf_exists)) {
            Printf(LOG_Error, "SQL_FixShelves: failed to load shelf for login_id %d and shelf_number %d\n", login_id, shelf_number);
        } else {
            chr.Nick = "nick";
            auto items_list = Login_UnserializeItems(items);
            if (!shelf::StoreOnShelf(chr, ServerIDType(shelf_number), std::move(items_list.Items), money)) {
                Printf(LOG_Error, "SQL_FixShelves: failed to save shelf for login_id %d and shelf_number %d\n", login_id, shelf_number);
            }
        }
    }

    SimpleSQL{"DELETE FROM shelf WHERE cabinet = 1;"};
}

void SQL_CreateTables() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->CreateTables();
}

void SQL_UpdateVersion1() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->UpdateVersion1();
}

void SQL_UpdateAllowFemale() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->UpdateAllowFemale();
}

void SQL_UpdateReclassed() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->UpdateReclassed();
}

void SQL_UpdateSigil() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->UpdateSigil();
}

void SQL_UpdateCheckpoint() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->UpdateCheckpoint();
}

namespace {

uint64_t BackfillTreasuresFromStats(uint8_t body, uint8_t reaction, uint8_t mind, uint8_t spirit, bool is_female) {
    uint64_t mask = 0;
    const uint8_t max_body = is_female ? 56 : 55;
    if (body >= max_body) {
        mask |= treasures::kServer6Mask;
    }
    if (mind >= 70) {
        mask |= treasures::kServer7Mask;
    }
    if (spirit >= 70) {
        mask |= treasures::kServer8Mask;
    }
    if (reaction >= 70) {
        mask |= treasures::kServer9Mask;
    }
    if (mind >= 76 && spirit >= 76 && reaction >= 76) {
        mask |= treasures::kServer10Mask;
    }
    return mask;
}

void BackfillCirclesAndTreasures() {
    auto res = SQL_Select(
        "SELECT id, nick, class, body, reaction, mind, spirit, ascended, completed_circles, collected_treasures "
        "FROM characters WHERE deleted = 0;");
    if (!res) {
        Printf(LOG_Warning, "[DB] BackfillCirclesAndTreasures: failed to select characters: %s\n", SQL_Error().c_str());
        return;
    }

    struct Row {
        int id;
        bool is_female;
        uint8_t completed_circles;
        uint64_t collected_treasures;
        bool eligible_checkpoint_backfill;
    };
    std::vector<Row> updates;

    while (res->NextRow()) {
        CCharacter chr;
        chr.ID = res->GetInt("id");
        chr.Nick = res->GetString("nick");
        chr.Sex = static_cast<uint8_t>(res->GetInt("class"));
        chr.Body = static_cast<uint8_t>(res->GetInt("body"));
        chr.Reaction = static_cast<uint8_t>(res->GetInt("reaction"));
        chr.Mind = static_cast<uint8_t>(res->GetInt("mind"));
        chr.Spirit = static_cast<uint8_t>(res->GetInt("spirit"));
        const int ascended = res->GetInt("ascended");
        const uint8_t old_circles = static_cast<uint8_t>(res->GetInt("completed_circles"));
        const uint64_t old_treasures = static_cast<uint64_t>(res->GetInt64("collected_treasures"));

        const int circle_num = circle::Circle(chr);
        uint8_t new_circles = old_circles;
        if (circle_num > 0) {
            const int claimed = IsCharacterAllowed(chr, NIGHTMARE)
                ? (std::min)(circle_num, 7)
                : (std::min)(circle_num - 1, 7);
            if (claimed > 0) {
                new_circles |= static_cast<uint8_t>((1u << claimed) - 1u);
            }
        }

        uint64_t new_treasures = old_treasures;
        const bool backfill_treasures = (circle_num > 0 || ascended > 0);
        if (backfill_treasures) {
            new_treasures |= BackfillTreasuresFromStats(chr.Body, chr.Reaction, chr.Mind, chr.Spirit, chr.IsFemale());
        }

        if (new_circles != old_circles || new_treasures != old_treasures || backfill_treasures) {
            updates.push_back(Row{chr.ID, chr.IsFemale(), new_circles, new_treasures, backfill_treasures});
        }
    }
    res.reset();

    for (const Row& row : updates) {
        SimpleSQL update_chr(Format(
            "UPDATE characters SET completed_circles = %u, collected_treasures = %" PRIu64 " WHERE id = %d;",
            static_cast<unsigned>(row.completed_circles), row.collected_treasures, row.id));
        if (!update_chr) {
            Printf(LOG_Warning, "[DB] BackfillCirclesAndTreasures: failed updating character %d: %s\n", row.id, SQL_Error().c_str());
        }

        if (row.eligible_checkpoint_backfill) {
            auto cp = SQL_Select(Format("SELECT body, reaction, mind, spirit, collected_treasures FROM checkpoint WHERE id = %d;", row.id));
            if (cp && cp->NumRows() > 0) {
                cp->NextRow();
                const uint8_t body = static_cast<uint8_t>(cp->GetInt("body"));
                const uint8_t reaction = static_cast<uint8_t>(cp->GetInt("reaction"));
                const uint8_t mind = static_cast<uint8_t>(cp->GetInt("mind"));
                const uint8_t spirit = static_cast<uint8_t>(cp->GetInt("spirit"));
                const uint64_t old_cp = static_cast<uint64_t>(cp->GetInt64("collected_treasures"));
                const uint64_t new_cp = old_cp | BackfillTreasuresFromStats(body, reaction, mind, spirit, row.is_female);
                cp.reset();
                if (new_cp != old_cp) {
                    SimpleSQL update_cp(Format(
                        "UPDATE checkpoint SET collected_treasures = %" PRIu64 " WHERE id = %d;",
                        new_cp, row.id));
                }
            }
        }
    }
    Printf(LOG_Info, "[DB] Backfilled circles & treasures for %zu characters\n", updates.size());
}

} // namespace

void SQL_UpdateCirclesAndTreasures(bool force_backfill) {
    if (!SQL_CheckConnected()) {
        return;
    }
    bool added = false;
    if (SQL::ActiveDatabase->UpdateCirclesAndTreasures(&added)) {
        if (added || force_backfill) {
            BackfillCirclesAndTreasures();
        }
    }
}

void SQL_UpdateCampaign() {
    if (!SQL_CheckConnected()) {
        return;
    }
    SQL::ActiveDatabase->UpdateCampaign();
}

std::string SQL_BuildInsertCharacterQuery(uint32_t login_id, CCharacter& chr) {
    std::vector<uint8_t>& data_40A40A40 = chr.Section40A40A40.GetBuffer();
    std::vector<uint8_t>& data_55555555 = chr.Section55555555.GetBuffer();

    return Format(
        "INSERT INTO `characters` ( "
        "`login_id`, `id1`, `id2`, `hat_id`, "
        "`unknown_value_1`, `unknown_value_2`, `unknown_value_3`, "
        "`nick`, `clan`, "
        "`picture`, `body`, `reaction`, `mind`, `spirit`, "
        "`class`, `mainskill`, `flags`, `color`, "
        "`monsters_kills`, `players_kills`, `frags`, `deaths`, "
        "`spells`, `active_spell`, `money`, "
        "`exp_fire_blade`, `exp_water_axe`, "
        "`exp_air_bludgeon`, `exp_earth_pike`, "
        "`exp_astral_shooting`, `bag`, `dress`, `clantag`, "
        "`sec_55555555`, `sec_40A40A40`, `retarded`, `deleted`, "
        "`ascended`, `reclassed`, `points`) VALUES ( "
        "'%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', "
        "'%s', '%s', "
        "'%u', '%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', "
        "'%u', '%u', '%u', '%u', '%u', "
        "'%s', '%s', '%s', %s, %s, '0', '0', '0', '0', '0')",
        login_id, chr.Id1, chr.Id2, chr.HatId,
        chr.UnknownValue1, chr.UnknownValue2, chr.UnknownValue3,
        SQL_Escape(chr.Nick).c_str(), SQL_Escape(chr.Clan).c_str(),
        chr.Picture, chr.Body, chr.Reaction, chr.Mind, chr.Spirit,
        chr.Sex, chr.MainSkill, chr.Flags, chr.Color,
        chr.MonstersKills, chr.PlayersKills, chr.Frags, chr.Deaths,
        chr.Spells, chr.ActiveSpell, chr.Money,
        chr.ExpFireBlade, chr.ExpWaterAxe,
        chr.ExpAirBludgeon, chr.ExpEarthPike,
        chr.ExpAstralShooting,
        Login_SerializeItems(chr.Bag).c_str(),
        Login_SerializeItems(chr.Dress).c_str(),
        SQL_Escape(chr.ClanTag).c_str(),
        SQL_FormatBlob(data_55555555).c_str(),
        SQL_FormatBlob(data_40A40A40).c_str());
}

bool SQL_RecoverCharacter(uint32_t login_id, CCharacter& chr) {
    return (SQL_Query(SQL_BuildInsertCharacterQuery(login_id, chr)) == 0);
}

void SQL_UpdateTables() {
    if (!SQL_CheckConnected()) {
        return;
    }

    if (!SQL::ActiveDatabase->RenameTable("characters", "characters_old")) {
        Printf(LOG_Silent, "[DB] Error: %s\n", SQL_Error().c_str());
        Printf(LOG_Silent, "[DB] Error: table `characters` not updated!\n");
        return;
    }

    SQL_CreateTables();

    auto result = SQL_Select("SELECT * FROM `characters_old`");
    if (!result) {
        Printf(LOG_Silent, "[DB] Error: table `characters` not updated!\n");
        return;
    }

    while (result->NextRow()) {
        uint32_t login_id = result->GetInt("login_id");
        uint32_t id1 = result->GetInt("id1");
        uint32_t id2 = result->GetInt("id2");
        std::string data = result->GetString("data");

        if (data.size() == 0x30) {
            Printf(LOG_Silent, "[DB] Warning: retarded character %u:%u not recovered!\n", id1, id2);
            continue;
        }

        ByteStream strm;
        strm.WriteFixedString(data, data.length());

        CCharacter chr;
        if (!chr.LoadFromStream(strm) || !SQL_RecoverCharacter(login_id, chr)) {
            Printf(LOG_Silent, "[DB] Warning: character %u:%u not recovered!\n", id1, id2);
        }
    }
}

std::string SQL_Escape(std::string string) {
    if (SQL::ActiveDatabase) {
        return SQL::ActiveDatabase->Escape(string);
    }

    // Fallback when no database backend is initialized (e.g. unit tests).
    string = Trim(string);
    std::string output;
    output.reserve(string.size());
    for (char ch : string) {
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

std::string SQL_FormatBlob(const std::vector<uint8_t>& data) {
    if (SQL::ActiveDatabase) {
        return SQL::ActiveDatabase->FormatBlob(data.data(), data.size());
    }

    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(data.size() * 2 + 3);
    out += "X'";
    for (uint8_t b : data) {
        out += hex[(b >> 4) & 0x0F];
        out += hex[b & 0x0F];
    }
    out += "'";
    return out;
}

int SQL_Query(std::string query) {
    if (!SQL_CheckConnected()) {
        return -1;
    }
    return SQL::ActiveDatabase->Execute(query) ? 0 : -1;
}

std::unique_ptr<db::Result> SQL_Select(const std::string& query) {
    if (!SQL_CheckConnected()) {
        return nullptr;
    }
    return SQL::ActiveDatabase->Query(query);
}

int SQL_AffectedRows() {
    if (!SQL_CheckConnected()) {
        return 0;
    }
    return SQL::ActiveDatabase->AffectedRows();
}

SimpleSQL::SimpleSQL(std::string query) {
    this->query = std::move(query);
    this->result = nullptr;
    this->success = true;

    if (IsSelectQuery(this->query)) {
        this->result = SQL_Select(this->query);
        if (!this->result) {
            Printf(LOG_Error, "[DB] Query failed: %s --- %s\n", this->query.c_str(), SQL_Error().c_str());
            this->success = false;
        }
        return;
    }

    if (SQL_Query(this->query) != 0) {
        Printf(LOG_Error, "[DB] Query failed: %s --- %s\n", this->query.c_str(), SQL_Error().c_str());
        this->success = false;
    }
}
