#include "sql.h"

#include <iostream>

#include "CCharacter.h"
#include "config.h"
#include "db_mysql.h"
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

    if (db_type == "sqlite" || db_type == "sqlite3") {
        database = std::make_unique<db::SqliteDatabase>(Config::SqlDatabase);
    } else if (db_type.empty() || db_type == "mysql") {
        db::MySqlConfig cfg{
            .host = Config::SqlAddress,
            .port = Config::SqlPort,
            .user = Config::SqlLogin,
            .password = Config::SqlPassword,
            .database = Config::SqlDatabase,
        };
        database = std::make_unique<db::MySqlDatabase>(std::move(cfg));
    } else {
        Printf(LOG_FatalError, "[DB] Unknown SQL driver type: '%s'\n", Config::SqlType.c_str());
        return false;
    }

    if (!database->Open()) {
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

void SQL_Lock() {
}

void SQL_Unlock() {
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

bool SQL_RecoverCharacter(uint32_t login_id, CCharacter& chr) {
    std::vector<uint8_t>& data_40A40A40 = chr.Section40A40A40.GetBuffer();
    std::vector<uint8_t>& data_55555555 = chr.Section55555555.GetBuffer();

    std::string chr_query_update = Format(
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
        "`exp_astral_shooting`, `bag`, `dress`, "
        "`sec_55555555`, `sec_40A40A40`, `retarded`) VALUES ( "
        "'%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', "
        "'%s', '%s', "
        "'%u', '%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', '%u', "
        "'%u', '%u', '%u', "
        "'%u', '%u', '%u', '%u', '%u', "
        "'%s', '%s', %s, %s, '0')",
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
        Login_SerializeItems(chr.Bag).c_str(), Login_SerializeItems(chr.Dress).c_str(),
        SQL_FormatBlob(data_55555555).c_str(),
        SQL_FormatBlob(data_40A40A40).c_str()
    );

    return (SQL_Query(chr_query_update) == 0);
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

        BinaryStream strm;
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
