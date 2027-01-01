#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "UnitTest++.h"

#include "../CCharacter.h"
#include "../campaign_db.h"
#include "../checkpoint.h"
#include "../circle.h"
#include "../config.h"
#include "../core/treasures.h"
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
    uint32_t id1 = 0;
    uint32_t id2 = 0;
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
    uint32_t d1 = 0;
    uint32_t d2 = 0;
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

    ByteStream strm;
    CHECK(chr.SaveToStream(strm));
    auto& buf = strm.GetBuffer();

    CHECK(Login_SetCharacter("alice", 1001, 2002, static_cast<uint32_t>(buf.size()), reinterpret_cast<char*>(buf.data()), chr.Nick, EASY));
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
    uint32_t raw_size = 0;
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

    ByteStream strm;
    CHECK(chr.SaveToStream(strm));
    auto& buf = strm.GetBuffer();

    CHECK(Login_SetCharacter("cyruser", 55, 66, static_cast<uint32_t>(buf.size()), reinterpret_cast<char*>(buf.data()), upper_nick, EASY));
    CHECK(Login_NickExists(upper_nick, static_cast<int>(Config::HatID)));
    CHECK(Login_NickExists(lower_nick, static_cast<int>(Config::HatID)));
}

TEST(Sqlite_BackfillCirclesTreasuresAndRestoreRelics) {
    ScopedSqliteDb db;

    CHECK(Login_Create("alice", "pass"));
    auto lgn = SQL_Select("SELECT id FROM logins WHERE name = 'alice';");
    CHECK(lgn && lgn->NextRow());
    int login_id = lgn->GetInt("id");
    lgn.reset();

    // 1. Existing Circle 3 NM warrior (should backfill completed_circles=0b111 and full S6..S10 treasures).
    CHECK(SQL_Query(Format(
        "INSERT INTO characters (login_id, id1, id2, nick, class, body, reaction, mind, spirit, ascended, bag, dress) "
        "VALUES (%d, 1, 1, '3cwar', 0, 55, 76, 76, 76, 0, '[0,0,0,0]', '[0,0,40,12]');", login_id)) == 0);
    // 2. Existing Circle 0 un-ascended NM warrior (Option A: collected_treasures stays 0!).
    CHECK(SQL_Query(Format(
        "INSERT INTO characters (login_id, id1, id2, nick, class, body, reaction, mind, spirit, ascended, bag, dress) "
        "VALUES (%d, 2, 2, 'zero', 0, 55, 76, 76, 76, 0, '[0,0,0,0]', '[0,0,40,12]');", login_id)) == 0);
    // 3. Existing Legend on Circle 2 still on EASY (backfill completed_circles=0b001, NOT 0b011; RestoreRelics skips EASY Legend).
    CHECK(SQL_Query(Format(
        "INSERT INTO characters (login_id, id1, id2, nick, class, body, reaction, mind, spirit, ascended, bag, dress) "
        "VALUES (%d, 3, 3, '_2leg', 0, 10, 10, 10, 10, 1, '[0,0,0,0]', '[0,0,40,12]');", login_id)) == 0);

    SQL_UpdateCirclesAndTreasures(true);

    CCharacter c1, c2, c3;
    CHECK(Login_GetCharacter("alice", 1, 1, c1));
    CHECK(Login_GetCharacter("alice", 2, 2, c2));
    CHECK(Login_GetCharacter("alice", 3, 3, c3));

    CHECK_EQUAL(0x07u, static_cast<unsigned>(c1.CompletedCircles));
    CHECK_EQUAL(treasures::kAllTreasuresMask, c1.CollectedTreasures);
    CHECK_EQUAL(0u, static_cast<unsigned>(c2.CompletedCircles));
    CHECK_EQUAL(0ULL, c2.CollectedTreasures);
    CHECK_EQUAL(0x01u, static_cast<unsigned>(c3.CompletedCircles));
    CHECK_EQUAL(0ULL, c3.CollectedTreasures);

    // Bestow sigils and run RestoreRelics:
    CHECK(BestowSigil(c1) != 0);
    CHECK(BestowSigil(c3) != 0);
    RestoreRelics(false);

    // c1 (on NM) got its 3 missing circle relics restored into bag.
    CHECK(Login_GetCharacter("alice", 1, 1, c1));
    CHECK_EQUAL(3u, c1.Bag.Items.size());

    // c3 (Legend on EASY) must NOT receive relics on EASY!
    CHECK(Login_GetCharacter("alice", 3, 3, c3));
    CHECK_EQUAL(0u, c3.Bag.Items.size());

    // 4. Additional backfill edge cases:
    //    - Circle 3 on HARD (not NM yet) -> completed_circles = 0x03 (circles 1-2 only).
    //    - Circle 1 on EASY -> completed_circles = 0x00.
    //    - Circle 7 on NM -> 0x7F (all circles 1-7) and all 31 treasures.
    //    - Ascended Circle 0 with partially-drunk stats (55/68/76/53) -> S6+S7 only (0x00001FFF).
    CHECK(SQL_Query(Format(
        "INSERT INTO characters (login_id, id1, id2, nick, class, body, reaction, mind, spirit, ascended, bag, dress) "
        "VALUES (%d, 4, 4, '3hard', 0, 49, 49, 49, 49, 0, '[0,0,0,0]', '[0,0,40,12]');", login_id)) == 0);
    CHECK(SQL_Query(Format(
        "INSERT INTO characters (login_id, id1, id2, nick, class, body, reaction, mind, spirit, ascended, bag, dress) "
        "VALUES (%d, 5, 5, '1easy', 0, 10, 10, 10, 10, 0, '[0,0,0,0]', '[0,0,40,12]');", login_id)) == 0);
    CHECK(SQL_Query(Format(
        "INSERT INTO characters (login_id, id1, id2, nick, class, body, reaction, mind, spirit, ascended, bag, dress) "
        "VALUES (%d, 6, 6, '7full', 192, 56, 76, 76, 76, 1, '[0,0,0,0]', '[0,0,40,12]');", login_id)) == 0);
    CHECK(SQL_Query(Format(
        "INSERT INTO characters (login_id, id1, id2, nick, class, body, reaction, mind, spirit, ascended, bag, dress) "
        "VALUES (%d, 7, 7, 'ragnar', 0, 55, 68, 76, 53, 1, '[0,0,0,0]', '[0,0,40,12]');", login_id)) == 0);

    // Also insert a Legend checkpoint for c3 (id=3) with Mind=70 to verify checkpoint backfill + load.
    CHECK(SQL_Query(
        "INSERT INTO checkpoint (id, body, reaction, mind, spirit, monsters_kills, players_kills, frags, deaths, "
        "exp_fire_blade, exp_water_axe, exp_air_bludgeon, exp_earth_pike, exp_astral_shooting, dress, bag, collected_treasures) "
        "VALUES (3, 55, 50, 70, 50, 0, 0, 0, 0, 0, 0, 0, 0, 0, '[0,0,40,12]', '[0,0,0,0]', 0);") == 0);

    SQL_UpdateCirclesAndTreasures(true);

    CCharacter c4, c5, c6, c7;
    CHECK(Login_GetCharacter("alice", 4, 4, c4));
    CHECK(Login_GetCharacter("alice", 5, 5, c5));
    CHECK(Login_GetCharacter("alice", 6, 6, c6));
    CHECK(Login_GetCharacter("alice", 7, 7, c7));

    CHECK_EQUAL(0x03u, static_cast<unsigned>(c4.CompletedCircles));
    CHECK_EQUAL(0ULL, c4.CollectedTreasures);
    CHECK_EQUAL(0x00u, static_cast<unsigned>(c5.CompletedCircles));
    CHECK_EQUAL(0ULL, c5.CollectedTreasures);
    CHECK_EQUAL(0x7Fu, static_cast<unsigned>(c6.CompletedCircles));
    CHECK_EQUAL(treasures::kAllTreasuresMask, c6.CollectedTreasures);
    CHECK_EQUAL(0x00u, static_cast<unsigned>(c7.CompletedCircles));
    CHECK_EQUAL(treasures::kServer6Mask | treasures::kServer7Mask, c7.CollectedTreasures);

    // Verify checkpoint collected_treasures was backfilled to S6+S7.
    checkpoint::Checkpoint loaded_cp(c3.ID);
    CHECK(loaded_cp.loaded_from_db);
    CHECK_EQUAL(treasures::kServer6Mask | treasures::kServer7Mask, loaded_cp.collected_treasures);

    // Running RestoreRelics a second time does not duplicate c1's already-restored 3 relics.
    RestoreRelics(false);
    CHECK(Login_GetCharacter("alice", 1, 1, c1));
    CHECK_EQUAL(3u, c1.Bag.Items.size());
}

TEST(Sqlite_InitAutoCreatesTablesAndParentDir) {
    const std::string saved_type = Config::SqlType;
    const std::string saved_db = Config::SqlDatabase;

    auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    std::filesystem::path root_dir = std::filesystem::temp_directory_path() /
        ("a2_sqlite_init_test_" + std::to_string(static_cast<uint64_t>(tick)));
    std::filesystem::path db_file = root_dir / "nested" / "redhat.db";

    struct Cleanup {
        std::string type;
        std::string db;
        std::filesystem::path dir;
        ~Cleanup() {
            SQL_Close();
            Config::SqlType = this->type;
            Config::SqlDatabase = this->db;
            std::error_code ec;
            std::filesystem::remove_all(this->dir, ec);
        }
    } cleanup{saved_type, saved_db, root_dir};

    Config::SqlType = "sqlite";
    Config::SqlDatabase = db_file.string();

    CHECK(SQL_Init());
    CHECK(std::filesystem::exists(db_file));
    CHECK(Login_Create("auto_user", "auto_pass"));
    CHECK(Login_Exists("auto_user"));

    // Re-opening an existing DB through SQL_Init is idempotent and preserves data.
    SQL_Close();
    CHECK(SQL_Init());
    CHECK(Login_Exists("auto_user"));
}

TEST(Character_LoadFromBufferRoundTripsWithCCharacter) {
    CCharacter src;
    src.Id1 = 1001;
    src.Id2 = 2002;
    src.HatId = 1000;
    src.UnknownValue1 = 1;
    src.UnknownValue2 = 2;
    src.UnknownValue3 = 3;
    src.Nick = "Hero";
    src.Clan = "ClanX";
    src.Picture = 2;
    src.Sex = 0;
    src.MainSkill = 1;
    src.Flags = 0;
    src.Color = 1;
    src.MonstersKills = 1234;
    src.PlayersKills = 56;
    src.Frags = 78;
    src.Deaths = 9;
    src.Money = 987654;
    src.Spells = 0;
    src.ActiveSpell = 0;
    src.Body = 30;
    src.Reaction = 31;
    src.Mind = 32;
    src.Spirit = 33;
    src.ExpFireBlade = 100000;
    src.ExpWaterAxe = 200000;
    src.ExpAirBludgeon = 300000;
    src.ExpEarthPike = 400000;
    src.ExpAstralShooting = 500000;
    src.Bag = Login_UnserializeItems("[0,0,0,1]");
    src.Dress = Login_UnserializeItems("[0,0,40,12];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1]");

    ByteStream bs;
    CHECK(src.SaveToStream(bs));
    std::vector<uint8_t> bytes = bs.GetBuffer();

    CCharacter parsed;
    CHECK(parsed.LoadFromBuffer(bytes.data(), static_cast<uint32_t>(bytes.size())));
    CHECK_EQUAL(1001u, parsed.Id1);
    CHECK_EQUAL(2002u, parsed.Id2);
    CHECK_EQUAL(1000u, parsed.HatId);
    CHECK_EQUAL("Hero", parsed.Nick);
    CHECK_EQUAL("ClanX", parsed.Clan);
    CHECK_EQUAL(1234u, parsed.MonstersKills);
    CHECK_EQUAL(56u, parsed.PlayersKills);
    CHECK_EQUAL(78u, parsed.Frags);
    CHECK_EQUAL(9u, parsed.Deaths);
    CHECK_EQUAL(987654u, parsed.Money);
    CHECK_EQUAL(30, static_cast<int>(parsed.Body));
    CHECK_EQUAL(31, static_cast<int>(parsed.Reaction));
    CHECK_EQUAL(32, static_cast<int>(parsed.Mind));
    CHECK_EQUAL(33, static_cast<int>(parsed.Spirit));
    CHECK_EQUAL(100000u, parsed.ExpFireBlade);
    CHECK_EQUAL(200000u, parsed.ExpWaterAxe);
    CHECK_EQUAL(300000u, parsed.ExpAirBludgeon);
    CHECK_EQUAL(400000u, parsed.ExpEarthPike);
    CHECK_EQUAL(500000u, parsed.ExpAstralShooting);
}

TEST(Sqlite_CampaignPersistenceAndCharacterIsolation) {
    ScopedSqliteDb db;
    SQL_UpdateCampaign();

    const uint32_t saved_hat_id = Config::HatID;
    const uint32_t saved_camp_id = Config::HatIDCampaign;
    struct RestoreConfig {
        uint32_t h1;
        uint32_t h2;
        ~RestoreConfig() {
            Config::HatID = this->h1;
            Config::HatIDCampaign = this->h2;
        }
    } restore{saved_hat_id, saved_camp_id};
    Config::HatID = 1000;
    Config::HatIDCampaign = 4000;

    // 1. Load-or-create creates an active campaign for server 7.
    CampaignRecord rec;
    CHECK(Campaign_LoadOrCreateActive(7, rec));
    CHECK(rec.id > 0);
    CHECK_EQUAL(7, rec.server_id);
    CHECK_EQUAL(0, rec.status);
    CHECK_EQUAL(1, rec.current_town_id);

    // Calling again returns the same active campaign.
    CampaignRecord rec2;
    CHECK(Campaign_LoadOrCreateActive(7, rec2));
    CHECK_EQUAL(rec.id, rec2.id);

    // 2. Save binary scenario_blob containing NUL, quotes, backslashes, and 0xFF.
    rec.current_town_id = 2;
    rec.scenario_blob = { 0x00, 0x27, 0x5C, 0xFF, 0x42, 0x00, 0xAB, 0xCD };
    CHECK(Campaign_SaveState(rec));

    CampaignRecord loaded;
    CHECK(Campaign_LoadById(rec.id, loaded));
    CHECK_EQUAL(2, loaded.current_town_id);
    CHECK_EQUAL(rec.scenario_blob.size(), loaded.scenario_blob.size());
    CHECK(loaded.scenario_blob == rec.scenario_blob);

    // 3. Create one regular MP char and two campaign chars; test strict isolation & main-player binding.
    CHECK(Login_Create("p1", "pw"));
    CHECK(Login_Create("p2", "pw"));

    auto save_full_char = [](const std::string& login, const std::string& nick, uint32_t id1, uint32_t id2, uint32_t hat_id) {
        CCharacter chr{};
        chr.Id1 = id1;
        chr.Id2 = id2;
        chr.HatId = hat_id;
        chr.Nick = nick;
        chr.Picture = 2;
        chr.Body = 14;
        chr.Reaction = 5;
        chr.Mind = 1;
        chr.Spirit = 1;
        chr.MainSkill = 1;
        chr.Bag = Login_UnserializeItems("[0,0,0,1]");
        chr.Dress = Login_UnserializeItems("[0,0,0,1]");
        ByteStream bs;
        if (!chr.SaveToStream(bs)) {
            return false;
        }
        std::vector<uint8_t> bytes = bs.GetBuffer();
        return Login_SetCharacter(login, id1, id2, static_cast<uint32_t>(bytes.size()),
                                  reinterpret_cast<char*>(bytes.data()), nick, EASY);
    };

    CHECK(save_full_char("p1", "RegularHero", 101, 201, Config::HatID));
    CHECK(save_full_char("p1", "CampHero1", 102, 202, Config::HatIDCampaign));
    CHECK(save_full_char("p2", "CampHero2", 103, 203, Config::HatIDCampaign));

    uint32_t c1_db_id = 0;
    uint32_t c2_db_id = 0;
    CHECK(Campaign_SetCharacterCampaignId("p1", 102, 202, rec.id, Config::HatIDCampaign, &c1_db_id));
    CHECK(Campaign_SetCharacterCampaignId("p2", 103, 203, rec.id, Config::HatIDCampaign, &c2_db_id));
    CHECK(c1_db_id > 0);
    CHECK(c2_db_id > 0);
    CHECK_EQUAL(rec.id, Campaign_GetCharacterCampaignId("p1", 102, 202));
    CHECK_EQUAL(0u, Campaign_GetCharacterCampaignId("p1", 101, 201));

    // Verify CCharacter::CampaignId is loaded via Login_GetCharacter, and saving a raw .chr
    // with HatId=0 (e.g. mid-mission disconnect batch save) preserves Config::HatIDCampaign.
    CHECK(save_full_char("p1", "CampHero1", 102, 202, 0));
    CCharacter ch_mp, ch_c1;
    CHECK(Login_GetCharacter("p1", 101, 201, ch_mp));
    CHECK_EQUAL(0u, ch_mp.CampaignId);
    CHECK(Login_GetCharacter("p1", 102, 202, ch_c1));
    CHECK_EQUAL(rec.id, ch_c1.CampaignId);
    CHECK_EQUAL(Config::HatIDCampaign, ch_c1.HatId);

    // Verify Login_GetCharacterList isolates regular MP vs Campaign.
    std::vector<CharacterInfo> list_mp;
    std::vector<CharacterInfo> list_camp;
    CHECK(Login_GetCharacterList("p1", list_mp, static_cast<int>(Config::HatID)));
    CHECK(Login_GetCharacterList("p1", list_camp, static_cast<int>(Config::HatIDCampaign)));
    CHECK_EQUAL(1u, list_mp.size());
    if (!list_mp.empty()) {
        CHECK_EQUAL(101u, list_mp[0].ID1);
    }
    CHECK_EQUAL(1u, list_camp.size());
    if (!list_camp.empty()) {
        CHECK_EQUAL(102u, list_camp[0].ID1);
    }

    // 4. Resetting the campaign archives the old campaign, marks its characters deleted,
    // frees their nicknames for reuse, and blocks late saves from un-deleting them.
    CHECK(Login_NickExists("CampHero1", static_cast<int>(Config::HatIDCampaign)));
    CHECK(Login_NickExists("CampHero2", static_cast<int>(Config::HatIDCampaign)));
    CHECK(!Campaign_IsCharacterArchivedOrDeleted("p1", 102, 202, rec.id));

    CampaignRecord rec_new;
    CHECK(Campaign_ResetActive(7, 1, rec_new));
    CHECK(rec_new.id > rec.id);
    CHECK_EQUAL(0, rec_new.status);

    list_camp.clear();
    CHECK(Login_GetCharacterList("p1", list_camp, static_cast<int>(Config::HatIDCampaign)));
    CHECK_EQUAL(0u, list_camp.size());
    CHECK(!Login_NickExists("CampHero1", static_cast<int>(Config::HatIDCampaign)));
    CHECK(!Login_NickExists("CampHero2", static_cast<int>(Config::HatIDCampaign)));
    CHECK(Login_NickExists("RegularHero", static_cast<int>(Config::HatID)));
    CHECK(Campaign_IsCharacterArchivedOrDeleted("p1", 102, 202, rec_new.id));
    CHECK(Campaign_IsCharacterArchivedOrDeleted("p2", 103, 203, rec_new.id));
    CHECK(!Campaign_IsCharacterArchivedOrDeleted("p1", 101, 201, rec_new.id));

    // 5. Verify owner claim (first non-empty wins), last_activity_at, and completed mission count from blob.
    CHECK(rec_new.owner_login.empty());
    CHECK_EQUAL(0, rec_new.last_activity_at);
    CHECK_EQUAL(0u, Campaign_CountCompletedMissions(rec_new.scenario_blob));

    CHECK(Campaign_ClaimOwnerIfEmpty(rec_new.id, "p1"));
    CHECK(Campaign_ClaimOwnerIfEmpty(rec_new.id, "p2")); // Must not overwrite existing owner.

    std::vector<uint8_t> progress_blob(0x1000, 0);
    int32_t one = 1;
    std::memcpy(progress_blob.data() + 0xE00 + 10 * sizeof(int32_t), &one, sizeof(int32_t));
    std::memcpy(progress_blob.data() + 0xE00 + 20 * sizeof(int32_t), &one, sizeof(int32_t));
    std::memcpy(progress_blob.data() + 0xE00 + 30 * sizeof(int32_t), &one, sizeof(int32_t));
    rec_new.scenario_blob = progress_blob;
    rec_new.last_activity_at = 1700000123;
    CHECK(Campaign_SaveState(rec_new));

    CampaignRecord reloaded;
    CHECK(Campaign_LoadById(rec_new.id, reloaded));
    CHECK_EQUAL("p1", reloaded.owner_login);
    CHECK_EQUAL(1700000123, reloaded.last_activity_at);
    CHECK_EQUAL(3u, Campaign_CountCompletedMissions(reloaded.scenario_blob));
}

} // namespace
