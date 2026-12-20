#include <stdint.h>
#include <string>
#include <sstream>

#include "UnitTest++.h"

#include "../checkpoint.h"
#include "../circle.h"
#include "../client.h"
#include "../core/treasures.h"
#include "../kill_stats.h"
#include "../login.h"
#include "../relic.h"
#include "../server_id.h"
#include "../update_character.h"

namespace
{

const std::string empty_bag = "[0,0,0,0]";
const std::string empty_dress = "[0,0,40,12];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1]";

// A couple structs to conveniently construct a character for tests.
struct Info {
    uint8_t main_skill;
    uint8_t picture;
    uint8_t sex;
    uint32_t deaths;
    uint32_t kills;
    std::string nick;
    std::string clan;
    int login_id;
    uint32_t ascended;
    uint8_t completed_circles;
    uint64_t collected_treasures;
};

struct Stats {
    uint8_t body;
    uint8_t reaction;
    uint8_t mind;
    uint8_t spirit;
};

struct Skills {
    uint32_t fire;
    uint32_t water;
    uint32_t air;
    uint32_t earth;
    uint32_t astral;
};

struct Items {
    uint32_t money;
    uint32_t spells;
    std::string bag;
    std::string dress;
};

struct CharacterOpts {
    Info info;
    Stats stats;
    Skills skills;
    Items items;
};

bool store_on_shelf_called;
int shelf_login_id;
ServerIDType shelf_server_id;
std::string shelf_items;
int64_t shelf_money;

bool FakeStoreOnShelf(const CCharacter& chr, ServerIDType server_id, std::vector<CItem> inventory, int64_t money) {
    store_on_shelf_called = true;
    shelf_login_id = chr.LoginID;
    shelf_server_id = server_id;
    CItemList item_list{.Items=std::move(inventory)};
    shelf_items = Login_SerializeItems(item_list);
    shelf_money = money;
    return true;
}

CCharacter FakeCharacter(const CharacterOpts& opts) {
    CCharacter chr;

    chr.MainSkill = opts.info.main_skill ? opts.info.main_skill : 1;
    chr.Picture = opts.info.picture;
    chr.Sex = opts.info.sex;
    chr.Deaths = opts.info.deaths;
    chr.MonstersKills = opts.info.kills;
    chr.PlayersKills = 0;
    chr.Frags = 0;
    chr.Nick = opts.info.nick;
    chr.Clan = opts.info.clan;
    chr.LoginID = opts.info.login_id;
    chr.Ascended = opts.info.ascended;
    chr.CompletedCircles = opts.info.completed_circles;
    chr.CollectedTreasures = opts.info.collected_treasures;

    chr.Body = opts.stats.body;
    chr.Reaction = opts.stats.reaction;
    chr.Mind = opts.stats.mind;
    chr.Spirit = opts.stats.spirit;

    chr.ExpFireBlade = opts.skills.fire;
    chr.ExpWaterAxe = opts.skills.water;
    chr.ExpAirBludgeon = opts.skills.air;
    chr.ExpEarthPike = opts.skills.earth;
    chr.ExpAstralShooting = opts.skills.astral;

    chr.Money = opts.items.money;
    chr.Spells = opts.items.spells;
    chr.Bag = Login_UnserializeItems(!opts.items.bag.empty() ? opts.items.bag : empty_bag);
    chr.Dress = Login_UnserializeItems(!opts.items.dress.empty() ? opts.items.dress : empty_dress);

    return chr;
}

// Check that the character is the same as expected.
// This macro is inspired by UNITTEST_CHECK. It's a macro so that __LINE__ works correctly.
#define CHECK_CHARACTER(got, want)                                                                                                          \
   {                                                                                                                                        \
      std::string diff = CharacterDiff(got, want);                                                                                          \
      if (diff.length() > 1)                                                                                                                    \
         UnitTest::CurrentTest::Results()->OnTestFailure(UnitTest::TestDetails(*UnitTest::CurrentTest::Details(), __LINE__), diff.c_str()); \
   }

// Get the diff between two characters. Ihe output always starts with a newline.
std::string CharacterDiff(CCharacter got, CCharacter want) {
    std::stringstream result;

    result << "\n";

    #ifdef A2_TEST_DIFF
    #error Are you kidding me? A2_TEST_DIFF is defined, why?
    #endif // A2_TEST_DIFF

    #define A2_TEST_DIFF(NAME, GOT, WANT) if (GOT != WANT) { result << "  " << NAME << ": got " << GOT << ", want " << WANT << "\n"; }
    #define A2_TEST_DIFF_FIELD(FIELD) A2_TEST_DIFF(#FIELD, (int)got.FIELD, (int)want.FIELD)

    A2_TEST_DIFF_FIELD(MainSkill);
    A2_TEST_DIFF_FIELD(Picture);
    A2_TEST_DIFF_FIELD(Sex);
    A2_TEST_DIFF_FIELD(Deaths);
    A2_TEST_DIFF_FIELD(MonstersKills);
    A2_TEST_DIFF("Nick", got.Nick, want.Nick);
    A2_TEST_DIFF("Clan", got.Clan, want.Clan);
    A2_TEST_DIFF_FIELD(LoginID);
    A2_TEST_DIFF_FIELD(Ascended);
    A2_TEST_DIFF_FIELD(CompletedCircles);
    A2_TEST_DIFF("CollectedTreasures", got.CollectedTreasures, want.CollectedTreasures);

    A2_TEST_DIFF_FIELD(Body);
    A2_TEST_DIFF_FIELD(Reaction);
    A2_TEST_DIFF_FIELD(Mind);
    A2_TEST_DIFF_FIELD(Spirit);

    A2_TEST_DIFF_FIELD(ExpFireBlade);
    A2_TEST_DIFF_FIELD(ExpWaterAxe);
    A2_TEST_DIFF_FIELD(ExpAirBludgeon);
    A2_TEST_DIFF_FIELD(ExpEarthPike);
    A2_TEST_DIFF_FIELD(ExpAstralShooting);

    A2_TEST_DIFF_FIELD(Money);
    A2_TEST_DIFF_FIELD(Spells);
    A2_TEST_DIFF("Bag", Login_SerializeItems(got.Bag), Login_SerializeItems(want.Bag));
    A2_TEST_DIFF("Dress", Login_SerializeItems(got.Dress), Login_SerializeItems(want.Dress));

    #undef A2_TEST_DIFF
    #undef A2_TEST_DIFF_FIELD

    return result.str();
}

TEST(UpdateCharacter_NoChanges) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .stats={.body=12, .reaction=3, .mind=13, .spirit=12},
            .skills={.astral=1234},
        }
    );

    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .stats={.body=12, .reaction=3, .mind=13, .spirit=12},
            .skills={.astral=1234},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn23_Failed_NoMoney) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10},
            .stats={.body=15, .reaction=10, .mind=15, .spirit=15},
            .skills={.astral=1234},
            .items={.money=52, .spells=268385790, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]"},
        }
    );

    store_on_shelf_called = false;
    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10},
            .stats={.body=14, .reaction=10, .mind=14, .spirit=14}, // All that was 15 is reduced to 14.
            .skills={.astral=1234},
            .items={.money=5052, .spells=268385790, .bag="[0,0,0,2];[1000,0,0,1];[2000,0,0,2]"}, // Money is untouched, treasure disappears.
        }
    );

    CHECK_CHARACTER(chr, want);

    CHECK_EQUAL(store_on_shelf_called, false);
}

TEST(UpdateCharacter_Reborn23_Failed_NoTreasure) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10},
            .stats={.body=15, .reaction=10, .mind=15, .spirit=15},
            .skills={.astral=1234},
            .items={.money=35000, .spells=268385790, .bag="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10},
            .stats={.body=14, .reaction=10, .mind=14, .spirit=14}, // All that was 15 is reduced to 14.
            .skills={.astral=1234},
            .items={.money=35000, .spells=268385790, .bag="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn23_Failed_HardCoreNoExp) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.deaths=0},
            .stats={.body=15, .reaction=10, .mind=15, .spirit=15},
            .skills={.astral=30000},
            .items={.money=35000, .spells=268385790, .bag="[0,0,0,2];[3667,0,0,1];[1000,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.deaths=0},
            .stats={.body=14, .reaction=10, .mind=14, .spirit=14}, // All that was 15 is reduced to 14.
            .skills={.astral=30000},
            .items={.money=40000, .spells=268385790, .bag="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn23_Success_Mage) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=3, .sex=64, .deaths=10, .login_id=42},
            .stats={.body=15, .reaction=11, .mind=15, .spirit=15},
            .skills={.fire=1000, .water=2000, .air=3000, .earth=4000, .astral=5000},
            .items={.money=35000, .spells=268385790, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]", .dress="[0,0,0,2];[1000,0,0,1];[0,0,0,1]"},
        }
    );

    store_on_shelf_called = false;
    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=3, .picture=64, .sex=64, .deaths=10, .login_id=42},
            .stats={.body=15, .reaction=11, .mind=15, .spirit=15},
            .skills={.fire=500, .water=1000, .air=0, .earth=2000, .astral=0}, // Main skill and astral are cleared, others halved.
            .items={.spells=16778240}, // Money, bag and dress are wiped, spells are reset.
        }
    );
    CHECK_CHARACTER(chr, want);

    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(42, shelf_login_id);
    CHECK_EQUAL(EASY, shelf_server_id);
    CHECK_EQUAL("[0,0,0,4];[1000,0,0,1];[2000,0,0,2];[1000,0,0,1];[0,0,0,1]", shelf_items);
    CHECK_EQUAL(5000, shelf_money); // 35000 + 5000 (treasure) - 35000 (reborn price)
}

TEST(UpdateCharacter_Reborn45_Success_Warrior) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=3, .sex=0, .deaths=10, .login_id=42},
            .stats={.body=29, .reaction=30, .mind=28, .spirit=27},
            .skills={.fire=1000, .water=2000, .air=3000, .earth=4000, .astral=5000},
            .items={.money=1500003, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    store_on_shelf_called = false;
    auto result = UpdateCharacter(chr, NIVAL, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=3, .sex=0, .deaths=10, .login_id=42},
            .stats={.body=29, .reaction=30, .mind=28, .spirit=27},
            .skills={.fire=500, .water=1000, .air=0, .earth=2000, .astral=1250}, // Main skill is cleared, shooting is divided by server number (3), others halved.
            .items={.dress="[0,0,0,1];[1000,0,0,1]"}, // Money and bag are wiped.
        }
    );
    CHECK_CHARACTER(chr, want);

    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(42, shelf_login_id);
    CHECK_EQUAL(NIVAL, shelf_server_id);
    CHECK_EQUAL("[0,0,0,2];[1000,0,0,1];[2000,0,0,2]", shelf_items);
    CHECK_EQUAL(3, shelf_money);
}

TEST(UpdateCharacter_Reborn67_Success) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=2, .sex=64, .deaths=10},
            .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
            .skills={.fire=1000, .water=2000, .air=3000, .earth=4000, .astral=5000},
            .items={.money=50000000, .spells=268385790, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, HARD, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=2, .sex=64, .deaths=10},
            .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
            .skills={.fire=500, .water=0, .air=1500, .earth=2000, .astral=0}, // Main skill and astral are cleared, others halved.
            .items={.spells=16777248}, // Money, bag and dress are wiped, spells are reset.
        }
    );
    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_RebornToNightmare_Stats) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=2, .sex=64, .deaths=10},
            .stats={.body=50, .reaction=50, .mind=49, .spirit=50}, // Mind is not 50, so it's not a reborn attempt.
            .skills={.fire=1000, .water=2000, .air=3000, .earth=4000, .astral=5000},
            .items={.money=50000000, .spells=268385790, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, HARD, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=2, .sex=64, .deaths=10},
            .stats={.body=50, .reaction=50, .mind=49, .spirit=50},
            .skills={.fire=1000, .water=2000, .air=3000, .earth=4000, .astral=5000},
            .items={.money=51000000, .spells=268385790, .bag="[0,0,0,2];[1000,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );
    CHECK_CHARACTER(chr, want);
}

// Fresh un-circled female characters now use regular reborn rules (not hell rules).
TEST(UpdateCharacter_Reborn3_Success_Amazon_RegularRules) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.sex=128, .deaths=5, .kills=5000},
            .stats={.body=20, .reaction=20, .mind=20, .spirit=15},
            .skills={.astral=40000},
            .items={.money=350000, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]"},
        }
    );

    auto result = UpdateCharacter(chr, KIDS, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.sex=128, .deaths=5, .kills=5000},
            .stats={.body=20, .reaction=20, .mind=20, .spirit=15},
            .skills={.astral=13333}, // Regular fighter rule: astral / (server_id + 1) = 40000 / 3
            .items={.money=0, .bag="[0,0,0,0]"},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn5_Failed_Witch_NoGold) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.sex=192, .kills=5000},
            .stats={.body=40, .reaction=40, .mind=40, .spirit=35},
            .skills={.astral=40000000},
            .items={.money=350000, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]"},
        }
    );

    auto result = UpdateCharacter(chr, MEDIUM, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.sex=192, .kills=5000},
            .stats={.body=39, .reaction=39, .mind=39, .spirit=35},
            .skills={.astral=15000000}, // Reduce skills to the ceiling.
            .items={.money=850000, .bag="[0,0,0,2];[1000,0,0,1];[2000,0,0,2]"},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn45_Failed_Hell_NoExp) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10, .nick="3hell"},
            .stats={.body=40, .reaction=40, .mind=40, .spirit=40},
            .skills={.astral=1000}, // Enough for a regular character, not enough for hell character.
            .items={.money=100000000, .bag="[0,0,0,1];[3667,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, MEDIUM, FakeStoreOnShelf, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10, .nick="3hell"},
            .stats={.body=39, .reaction=39, .mind=39, .spirit=39},
            .skills={.astral=1000},
            .items={.money=100500000, .bag="[0,0,0,0]"},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn45_Failed_Hell_NoMobs) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10, .nick="3hell"},
            .stats={.body=40, .reaction=40, .mind=40, .spirit=40},
            .skills={.astral=22000000},
            .items={.money=100000000, .bag="[0,0,0,1];[3667,0,0,1]"},
        }
    );

    KillStats kill_stats;
    kill_stats.by_server_id.fill(3); // Pretend we've killed 3 mobs of each type.
    bool ok = kill_stats.Marshal(chr.Section55555555);
    CHECK_EQUAL(true, ok);

    auto result = UpdateCharacter(chr, MEDIUM, FakeStoreOnShelf, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.deaths=10, .nick="3hell"},
            .stats={.body=39, .reaction=39, .mind=39, .spirit=39},
            .skills={.astral=15000000}, // Cut the skills
            .items={.money=100500000, .bag="[0,0,0,0]"},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn23_Success_Witch) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=4, .picture=15, .sex=192, .kills=2000},
            .stats={.body=14, .reaction=12, .mind=15, .spirit=14},
            .skills={.fire=10000, .water=20000, .air=30000, .earth=40000, .astral=50000},
            .items={.money=100000, .spells=268385790, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);
    CHECK_EQUAL(result.points, 1);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=4, .picture=15, .sex=192, .kills=2000}, // Doesn't get zombie picture.
            .stats={.body=14, .reaction=12, .mind=15, .spirit=14},
            .skills={.fire=5000, .water=10000, .air=15000, .earth=0, .astral=25000}, // Regular Circle 0 reborn preserves half off-sphere exp.
            .items={.money=0, .spells=16842752}, // Wipe money, bag and dress, reset spells.
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn23_Success_Warrior) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=4, .sex=0, .kills=2000},
            .stats={.body=14, .reaction=12, .mind=15, .spirit=14},
            .skills={.fire=10000, .water=20000, .air=30000, .earth=40000, .astral=50000},
            .items={.money=100000, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);
    CHECK_EQUAL(result.points, 1);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=4, .picture=64, .sex=0, .kills=2000}, // Get zombie picture.
            .stats={.body=14, .reaction=12, .mind=15, .spirit=14},
            .skills={.fire=5000, .water=10000, .air=15000, .earth=0, .astral=25000}, // Main skill is cleared, others halved.
            .items={.money=0, .dress="[0,0,0,1];[1000,0,0,1]"}, // Wipe money and bag.
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_Reborn23_Failure_Solo_Treasures) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=4, .kills=2000, .nick="@ironman"},
            .stats={.body=14, .reaction=12, .mind=15, .spirit=14},
            .skills={.fire=10000, .water=20000, .air=30000, .earth=40000, .astral=50000},
            .items={.money=100000, .bag="[0,0,0,3];[1000,0,0,1];[3667,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    auto result = UpdateCharacter(chr, EASY, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);
    CHECK_EQUAL(result.points, 1);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=4, .kills=2000, .nick="@ironman"},
            .stats={.body=14, .reaction=12, .mind=14, .spirit=14}, // Reduce mind.
            .skills={.fire=10000, .water=20000, .air=30000, .earth=40000, .astral=50000},
            .items={.money=105000, .bag="[0,0,0,2];[1000,0,0,1];[2000,0,0,2]", .dress="[0,0,0,1];[1000,0,0,1]"}, // Remove treasure.
        }
    );

    CHECK_CHARACTER(chr, want);
}

CItem MakeUniqueTreasure(uint8_t treasure_id) {
    return CItem{.Id=3667, .IsMagic=1, .Price=0, .Count=1, .Effects={{treasures::kTreasureModifierId, treasure_id}}};
}

TEST(UpdateCharacter_Ascend_RequiresAscendClan) {
    // Character already has 30 of 31 treasures (missing #31 Mount Horror), picks up #31 WITHOUT clan `ascend`.
    const uint64_t thirty_treasures = treasures::kAllTreasuresMask & ~treasures::BitForId(31);
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .picture=6, .sex=192, .deaths=10, .kills=4200, .login_id=42, .collected_treasures=thirty_treasures},
            .stats={.body=56, .reaction=74, .mind=74, .spirit=74},
            .skills={.fire=1000},
            .items={.money=2147001000, .spells=268385790, .bag="[0,0,0,1];[1000,0,0,1]", .dress="[0,0,0,1];[1000,0,0,1]"},
        }
    );
    chr.Bag.Items.push_back(MakeUniqueTreasure(31));

    store_on_shelf_called = false;
    auto first = UpdateCharacter(chr, QUEST_T4, FakeStoreOnShelf, false);

    // Without clan `ascend`, stats increase to 76/76/76 and all 31 treasures are recorded, but NO ascension happens.
    CHECK_EQUAL(false, first.ascended);
    CHECK_EQUAL(1, first.points);
    CHECK_EQUAL(0u, chr.Ascended);
    CHECK_EQUAL(treasures::kAllTreasuresMask, chr.CollectedTreasures);
    CHECK_EQUAL(56, chr.Body);
    CHECK_EQUAL(76, chr.Reaction);
    CHECK_EQUAL(76, chr.Mind);
    CHECK_EQUAL(76, chr.Spirit);
    CHECK_EQUAL(false, store_on_shelf_called);

    // Later camping with clan `ascend` (even with 0 treasures in bag) triggers Ascension.
    chr.Clan = "ascend";
    chr.Money = 2147001000;
    auto result = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL(true, result.ascended);
    CHECK_EQUAL(0, result.points);
    // Cut to 1/1/1/1, exp/treasures/spells wiped, sex/picture unchanged, 2147m deducted & remainder + gear + staff shelved.
    CHECK_EQUAL(192, chr.Sex);
    CHECK_EQUAL(6, chr.Picture);
    CHECK_EQUAL(1, chr.Body);
    CHECK_EQUAL(1, chr.Reaction);
    CHECK_EQUAL(1, chr.Mind);
    CHECK_EQUAL(1, chr.Spirit);
    CHECK_EQUAL(0u, chr.ExpFireBlade);
    CHECK_EQUAL(16777218u, chr.Spells);
    CHECK_EQUAL(1u, chr.Ascended);
    CHECK_EQUAL(0ULL, chr.CollectedTreasures);
    CHECK_EQUAL(0u, chr.Bag.Items.size());
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(42, shelf_login_id);
    CHECK_EQUAL(1000, shelf_money);
    CHECK(shelf_items.find("[53709,") != std::string::npos);

    // Collecting all 31 treasures again later with clan `ascend` does NOT ascend a second time.
    chr.CollectedTreasures = thirty_treasures;
    chr.Body = 56;
    chr.Reaction = 74;
    chr.Mind = 74;
    chr.Spirit = 74;
    chr.Money = 2147001000;
    chr.Clan = "ascend";
    chr.Bag.Items.push_back(MakeUniqueTreasure(31));
    auto second = UpdateCharacter(chr, QUEST_T4, FakeStoreOnShelf, false);
    CHECK_EQUAL(false, second.ascended);
    CHECK_EQUAL(1u, chr.Ascended);
    CHECK_EQUAL(76, chr.Reaction);
}

TEST(UpdateCharacter_Ascend_Amazon_All31TreasuresWithClan) {
    const uint64_t thirty_treasures = treasures::kAllTreasuresMask & ~treasures::BitForId(8);
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .picture=11, .sex=128, .deaths=0, .kills=4200, .clan="ascend", .login_id=99, .collected_treasures=thirty_treasures},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .items={.money=2147000000},
        }
    );
    chr.Bag.Items.push_back(MakeUniqueTreasure(8));

    store_on_shelf_called = false;
    auto result = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL(true, result.ascended);
    CHECK_EQUAL(128, chr.Sex);
    CHECK_EQUAL(11, chr.Picture);
    CHECK_EQUAL(1, chr.Body);
    CHECK_EQUAL(1, chr.Reaction);
    CHECK_EQUAL(1, chr.Mind);
    CHECK_EQUAL(1, chr.Spirit);
    CHECK_EQUAL(133u, chr.Money); // HC starter bow gold
    CHECK_EQUAL(1u, chr.Ascended);
    CHECK_EQUAL(0ULL, chr.CollectedTreasures);
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK(shelf_items.find("[18118,") != std::string::npos);
}

TEST(UpdateCharacter_CircleDoesNotAscend) {
    const uint64_t thirty_treasures = treasures::kAllTreasuresMask & ~treasures::BitForId(31);
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=0, .nick="3hero", .clan="ascend", .collected_treasures=thirty_treasures},
            .stats={.body=55, .reaction=74, .mind=74, .spirit=74},
        }
    );
    chr.Bag.Items.push_back(MakeUniqueTreasure(31));

    auto result = UpdateCharacter(chr, QUEST_T4, FakeStoreOnShelf, false);
    CHECK_EQUAL(false, result.ascended);
    CHECK_EQUAL(0u, chr.Ascended);
    CHECK_EQUAL(76, chr.Reaction);
    CHECK_EQUAL(76, chr.Mind);
    CHECK_EQUAL(76, chr.Spirit);
}

TEST(UpdateCharacter_NoChanges_Nightmare) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=64, .deaths=10, .kills=4200},
            .stats={.body=51, .reaction=52, .mind=53, .spirit=54},
            .skills={.fire=1000, .water=2000, .air=3000, .earth=4000, .astral=5000},
            .items={.money=60000000, .spells=268385790},
        }
    );

    auto result = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);
    CHECK_EQUAL(result.points, 0);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=64, .deaths=10, .kills=4200},
            .stats={.body=51, .reaction=52, .mind=53, .spirit=54},
            .skills={.fire=1000, .water=2000, .air=3000, .earth=4000, .astral=5000},
            .items={.money=60000000, .spells=268385790},
        }
    );
    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_UniqueTreasures_StatsAndDuplicateNoExtraStats) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
            .skills={.astral=1000},
            .items={.money=1337},
        }
    );

    // Server 6: 2 unique treasures (#1, #2) -> floor(5*2/8) = +1 Body (51).
    chr.Bag.Items.push_back(MakeUniqueTreasure(1));
    chr.Bag.Items.push_back(MakeUniqueTreasure(2));
    auto res = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL(2, res.points);
    CHECK_EQUAL(51, chr.Body);
    CHECK_EQUAL(3001337u, chr.Money);

    // Duplicate #1 gives gold, no extra Body.
    chr.Bag.Items.push_back(MakeUniqueTreasure(1));
    res = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL(1, res.points);
    CHECK_EQUAL(51, chr.Body);
    CHECK_EQUAL(6001337u, chr.Money);

    // Server 7: 2 unique levels (#9, #10) -> +8 Mind (58).
    chr.Bag.Items.push_back(MakeUniqueTreasure(9));
    chr.Bag.Items.push_back(MakeUniqueTreasure(10));
    UpdateCharacter(chr, QUEST_T1, FakeStoreOnShelf, false);
    CHECK_EQUAL(58, chr.Mind);

    // Server 8: 3 unique treasures (#14, #15, #16) -> 50 + floor(20*3/6) = 60 Spirit.
    chr.Bag.Items.push_back(MakeUniqueTreasure(14));
    chr.Bag.Items.push_back(MakeUniqueTreasure(15));
    chr.Bag.Items.push_back(MakeUniqueTreasure(16));
    UpdateCharacter(chr, QUEST_T2, FakeStoreOnShelf, false);
    CHECK_EQUAL(60, chr.Spirit);

    // Server 9: all 9 unique treasures (#20..#28) -> 70 Reaction.
    for (uint8_t id = 20; id <= 28; ++id) {
        chr.Bag.Items.push_back(MakeUniqueTreasure(id));
    }
    UpdateCharacter(chr, QUEST_T3, FakeStoreOnShelf, false);
    CHECK_EQUAL(70, chr.Reaction);

    // Server 10: 1 unique treasure (#29) -> +2 to Mind (60), Spirit (62), Reaction (72).
    chr.Bag.Items.push_back(MakeUniqueTreasure(29));
    UpdateCharacter(chr, QUEST_T4, FakeStoreOnShelf, false);
    CHECK_EQUAL(60, chr.Mind);
    CHECK_EQUAL(62, chr.Spirit);
    CHECK_EQUAL(72, chr.Reaction);
}

TEST(UpdateCharacter_Circle_FromZero_FreeAndLowestUncompleted) {
    // Entering a circle from Circle 0 costs 0 gold and `|hell` picks lowest uncompleted (1).
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=2, .sex=64, .deaths=10, .nick="@acharacter", .clan="hell", .login_id=100, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.astral=200000000},
            .items={.money=500, .spells=268385790, .bag="[0,0,0,1];[1000,0,0,1]", .dress="[0,0,0,2];[1000,0,0,1];[0,0,0,1]"},
        }
    );

    store_on_shelf_called = false;
    auto result = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL(false, result.ascended);
    CHECK_EQUAL("@1acharacte", chr.Nick);
    CHECK_EQUAL(64, chr.Sex); // Gender does NOT change.
    CHECK_EQUAL(1, chr.Body);
    CHECK_EQUAL(1, chr.Reaction);
    CHECK_EQUAL(0ULL, chr.CollectedTreasures);
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(500, shelf_money); // 0 gold paid when leaving circle 0.
}

TEST(UpdateCharacter_Circle_HellStep_Disabled) {
    // `hell_step` is disabled: characters must pay with exp & stats via `hell` / `hell<N>`.
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=2, .sex=0, .deaths=10, .nick="5hero", .clan="hell_step", .login_id=100, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.astral=200000000},
            .items={.money=1234567890, .bag="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    store_on_shelf_called = false;
    UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL(false, store_on_shelf_called);
    CHECK_EQUAL(1234567890u, chr.Money);
    CHECK_EQUAL(false, circle::IsCompleted(chr, 5));
    CHECK_EQUAL(76, chr.Reaction);
    CHECK_EQUAL("5hero", chr.Nick);

    // Using `hell` claims Circle 5's relic to NIGHTMARE shelf (-1B), resets to 1/1/1/1, and advances to Circle 1.
    chr.Clan = "hell";
    UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("1hero", chr.Nick);
    CHECK_EQUAL(true, circle::IsCompleted(chr, 5));
    CHECK_EQUAL(1, chr.Body);
    CHECK_EQUAL(1, chr.Reaction);
    CHECK_EQUAL(0u, chr.ExpAstralShooting);
    CHECK_EQUAL(0ULL, chr.CollectedTreasures);
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(234567890, shelf_money);
    CHECK(shelf_items.find("[18257,") != std::string::npos);
}

TEST(UpdateCharacter_Circle_HellShortcut_ClaimsToShelfAndAdvances) {
    // Regular char on unclaimed Circle 3 uses `|hell7`: claims Circle 3 relic to shelf (-1B) and enters Circle 7.
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=1, .sex=0, .deaths=10, .nick="3hero", .clan="hell7", .login_id=55, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.astral=200000000},
            .items={.money=1234567890, .bag="[0,0,0,1];[1000,0,0,1]"},
        }
    );

    store_on_shelf_called = false;
    UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL("7hero", chr.Nick);
    CHECK_EQUAL(true, circle::IsCompleted(chr, 3));
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(234567890, shelf_money); // 1B paid for claiming circle 3.
    // Circle 3 warrior relic (19034) is in shelved items.
    CHECK(shelf_items.find("[19034,") != std::string::npos);
}

TEST(UpdateCharacter_Circle_CannotReenterCompletedCircle) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=1, .sex=0, .deaths=10, .nick="3hero", .clan="hell5", .completed_circles=(1u << 4), .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.astral=200000000},
            .items={.money=1500000000},
        }
    );

    UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("3hero", chr.Nick); // Rejected because Circle 5 is already completed.
    CHECK_EQUAL(76, chr.Reaction);
}

TEST(UpdateCharacter_LegendAndPure_RelicsNotShelvedAndAutoReturnedOnHard) {
    // Pure character on unclaimed Circle 2 uses `|hell4`: non-relic gear shelves to cabinet 0,
    // existing relics are stripped from shelf, and NO shelf copy of Circle 2 relic is created.
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=1, .sex=0, .deaths=10, .nick="!2hero", .clan="hell4", .login_id=77, .ascended=1, .completed_circles=(1u << 0), .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.astral=200000000},
            .items={.money=1500000000, .bag="[0,0,0,1];[1000,0,0,1]"},
        }
    );
    chr.Bag.Items.push_back(ascension_crown);
    chr.Bag.Items.push_back(circle::Reward(sex::warrior, 1));

    store_on_shelf_called = false;
    UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL("!4hero", chr.Nick);
    CHECK_EQUAL(true, circle::IsCompleted(chr, 1));
    CHECK_EQUAL(true, circle::IsCompleted(chr, 2));
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(500000000, shelf_money);
    // Non-relic item 1000 went to shelf, relics (18118, 18515, 19550) did NOT.
    CHECK(shelf_items.find("[1000,") != std::string::npos);
    CHECK(shelf_items.find("18118") == std::string::npos);
    CHECK(shelf_items.find("18515") == std::string::npos);
    CHECK(shelf_items.find("19550") == std::string::npos);

    // Later, Pure character beats HARD -> NIGHTMARE on Circle 4: gets Crown + Circle 1 + Circle 2 relics returned!
    chr.Clan = "";
    chr.Body = 50;
    chr.Reaction = 50;
    chr.Mind = 50;
    chr.Spirit = 50;
    chr.ExpFireBlade = 60000000;
    chr.Money = 120000000;
    chr.Bag.Items.clear();
    chr.Bag.Items.push_back(CItem{.Id=3667, .Count=1});
    KillStats kills;
    kills.by_server_id.fill(20);
    chr.Section55555555.Reset();
    kills.Marshal(chr.Section55555555);

    UpdateCharacter(chr, HARD, FakeStoreOnShelf, false);
    bool has_crown = false, has_c1 = false, has_c2 = false, has_c4 = false;
    for (const auto& item : chr.Bag.Items) {
        if (item.Id == ascension_crown.Id) has_crown = true;
        if (item.Id == circle::Reward(sex::warrior, 1).Id) has_c1 = true;
        if (item.Id == circle::Reward(sex::warrior, 2).Id) has_c2 = true;
        if (item.Id == circle::Reward(sex::warrior, 4).Id) has_c4 = true;
    }
    CHECK_EQUAL(true, has_crown);
    CHECK_EQUAL(true, has_c1);
    CHECK_EQUAL(true, has_c2);
    CHECK_EQUAL(false, has_c4); // Circle 4 not completed yet!
}

TEST(UpdateCharacter_Circle_Fail_NoMobs) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=2, .sex=64, .deaths=10, .nick="@acharacter", .clan="hell", .login_id=100, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.astral=200000000},
            .items={.money=1234567890, .spells=268385790, .bag="[0,0,0,1];[1000,0,0,1]", .dress="[0,0,0,2];[1000,0,0,1];[0,0,0,1]"},
        }
    );

    KillStats kill_stats;
    kill_stats.by_server_id.fill(4); // Pretend we've killed 4 mobs of each type.
    bool ok = kill_stats.Marshal(chr.Section55555555);
    CHECK_EQUAL(true, ok);

    auto result = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info{.main_skill=2, .sex=64, .deaths=10, .nick="@acharacter", .clan="hell", .login_id=100, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.astral=200000000},
            .items={.money=1234567890, .spells=268385790, .bag="[0,0,0,1];[1000,0,0,1]", .dress="[0,0,0,2];[1000,0,0,1];[0,0,0,1]"},
        }
    );

    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_TreasureMoneyOverflow) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
            .items={.money=2147400000},
        }
    );
    chr.Bag.Items.push_back(MakeUniqueTreasure(1));
    chr.Bag.Items.push_back(MakeUniqueTreasure(2));

    auto result = UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);

    CHECK_EQUAL(result.ascended, false);
    CHECK_EQUAL(result.points, 2);

    CCharacter want = FakeCharacter(
        CharacterOpts{
            .info={.collected_treasures=(treasures::BitForId(1) | treasures::BitForId(2))},
            .stats={.body=51, .reaction=50, .mind=50, .spirit=50},
            .items={.money=2147483647, .bag="[0,0,0,0]"},
        }
    );
    CHECK_CHARACTER(chr, want);
}

TEST(UpdateCharacter_UniqueTreasures_WitchFromBody1_OneByOneAndByPairs) {
    // Witch starting at Body=1 taking all 8 Server 6 treasures one by one: smooth climb 1 -> 56.
    CCharacter one_by_one = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::witch, .deaths=5},
            .stats={.body=1, .reaction=50, .mind=50, .spirit=50},
        }
    );
    const uint8_t expected_one_by_one[8] = {7, 14, 21, 28, 35, 42, 49, 56};
    for (uint8_t id = 1; id <= 8; ++id) {
        one_by_one.Bag.Items.push_back(MakeUniqueTreasure(id));
        auto res = UpdateCharacter(one_by_one, NIGHTMARE, FakeStoreOnShelf, false);
        CHECK_EQUAL(false, res.ascended);
        CHECK_EQUAL(expected_one_by_one[id - 1], one_by_one.Body);
    }
    CHECK_EQUAL(56, one_by_one.Body);
    CHECK_EQUAL(treasures::kServer6Mask, one_by_one.CollectedTreasures);

    // Same Witch taking the 8 Server 6 treasures by pairs (2 per camp): identical milestones.
    CCharacter by_pairs = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::witch, .deaths=5},
            .stats={.body=1, .reaction=50, .mind=50, .spirit=50},
        }
    );
    const uint8_t expected_pairs[4] = {14, 28, 42, 56};
    for (int pair = 0; pair < 4; ++pair) {
        by_pairs.Bag.Items.push_back(MakeUniqueTreasure(static_cast<uint8_t>(pair * 2 + 1)));
        by_pairs.Bag.Items.push_back(MakeUniqueTreasure(static_cast<uint8_t>(pair * 2 + 2)));
        auto res = UpdateCharacter(by_pairs, NIGHTMARE, FakeStoreOnShelf, false);
        CHECK_EQUAL(false, res.ascended);
        CHECK_EQUAL(expected_pairs[pair], by_pairs.Body);
    }
    CHECK_EQUAL(56, by_pairs.Body);
    CHECK_EQUAL(treasures::kServer6Mask, by_pairs.CollectedTreasures);

    // Amazon starting at Body=25 taking all 8 Server 6 treasures 1-by-1 and by pairs: smooth climb 25 -> 56.
    CCharacter ama_one = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::amazon, .deaths=5},
            .stats={.body=25, .reaction=50, .mind=50, .spirit=50},
        }
    );
    const uint8_t expected_ama_one[8] = {28, 32, 36, 40, 44, 48, 52, 56};
    for (uint8_t id = 1; id <= 8; ++id) {
        ama_one.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(ama_one, NIGHTMARE, FakeStoreOnShelf, false);
        CHECK_EQUAL(expected_ama_one[id - 1], ama_one.Body);
    }

    CCharacter ama_pairs = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::amazon, .deaths=5},
            .stats={.body=25, .reaction=50, .mind=50, .spirit=50},
        }
    );
    const uint8_t expected_ama_pairs[4] = {32, 40, 48, 56};
    for (int pair = 0; pair < 4; ++pair) {
        ama_pairs.Bag.Items.push_back(MakeUniqueTreasure(static_cast<uint8_t>(pair * 2 + 1)));
        ama_pairs.Bag.Items.push_back(MakeUniqueTreasure(static_cast<uint8_t>(pair * 2 + 2)));
        UpdateCharacter(ama_pairs, NIGHTMARE, FakeStoreOnShelf, false);
        CHECK_EQUAL(expected_ama_pairs[pair], ama_pairs.Body);
    }

    // New female character starting at Body=50 still climbs 50 -> 56 evenly in both 1-by-1 and pairs.
    CCharacter fem_50 = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::witch, .deaths=5},
            .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
        }
    );
    const uint8_t expected_fem_50[8] = {50, 51, 52, 53, 53, 54, 55, 56};
    for (uint8_t id = 1; id <= 8; ++id) {
        fem_50.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(fem_50, NIGHTMARE, FakeStoreOnShelf, false);
        CHECK_EQUAL(expected_fem_50[id - 1], fem_50.Body);
    }
}

TEST(UpdateCharacter_UniqueTreasures_LegacyFighterBody54_Stays54UntilLastTreasure) {
    // Legacy fighter who already had Body=54 before migration (collected_treasures=0).
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5},
            .stats={.body=54, .reaction=50, .mind=50, .spirit=50},
        }
    );

    for (uint8_t id = 1; id <= 7; ++id) {
        chr.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);
        CHECK_EQUAL(54, chr.Body);
    }

    // 8th (last) Server 6 treasure raises Body from 54 to 55.
    chr.Bag.Items.push_back(MakeUniqueTreasure(8));
    UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL(55, chr.Body);
    CHECK_EQUAL(treasures::kServer6Mask, chr.CollectedTreasures);
}

TEST(UpdateCharacter_UniqueTreasures_All31_OutOfOrderAndLegacyPartialStats) {
    // Take Server 10 BEFORE S6..S9, then complete S6, S7, S8, S9 in reverse order.
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::amazon, .deaths=5},
            .stats={.body=25, .reaction=50, .mind=50, .spirit=50},
        }
    );

    // S10 (IDs 29..31): +2 Mind, Spirit, Reaction each (50 -> 52 -> 54 -> 56).
    for (uint8_t id = 29; id <= 31; ++id) {
        chr.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(chr, QUEST_T4, FakeStoreOnShelf, false);
    }
    CHECK_EQUAL(25, chr.Body);
    CHECK_EQUAL(56, chr.Reaction);
    CHECK_EQUAL(56, chr.Mind);
    CHECK_EQUAL(56, chr.Spirit);

    // S9 (IDs 20..28): Reaction climbs from 56 -> 76.
    for (uint8_t id = 28; id >= 20; --id) {
        chr.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(chr, QUEST_T3, FakeStoreOnShelf, false);
    }
    CHECK_EQUAL(76, chr.Reaction);
    CHECK_EQUAL(56, chr.Mind);
    CHECK_EQUAL(56, chr.Spirit);

    // S8 (IDs 14..19): Spirit climbs from 56 -> 76.
    for (uint8_t id = 14; id <= 19; ++id) {
        chr.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(chr, QUEST_T2, FakeStoreOnShelf, false);
    }
    CHECK_EQUAL(76, chr.Spirit);

    // S7 (IDs 9..13): Mind climbs +4 per level from 56 -> 76.
    for (uint8_t id = 9; id <= 13; ++id) {
        chr.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(chr, QUEST_T1, FakeStoreOnShelf, false);
    }
    CHECK_EQUAL(76, chr.Mind);

    // S6 (IDs 1..8): Body climbs to 56 for Amazon.
    for (uint8_t id = 1; id <= 8; ++id) {
        chr.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(chr, NIGHTMARE, FakeStoreOnShelf, false);
    }
    CHECK_EQUAL(56, chr.Body);
    CHECK_EQUAL(76, chr.Reaction);
    CHECK_EQUAL(76, chr.Mind);
    CHECK_EQUAL(76, chr.Spirit);
    CHECK_EQUAL(treasures::kAllTreasuresMask, chr.CollectedTreasures);

    // Legacy partially-drunk stats (like Ragnar: 55/68/76/53 with S6+S7 backfilled):
    // never loses Mind=76 or Reaction=68; finishes to 76/76/76 once S8+S9+S10 are collected.
    CCharacter legacy = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .ascended=1, .collected_treasures=(treasures::kServer6Mask | treasures::kServer7Mask)},
            .stats={.body=55, .reaction=68, .mind=76, .spirit=53},
        }
    );
    for (uint8_t id = 20; id <= 27; ++id) {
        legacy.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(legacy, QUEST_T3, FakeStoreOnShelf, false);
        CHECK_EQUAL(68, legacy.Reaction); // Stays 68 through first 8 S9 treasures
        CHECK_EQUAL(76, legacy.Mind);
    }
    legacy.Bag.Items.push_back(MakeUniqueTreasure(28));
    UpdateCharacter(legacy, QUEST_T3, FakeStoreOnShelf, false);
    CHECK_EQUAL(70, legacy.Reaction); // Hits 70 on 9th S9 treasure

    for (uint8_t id = 14; id <= 19; ++id) {
        legacy.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(legacy, QUEST_T2, FakeStoreOnShelf, false);
    }
    CHECK_EQUAL(70, legacy.Spirit);

    for (uint8_t id = 29; id <= 31; ++id) {
        legacy.Bag.Items.push_back(MakeUniqueTreasure(id));
        UpdateCharacter(legacy, QUEST_T4, FakeStoreOnShelf, false);
    }
    CHECK_EQUAL(55, legacy.Body);
    CHECK_EQUAL(76, legacy.Reaction);
    CHECK_EQUAL(76, legacy.Mind);
    CHECK_EQUAL(76, legacy.Spirit);
    CHECK_EQUAL(treasures::kAllTreasuresMask, legacy.CollectedTreasures);
}

TEST(UpdateCharacter_UniqueTreasures_DuplicatesUnstampedInvalidAndHardServer) {
    // 1. Duplicate copies in same bag + unstamped + out-of-range IDs (0 and 32):
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
            .items={.money=100},
        }
    );
    chr.Bag.Items.push_back(MakeUniqueTreasure(9));  // S7 Astral (valid)
    chr.Bag.Items.push_back(MakeUniqueTreasure(9));  // Duplicate in same bag
    chr.Bag.Items.push_back(CItem{.Id=3667, .IsMagic=0, .Count=1}); // Legacy unstamped
    chr.Bag.Items.push_back(MakeUniqueTreasure(0));  // Invalid ID 0
    chr.Bag.Items.push_back(MakeUniqueTreasure(32)); // Invalid ID 32

    auto res = UpdateCharacter(chr, QUEST_T1, FakeStoreOnShelf, false);
    CHECK_EQUAL(5, res.points);
    CHECK_EQUAL(treasures::BitForId(9), chr.CollectedTreasures);
    CHECK_EQUAL(54, chr.Mind); // Only +4 once despite 2 copies of #9
    CHECK_EQUAL(0u, chr.Bag.Items.size());

    // 2. Stamped treasure carried on HARD (server 5) does NOT set collected_treasures.
    CCharacter on_hard = FakeCharacter(
        CharacterOpts{
            .stats={.body=45, .reaction=45, .mind=45, .spirit=45},
            .items={.money=100},
        }
    );
    on_hard.Bag.Items.push_back(MakeUniqueTreasure(1));
    UpdateCharacter(on_hard, HARD, FakeStoreOnShelf, false);
    CHECK_EQUAL(0ULL, on_hard.CollectedTreasures);
    CHECK_EQUAL(45, on_hard.Body);
}

TEST(UpdateCharacter_Ascend_EdgeCases) {
    // 1. Missing 1 treasure (30/31) with clan `ascend` and enough gold: rejected.
    const uint64_t thirty = treasures::kAllTreasuresMask & ~treasures::BitForId(15);
    CCharacter missing_one = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5, .clan="ascend", .collected_treasures=thirty},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .items={.money=2147000000},
        }
    );
    auto r1 = UpdateCharacter(missing_one, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL(false, r1.ascended);
    CHECK_EQUAL(0u, missing_one.Ascended);
    CHECK_EQUAL(76, missing_one.Reaction);

    // 1b. All 31 treasures with clan `ascend` but insufficient gold (< 2147m): rejected.
    CCharacter not_enough_gold = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5, .clan="ascend", .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .items={.money=2146999999},
        }
    );
    auto r1b = UpdateCharacter(not_enough_gold, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL(false, r1b.ascended);
    CHECK_EQUAL(0u, not_enough_gold.Ascended);
    CHECK_EQUAL(76, not_enough_gold.Reaction);
    CHECK_EQUAL(2146999999u, not_enough_gold.Money);

    // 2. On HARD (server 5) with all 31 treasures and clan `ascend`: rejected.
    CCharacter on_hard = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5, .clan="ascend", .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=45, .reaction=45, .mind=45, .spirit=45},
            .items={.money=2147000000},
        }
    );
    auto r2 = UpdateCharacter(on_hard, HARD, FakeStoreOnShelf, false);
    CHECK_EQUAL(false, r2.ascended);
    CHECK_EQUAL(0u, on_hard.Ascended);

    // 3. Male Mage ascending (non-HC): pays 2147m, gets Staff (53709) on shelf, Money == 0, sex/picture unchanged.
    CCharacter male_mage = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=2, .picture=15, .sex=sex::mage, .deaths=3, .clan="ascend", .login_id=71, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .items={.money=2147009999, .spells=268385790},
        }
    );
    store_on_shelf_called = false;
    auto r3 = UpdateCharacter(male_mage, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL(true, r3.ascended);
    CHECK_EQUAL(sex::mage, male_mage.Sex);
    CHECK_EQUAL(15, male_mage.Picture);
    CHECK_EQUAL(0u, male_mage.Money);
    CHECK_EQUAL(1u, male_mage.Ascended);
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(9999, shelf_money);
    CHECK(shelf_items.find("[53709,") != std::string::npos);

    // 4. Legend (`_hero`) ascending: non-relic gear shelves to cabinet 0, Crown NOT shelved,
    //    and upon later HARD -> NIGHTMARE reborn, Ascension Crown is auto-returned to bag!
    CCharacter legend = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=0, .nick="_hero", .clan="ascend", .login_id=88, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .items={.money=2147005000, .bag="[0,0,0,1];[1000,0,0,1]"},
        }
    );
    store_on_shelf_called = false;
    auto r4 = UpdateCharacter(legend, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL(true, r4.ascended);
    CHECK_EQUAL(1u, legend.Ascended);
    CHECK_EQUAL(1, legend.Body);
    CHECK_EQUAL(133u, legend.Money);
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK(shelf_items.find("[1000,") != std::string::npos);
    CHECK(shelf_items.find("18118") == std::string::npos);

    // Later HARD -> NIGHTMARE reborn returns the Ascension Crown directly into bag.
    legend.Clan = "";
    legend.Body = 50;
    legend.Reaction = 50;
    legend.Mind = 50;
    legend.Spirit = 50;
    legend.ExpFireBlade = 60000000;
    legend.Money = 120000000;
    legend.Bag.Items.clear();
    legend.Bag.Items.push_back(CItem{.Id=3667, .Count=1});
    KillStats kills;
    kills.by_server_id.fill(20);
    legend.Section55555555.Reset();
    kills.Marshal(legend.Section55555555);

    UpdateCharacter(legend, HARD, FakeStoreOnShelf, false);
    bool got_crown = false;
    for (const auto& item : legend.Bag.Items) {
        if (item.Id == ascension_crown.Id) {
            got_crown = true;
        }
    }
    CHECK_EQUAL(true, got_crown);
}

TEST(UpdateCharacter_Circle_FinalSeventhAndRejectionsAndAliases) {
    // 1. On Circle 7 unclaimed with circles 1..6 already completed (0x3F):
    //    `hell8` is rejected (no Circle 8 exists), while `hell` claims Circle 7's relic to shelf,
    //    charges 1B gold, resets to 1/1/1/1, and keeps nick `7witch`.
    CCharacter c7 = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::witch, .deaths=5, .nick="7witch", .clan="hell8", .login_id=77, .completed_circles=0x3F, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=56, .reaction=76, .mind=76, .spirit=76},
            .skills={.fire=200000000},
            .items={.money=1500000000},
        }
    );
    store_on_shelf_called = false;
    UpdateCharacter(c7, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("7witch", c7.Nick);
    CHECK_EQUAL(0x3Fu, static_cast<unsigned>(c7.CompletedCircles));
    CHECK_EQUAL(1500000000u, c7.Money);
    CHECK_EQUAL(false, store_on_shelf_called);

    // `hell` claims Circle 7 Vampic Crown (54885) onto shelf and resets to 1/1/1/1.
    c7.Clan = "hell";
    UpdateCharacter(c7, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("7witch", c7.Nick);
    CHECK_EQUAL(0x7Fu, static_cast<unsigned>(c7.CompletedCircles));
    CHECK_EQUAL(1, c7.Body);
    CHECK_EQUAL(1, c7.Reaction);
    CHECK_EQUAL(0u, c7.ExpFireBlade);
    CHECK_EQUAL(0ULL, c7.CollectedTreasures);
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(500000000, shelf_money);
    CHECK(shelf_items.find("[54885,") != std::string::npos);

    // Once all 7 circles are completed (0x7F), `hell` / `hell1` are no-ops.
    c7.Clan = "hell";
    c7.Body = 56;
    c7.Reaction = 76;
    c7.Mind = 76;
    c7.Spirit = 76;
    c7.ExpFireBlade = 200000000;
    c7.CollectedTreasures = treasures::kAllTreasuresMask;
    c7.Money = 1500000000;
    store_on_shelf_called = false;
    UpdateCharacter(c7, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("7witch", c7.Nick);
    CHECK_EQUAL(76, c7.Reaction);
    CHECK_EQUAL(1500000000u, c7.Money);
    CHECK_EQUAL(false, store_on_shelf_called);

    // 2. `hell` on an already-claimed circle (e.g. legacy migrated Circle 3 with 0x07) advances for 0 gold.
    CCharacter already_claimed = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5, .nick="3hero", .clan="hell", .completed_circles=0x07, .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.fire=200000000},
            .items={.money=12345},
        }
    );
    store_on_shelf_called = false;
    UpdateCharacter(already_claimed, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("4hero", already_claimed.Nick);
    CHECK_EQUAL(1, already_claimed.Body);
    CHECK_EQUAL(true, store_on_shelf_called);
    CHECK_EQUAL(12345, shelf_money);

    // 3. `hell<N>` on unclaimed Circle 2 without 1B gold is rejected.
    CCharacter poor = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5, .nick="2hero", .clan="hell5", .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.fire=200000000},
            .items={.money=999999999},
        }
    );
    UpdateCharacter(poor, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("2hero", poor.Nick);
    CHECK_EQUAL(0u, static_cast<unsigned>(poor.CompletedCircles));

    // 4. `circle4` alias works and clamps 11-char nickname to max 11 chars.
    CCharacter long_nick = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5, .nick="abcdefghijk", .clan="circle4", .collected_treasures=treasures::kAllTreasuresMask},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.fire=200000000},
            .items={.money=0},
        }
    );
    UpdateCharacter(long_nick, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("4abcdefghij", long_nick.Nick);
    CHECK_EQUAL(1, long_nick.Body);

    // 5. Missing 1 treasure (30/31) fails `hell` entry from Circle 0.
    CCharacter missing_t = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .deaths=5, .nick="hero", .clan="hell3", .collected_treasures=(treasures::kAllTreasuresMask & ~treasures::BitForId(1))},
            .stats={.body=55, .reaction=76, .mind=76, .spirit=76},
            .skills={.fire=200000000},
        }
    );
    UpdateCharacter(missing_t, NIGHTMARE, FakeStoreOnShelf, false);
    CHECK_EQUAL("hero", missing_t.Nick);
    CHECK_EQUAL(76, missing_t.Reaction);
}

TEST(NightmareCheckpoint_TriggersPerCompletedServerInAnyOrder) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.main_skill=1, .sex=sex::warrior, .nick="_hero"},
            .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
        }
    );

    // 1. Clearing S10 FIRST triggers "quest_4" on the 3rd S10 treasure (even at 56/56/56).
    uint64_t before = chr.CollectedTreasures;
    update_character::DrinkTreasure(chr, QUEST_T4, treasures::BitForId(29) | treasures::BitForId(30));
    CHECK(update_character::NightmareCheckpoint(chr, before) == nullptr);

    before = chr.CollectedTreasures;
    update_character::DrinkTreasure(chr, QUEST_T4, treasures::BitForId(31));
    CHECK_EQUAL("quest_4", std::string(update_character::NightmareCheckpoint(chr, before)));
    CHECK_EQUAL(56, chr.Mind);

    // Repeating an S10 treasure does NOT re-trigger.
    before = chr.CollectedTreasures;
    update_character::DrinkTreasure(chr, QUEST_T4, treasures::BitForId(31));
    CHECK(update_character::NightmareCheckpoint(chr, before) == nullptr);

    // 2. Clearing S7 afterward: crossing Mind=72 at 4/5 does NOT trigger early; 5/5 triggers "quest_1"!
    for (uint8_t id = 9; id <= 12; ++id) {
        before = chr.CollectedTreasures;
        update_character::DrinkTreasure(chr, QUEST_T1, treasures::BitForId(id));
        CHECK(update_character::NightmareCheckpoint(chr, before) == nullptr);
    }
    CHECK_EQUAL(72, chr.Mind);

    before = chr.CollectedTreasures;
    update_character::DrinkTreasure(chr, QUEST_T1, treasures::BitForId(13));
    CHECK_EQUAL("quest_1", std::string(update_character::NightmareCheckpoint(chr, before)));
    CHECK_EQUAL(76, chr.Mind);

    // 3. Completing S6, S8, S9 triggers "nightmare", "quest_2", "quest_3" respectively.
    before = chr.CollectedTreasures;
    update_character::DrinkTreasure(chr, NIGHTMARE, treasures::kServer6Mask);
    CHECK_EQUAL("nightmare", std::string(update_character::NightmareCheckpoint(chr, before)));

    before = chr.CollectedTreasures;
    update_character::DrinkTreasure(chr, QUEST_T2, treasures::kServer8Mask);
    CHECK_EQUAL("quest_2", std::string(update_character::NightmareCheckpoint(chr, before)));

    before = chr.CollectedTreasures;
    update_character::DrinkTreasure(chr, QUEST_T3, treasures::kServer9Mask);
    CHECK_EQUAL("quest_3", std::string(update_character::NightmareCheckpoint(chr, before)));
}

TEST(UpdateCharacter_HardToNightmare_FemaleKeepsBody50) {
    // Female characters (Witch & Amazon) no longer reset Body to 1 / 25 on HARD -> NIGHTMARE.
    for (uint8_t female_sex : {sex::amazon, sex::witch}) {
        CCharacter chr = FakeCharacter(
            CharacterOpts{
                .info={.main_skill=1, .sex=female_sex, .deaths=5, .nick="heroine"},
                .stats={.body=50, .reaction=50, .mind=50, .spirit=50},
                .skills={.fire=60000000},
                .items={.money=120000000, .bag="[0,0,0,1];[3667,0,0,1]"},
            }
        );
        KillStats kills;
        kills.by_server_id.fill(20);
        chr.Section55555555.Reset();
        kills.Marshal(chr.Section55555555);

        UpdateCharacter(chr, HARD, FakeStoreOnShelf, false);
        CHECK_EQUAL(50, chr.Body);
        CHECK_EQUAL(50, chr.Reaction);
        CHECK_EQUAL(50, chr.Mind);
        CHECK_EQUAL(50, chr.Spirit);
    }
}

TEST(CheckNicknameCreation_Circles1To7) {
    CHECK_EQUAL(0u, CheckNickname_creation("Hero", 0, true));
    CHECK_EQUAL(0u, CheckNickname_creation("7Hero", 0, true));
    CHECK_EQUAL(0u, CheckNickname_creation("_3Hero", 0, true));
    CHECK_EQUAL(0u, CheckNickname_creation("@1Hero", 0, true));
    CHECK_EQUAL(0u, CheckNickname_creation("!5Hero", 0, true));
    CHECK(CheckNickname_creation("0Hero", 0, true) != 0);
    CHECK(CheckNickname_creation("8Hero", 0, true) != 0);
    CHECK(CheckNickname_creation("9Hero", 0, true) != 0);
    CHECK(CheckNickname_creation("_8Hero", 0, true) != 0);
    CHECK(CheckNickname_creation("He3ro", 0, true) != 0);
}

TEST(Checkpoint_Bag) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .stats={.body=55, .reaction=50, .mind=50, .spirit=50},
            .items={
                .bag=
                    "[0,0,0,17]"
                    ";[1000,0,100,1]"                 // Non-magic item (ignored)
                    ";[1001,1,2,1,{2:1:0:0}]"         // Quest item 1 (saved)
                    ";[3587,1,100,1,{42:1:0:0}]"      // Magic book (0x0E03, top byte 0x0e, ignored)
                    ";[3621,1,100,1,{42:1:0:0}]"      // Magic scroll (0x0E25, top byte 0x0e, ignored)
                    ";[2001,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 1 (saved)
                    ";[2002,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 2 (saved)
                    ";[2003,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 3 (saved)
                    ";[2004,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 4 (saved)
                    ";[2005,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 5 (saved)
                    ";[1002,1,2,1,{2:2:0:0}]"         // Quest item 2 (saved, doesn't count towards 10 limit)
                    ";[2006,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 6 (saved)
                    ";[2007,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 7 (saved)
                    ";[2008,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 8 (saved)
                    ";[2009,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 9 (saved)
                    ";[2010,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 10 (saved)
                    ";[2011,1,100,1,{2:1:0:0}]"       // Magic weapon/armor 11 (exceeds 10 limit, ignored)
                    ";[1003,1,2,1,{2:3:0:0}]",        // Quest item 3 (saved even after 10 magic items)
            },
        }
    );

    // Default checkpoint does not save bag.
    checkpoint::Checkpoint cp_default(chr);
    CHECK_EQUAL("[0,0,0,0]", cp_default.bag);

    // Stats-only checkpoint does not save bag.
    checkpoint::Checkpoint cp_stats(chr, true, true);
    CHECK_EQUAL("[0,0,0,0]", cp_stats.bag);

    // Nightmare checkpoint saves quest items and first 10 non-0x0e magic items.
    checkpoint::Checkpoint cp_nightmare(chr, false, true);
    CHECK_EQUAL(
        "[0,0,0,13]"
        ";[1001,1,2,1,{2:1:0:0}]"
        ";[2001,1,100,1,{2:1:0:0}]"
        ";[2002,1,100,1,{2:1:0:0}]"
        ";[2003,1,100,1,{2:1:0:0}]"
        ";[2004,1,100,1,{2:1:0:0}]"
        ";[2005,1,100,1,{2:1:0:0}]"
        ";[1002,1,2,1,{2:2:0:0}]"
        ";[2006,1,100,1,{2:1:0:0}]"
        ";[2007,1,100,1,{2:1:0:0}]"
        ";[2008,1,100,1,{2:1:0:0}]"
        ";[2009,1,100,1,{2:1:0:0}]"
        ";[2010,1,100,1,{2:1:0:0}]"
        ";[1003,1,2,1,{2:3:0:0}]",
        cp_nightmare.bag
    );
}

TEST(Checkpoint_Describe) {
    CCharacter chr = FakeCharacter(
        CharacterOpts{
            .info={.deaths=3, .kills=7},
            .stats={.body=20, .reaction=21, .mind=22, .spirit=23},
            .skills={.fire=1, .water=2, .air=3, .earth=4, .astral=5},
            .items={
                .money=100,
                .spells=6,
                .bag="[0,0,0,3];[1000,0,0,1];[0,0,0,1];[1001,1,2,1,{2:1:0:0}]",
                .dress="[0,0,40,4];[2000,0,0,1];[0,0,0,1];[0,0,0,1];[2001,0,0,1]",
            },
        }
    );

    // Only items with non-zero ID are counted.
    CHECK_EQUAL(
        "stats={20, 21, 22, 23}, "
        "kills={monsters=7, players=0, frags=0, deaths=3}, "
        "exp={1, 2, 3, 4, 5}, "
        "money=100, spells=0x6, dress=2 items, bag=2 items",
        checkpoint::DescribeCharacter(chr)
    );

    // Bag is saved only at nightmare+, so only the magic item ends up in the checkpoint.
    CHECK_EQUAL(
        "stats={20, 21, 22, 23}, "
        "kills={monsters=7, players=0, frags=0, deaths=3}, "
        "exp={1, 2, 3, 4, 5}, "
        "dress=2 items, bag=1 items",
        checkpoint::Checkpoint(chr, false, true).Describe()
    );

    // Stats-only checkpoint has an empty dress and bag.
    CHECK_EQUAL(
        "stats={20, 21, 22, 23}, "
        "kills={monsters=0, players=0, frags=0, deaths=3}, "
        "exp={0, 0, 0, 0, 0}, "
        "dress=0 items, bag=0 items",
        checkpoint::Checkpoint(chr, true).Describe()
    );
}

}
