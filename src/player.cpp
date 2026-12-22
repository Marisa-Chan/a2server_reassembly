#include "player.h"
#include "director.h"

#include <cmath>
#include <cstring>
#include "game_app.h"
#include "group.h"
#include "unit.h"
#include "unit_list.h"
#include "world.h"
#include "server.h"
#include "patch/flags.h"
#include "patch/tangar_log.h"
#include "patch/config_new.h"
#include "core/time_util.h"

// 5a5047 (client: 5731b7)
Settings::Settings() {
    memset(this, 0, sizeof(Settings));
    this->formation    = 2;
    this->autobuff_mask = AutoCastSettings::ALL;
}

// 534118 (client: 51f914)
Player::Player() {
    this->player_id = 0;
    this->hat_player_id = 0;
    this->flags = 0;
    this->name = "-unnamed-";
    this->main_unit = nullptr;
    this->money = 0;
    this->token_id = 1;
    this->color_slot = 0;
    this->monster_kills = 0;
    this->player_kills = 0;
    this->mission_result = mission_result::in_progress;
    this->gm_level = 0;
    this->gap_0x20 = -10000;
    this->vision_sharing_id = 0;
    this->is_in_world = 0;
    this->is_logged_in = 0;
    this->is_active = 0;
    this->deaths = 0;
    this->frags = 0;
    this->drop_deadline_tick16 = 0;
    this->mana_percent = 0x5F; // '_'
    this->has_cd = 0;
    this->unit_list = new UnitList();
    this->group_list = new GroupList();
    memset(this->kill_stats, 0, sizeof(this->kill_stats));
    this->is_ai = 1;
    this->settings = new Settings();
    this->building_entered_from_yx = 0;
    this->login.clear();
    this->quest_ai = 0;
    this->respawn_requested = 0;
    this->shout_cooldown = 0;
    this->last_save_tick = 0;
    this->hat_char_id2 = 0;
    this->hat_char_id1 = 0;
    this->max_server_level = 0;
    this->min_server_level = 0;
    this->team_ready = 1;
    this->team = 0;
    this->afk_expire_tick = 0;
    this->afk_notify_tick = 0;
}

// 5b051f (client: 57e68f)
void Settings::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar.Write(this, sizeof(Settings));
    } else {
        ar.Read(this, sizeof(Settings));
    }
}

// 55b343 (client: 536ee7)
void Player::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->name;
        ar << this->player_id;
        ar << this->token_id;

        ar.Write(&this->hat_player_id, 8);      // hat_player_id + flags (4+4 bytes)
        ar << this->color_slot;
        ar << this->is_ai;
        ar << this->vision_sharing_id;

        ar << ((uint32_t)this->money ^ 0x5C073F4D);
        ar << this->mission_result;
        ar << this->is_in_world;

        ar << ((uint32_t)this->monster_kills ^ 0x5C073F4D);
        ar << this->drop_deadline_tick16;

        ar << (this->deaths > 0x7FFF ? (uint16_t)0x7FFF : (uint16_t)this->deaths);
        ar << (this->player_kills > 0x7FFF ? (uint16_t)0x7FFF : (uint16_t)this->player_kills);
        ar << this->mana_percent;

        // TODO(64bit): truncates 64-bit pointers to 32-bit keys for saved_ptr_map.
        ar << static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this->main_unit));
        ar << static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this));

        ar.Write(this->kill_stats, 0xA00);
    } else {
        ar >> this->name;
        ar >> this->player_id;
        ar >> this->token_id;

        ar.Read(&this->hat_player_id, 8);
        ar >> this->color_slot;
        ar >> this->is_ai;
        ar >> this->vision_sharing_id;
        this->vision_sharing_mask = this->vision_sharing_id;

        ar >> this->money;
        this->money ^= 0x5C073F4D;
        ar >> this->mission_result;
        ar >> this->is_in_world;

        ar >> this->monster_kills;
        this->monster_kills ^= 0x5C073F4D;        
        ar >> this->drop_deadline_tick16;

        int16_t t16;
        ar >> t16;
        this->deaths = t16;
        ar >> t16;
        this->player_kills = t16;
        ar >> this->mana_percent;

        uint32_t raw;
        ar >> raw;
        this->main_unit = (Human*)(uintptr_t)raw;

        ar >> raw;
        g_Director->server->saved_ptr_map[(void*)(uintptr_t)raw] = (void*)this;

        ar.Read(this->kill_stats, 0xA00);
    }

    this->group_list->Serialize(ar);
    this->settings->Serialize(ar);

    if (ar.IsLoading()) {
        // Resolve raw main_unit pointer via the server's pointer-remap table.
        void* remapped = nullptr;
        if (MapLookup(g_Director->server->saved_ptr_map, (void*)this->main_unit, remapped)) {
            this->main_unit = (Human*)remapped;
        } else {
            this->main_unit = nullptr;
        }

        // Rebuild unit_list: collect all units from all groups and set pOwner.
        auto outer = this->group_list->groups.begin();
        while (outer != this->group_list->groups.end()) {
            Group* grp = *outer++;
            auto inner = grp->unit_list.begin();
            while (inner != grp->unit_list.end()) {
                Unit* unit = *inner++;
                this->unit_list->AddTail(unit);
                unit->pOwner = this;
            }
        }
    }
}

// 53442f (client: 51fbc2)
Player::~Player() {
    // Unregister from world: clear presence flag at diplomacy[0][player_id]
    if (g_Director->world) {
        g_Director->world->diplomacy.diplomacy[0][(int16_t)this->player_id] = 0;
    }

    if (this->unit_list) {
        delete this->unit_list;
        this->unit_list = nullptr;
    }

    if (this->group_list) {
        while (!this->group_list->groups.empty()) {
            Group* g = ListPopFront(this->group_list->groups);
            delete g;
        }
        delete this->group_list;
        this->group_list = nullptr;
    }

    if (this->settings) {
        delete this->settings;
        this->settings = nullptr;
    }
    // name, str, login: ~std::string() called automatically
}

Player player_instantiation_check;

// 609088
IMPLEMENT_SERIALIZABLE(Player, Serializable, 1);



// 534ac1 (client: 51fe74)
void Player::AddMoney(int32_t amount, uint32_t notify_flag) {
#ifdef A2TANGAR_HAT
    // imp_FixMoney hook (534AC1): clamp player gold at INT32_MAX and drop excess into a ground sack.
    if (amount < 0) {
        int64_t updated = static_cast<int64_t>(this->money) + static_cast<int64_t>(amount);
        if (updated < 0) {
            this->money = 0;
        } else if (updated > 0x7FFFFFFF) {
            this->money = 0x7FFFFFFF;
        } else {
            this->money = static_cast<int32_t>(updated);
        }
        g_Director->net_main.SendInfoPacket(MONEY_UPDATE, this->money, notify_flag, this);
        return;
    }

    uint32_t leftover = 0;
    uint32_t add_money = static_cast<uint32_t>(amount);
    uint32_t cur_money = this->money < 0 ? 0u : static_cast<uint32_t>(this->money);
    if (cur_money > 0x7FFFFFFFu) {
        leftover += cur_money - 0x7FFFFFFFu;
        cur_money = 0x7FFFFFFFu;
    }

    cur_money += add_money;
    if (cur_money > 0x7FFFFFFFu) {
        leftover += cur_money - 0x7FFFFFFFu;
        cur_money = 0x7FFFFFFFu;
    }

    this->money = static_cast<int32_t>(cur_money);
    if (leftover > 0x7FFFFFFFu) {
        leftover = 0x7FFFFFFFu;
    }

    if (this->main_unit != nullptr && this->main_unit->position != nullptr && leftover != 0 &&
        g_Director->server != nullptr && g_Director->server->object_lists != nullptr && g_Director->server->object_lists->sack_list != nullptr) {
        TokenPos pos(this->main_unit->position->x, this->main_unit->position->y, g_Director->map);
        g_Director->server->object_lists->sack_list->DumpInventoryAt(&pos, nullptr, static_cast<int>(leftover), 0);
    }

    g_Director->net_main.SendInfoPacket(MONEY_UPDATE, this->money, notify_flag, this);
#else
    this->money += amount;
    g_Director->net_main.SendInfoPacket(MONEY_UPDATE, this->money, notify_flag, this);
#endif
}

// 534b17 (client: none) - Initialize inactivity timer (sets this+0A90h/0A94h from GetTickCount)
void Player::StartAfkTimer() {
    if (this->afk_expire_tick == 0) {
        this->afk_expire_tick = GetTicksMs() + 30500;
        this->afk_notify_tick = this->afk_expire_tick - 35500;
    }
}

// 534b59 (client: none) - Reset inactivity timer and notify CHlDriver
void Player::ResetAfkTimer() {
    if (this->afk_expire_tick != 0) {
        this->afk_expire_tick = 0;
        this->afk_notify_tick = 0;
        g_Director->net_main.SendTeamNotify(0xf, 0, this);
        // cancel_camp hook (534B59)
        if (g_Director->config.LogMode & SVL_CAMPING) {
            Printf("Player %s cancelled camping.", this->name.c_str());
        }
    }
}

// 534778 (client: 51fda1)
void Player::Deactivate() {
    this->is_active = 0;
    this->is_logged_in = 0;
    this->drop_deadline_tick16 = g_Director->server->tick16;
}

// 5346ac (client: 51fd40) - Kill all of this player's units on the map
void Player::KillAllUnits() {
    auto it = this->unit_list->unit_list.begin();
    while (it != this->unit_list->unit_list.end()) {
        Unit* unit = *it++;
        unit->hp = -50;
    }
}

// 5347a1 (client: 51fdca) - Remove a unit from this player's unit list (PlayerRemoveUnit)
void Player::RemoveUnitFromGroup(Unit* unit) {
    Group* group = unit->group;
    if (group == nullptr) {
        LogMessage("Warning! Player::RemoveUnit from NULL group!");
    } else {
        group->RemoveUnit(unit);
        if (group->unit_list.empty() && !group->owner->is_ai) {
            auto it = ListFind(this->group_list->groups, group);
            if (it != this->group_list->groups.end()) {
                this->group_list->groups.erase(it);
            }
            delete group;
        }
    }

    auto it = ListFind(this->unit_list->unit_list, unit);
    if (it != this->unit_list->unit_list.end()) {
        this->unit_list->unit_list.erase(it);
    }
}

// 534a74 (client: 51fe27)
void Player::RemoveUnit(Unit* unit) {
    this->RemoveUnitFromGroup(unit);
    delete unit;
}




namespace ExperienceTable {
static int32_t g_ExperienceLevelTable[150];

// 53069e (client: 51c460)
void InitTable() {
    for (int i = 0; i < 150; i++) {
        g_ExperienceLevelTable[i] = (std::pow(1.1, i) - 1.0) * 1000.0;
    }
}

// 5306ea (client: 51c4ac)
int32_t __cdecl GetLevel(uint32_t ex) {
    for (int i = 0; i < 150; i++) {
        if (ex < g_ExperienceLevelTable[i + 1]) {
            return i;
        }
    }
    return g_ExperienceLevelTable[149];  // WAT !?   may be return index(149)?
}

// 530726 (client: 51c4e8)
int32_t __cdecl GetExp(uint32_t lvl) {
    if (lvl >= 150) {
        lvl = 149;
    }
    return g_ExperienceLevelTable[lvl];
}
}
