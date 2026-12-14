#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "UnitTest++.h"

#include "../CCharacter.h"
#include "../checkpoint.h"
#include "../config.h"
#include "../db_sqlite.h"
#include "../login.h"
#include "../relic.h"
#include "../shelf.h"
#include "../sql.h"
#include "../update_character.h"
#include "../utils.h"

namespace {

struct ScopedSqliteDb {
    ScopedSqliteDb() {
        auto database = std::make_unique<db::SqliteDatabase>(":memory:");
        CHECK(database->Open());
        CHECK(database->CreateTables());
        SQL_SetDatabase(std::move(database));
    }

    ~ScopedSqliteDb() {
        SQL_Close();
    }
};

TEST(Sqlite_LoginLifecycleAndEscaping) {
    ScopedSqliteDb db;

    const std::string login = "O'Brien\\Test";
    const std::string password = "p'a\\ss";
    CHECK(!Login_Exists(login));
    CHECK(Login_Create(login, password));
    CHECK(Login_Exists(login));
    CHECK(Login_Exists("o'brien\\test")); // Case-insensitive lookup

    // Duplicate creation fails.
    CHECK(!Login_Create(login, password));

    std::string stored_pw;
    CHECK(Login_GetPassword(login, stored_pw));
    CHECK_EQUAL(Login_MakePassword(password), stored_pw);

    CHECK(Login_SetPassword(login, "new'pass"));
    CHECK(Login_GetPassword(login, stored_pw));
    CHECK_EQUAL(Login_MakePassword("new'pass"), stored_pw);

    // Lock / unlock.
    CHECK(Login_SetLocked(login, true, true, 111, 222, HARD));
    bool locked_hat = false;
    bool locked = false;
    unsigned long id1 = 0;
    unsigned long id2 = 0;
    ServerIDType srvid = UNDEFINED;
    CHECK(Login_GetLocked(login, locked_hat, locked, id1, id2, srvid));
    CHECK(locked_hat);
    CHECK(locked);
    CHECK_EQUAL(111u, id1);
    CHECK_EQUAL(222u, id2);
    CHECK_EQUAL(HARD, srvid);

    CHECK(Login_UnlockOne(login));
    CHECK(Login_GetLocked(login, locked_hat, locked, id1, id2, srvid));
    CHECK(!locked_hat);

    // Ban & mute with quotes and backslashes.
    CHECK(Login_SetBanned(login, true, 1000, 2000, "ban'reason\\1"));
    bool banned = false;
    unsigned long d1 = 0;
    unsigned long d2 = 0;
    std::string reason;
    CHECK(Login_GetBanned(login, banned, d1, d2, reason));
    CHECK(banned);
    CHECK_EQUAL(1000u, d1);
    CHECK_EQUAL(2000u, d2);
    CHECK_EQUAL("ban'reason\\1", reason);

    CHECK(Login_SetMuted(login, true, 3000, 4000, "mute'reason\\2"));
    bool muted = false;
    CHECK(Login_GetMuted(login, muted, d1, d2, reason));
    CHECK(muted);
    CHECK_EQUAL(3000u, d1);
    CHECK_EQUAL(4000u, d2);
    CHECK_EQUAL("mute'reason\\2", reason);

    // IP filter.
    CHECK(Login_SetIPF(login, "127.0.0.1"));
    std::string ipf;
    CHECK(Login_GetIPF(login, ipf));
    CHECK_EQUAL("127.0.0.1", ipf);

    // Authlog uses NOW().
    CHECK(Login_LogAuthentication(login, "127.0.0.1", "uuid-123"));
    SimpleSQL auth_rows("SELECT login_name, ip, uuid, date FROM authlog;");
    CHECK(auth_rows);
    CHECK_EQUAL(1, auth_rows.result->NumRows());
    CHECK(auth_rows.result->NextRow());
    CHECK_EQUAL(login, auth_rows.result->GetString("login_name"));
    CHECK_EQUAL("127.0.0.1", auth_rows.result->GetString("ip"));
    CHECK_EQUAL("uuid-123", auth_rows.result->GetString("uuid"));
    CHECK(!auth_rows.result->GetString("date").empty());

    // Default allow_mage / allow_female.
    CHECK_EQUAL(0, AllowMage(login.c_str()));
    CHECK_EQUAL(-1, AllowFemale(login));

    CHECK(Login_Delete(login));
    CHECK(!Login_Exists(login));
}

TEST(Sqlite_CharacterRoundTripWithBinaryBlobs) {
    ScopedSqliteDb db;

    CHECK(Login_Create("alice", "secret"));

    // Create a retarded character first (0x30 bytes).
    char retarded[0x30]{};
    const std::string nick = "Hero";
    *(uint32_t*)(retarded + 0) = 0xFFDDAA11;
    *(uint8_t*)(retarded + 4) = static_cast<uint8_t>(nick.size());
    *(uint8_t*)(retarded + 5) = 14; // body
    *(uint8_t*)(retarded + 6) = 5;  // reaction
    *(uint8_t*)(retarded + 7) = 1;  // mind
    *(uint8_t*)(retarded + 8) = 1;  // spirit
    *(uint8_t*)(retarded + 9) = 1;  // mainskill
    *(uint8_t*)(retarded + 10) = 2; // picture
    *(uint8_t*)(retarded + 11) = 0; // class
    *(uint32_t*)(retarded + 12) = 1001;
    *(uint32_t*)(retarded + 16) = 2002;
    memcpy(retarded + 20, nick.data(), nick.size());

    CHECK(Login_SetCharacter("alice", 1001, 2002, sizeof(retarded), retarded, nick, EASY));
    CHECK(Login_CharExists("alice", 1001, 2002, false));
    CHECK(!Login_CharExists("alice", 1001, 2002, true));

    // Now save a full character with arbitrary binary bytes (NUL, quote, backslash, 0xFF) in sections.
    CCharacter chr{};
    chr.Id1 = 1001;
    chr.Id2 = 2002;
    chr.HatId = Config::HatID;
    chr.UnknownValue1 = 1;
    chr.UnknownValue2 = 2;
    chr.UnknownValue3 = 3;
    chr.Nick = "Hero";
    chr.Clan = "Guild";
    chr.ClanTag = "";
    chr.Picture = 2;
    chr.Body = 20;
    chr.Reaction = 18;
    chr.Mind = 12;
    chr.Spirit = 15;
    chr.Sex = 0;
    chr.MainSkill = 1;
    chr.Flags = 0;
    chr.Color = 1;
    chr.MonstersKills = 42;
    chr.PlayersKills = 3;
    chr.Frags = 5;
    chr.Deaths = 1;
    chr.Money = 12345;
    chr.Spells = 0;
    chr.ActiveSpell = 0;
    chr.ExpFireBlade = 1000;
    chr.ExpWaterAxe = 0;
    chr.ExpAirBludgeon = 0;
    chr.ExpEarthPike = 0;
    chr.ExpAstralShooting = 500;
    chr.Bag = Login_UnserializeItems("[0,0,0,1];[3649,0,10,5]");
    chr.Dress = Login_UnserializeItems("[0,0,40,12];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1]");

    std::vector<uint8_t> sec55 = {0x00, 0x27, 0x5C, 0xFF, 0x01, 0x00, 0x42};
    chr.Section55555555.GetBuffer() = sec55;

    BinaryStream strm;
    CHECK(chr.SaveToStream(strm));
    auto& buf = strm.GetBuffer();

    CHECK(Login_SetCharacter("alice", 1001, 2002, static_cast<unsigned long>(buf.size()), reinterpret_cast<char*>(buf.data()), chr.Nick, EASY));
    CHECK(Login_CharExists("alice", 1001, 2002, true));
    CHECK(Login_NickExists("hero", static_cast<int>(Config::HatID)));

    std::vector<CharacterInfo> list;
    CHECK(Login_GetCharacterList("alice", list, static_cast<int>(Config::HatID)));
    CHECK_EQUAL(1u, list.size());
    CHECK_EQUAL(1001u, list[0].ID1);
    CHECK_EQUAL(2002u, list[0].ID2);

    CCharacter loaded;
    CHECK(Login_GetCharacter("alice", 1001, 2002, loaded));
    CHECK_EQUAL("Hero", loaded.Nick);
    CHECK_EQUAL("Guild", loaded.Clan);
    CHECK_EQUAL(20, loaded.Body);
    CHECK_EQUAL(42u, loaded.MonstersKills);
    CHECK_EQUAL(12345u, loaded.Money);
    CHECK(loaded.Section55555555.GetBuffer() == sec55);
    // CCharacter::SaveToStream always emits 72 zero bytes (9 * 8) for section 0x40A40A40.
    CHECK(loaded.Section40A40A40.GetBuffer() == std::vector<uint8_t>(72, 0));

    // Binary overload of Login_GetCharacter.
    unsigned long raw_size = 0;
    char* raw_data = nullptr;
    std::string raw_nick;
    CHECK(Login_GetCharacter("alice", 1001, 2002, raw_size, raw_data, raw_nick, false));
    CHECK(raw_size > 0);
    CHECK(raw_data != nullptr);
    CHECK_EQUAL("Hero", raw_nick);
    delete[] raw_data;

    // Delete character.
    CHECK(Login_DelCharacter("alice", 1001, 2002));
    CHECK(!Login_CharExists("alice", 1001, 2002, false));
}

TEST(Sqlite_CheckpointShelfSigilTreasure) {
    ScopedSqliteDb db;

    // Checkpoint insert, load, update, update deaths.
    CCharacter chr{};
    chr.ID = 77;
    chr.LoginID = 12;
    chr.Nick = "_Legend";
    chr.Body = 30;
    chr.Reaction = 31;
    chr.Mind = 32;
    chr.Spirit = 33;
    chr.MonstersKills = 100;
    chr.PlayersKills = 2;
    chr.Frags = 4;
    chr.Deaths = 1;
    chr.ExpFireBlade = 1000;
    chr.ExpWaterAxe = 2000;
    chr.ExpAirBludgeon = 3000;
    chr.ExpEarthPike = 4000;
    chr.ExpAstralShooting = 5000;
    chr.Dress = Login_UnserializeItems("[0,0,40,12];[2000,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1]");
    chr.Bag = Login_UnserializeItems("[0,0,0,1];[1001,1,2,1,{2:1:0:0}]");

    checkpoint::Checkpoint cp(chr, false, true);
    CHECK(cp.SaveToDB(chr.ID));

    checkpoint::Checkpoint loaded_cp(chr.ID);
    CHECK(loaded_cp.loaded_from_db);
    CHECK(!loaded_cp.load_failed);
    CHECK_EQUAL(30, loaded_cp.body);
    CHECK_EQUAL(100u, loaded_cp.monsters_kills);
    CHECK_EQUAL(1u, loaded_cp.deaths);
    CHECK_EQUAL("[0,0,0,1];[1001,1,2,1,{2:1:0:0}]", loaded_cp.bag);

    CHECK(checkpoint::UpdateDeaths(chr.ID, 5));
    checkpoint::Checkpoint after_death(chr.ID);
    CHECK_EQUAL(5u, after_death.deaths);

    // Shelf store & pick.
    CCharacter reg{};
    reg.LoginID = 12;
    reg.Nick = "Normie";
    std::vector<CItem> stash = {CItem{.Id = 3649, .IsMagic = false, .Price = 10, .Count = 7}};
    CHECK(shelf::StoreOnShelf(reg, NIGHTMARE, stash, 500));

    int32_t mutex = -1;
    std::string items_repr;
    int64_t money = 0;
    bool exists = false;
    CHECK(shelf::PickFromShelf(reg, NIGHTMARE, &mutex, &items_repr, &money, exists));
    CHECK(exists);
    CHECK_EQUAL(0, mutex);
    CHECK_EQUAL(500, money);
    auto unpacked = Login_UnserializeItems(items_repr);
    CHECK_EQUAL(1u, unpacked.Items.size());
    CHECK_EQUAL(3649u, unpacked.Items[0].Id);
    CHECK_EQUAL(7, unpacked.Items[0].Count);

    // Sigil bestow is stable per character.
    uint32_t sigil1 = BestowSigil(chr);
    CHECK(sigil1 > 0);
    CHECK_EQUAL(sigil1, BestowSigil(chr));

    // Treasure points insert + accumulate.
    update_character::SaveTreasurePoints(chr.ID, NIGHTMARE, 3);
    update_character::SaveTreasurePoints(chr.ID, NIGHTMARE, 2);
    SimpleSQL tp(Format("SELECT treasure_points FROM treasure WHERE server_id = %d AND character_id = %d;", NIGHTMARE, chr.ID));
    CHECK(tp);
    CHECK_EQUAL(1, tp.result->NumRows());
    CHECK(tp.result->NextRow());
    CHECK_EQUAL(5, tp.result->GetInt("treasure_points"));
}

TEST(Sqlite_UpdateVersion1AndRenameTable) {
    auto database = std::make_unique<db::SqliteDatabase>(":memory:");
    CHECK(database->Open());

    // Create an old-style shelf table without `cabinet` column.
    CHECK(database->Execute("CREATE TABLE shelf (login_id INTEGER NOT NULL, server_id INTEGER NOT NULL, mutex INTEGER, items TEXT, money INTEGER);"));
    CHECK(database->Execute("CREATE INDEX shelf_id_index ON shelf (login_id, server_id);"));
    CHECK(database->Execute("INSERT INTO shelf (login_id, server_id, mutex, items, money) VALUES (1, -6, 0, '[0,0,0,0]', 100);"));
    CHECK(database->Execute("INSERT INTO shelf (login_id, server_id, mutex, items, money) VALUES (2, 4, 0, '[0,0,0,0]', 200);"));

    CHECK(database->UpdateVersion1());
    // Idempotent second call.
    CHECK(database->UpdateVersion1());

    auto res = database->Query("SELECT login_id, server_id, cabinet FROM shelf ORDER BY login_id ASC;");
    CHECK(res != nullptr);
    CHECK_EQUAL(2, res->NumRows());
    CHECK(res->NextRow());
    CHECK_EQUAL(1, res->GetInt("login_id"));
    CHECK_EQUAL(6, res->GetInt("server_id"));
    CHECK_EQUAL(1, res->GetInt("cabinet"));
    CHECK(res->NextRow());
    CHECK_EQUAL(2, res->GetInt("login_id"));
    CHECK_EQUAL(4, res->GetInt("server_id"));
    CHECK_EQUAL(0, res->GetInt("cabinet"));

    CHECK(database->RenameTable("shelf", "shelf_old"));
    auto renamed = database->Query("SELECT COUNT(*) AS cnt FROM shelf_old;");
    CHECK(renamed != nullptr);
    CHECK(renamed->NextRow());
    CHECK_EQUAL(2, renamed->GetInt("cnt"));
}

TEST(Sqlite_LowerCp866) {
    ScopedSqliteDb db;

    // CP866: "ВоинЁжЯ" (0x82 0xAE 0xA8 0xAD 0xF0 0xA6 0x9F) vs "воинёжя" (0xA2 0xAE 0xA8 0xAD 0xF1 0xA6 0xEF)
    const std::string upper_nick = "\x82\xAE\xA8\xAD\xF0\xA6\x9F";
    const std::string lower_nick = "\xA2\xAE\xA8\xAD\xF1\xA6\xEF";

    CHECK(Login_Create("cyruser", "pass"));

    CCharacter chr{};
    chr.Id1 = 55;
    chr.Id2 = 66;
    chr.HatId = Config::HatID;
    chr.Nick = upper_nick;
    chr.MainSkill = 1;
    chr.Body = 14;
    chr.Reaction = 5;
    chr.Mind = 1;
    chr.Spirit = 1;
    chr.Bag = Login_UnserializeItems("[0,0,0,0]");
    chr.Dress = Login_UnserializeItems("[0,0,40,12];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1]");

    BinaryStream strm;
    CHECK(chr.SaveToStream(strm));
    auto& buf = strm.GetBuffer();

    CHECK(Login_SetCharacter("cyruser", 55, 66, static_cast<unsigned long>(buf.size()), reinterpret_cast<char*>(buf.data()), upper_nick, EASY));
    CHECK(Login_NickExists(upper_nick, static_cast<int>(Config::HatID)));
    CHECK(Login_NickExists(lower_nick, static_cast<int>(Config::HatID)));
}

} // namespace
