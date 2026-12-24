#include "inn.h"
#include "director.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "buildings_list.h"
#include "building.h"
#include "constants.h"
#include "effect.h"
#include "game_app.h"
#include "group.h"
#include "inventory.h"
#include "packet.h"
#include "player.h"
#include "players_list.h"
#include "quest.h"
#include "quest_glue.h"
#include "quest_map.h"
#include "server.h"
#include "shop_assortment.h"
#include "spell.h"
#include "token.h"
#include "unit.h"
#include "unit_list.h"
#include "world.h"
#include "map_stuff.h"
#include "core/platform_compat.h"
#include "core/time_util.h"

#ifndef A2CLIENT
#include "patch/config_new.h"
#endif

#ifdef A2TANGAR_HAT
#include "patch/config_new.h"
#include "patch/quest_filters.h"
#include "patch/player_settings.h"
#endif

IMPLEMENT_SERIALIZABLE(Inn, Building, 1); // 637330.

// 56046b (client: 539266)
Inn::Inn() {
    this->has_kill_all_humans = 0;
    this->has_kill_all_monsters = 0;
    this->has_kill_all_undead = 0;
    this->has_raise_dead = 0;
    this->delivery_item_id = 0;
    this->quest_roll_counter = 0;
}

// 5605cc (client: 539332)
Inn::Inn(uint8_t type_id, TokenPos* pos) : Building(type_id, pos, 0, 0) {
    this->has_kill_all_humans = 0;
    this->has_kill_all_monsters = 0;
    this->has_kill_all_undead = 0;
    this->has_raise_dead = 0;
    this->delivery_item_id = 0;
    this->quest_roll_counter = 0;
}

// 56073e (client: 53940c)
Inn::~Inn() {
    for (const auto& kv : this->quest_map_per_player) {
        delete kv.second;
    }
    for (const auto& kv : this->rewards_per_player) {
        delete kv.second;
    }
}

// Helper: store a new quest as active_quest.
// split from 562148 (client: 53a15e)
static Quest* MakeActiveQuest(Inn* inn, Quest* q) {
    q->quest_map = nullptr;
    inn->active_quest = q;
    return q;
}

// Helper: register quest (initialize, set state, register in quest_map)
// split from 562148 (client: 53a15e)
static void RegisterQuest(Inn* inn, Quest* q, int quest_id, int player_id, int building_id, int obj, int landmark_id, int limit, int reward) {
    q->Initialize(quest_id, player_id, building_id, obj, landmark_id, limit, reward);
    q->quest_data.state = Quest::STATE_INN_CANDIDATE;
    inn->quest_map->RegisterQuest(q);
}

// 567b4d (client: 53de79) - Check if this player has a quest taken in this inn.
bool Inn::HasQuest(Player* player) {
    if (!MapLookup(this->quest_map_per_player, player->player_id, this->quest_map)) {
        return false;
    }
    return !this->quest_map->quests_map.empty();
}

// 562148 (client: 53a15e)
void Inn::InnCreateQuests(Player* player) {
    // ---- QuestMap lookup / creation ----
    if (!MapLookup(this->quest_map_per_player, player->player_id, this->quest_map)) {
        this->quest_map = new QuestMap();
        this->quest_map_per_player[player->player_id] = this->quest_map;
    }

    // ---- Early-out conditions ----
    if (g_Director->server_config.gameType == GAME_TYPE_ARENA) {
        return;
    }
    if (g_Director->quest_map.OnEvent(Quest::EVENT_QUERY_PLAYER_INN_QUEST, player->player_id, this->building_id) != 0) {
        return;
    }
    if (this->HasQuest(player)) {
        return;
    }

    // ---- Player level info ----
#ifndef A2CLIENT
    if (player == nullptr || player->main_unit == nullptr) {
        return;
    }
    this->quest_roll_counter_per_player[player->player_id] = 0;
#endif
    int32_t exp = player->main_unit->experience;
    int max_skill = 0;
    for (int i = 1; i < 6; i++) {
        max_skill = (std::max)(max_skill, (int)player->main_unit->hit_values.skill_levels[i]);
    }

#ifdef A2TANGAR_HAT
    int def_min = max_skill * 3 - 100;
    int def_max = max_skill * 100 + 75;
#else
    int def_min = max_skill * 3 - 50;
    int def_max = max_skill * 3 + 75;
#endif

    // ---- Map width and distance thresholds (kept as 32-bit values, 562479-56249f) ----
    int32_t map_width = g_Director->map->map_width;
    int32_t dist_threshold  = (map_width - 16 < 128) ? 64 : map_width / 2;
    uint8_t dist_threshold2 = 64;

    BuildingsList* building_list = g_Director->server->object_lists->building_list;

    // =====================================================================
    //  KillN (vtable: 60F9C0)
    // =====================================================================
    {
        // Collect type/face histogram: counts[face - 1][typeId]
        // typeId in 0x40..0x80 (actually, 0x40..0x6a, but the loop below goes through 0x40 values),
        // face in 1..5 (56270d SUB EDX,1: the binary indexes the row by face - 1, so faces 1..5 are
        // counted and the candidate face is row + 1).
        static const int TYPE_MIN = 0x40;
        static const int TYPE_MAX = 0x80;
        static const int FACE_MIN = 1;
        static const int FACE_MAX = 5;
        int counts[FACE_MAX][TYPE_MAX] = {};

        auto pos = g_Director->players->list.begin();
        while (pos != g_Director->players->list.end()) {
            Player* p = *pos++;
            if (!p->is_ai) {
                continue;
            }

            #ifndef A2CLIENT
            // bug_0017: an AI player's unit_list can be null - bail out of
            // quest generation (recovery = function exit; the histogram loops
            // have no observable side effects, so guarding the first walk
            // matches the patched site wherever it fires)
            if (p->unit_list == nullptr) {
                return;
            }
            #endif
            auto upos = p->unit_list->unit_list.begin();
            while (upos != p->unit_list->unit_list.end()) {
                Unit* u = *upos++;
                if (u->summon_id) {
                    continue;
                }

                int tid = (uint8_t)u->typeId;
                int fid = (uint8_t)u->face;
                // The binary has no face range test: face 0 lands below the histogram and face 6 or
                // more writes past it. Such units are skipped here on purpose.
                if (fid < FACE_MIN || fid > FACE_MAX) {
                    continue;
                }
                if (tid < TYPE_MIN || tid >= TYPE_MAX) {
                    continue;
                }

                // Type ID filter
                if (0x3f < tid && tid < 0x52 && this->has_kill_all_monsters) {
                } else if (0x66 < tid && tid < 0x6b && this->has_kill_all_monsters) {
                } else if (0x51 < tid && tid < 0x63 && this->has_kill_all_undead) {
                } else {
                    continue;
                }

                // Defense range filter
                int32_t def = u->GetQuestDefense();
                if (def <= def_min || def >= def_max) {
                    continue;
                }

#ifdef A2TANGAR_HAT
                // remove_existing_n_monters_quests_wrapper hook (56289E):
                // duplicate-quest and name-filter gating before counting
                if (tangar_quests::FilterKillNCandidate(player, MonsterTypeFace::Make(tid, fid))) {
                    counts[fid - 1][tid]++;
                }
#else
                counts[fid - 1][tid]++;
#endif
            }
        }

        // Build candidate list of (face, typeId) pairs with nonzero counts
        struct Candidate { int face; int typeId; int count; };
        // Vanilla code allocates a fixed array of 256 entries. std::vector is cleaner.
        std::vector<Candidate> candidates;
        for (int f = 0; f < FACE_MAX; f++) {
            for (int t = TYPE_MIN; t < TYPE_MAX; t++) {
                if (counts[f][t] > 0) {
                    candidates.push_back({f + 1, t, counts[f][t]});
                }
            }
        }

        if (candidates.size() > 0) {
            int pick = Random0N(candidates.size() - 1);
            Candidate& candidate = candidates[pick];

            int type_id = GetGameDataRes().GetMonsterTableIndex(candidate.typeId, candidate.face);
            if (type_id == 0xA3) { // Replace campaign orc-shamans with regular ones?
                type_id = 0x51;
            }

            int amount = 0;
#ifdef A2TANGAR_HAT
            // quest_change_kill_n_count hook (562996): rebalanced ranges
            // plus the player's quest_mob_count preference
            {
                settings::PlayerSettings* ps = settings::Find(player->name.c_str());
                int desired = ps != nullptr ? ps->quest_mob_count : 0;
                int min_mobs = 0, max_mobs = 0;
                if (candidate.count < 2) {
                    min_mobs = 1; max_mobs = 4;
                } else if (candidate.count < 4) {
                    min_mobs = 1; max_mobs = 6; // was 2..5, lowered for dragon.4 quests
                } else if (candidate.count < 8) {
                    min_mobs = 1; max_mobs = 7; // was 2..7
                } else {
                    min_mobs = 5; max_mobs = 25; // was 2..10
                }
                if (min_mobs <= desired && desired <= max_mobs) {
                    amount = desired;
                } else {
                    amount = Random0N(max_mobs - min_mobs) + min_mobs;
                }
            }
#else
            if (candidate.count < 2) {
                amount = Random0N(3) + 1;
            } else if (candidate.count < 4) {
                amount = Random0N(4) + 2;
            } else if (candidate.count < 8) {
                amount = Random0N(5) + 2;
            } else {
                amount = Random0N(8) + 2;
            }
#endif

            int reward = 0;
            if (type_id >= 0 && type_id < IntSize(GetGameDataRes().monsters)) {
                reward = GetGameDataRes().monsters[type_id].Values()[0].experience * amount;
            }

            Quest* q = MakeActiveQuest(this, new QuestKillN());
            int32_t kind = q->Kind();
            int32_t encoded_unit_id = MonsterTypeFace::Make(candidate.typeId, candidate.face);
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, encoded_unit_id, 0, amount, reward);
        }
    }

    // =====================================================================
    //  KillMob (vtable: 60F9F8)
    // =====================================================================
    {
        std::vector<Unit*> candidates;

        auto pos = g_Director->players->list.begin();
        while (pos != g_Director->players->list.end()) {
            Player* p = *pos++;
            if (!p->is_ai || p == this->pOwner) {
                continue;
            }

            auto upos = p->unit_list->unit_list.begin();
            while (upos != p->unit_list->unit_list.end()) {
                Unit* u = *upos++;
                if (!u || !u->quest_kill_mark) {
                    continue;
                }

                uint8_t tid = (uint8_t)u->typeId;

                // Type ID filter
                if (unit_type::humanoid_last < u->typeId && u->typeId < unit_type::zombie && this->has_kill_all_monsters) {
                } else if (unit_type::merc_troll < u->typeId && u->typeId < unit_type::monster_last && this->has_kill_all_monsters) {
                } else if (unit_type::orc_shaman < u->typeId && u->typeId <= unit_type::necromancer && this->has_kill_all_undead) {
                } else if (u->typeId < unit_type::monster_first && this->has_kill_all_humans) {
                } else {
                    continue;
                }
                if (this->position->Distance(u->position) >= dist_threshold) {
                    continue;
                }

                int def = u->GetQuestDefense();
                if (def <= def_min || def >= def_max) {
                    continue;
                }

#ifdef A2TANGAR_HAT
                // remove_existing_monster_quests_wrapper hook (562E10)
                if (tangar_quests::FilterKillMobCandidate(player, u)) {
                    candidates.push_back(u);
                }
#else
                candidates.push_back(u);
#endif
            }
        }

        if (candidates.size() > 0) {
            int pick = Random0N(candidates.size() - 1);
            Unit* unit = candidates[pick];
            Building* near_building = building_list->FindClosest(unit->position);

            int32_t obj = unit->building_id;
            int32_t near_id = near_building ? near_building->building_id : 0;
            int32_t landmark_id = QuestLandmarkId::MakeHint(near_id);

            Quest* q = MakeActiveQuest(this, new QuestKillMob());
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, obj, landmark_id, 0, unit->worth * 2);
        }
    }

    // =====================================================================
    //  KillGroup (vtable: 60F988)
    // =====================================================================
    {
        std::vector<Group*> candidates;

        auto pos = g_Director->players->list.begin();
        while (pos != g_Director->players->list.end()) {
            Player* p = *pos++;
            if (!p->is_ai || p == this->pOwner) {
                continue;
            }

            auto gpos = p->group_list->groups.begin();
            while (gpos != p->group_list->groups.end()) {
                Group* grp = *gpos++;
                if (!grp->has_quest_kill) {
                    continue;
                }
#ifdef A2TANGAR_HAT
                // remove_existing_group_quests_wrapper hook (563355):
                // groups already covered by a live quest are skipped
                if (g_Director->config.AllowOnlyOneQuest_KillTheGroup && tangar_quests::HasQuestForMonsterGroup(player, grp->group_id)) {
                    continue;
                }
#endif

                auto upos = grp->unit_list.begin();
                while (upos != grp->unit_list.end()) {
                    Unit* u = *upos++;
                    int def = u->GetQuestDefense();
                    if (def <= def_min || def >= def_max) {
                        continue;
                    }
                    if (this->position->Distance(u->position) >= dist_threshold) {
                        continue;
                    }
                    if (g_Director->quest_map.OnEvent(Quest::EVENT_QUERY_GROUP_ACTIVE, grp->group_id, 0)) {
                        continue;
                    }
#ifdef A2TANGAR_HAT
                    // name-filter gate per unit (retry with next unit)
                    if (!tangar_quests::FilterKillGroupCandidateUnit(player, u)) {
                        continue;
                    }
#endif
                    
                    candidates.push_back(grp);
                    break;
                }
            }
        }

        if (candidates.size() > 0) {
            int pick = Random0N(candidates.size() - 1);
            Group* grp = candidates[pick];

            int avg_x = 0, avg_y = 0, count = 0, max_exp = 0;

            auto upos = grp->unit_list.begin();
            while (upos != grp->unit_list.end()) {
                Unit* u = *upos++;
                avg_x += u->position->x;
                avg_y += u->position->y;
                count++;
#ifdef A2TANGAR_HAT
                max_exp += u->worth;
#else
                if (u->worth > max_exp) {
                    max_exp = u->worth;
                }
#endif
            }
            if (count == 0) {
                count = 1;
            }

            avg_x /= count;
            avg_y /= count;

            TokenPos pos(avg_x, avg_y, g_Director->world->map_stuff);
            Building* near_building = building_list->FindClosest(&pos);

            int32_t obj = grp->group_id;
            int32_t near_id = near_building ? near_building->building_id : 0;
            int32_t landmark_id = QuestLandmarkId::MakeHint(near_id);

            Quest* q = MakeActiveQuest(this, new QuestKillGroup());
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
#ifdef A2TANGAR_HAT
            int32_t reward = max_exp * 2;
#else
            int32_t reward = max_exp * 5;
#endif
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, obj, landmark_id, 0, reward);
        }
    }

    // =====================================================================
    //  InterceptUnit (vtable: 60F800)
    // =====================================================================
    {
        std::vector<Unit*> candidates;

        auto pos = g_Director->players->list.begin();
        while (pos != g_Director->players->list.end()) {
            Player* p = *pos++;
            if (!p->is_ai) {
                continue;
            }
            if (!(g_Director->world->diplomacy.diplomacy[player->player_id][p->player_id] & DIPLO_WAR)) {
                continue;
            }

            auto upos = p->unit_list->unit_list.begin();
            while (upos != p->unit_list->unit_list.end()) {
                Unit* u = *upos++;
                if (!u->quest_intercept_mark) {
                    continue;
                }

                if (unit_type::humanoid_last < u->typeId && u->typeId < unit_type::zombie && this->has_kill_all_monsters) {
                } else if (unit_type::merc_troll < u->typeId && u->typeId < unit_type::monster_last && this->has_kill_all_monsters) {
                } else if (unit_type::orc_shaman < u->typeId && u->typeId <= unit_type::necromancer && this->has_kill_all_undead) {
                } else if (u->typeId < unit_type::monster_first && this->has_kill_all_humans) {
                } else {
                    continue;
                }

                if (this->position->Distance(u->position) >= dist_threshold2) {
                    continue;
                }

                int32_t def = u->GetQuestDefense();
                if (def <= def_min || def >= def_max) {
                    continue;
                }
                if (g_Director->quest_map.OnEvent(Quest::EVENT_QUERY_UNIT_ACTIVE, u->building_id, 0)) {
                    continue;
                }

                candidates.push_back(u);
            }
        }

        if (candidates.size() > 0) {
            int pick = Random0N(candidates.size() - 1);
            Unit* unit = candidates[pick];
            Building* near_building = building_list->FindClosest(unit->position);

            int32_t obj = unit->building_id;
            int32_t landmark_id = this->building_id;

            Quest* q = MakeActiveQuest(this, new QuestInterceptUnit());
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, obj, landmark_id, 0, unit->worth * 3);
        }
    }

    // =====================================================================
    //  InterceptGroup (vtable: 60F7C8)
    // =====================================================================
    {
        std::vector<Group*> candidates;

        auto pos = g_Director->players->list.begin();
        while (pos != g_Director->players->list.end()) {
            Player* p = *pos++;
            if (!p->is_ai) {
                continue;
            }
            if (!(g_Director->world->diplomacy.diplomacy[player->player_id][p->player_id] & DIPLO_WAR)) {
                continue;
            }

            auto gpos = p->group_list->groups.begin();
            while (gpos != p->group_list->groups.end()) {
                Group* grp = *gpos++;
                if (!grp->has_quest_intercept) {
                    continue;
                }

                // Check units in the group
                int32_t max_exp = 0;
                bool ok = false;
                auto upos = grp->unit_list.begin();
                while (upos != grp->unit_list.end()) {
                    Unit* u = *upos++;
                    int32_t def = u->GetQuestDefense();
                    if (def <= def_min || def >= def_max) {
                        continue;
                    }
                    if (this->position->Distance(u->position) >= dist_threshold2) {
                        continue;
                    }
                    if (g_Director->quest_map.OnEvent(Quest::EVENT_QUERY_GROUP_ACTIVE, grp->group_id, 0)) {
                        continue;
                    }
                    candidates.push_back(grp);
                    break;
                }
            }
        }

        if (candidates.size() > 0) {
            int pick = Random0N(candidates.size() - 1);
            Group* grp = candidates[pick];

            int max_exp = 0;

            auto upos = grp->unit_list.begin();
            while (upos != grp->unit_list.end()) {
                Unit* u = *upos++;
                if (u->worth > max_exp) {
                    max_exp = u->worth;
                }
            }

            int32_t obj = grp->group_id;
            int32_t landmark_id = this->building_id;

            Quest* q = MakeActiveQuest(this, new QuestInterceptGroup());
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, obj, landmark_id, 0, max_exp * 6);
        }
    }

    // =====================================================================
    //  Escort (vtable: 60F950)
    // =====================================================================
    {
#ifdef A2TANGAR_HAT
        struct EscortCandidate {
            Unit* unit;
            std::vector<int32_t> dest_inns;
        };
        std::vector<EscortCandidate> candidates;

        if (IntSize(g_Director->quest_map.glues_map) >= 2 && this->pOwner != nullptr) {
            auto& owner_units = this->pOwner->unit_list->unit_list;
            for (auto upos = owner_units.begin(); upos != owner_units.end();) {
                Unit* u = *upos++;
                if (!u->quest_escort_mark || u->decay != Unit::DECAY_ALIVE) {
                    continue;
                }
                if (g_Director->quest_map.OnEvent(Quest::EVENT_QUERY_UNIT_ACTIVE, u->building_id, 0)) {
                    continue;
                }

                std::vector<int32_t> dest_inns;
                auto gpos = g_Director->quest_map.glues_map.begin();
                while (gpos != g_Director->quest_map.glues_map.end()) {
                    uint32_t inn_id = 0;
                    QuestInnGlue* glue = nullptr;
                    auto _cur_gpos = gpos++; inn_id = _cur_gpos->first; glue = _cur_gpos->second;
                    if (inn_id == static_cast<uint32_t>(this->building_id) || glue == nullptr || glue->position == nullptr) {
                        continue;
                    }
                    if (u->position->Distance(glue->position) <= 10) {
                        continue;
                    }
                    dest_inns.push_back(static_cast<int32_t>(inn_id));
                }

                if (!dest_inns.empty()) {
                    candidates.push_back({u, std::move(dest_inns)});
                }
            }
        }
        if (candidates.size() > 0) {
            int pick = Random0N(candidates.size() - 1);
            EscortCandidate& chosen = candidates[pick];
            Unit* unit = chosen.unit;
            int32_t escort_dest = chosen.dest_inns[Random0N(chosen.dest_inns.size() - 1)];

            int32_t reward = static_cast<int32_t>(player->main_unit->experience) / 33;

            Quest* q = MakeActiveQuest(this, new QuestEscort());
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, unit->building_id, escort_dest, 0, reward);
        }
#else
        std::vector<Unit*> candidates;

        int escort_dest = g_Director->quest_map.PickRandomOtherInn(this->building_id);
        if (escort_dest != 0 && this->pOwner != nullptr) {
            auto& owner_units = this->pOwner->unit_list->unit_list;
            for (auto upos = owner_units.begin(); upos != owner_units.end();) {
                Unit* u = *upos++;
                if (!u->quest_escort_mark || u->decay != Unit::DECAY_ALIVE) {
                    continue;
                }
                if (g_Director->quest_map.OnEvent(Quest::EVENT_QUERY_UNIT_ACTIVE, u->building_id, 0)) {
                    continue;
                }
                candidates.push_back(u);
            }
        }
        if (candidates.size() > 0) {
            int pick = Random0N(candidates.size() - 1);
            Unit* unit = candidates[pick];

            int32_t reward = static_cast<int32_t>(player->main_unit->experience) / 33;
            int32_t obj = 0;

            Quest* q = MakeActiveQuest(this, new QuestEscort());
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, unit->building_id, escort_dest, 0, reward);
        }
#endif
    }

    // =====================================================================
    //  Raise undeads (Ghosts / Skeletons / Zombies)
    //  vtables: Ghosts=60F838, Skeletons=60F870, Zombies=60F8A8
    // =====================================================================
    if ((player->main_unit->unit_attrs & Unit::ATTR_MAGE) != 0 && this->has_raise_dead != 0) {
        SpellBook* sb = player->main_unit->spell_book;
        if (sb && (sb->CalcSpellMask() & (1 << spell::animate_dead)) != 0) {
            int raise = Random0N(2);
            Quest* q = nullptr;
            if (raise == 0) {
                q = MakeActiveQuest(this, new QuestRaiseGhosts());
            } else if (raise == 1) {
                q = MakeActiveQuest(this, new QuestRaiseSkeletons());
            } else {
                q = MakeActiveQuest(this, new QuestRaiseZombies());
            }
            int amount = Random0N(6) + 3;
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, 0, this->building_id, amount, 0);
        }
    }

    // =====================================================================
    //  KillInnDefenders (vtable: 60F790)
    // =====================================================================
    {
        // Find an AI enemy player that owns a building and has quest_ai != 0,
        // and diplomacy with inn owner says hostile.
        struct Candidate { Player* p; Building* b; };
        std::vector<Candidate> candidates;

        auto pos = g_Director->players->list.begin();
        while (pos != g_Director->players->list.end()) {
            Player* p = *pos++;
            if (!p->is_ai || !this->pOwner) {
                continue;
            }
            if (!(g_Director->world->diplomacy.diplomacy[this->pOwner->player_id][p->player_id] & DIPLO_WAR)) {
                continue;
            }
            if (!p->quest_ai) {
                continue;
            }

            Building* found_building = building_list->FindPlayerInn(p);
            if (!found_building) {
                continue;
            }

            candidates.push_back({p, found_building});
        }

        if (candidates.size() > 0) {
            int32_t pick = Random0N(candidates.size() - 1);
            const Candidate& candidate = candidates[pick];

            auto upos = candidate.p->unit_list->unit_list.begin();
            int32_t max_exp = 0;
            while (upos != candidate.p->unit_list->unit_list.end()) {
                Unit* u = *upos++;
                if (u->worth > max_exp) {
                    max_exp = u->worth;
                }
            }

            int32_t obj = candidate.p->player_id;
            int32_t landmark_id = QuestLandmarkId::MakeHint(candidate.b->building_id);
            int32_t reward = max_exp * 10;

            Quest* q = MakeActiveQuest(this, new QuestKillInnDefenders());
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, obj, landmark_id, 0, reward);
        }
    }

    // =====================================================================
    //  DeliverMail (vtable: 60F8E0)
    // =====================================================================
    {
#ifdef A2TANGAR_HAT
        int32_t dest_id = 0;
#else
        int32_t dest_id = g_Director->quest_map.PickRandomOtherInn(this->building_id);
#endif
        if (dest_id != 0) {
            Building* target_building = building_list->FindById(dest_id);
            if (target_building) {
                // Compute limit: distance * (1.5 + rand/32767.0) / speed
                int32_t dx = (int32_t)this->position->GetX() - target_building->position->GetX();
                int32_t dy = (int32_t)this->position->GetY() - target_building->position->GetY();
                double dist = std::sqrt((double)(dx * dx + dy * dy)) * 256.0;
                double speed_d = (player->main_unit->speed > 0) ? (double)player->main_unit->speed : 1.0;
                int32_t limit = (int32_t)(dist * (1.5 + (double)A2Rand() / 32767.0) / speed_d);

                Quest* q = MakeActiveQuest(this, new QuestDeliverMail());
                int32_t kind = q->Kind();
                QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
                int32_t obj = player->main_unit->building_id;
                int32_t reward = static_cast<int32_t>(player->main_unit->experience) / 50;
                RegisterQuest(this, q, quest_id, player->player_id, this->building_id, obj, dest_id, limit, reward);
            }
        }
    }

    // =====================================================================
    //  DeliverItem (vtable: 60F918)
    // =====================================================================
    {
        int32_t dest_id = g_Director->quest_map.PickRandomOtherInn(this->building_id);
        if (dest_id != 0 && this->delivery_item_id != 0) {
            Quest* q = MakeActiveQuest(this, new QuestDeliverItem());
            int32_t reward = static_cast<int32_t>(player->main_unit->experience) / 100;
            int32_t kind = q->Kind();
            QuestId quest_id = QuestId::Make(this->building_id, player->player_id, kind);
            int32_t obj = this->delivery_item_id;
            RegisterQuest(this, q, quest_id, player->player_id, this->building_id, obj, dest_id, 0, reward);
        }
    }
}

#ifndef A2CLIENT
bool Inn::HasPlayerInside(uint32_t player_id) {
    for (Unit* unit : this->unit_list.unit_list) {
        if (unit != nullptr && unit->pOwner != nullptr && unit->pOwner->player_id == player_id) {
            return true;
        }
    }
    return false;
}

void Inn::ClearPlayerState(uint32_t player_id) {
    auto unit_it = this->unit_list.unit_list.begin();
    while (unit_it != this->unit_list.unit_list.end()) {
        auto cur_it = unit_it++;
        Unit* unit = *cur_it;
        if (unit == nullptr || unit->pOwner == nullptr || unit->pOwner->player_id == player_id) {
            this->unit_list.unit_list.erase(cur_it);
        }
    }

    auto quest_it = this->quest_map_per_player.find(player_id);
    if (quest_it != this->quest_map_per_player.end()) {
        if (this->quest_map == quest_it->second) {
            this->quest_map = nullptr;
        }
        delete quest_it->second;
        this->quest_map_per_player.erase(quest_it);
    }

    auto reward_it = this->rewards_per_player.find(player_id);
    if (reward_it != this->rewards_per_player.end()) {
        delete reward_it->second;
        this->rewards_per_player.erase(reward_it);
    }

    this->quest_roll_counter_per_player.erase(player_id);
}
#endif

// 567d74 (client: 53df77)
void Inn::RegenTick() {
    // Phase 1: Remove visitors whose owner has disconnected (is_active == 0).
    auto unit_it = this->unit_list.unit_list.begin();
    while (unit_it != this->unit_list.unit_list.end()) {
        auto cur_it = unit_it++;
        Unit* unit = *cur_it;
#ifndef A2CLIENT
        if (unit == nullptr || unit->pOwner == nullptr) {
            this->unit_list.unit_list.erase(cur_it);
            continue;
        }
#endif
        if (unit->pOwner->is_active == 0) {
            this->RemoveUnit(static_cast<Humanoid*>(unit), Inn::EXIT_LEAVE_NONE);
        }
    }

    // Phase 2: Tick the quest-roll counter; when it exceeds the interval and the
    // visitor has left, refresh candidate quests and reset the counter.
#ifndef A2CLIENT
    uint32_t roll_interval = g_Director->config.QuestRollInterval;
    auto quest_it = this->quest_map_per_player.begin();
    while (quest_it != this->quest_map_per_player.end()) {
        auto cur_it = quest_it++;
        uint32_t player_id = cur_it->first;
        QuestMap* qmap = cur_it->second;

        uint32_t& counter = this->quest_roll_counter_per_player[player_id];
        counter++;
        if (counter > roll_interval && !this->HasPlayerInside(player_id)) {
            qmap->RemovePlayerQuests(player_id);
            counter = 0;
        }
    }
#else
    this->quest_roll_counter++;

    int32_t roll_interval = Inn::DEFAULT_ROLL_INTERVAL;

    if (this->quest_roll_counter > roll_interval && this->unit_list.unit_list.empty()) {
        auto quest_it = this->quest_map_per_player.begin();
        while (quest_it != this->quest_map_per_player.end()) {
            uint32_t player_id;
            QuestMap* qmap;
            auto cur_it = quest_it++;
            player_id = cur_it->first;
            qmap = cur_it->second;
            qmap->RemovePlayerQuests(player_id);
        }
        this->quest_roll_counter = 0;
    }
#endif
}

// Data arrays for InnReward scroll/book/spell generation.
static const std::array<const char*, 34> ScrollsList = {
    "Scroll Fire Ball",
    "Scroll Fire Wall",
    "Scroll Protection from Fire",
    "Scroll Poison Cloud",
    "Scroll Blizzard",
    "Scroll Protection from Water",
    "Scroll Acid Stream",
    "Scroll Prismatic Spray",
    "Scroll Invisibility",
    "Scroll Protection from Air",
    "Scroll Wall of Earth",
    "Scroll Stone Curse",
    "Scroll Protection from Earth",
    "Scroll Bless",
    "Scroll Haste",
    "Scroll Teleport",
    "Scroll Heal",
    "SuperScroll Fire Ball",
    "SuperScroll Fire Wall",
    "SuperScroll Protection from Fire",
    "SuperScroll Poison Cloud",
    "SuperScroll Blizzard",
    "SuperScroll Protection from Water",
    "SuperScroll Acid Stream",
    "SuperScroll Prismatic Spray",
    "SuperScroll Invisibility",
    "SuperScroll Protection from Air",
    "SuperScroll Wall of Earth",
    "SuperScroll Stone Curse",
    "SuperScroll Protection from Earth",
    "SuperScroll Bless",
    "SuperScroll Haste",
    "SuperScroll Teleport",
    "SuperScroll Heal",
};

static const std::array<const char*, 22> TeachSpellBooks = {
    "Book Fire", "Book Fire", "Book Fire", "Book Fire",
    "Book Water", "Book Water", "Book Water", "Book Water",
    "Book Air", "Book Air", "Book Air", "Book Air",
    "Book Earth", "Book Earth", "Book Earth", "Book Earth",
    "Book Astral", "Book Astral", "Book Astral", "Book Astral", "Book Astral", "Book Astral",
};

static const std::array<const char*, 22> TeachSpellMagics = {
    "teachSpell=Fire_Arrow", "teachSpell=Fire_Ball", "teachSpell=Wall_of_Fire", "teachSpell=Protection_from_Fire",
    "teachSpell=Ice_Missile", "teachSpell=Poison_Cloud", "teachSpell=Blizzard", "teachSpell=Protection_from_Water",
    "teachSpell=Lightning", "teachSpell=Prismatic_Spray", "teachSpell=Invisibility", "teachSpell=Protection_from_Air",
    "teachSpell=Diamond_Dust", "teachSpell=Wall_of_Earth", "teachSpell=Stone_Curse", "teachSpell=Protection_from_Earth",
    "teachSpell=Bless", "teachSpell=Haste", "teachSpell=Control_Spirit", "teachSpell=Teleport", "teachSpell=Drain_Life", "teachSpell=Summon",
};

static const std::array<int, 22> TeachSpellIDs = {
    spell::fire_arrow, spell::fire_ball, spell::wall_of_fire, spell::protection_from_fire,
    spell::ice_missile, spell::poison_cloud, spell::blizzard, spell::protection_from_water,
    spell::lightning, spell::prismatic_spray, spell::invisibility, spell::protection_from_air,
    spell::stone_missile, spell::wall_of_earth, spell::stone_curse, spell::protection_from_earth,
    spell::bless, spell::haste, spell::animate_dead, spell::teleport, spell::drain_life, spell::summon,
};

// Helper to delete all items in a std::vector<Item*> and clear it.
// split from 565307 (client: 53c371)
static void DeleteItemArray(std::vector<Item*>& arr) {
    for (auto* item : arr) {
        delete item;
    }
    arr.clear();
}

// Helper to pick one random item from candidates, add to results, delete the rest.
// split from 565307 (client: 53c371)
static bool PickOneRandom(std::vector<Item*>& candidates, std::vector<Item*>& results) {
    if (candidates.empty()) {
        return false;
    }
    int pick = Random0N(IntSize(candidates) - 1);
    for (int i = 0; i < IntSize(candidates); i++) {
        if (i == pick) {
            results.push_back(candidates[i]);
        } else {
            if (candidates[i]) {
                delete candidates[i];
            }
        }
    }
    return true;
}

// 565307 (client: 53c371) - Generate reward items for completed quest
void Inn::InnReward(Player* player) {
    int reward = 0;

    // Find completed quest for this player at this inn.
    auto pos = g_Director->quest_map.quests_map.begin();
    while (pos != g_Director->quest_map.quests_map.end()) {
        uint32_t key;
        Quest* quest;
        auto _cur_pos = pos++; key = _cur_pos->first; quest = _cur_pos->second;
        if (quest && quest->quest_data.player_id == player->player_id && quest->quest_data.building_id == this->building_id && quest->quest_data.state == Quest::STATE_COMPLETED) {
            reward = quest->reward;
            break;
        }
    }

    if (reward == 0 && player->gm_level <= 50) {
        return;
    }

    // The reward can't be much higher: gold is sent in a uint16_t multiple of 250,
    // and 65535 * 250 = 16_383_750, so the max reward is just below that.
    int max_quest_reward = Inn::MAX_QUEST_REWARD;
    int min_quest_reward = Inn::MIN_QUEST_REWARD;

#ifdef A2TANGAR_HAT
    // bound_quest_reward hook (565406): configurable reward bounds
    // (defaults equal the retail constants)
    max_quest_reward = g_Director->config.MaxQuestReward;
    min_quest_reward = g_Director->config.MinQuestReward;
#endif

    if (reward > max_quest_reward) {
        reward = max_quest_reward;
    }
    if (reward < min_quest_reward) {
        reward = min_quest_reward;
    }

    // Check if player already has a reward stored.
    Inventory* existing;
    if (MapLookup(this->rewards_per_player, player->player_id, existing)) {
        return;
    }

    std::vector<Item*> temp_shelf;
    std::vector<Item*> result_items;
    std::vector<Item*> filtered_by_class;
    std::vector<Item*> temp_candidates;

    // Determine player class filter: warrior or mage.
    uint8_t item_type_filter;
    if (player->main_unit->unit_attrs & Unit::ATTR_MAGE) {
        item_type_filter = equip_suitable::mage;
    } else {
        item_type_filter = equip_suitable::warrior;
    }

    // --- Phase 1: Non-magic item ---
    ShopAssortment assortment;
    AssortGenParams params;
    params.max_cost = reward * 2;
    params.min_cost = reward;
    params.max_count = 100;
    params.max_same_count = 1;
    params.flags = AssortFlags::INN_NON_MAGIC_EQUIP;
    assortment.GenerateAssortment(&params);
    assortment.ArrangeShelfs(100, 1, params.min_cost, params.max_cost, &temp_shelf);

    for (Item* item : temp_shelf) {
        EquipData* equip_data = &item->world_equip->Values()[0];
        if (equip_data->suitable_for & item_type_filter) {
            filtered_by_class.push_back(item);
        } else {
            delete item;
        }
    }
    temp_shelf.clear();

    // --- Phase 2: Magic item ---
    params.max_cost = (reward * 3) / 2;
    params.min_cost = (reward * 3) / 4;
    params.flags = AssortFlags::INN_MAGIC_EQUIP;
    assortment.GenerateAssortment(&params);
    assortment.ArrangeShelfs(100, 1, params.min_cost, params.max_cost, &temp_shelf);

    for (Item* item : temp_shelf) {
        EquipData* equip_data = &item->world_equip->Values()[0];
        if (equip_data->suitable_for & item_type_filter) {
            temp_candidates.push_back(item);
        } else {
            delete item;
        }
    }
    temp_shelf.clear();

    // --- Phase 3: Pick one random from each equipment group ---
    if (PickOneRandom(filtered_by_class, result_items)) {
        result_items.back()->count = 1; // Set count to 1 for the picked item.
    }

    filtered_by_class.clear();

    if (PickOneRandom(temp_candidates, result_items)) {
        result_items.back()->count = 1; // Set count to 1 for the picked item.
    }

    temp_candidates.clear();

    // --- Phase 4: Scrolls ---
    for (int i = 0; i < ScrollsList.size(); i++) {
        std::string scroll_name(ScrollsList[i]);
        Item* scroll = new Item(scroll_name);

        int32_t exp_800 = scroll->worth * 800;
        if (scroll->worth < reward && reward < exp_800) {
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
            // inn_scrolls_reward hook (565B27)
            uint32_t scroll_reward = tangar_quests::InnScrollsReward(player, static_cast<uint32_t>(reward));
            if (scroll_reward == 0) {
                delete scroll;
                continue;
            }
            scroll->count = static_cast<int32_t>(scroll_reward) / scroll->worth;
#else
            scroll->count = reward / scroll->worth;
#endif
            if (scroll->count > 10) {
                scroll->count = (scroll->count - 10) / 2 + 10;
            }
            if (scroll->count > 20) {
                scroll->count = (scroll->count - 20) / 2 + 20;
            }
            if (scroll->count > 50) {
                scroll->count = (scroll->count - 50) / 2 + 50;
            }
            if (scroll->count > 100) {
                scroll->count = (scroll->count - 100) / 2 + 100;
            }
            temp_candidates.push_back(scroll);
        } else {
            delete scroll;
        }
    }

    // --- Phase 5: Pick one random scroll ---
    PickOneRandom(temp_candidates, result_items);

    // --- Phase 6: Spell books (wizards only) ---
    if (player->main_unit->unit_attrs & Unit::ATTR_MAGE) {
        temp_candidates.clear();
        for (int i = 0; i < TeachSpellIDs.size(); i++) {
            int32_t known_spells = player->main_unit->spell_book->CalcSpellMask();
            if ((known_spells & (1 << TeachSpellIDs[i])) == 0) {
                std::string book_name(TeachSpellBooks[i]);
                Item* book = new Item(book_name);

                book->ApplyPropertyString(TeachSpellMagics[i]);
                book->CalcValue();

                if (reward / 2 < book->worth && book->worth < reward * 5 / 4) {
                    temp_candidates.push_back(book);
                } else {
                    delete book;
                }
            }
        }
        PickOneRandom(temp_candidates, result_items);
    }

    // --- Phase 7: Stat potions ---
    if ((player->main_unit->experience > 18000000 && reward >= 1000000) || player->gm_level > 50) {
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
        // skip_potion_reward hook (5660C8)
        if (!tangar_quests::SkipPotionReward()) {
#else
        {
#endif
        bool is_fighter = (player->main_unit->unit_attrs & Unit::ATTR_MAGE) == 0;
        bool is_female = (player->main_unit->typeId == unit_type::hero_fighter_female || player->main_unit->typeId == unit_type::hero_mage_female);

        uint8_t max_body, max_reaction, max_mind, max_spirit;

#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
        // set_*_max_parameters_taking_potion hooks (566149/56617A/5661B6/
        // 5661EA): the stat-potion caps come from config
        const MainCharacterParameters& caps = is_fighter
            ? (is_female ? g_Director->config.WarriorFemaleMaxParameters : g_Director->config.WarriorMaleMaxParameters)
            : (is_female ? g_Director->config.MageFemaleMaxParameters : g_Director->config.MageMaleMaxParameters);
        max_body = caps.Body;
        max_reaction = caps.Reaction;
        max_mind = caps.Mind;
        max_spirit = caps.Spirit;
#else
        if (is_fighter && !is_female) {
            max_body = 52;
            max_reaction = 50;
            max_mind = 48;
            max_spirit = 46;
        } else if (is_fighter && is_female) {
            max_body = 50;
            max_reaction = 52;
            max_mind = 46;
            max_spirit = 48;
        } else if (!is_fighter && !is_female) {
            max_body = 48;
            max_reaction = 46;
            max_mind = 52;
            max_spirit = 50;
        } else { // !is_fighter && is_female
            max_body = 46;
            max_reaction = 48;
            max_mind = 50;
            max_spirit = 52;
        }
#endif

        // Note: vanilla logic used a retrying loop.
        std::vector<const char*> upgradable;
        upgradable.reserve(4);

        if (player->main_unit->body - player->main_unit->equipment_extra.body < max_body) {
            upgradable.push_back("Potion Body");
        }
        if (player->main_unit->mind - player->main_unit->equipment_extra.mind < max_mind) {
            upgradable.push_back("Potion Mind");
        }
        if (player->main_unit->spirit - player->main_unit->equipment_extra.spirit < max_spirit) {
            upgradable.push_back("Potion Spirit");
        }
        if (player->main_unit->reaction - player->main_unit->equipment_extra.reaction < max_reaction) {
            upgradable.push_back("Potion Reaction");
        }

        if (!upgradable.empty()) {
            const char* name = upgradable[Random0N(upgradable.size() - 1)];
            result_items.push_back(new Item(name));
        }
        }
    }

    // --- Phase 8: Gold ---
    {
        Item* gold = new Item();
        gold->item_id = ItemId::REWARD_GOLD;
        gold->count = reward / Inn::REWARD_GOLD_UNIT;
        result_items.push_back(gold);
    }

    // --- Phase 9: Experience ---
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    // skip_experience_reward hook (5666C1)
    if (!tangar_quests::SkipExperienceReward() && g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
#else
    if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
#endif
        Item* experience = new Item();
        experience->item_id = ItemId::REWARD_EXP;
        experience->count = reward / Inn::REWARD_GOLD_UNIT;
        result_items.push_back(experience);
    }

    // --- Phase 10: Mob reward ---
    if (player->unit_list->CountKillableMonsters() == 0) {
        int mob_idx = GetGameDataRes().GetRandomRecruitIndex(reward / 16);
        if (mob_idx != 0) {
            Item* mob = new Item();
            mob->item_id = ItemId::REWARD_ALLY;
            MonsterInfoData* data = GetGameDataRes().monsters[mob_idx].Values().data();
            mob->count = MonsterTypeFace::Make(data->type_id, data->face);
            result_items.push_back(mob);
        }
    }

    // --- Phase 11: Upgrade item ---
    {
        int high_skills = 0;
        for (int i = 1; i < 6; i++) {
            if (player->main_unit->hit_values.skill_levels[i] > 75) {
                high_skills++;
            }
        }

        if ((high_skills > 3 && reward >= 1000000) || player->gm_level > 50) {
            temp_candidates.clear();

            for (int slot = item_slot::weapon; slot < item_slot::count; slot++) {
                Item* equip;
                if (slot == item_slot::weapon) {
                    equip = player->main_unit->weapon;
                } else if (slot == item_slot::shield) {
                    equip = player->main_unit->shield;
                } else {
                    equip = player->main_unit->equipment[slot];
                }

                if (equip) {
                    equip->RecalcFromTemplate();
                }

#ifdef A2TANGAR_HAT
                // imp_UpgradeItem hook (5669A6): quest items (price 2) are
                // not upgradable at the inn
                if (!equip || equip->IsSimpleItem() != 0 || equip->magic_volume <= 0 || equip->worth == 2) {
#else
                if (!equip || equip->IsSimpleItem() != 0 || equip->magic_volume <= 0) {
#endif
                    continue;
                }

                // Get the first effect on the item.
                Effect* effect = nullptr;
                if (!equip->_effects.empty()) {
                    effect = equip->_effects.front();
                }
                if (!effect) {
                    continue;
                }

                int mana_cost = GetGameDataRes().magics[effect->effect_id].Values()[0].mana_cost;
                if (mana_cost > equip->magic_volume) {
                    continue;
                }

                uint32_t capacity = 0;
                int32_t effect_max = GetGameDataRes().magics[effect->effect_id].Values()[0].affect_max;
                int32_t diff = 0;

                switch (effect->effect_id) {
                    case modifier::body:
                    case modifier::mind:
                    case modifier::reaction:
                    case modifier::spirit:
                    case modifier::absorbtion:
                    case modifier::speed:
                    case modifier::rotationspeed:
                    case modifier::scanrange:
                        capacity = (effect->full_magic_value < effect_max) ? 1 : 0;
                        break;
                    case modifier::health:
                    case modifier::healthmax:
                    case modifier::mana:
                    case modifier::manamax:
                    case modifier::tohit:
                    case modifier::damagemin:
                    case modifier::defence:
                    case modifier::damage:
                        diff = effect_max - effect->full_magic_value;
                        capacity = (diff < 9) ? diff : 8;
                        break;
                    case modifier::healthregeneration:
                    case modifier::manaregeneration:
                        diff = effect_max - effect->full_magic_value;
                        capacity = (diff < 21) ? diff : 20;
                        break;
                    case modifier::protection0:
                    case modifier::protectionfire:
                    case modifier::protectionwater:
                    case modifier::protectionair:
                    case modifier::protectionearth:
                    case modifier::protectionastral:
                    case modifier::fighterskill0:
                    case modifier::skillblade:
                    case modifier::skillaxe:
                    case modifier::skillbludgeon:
                    case modifier::skillpike:
                    case modifier::skillshooting:
                    case modifier::mageskill0:
                    case modifier::skillfire:
                    case modifier::skillwater:
                    case modifier::skillair:
                    case modifier::skillearth:
                    case modifier::skillastral:
                        diff = effect_max - effect->full_magic_value;
                        capacity = (diff < 6) ? diff : 5;
                        break;
                    case modifier::castspell:
                        effect_max = 100;
                        diff = 100 - (int)effect->spell_value;
                        capacity = (diff < 9) ? diff : 8;
                        break;
                    case modifier::damagefire:
                    case modifier::damagewater:
                    case modifier::damageair:
                    case modifier::damageearth:
                    case modifier::damageastral:
                    case modifier::damagebonus:
                        diff = effect_max - effect->damage_min - effect->damage_spread;
                        capacity = (diff < 9) ? diff : 8;
                        break;
                }

                if (capacity == 0) {
                    continue;
                }

                uint32_t upgrade_points = reward * capacity / 8000000;
                if (upgrade_points == 0) {
                    upgrade_points = 1;
                }
                if (upgrade_points > capacity) {
                    upgrade_points = capacity;
                }
                if (upgrade_points * mana_cost > equip->magic_volume) {
                    upgrade_points = equip->magic_volume / mana_cost;
                }

                equip->upgraded_at_inn = 1;

                // Create a copy of the item.
                Item* copy;
                if (slot == item_slot::weapon) {
                    copy = new Weapon((Weapon*)equip);
                } else if (slot == item_slot::shield) {
                    copy = new Shield((Shield*)equip);
                } else {
                    copy = new Armor((Armor*)equip);
                }

                // Get the first effect on the copy.
                effect = copy->_effects.front();

                // Reduce magic volume by the cost and apply upgrade.
                copy->magic_volume = copy->magic_volume - mana_cost * upgrade_points;

                if (effect->effect_id == modifier::castspell) {
                    effect->spell_value = effect->spell_value + upgrade_points;
                } else if (effect->effect_id >= modifier::damagefire && effect->effect_id <= modifier::damagebonus) {
                    effect->damage_min = effect->damage_min + upgrade_points;
                } else {
                    effect->full_magic_value = effect->full_magic_value + upgrade_points;
                }

                temp_candidates.push_back(copy);
            }

            PickOneRandom(temp_candidates, result_items);
        }
    }

    // --- Phase 12: Create inventory and store reward ---
    Inventory* inv = new Inventory();
    for (int i = 0; i < IntSize(result_items); i++) {
        inv->PutItemIntoBagAtDefault(result_items[i]);
    }
    this->rewards_per_player[player->player_id] = inv;
}

// 567a25 (client: 53ddf5) - Find active quest for player at this inn.
Quest* Inn::FindActiveQuest(Player* player) {
    auto quest_it = g_Director->quest_map.quests_map.begin();
    while (quest_it != g_Director->quest_map.quests_map.end()) {
        uint32_t key;
        Quest* quest;
        auto _cur_quest_it = quest_it++; key = _cur_quest_it->first; quest = _cur_quest_it->second;
        if (quest && quest->quest_data.player_id == player->player_id && quest->quest_data.building_id == this->building_id && quest->quest_data.state == Quest::STATE_COMPLETED) {
            return quest;
        }
    }
    return nullptr;
}

// 560c67 (client: 539510)
void Inn::UpdateQuests(Unit* unit) {
    Player* player = unit->pOwner;
    this->DeleteCompletedQuests(player);
    Quest* quest = this->FindActiveQuest(player);
    if (quest == nullptr) {
        this->InnCreateQuests(player);
        g_Director->net_main.SendPlayerQuests(this->quest_map, player, 1);
    } else {
        this->InnReward(player);
        Inventory* inventory = nullptr;
        if (MapLookup(this->rewards_per_player, player->player_id, inventory)) {
            g_Director->net_main.SendShopTable(unit, inventory, player, ITEM_LIST_INN_REWARDS);
        }
    }
#ifndef A2CLIENT
    if (!ListContains(this->unit_list.unit_list, unit)) {
        this->unit_list.AddTail(unit);
    }
#else
    this->unit_list.AddTail(unit);
#endif
    if (g_Director->server->multiplayer != 0) {
        unit->RemoveFromMap();
    }
}

// 567c21 (client: 53dec1)
void Inn::DeleteCompletedQuests(Player* player) {
    std::vector<Quest*> failed;
    for (const auto& kv : g_Director->quest_map.quests_map) {
        Quest* quest = kv.second;
        if (quest && quest->quest_data.player_id == player->player_id && quest->quest_data.building_id == this->building_id && quest->quest_data.state == Quest::STATE_FAILED) {
            failed.push_back(quest);
        }
    }
    for (Quest* quest : failed) {
        g_Director->quest_map.UnregisterQuest(quest);
        delete quest;
    }
}

// RemoveUnit вЂ” Handle inn quest/reward interaction.
// Called when a humanoid finishes interacting with the inn.
// `id`: < 0x100 = reward item index, >= 0x100 = accepted quest's `quest_id`.
// 560dc2 (client: 5395df)
void Inn::RemoveUnit(Humanoid* humanoid, int32_t id) {
    // Look up the unit by the building id
    Unit* found = this->unit_list.FindById(humanoid->building_id);
    if (!found) {
        return;
    }

    // Find and remove humanoid from the inn's unit list
    {
        auto pos = this->unit_list.unit_list.begin();
        while (pos != this->unit_list.unit_list.end()) {
            auto cur_pos = pos;
            Unit* u = *pos++;
            if (u == (Unit*)humanoid) {
                this->unit_list.unit_list.erase(cur_pos);
                break;
            }
        }
    }

    // Notify if server field is set
    if (g_Director->server->multiplayer != 0) {
        humanoid->ReturnToMap();
    }

    // Special cancel sentinel?
    if (id == Inn::EXIT_CANCEL_QUEST) {
        int32_t result = g_Director->quest_map.OnEvent(Quest::EVENT_QUERY_PLAYER_INN_QUEST, humanoid->pOwner->player_id, this->building_id);
        g_Director->quest_map.OnEvent(Quest::EVENT_FORCE_FAIL, result, 0);
        return;
    }

    if (static_cast<uint32_t>(id) >= Inn::REWARD_SLOT_LIMIT) { // Accepting quest (or leaving with EXIT_LEAVE_NONE).
        int32_t player_id = humanoid->pOwner->player_id;

        // Look up QuestMap for this player
        QuestMap* qm = nullptr;
        if (MapLookup(this->quest_map_per_player, player_id, qm)) {
            this->quest_map = qm;

            // Look up quest by id in the quest map
            Quest* quest = nullptr;
            if (MapLookup(qm->quests_map, id, quest)) {
                this->active_quest = quest;

                // Process the quest
                qm->UnregisterQuest(this->active_quest);
                this->active_quest->quest_data.state = Quest::STATE_IN_WORK;
                g_Director->quest_map.RegisterQuest(this->active_quest);
                g_Director->net_main.SendPlayerQuests(&g_Director->quest_map, humanoid->pOwner, 0);
                g_Director->net_main.SendTeamNotify(QuestMap::FLAG_ACCEPTED, 0, humanoid->pOwner);

                int32_t kind = this->active_quest->Kind();
                switch (kind) {
                    case Quest::KIND_ESCORT: { // Escort
                        Unit* escort_unit = g_Director->server_units->FindById(this->active_quest->quest_data.obj);
                        if (escort_unit == nullptr || humanoid == nullptr) {
                            g_Director->quest_map.UnregisterQuest(this->active_quest);
                            delete this->active_quest;
                            this->active_quest = nullptr;
                        } else {
                            g_Director->server->object_lists->TransferUnitOwnership(escort_unit, humanoid->pOwner);
                        }
                        break;
                    }
                    case Quest::KIND_DELIVER_ITEM: { // DeliverItem
                        uint8_t subtype = this->active_quest->quest_data.obj;
                        Item* new_item = new Item(item_slot::magic_item, subtype);
                        humanoid->inventory->PutItemIntoBagAtDefault(new_item);
                        g_Director->net_main.SendUnitUpdate(humanoid, humanoid->pOwner, UNIT_UPD_INVENTORY_WEIGHT, EQUIP_SLOTS_ALL, 0, 0);
                        break;
                    }
                    case Quest::KIND_DELIVER_MAIL: { // DeliverMail
                        this->active_quest->progress = GetTicksMs();
                        break;
                    }
                    case Quest::KIND_INTERCEPT_UNIT: { // Intercept unit
                        uint16_t unit_id = this->active_quest->quest_data.obj;
                        Unit* target_unit = g_Director->server_units->FindById(unit_id);
                        if (target_unit == nullptr) {
                            g_Director->quest_map.UnregisterQuest(this->active_quest);
                            delete this->active_quest;
                            this->active_quest = nullptr;
                        } else {
                            target_unit->group->order_state->active = 1;
                            uint8_t y = this->position->GetY();
                            uint8_t x = this->position->GetX();
                            g_Director->world->GroupAttackMoveCommand(target_unit->group, x, y);
                        }
                        break;
                    }
                    case Quest::KIND_INTERCEPT_GROUP: { // Intercept group
                        auto ppos = g_Director->players->list.begin();
                        Player* pl = nullptr;
                        while (ppos != g_Director->players->list.end()) {
                            pl = *ppos++;
                            if (pl->is_ai) {
                                auto gpos = pl->group_list->groups.begin();
                                bool found_group = false;
                                while (gpos != pl->group_list->groups.end()) {
                                    Group* grp = *gpos++;
                                    if (grp->group_id == this->active_quest->quest_data.obj) {
                                        grp->order_state->active = 1;
                                        uint8_t y = this->position->GetY();
                                        uint8_t x = this->position->GetX();
                                        g_Director->world->GroupAttackMoveCommand(grp, x, y);
                                        pl = nullptr;
                                        found_group = true;
                                        break;
                                    }
                                }
                                if (found_group) {
                                    break;
                                }
                            }
                        }
                        break;
                    }
                }
            }
        }
    } else {
        // ---- Reward item path (id < 256) ----
        int32_t player_id = humanoid->pOwner->player_id;

        // Look up Inventory from rewards_per_player
        Inventory* item_list = nullptr;
        if (MapLookup(this->rewards_per_player, player_id, item_list)) {
            int32_t inv_count = IntSize(item_list->items);
            Item* item = item_list->TakeItemAt(id, 0xFFFF);
            if (item != nullptr) {
                uint16_t item_hash = item->item_id;
                if (item_hash == ItemId::REWARD_ALLY) {
                    // ---- Monster reward ----
                    MonsterTypeFace mob_reward((uint16_t)item->count);
                    int monster_index = GetGameDataRes().GetMonsterDataIndex(mob_reward.type_id, mob_reward.face);

                    Unit* new_unit = new Unit(GetGameDataRes().monsters[monster_index].name);

                    if (new_unit != nullptr) {
#ifdef A2TANGAR_HAT
                        // Cap only the recruited ally. Wild monsters of the same type keep their original resistances.
                        // Resistance cap by server: 10 on #1, 20 on #2, 30 on #3, 40 on #4, 50 on #5 and above.
                        const int server_id = g_Director->config.ServerID;
                        const uint8_t max_resist = (server_id >= EASY && server_id < HARD) ? server_id * 10 : 50;

                        // Slots 1-5 hold the five weapon types and five magic spheres.
                        auto& resists = new_unit->protections;
                        for (int i = 1; i <= 5; ++i) {
                            resists.weapon_protections[i] = std::min<uint8_t>(resists.weapon_protections[i], max_resist);
                            resists.magic_protections[i] = std::min<int16_t>(resists.magic_protections[i], max_resist);
                        }
#endif
                        uint8_t y = humanoid->position->GetY();
                        uint8_t x = humanoid->position->GetX();
                        int placed = new_unit->PlaceOnMap(x, y, 5);
                        if (placed != 0) {
                            g_Director->server_units->AddTailAllocId(new_unit);
                            new_unit->pOwner = humanoid->pOwner;
                            humanoid->pOwner->unit_list->AddTail(new_unit);

                            Group* new_group = new Group();
                            std::list<Group*>& grp_list = humanoid->pOwner->group_list->groups;
                            grp_list.push_back(new_group);

                            new_group->AddUnit(new_unit);
                            g_Director->world->ResetUnitToHold(new_unit);
                            g_Director->world->ProcessAnimateDeadGroup(new_group);
                            g_Director->net_main.SendUnitUpdate(new_unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
                        } else {
                            // Placement failed — clean up
                            delete new_unit;
                        }
                    }
                    delete item;
                } else if (item_hash == ItemId::REWARD_EXP) {
                    // ---- Experience reward ----
                    uint32_t base_exp = ((uint32_t)item->count) * Inn::REWARD_GOLD_UNIT;
                    int32_t carry = 0;
#ifdef A2TANGAR_HAT
                    // imp_Experience7 hook (5610DC): raise skill XP cap to MAX_SKILL.
                    int32_t max_skill_exp = ExperienceTable::GetExp(g_Director->config.max_skill);
#else
                    int32_t max_skill_exp = ExperienceTable::GetExp(100);
#endif

                    for (int32_t sphere = 1; sphere <= 5; sphere++) {
                        if (sphere == 5 || sphere == humanoid->main_sphere) {
                            carry += base_exp / 5;
                        } else {
                            carry = carry / 8 + base_exp / 40;
                        }

                        if (humanoid->experience_per_sphere[sphere - 1] >= max_skill_exp) {
                            // Already at max
                            humanoid->experience_per_sphere[sphere - 1] = max_skill_exp;
                        } else if (humanoid->experience_per_sphere[sphere - 1] + carry >= max_skill_exp) {
                            // Would exceed max вЂ” clamp
                            carry -= (max_skill_exp - humanoid->experience_per_sphere[sphere - 1]);
                            humanoid->experience_per_sphere[sphere - 1] = max_skill_exp;
                        } else {
                            // Add carry to this sphere
                            humanoid->experience_per_sphere[sphere - 1] += carry;
                            carry = 0;

                            int32_t new_level = ExperienceTable::GetLevel(humanoid->experience_per_sphere[sphere - 1]);
                            if (new_level > humanoid->base_hit_values.skill_levels[sphere]) {
                                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_SPHERE_LEVELUP, sphere, humanoid->pOwner);

                                int16_t clamped_level;
                                humanoid->base_hit_values.skill_levels[sphere] = new_level;
                                if (humanoid->base_hit_values.skill_levels[sphere] > 100) {
                                    clamped_level = 100;
                                } else {
                                    clamped_level = humanoid->base_hit_values.skill_levels[sphere];
                                }
                                humanoid->hit_values.skill_levels[sphere] = clamped_level + humanoid->equipment_extra.hit_values.skill_levels[sphere];
                            }
                        }
                    }

                    // Recalculate total experience
                    humanoid->experience = 0;
                    for (int32_t sphere = 1; sphere <= 5; sphere++) {
                        humanoid->experience += humanoid->experience_per_sphere[sphere - 1];
                    }
                    g_Director->net_main.SendUnitUpdate(humanoid, nullptr, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
                    delete item;
                } else if (item_hash == ItemId::REWARD_GOLD) {
                    // ---- Money reward ----
                    humanoid->pOwner->AddMoney(((uint32_t)item->count) * Inn::REWARD_GOLD_UNIT, 0);
                    delete item;
                } else {
                    // ---- Regular item ----
                    bool is_item_improvement = (id >= inv_count - 1);

                    if (!is_item_improvement) {
                        // Not last item --- just give it to the unit
                        item->TokenID = 1;
                        humanoid->inventory->PutItemIntoBagAtDefault(item);
                        g_Director->net_main.SendUnitUpdate(humanoid, nullptr, UNIT_UPD_INVENTORY_WEIGHT_SPEED, EQUIP_SLOTS_ALL, 0, 0);
                    } else {
                        // Last item --- try to equip it, so `equipped` would be the item that was on the player before.
                        Item* equipped = item->Equip(humanoid);
                        if (equipped == nullptr || equipped->upgraded_at_inn == 0) {
#ifdef A2TANGAR_HAT
                            // imp_inn_item_upgrade_failed hook (56154E): only
                            // the upgraded copy is deleted; the original is put
                            // back on (or the copy taken off when it is missing)
                            if (equipped != nullptr) {
                                equipped->Equip(humanoid);
                            } else {
                                item->Unequip(humanoid);
                            }
                            delete item;
#else
                            // Failed --- burn the item.
                            item->Unequip(humanoid);
                            delete item;
                            if (equipped != nullptr) {
                                delete equipped;
                            }
#endif
                            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_FLAGGED, humanoid->pOwner->player_id, humanoid->pOwner);
                        } else {
                            // Use succeeded --- clean up equipped placeholder
                            delete equipped;
                        }
                        g_Director->net_main.SendUnitUpdate(humanoid, nullptr, UNIT_UPD_EQUIP_WEIGHT_SPEED, EQUIP_SLOTS_ALL, 0, 0);
                    }
                }
            }

            // Clean up the rewards_per_player entry
            this->rewards_per_player.erase(player_id);

            // Delete all remaining items from the inventory
            while (!item_list->items.empty()) {
                Item* remaining = item_list->items.front();
                auto pos = ListFind(item_list->items, remaining);
                if (pos != item_list->items.end()) {
                    item_list->items.erase(pos);
                }
                delete remaining;
            }
            delete item_list;
        }

        // Find and clean up any pending quest for this player
        this->active_quest = this->FindActiveQuest(humanoid->pOwner);
        if (this->active_quest != nullptr) {
            g_Director->quest_map.UnregisterQuest(this->active_quest);
            delete this->active_quest;
        }
    }
}
