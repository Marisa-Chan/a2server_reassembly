#include <filesystem>
#include "players_list.h"
#include "player.h"

#include "building.h"
#include "buildings_list.h"
#include "effect.h"
#include "game_app.h"
#include "group.h"
#include "map_stuff.h"
#include "net.h"
#include "quest_map.h"
#include "sack.h"
#include "server.h"
#include "token.h"
#include "unit.h"
#include "unit_list.h"
#include "world.h"
#if !defined(A2CLIENT) || defined(A2TANGAR_HAT)
#include "patch/player_info.h"
#endif

// Clear any remaining pOwner references on dead corpses, pooled summons,
// active units, buildings, or sacks before freeing `player` (dead pets and
// mercenaries were already detached from player->unit_list when they died).
static void DetachPlayerOwnedTokens(Player* player) {
    auto clear_unit_owner = [player](UnitList* ul) {
        if (ul == nullptr) {
            return;
        }
        for (auto unit_it = ul->unit_list.begin(); unit_it != ul->unit_list.end();) {
            Unit* u = *unit_it++;
            if (u != nullptr && u->pOwner == player) {
                u->pOwner = nullptr;
            }
        }
    };
    clear_unit_owner(g_ServerUnits);
    clear_unit_owner(g_UnitPool);
    if (g_Server != nullptr && g_Server->object_lists != nullptr) {
        clear_unit_owner(g_Server->object_lists->units_list);
        if (g_Server->object_lists->building_list != nullptr) {
            for (auto building_it = g_Server->object_lists->building_list->begin(); building_it != g_Server->object_lists->building_list->end();) {
                Building* bld = *building_it++;
                if (bld != nullptr && bld->pOwner == player) {
                    bld->pOwner = nullptr;
                }
            }
        }
        if (g_Server->object_lists->sack_list != nullptr) {
            for (auto sack_it = g_Server->object_lists->sack_list->list.begin(); sack_it != g_Server->object_lists->sack_list->list.end();) {
                Sack* sack = *sack_it++;
                if (sack != nullptr && sack->pOwner == player) {
                    sack->pOwner = nullptr;
                }
            }
        }
    }
}


// 5357c6 (client: 520219) - AddTail: append player to list
void PlayersList::AddPlayer(Player* player) {
    // Build a bitmask of player_id values (1..31) already in use.
    uint32_t used_mask = 0;
    for (auto it = this->list.begin(); it != this->list.end();) {
        Player* other = *it++;
        if (other->player_id < 32) {
            used_mask |= 1 << (other->player_id - 1);
        }
    }

    // AI players start at 1, human players start at 16.
    int32_t new_id = 1;
    if (!player->is_ai && g_Server->multiplayer != 0 && player->name != "Self") {
        new_id = 16;
    }

    while (new_id < 32) {
        if ((used_mask & (1u << (new_id - 1))) == 0) {
            player->player_id = new_id;
            if (this->next_player_id <= new_id) {
                this->next_player_id = new_id + 1;
            }
            break;
        }
        new_id++;
    }

    if (player->is_ai) {
        player->vision_sharing_id = 0;
    } else {
        if (player->player_id == 0) {
            LogMessage("Warning - no more free scanMask bit's");
            player->player_id = this->next_player_id;
            this->next_player_id = this->next_player_id + 1;
        }
        player->vision_sharing_id = 1 << (player->player_id % 16);
        player->vision_sharing_mask = player->vision_sharing_id;
        if (player->player_id > 32) {
            LogMessage("Warning - player number overflow 32");
        }
    }

    this->list.push_back(player);

    if (g_World != nullptr) {
        g_World->diplomacy.RegisterPlayer(player);
    }
}

// Find player by numeric id.
// 535b50 (client: 520402) - find player by numeric id
Player* PlayersList::FindById(uint16_t player_id) {
    for (auto it = this->list.begin(); it != this->list.end(); ++it) {
        Player* player = *it;
        if (player->player_id == player_id) {
            return player;
        }
    }

    return nullptr;
}

// Find player by token id.
// 535c46 (client: 520449) - GetByTokenID
Player* PlayersList::FindByTokenId(int16_t token_id) {
    for (auto it = this->list.begin(); it != this->list.end(); ++it) {
        Player* player = *it;
        if (player->token_id == token_id) {
            return player;
        }
    }

    return nullptr;
}

// Reset all players' frags to 0.
// 536286 (client: none) - Reset all players' frags to 0
void PlayersList::ResetFrags() {
    for (auto it = this->list.begin(); it != this->list.end();) {
        Player* player = *it++;
        player->frags = 0;
    }
}

// Returns max player_id in list.
// 535f97 (client: 52052f) - returns max player_id in list
int32_t PlayersList::GetMaxPlayerId() {
    int32_t max_id = 0;
    for (auto it = this->list.begin(); it != this->list.end();) {
        Player* player = *it++;
        if (player->player_id > max_id) {
            max_id = player->player_id;
        }
    }
    return max_id;
}

// Find player by exact name match.
// 535d39 (client: 52048d) - find player by name (name compared against player->name)
Player* PlayersList::FindByName(std::string name) {
    for (auto it = this->list.begin(); it != this->list.end(); ++it) {
        Player* player = *it;
        if (player->name == name) {
            return player;
        }
    }

    return nullptr;
}

// 535e94 (client: none) - find player by HAT character id (hat_char_id1==a && hat_char_id2==b)
Player* PlayersList::FindByHatCharId(int32_t a, int32_t b) {
    for (auto it = this->list.begin(); it != this->list.end(); ++it) {
        Player* player = *it;
        if (player->hat_char_id1 == a && player->hat_char_id2 == b) {
            return player;
        }
    }

    return nullptr;
}

// 53618f (client: 5205cf) - I guess it counts current human players?
int PlayersList::CountHumanPlayers() {

    if (this->list.empty()) {
        return 0;
    }

    int count = 0;

    for (auto it = this->list.begin(); it != this->list.end();) {
        if ((*it++)->is_ai == 0) {
            count++;
        }
    }
    return count;
}

// 536092 (client: 52057e)
int PlayersList::CountCD() {
    int count = 0;

    for (auto pos = this->list.begin(); pos != this->list.end();) {
        if ((*pos++)->has_cd != 0) {
            count++;
        }
    }
    return count;
}

// 53636e (client: none) - checks if team play is already started
int PlayersList::AreTeamsStarted() {
    if (g_ServerConfig.gameType != GAME_TYPE_TEAMPLAY) {
        return 1;
    }

    int32_t has_players = 0;
    int32_t has_blue = 0;
    int32_t has_red = 0;

    for (auto it = this->list.begin(); it != this->list.end();) {
        Player* player = *it++;
        if (player->is_ai) {
            continue;
        }
        if (player->team_ready == 0) {
            return 0;
        }
        if (player->team == 0) {
            has_blue = 1;
        } else {
            has_red = 1;
        }
        has_players = 1;
    }

    return (has_players && has_blue && has_red) ? 1 : 0;
}

#ifndef A2CLIENT
// 534ddd (client: 51ff32)
void PlayersList::ProcessPlayerTimeouts() {
    auto pos = this->list.begin();
    Player* player = nullptr;

    if (pos != this->list.end()) {
        player = *pos++;
    }

    while (player != nullptr) {
        // Inactivity timer check.
        if (player->afk_expire_tick != 0) {
            uint32_t now = GetTickCount();
            if (now > player->afk_expire_tick) {
                // Timer expired.
                // part_of_camp hook (534E87): forced save upon AFK
                // deactivation ("autosave upon camping")
                g_Server->SaveCharacter(player->main_unit);
                player->Deactivate();
                player->drop_deadline_tick16--;
                player->afk_expire_tick = 0;
            } else if (now - player->afk_notify_tick >= 5000) {
                // Send countdown notification every 5 seconds.
                g_NetStru1_main.SendTeamNotify(0xE, (player->afk_expire_tick - now) / 1000, player);
                player->afk_notify_tick += 5000;
            }
        }

        // Decrement shout_cooldown if positive.
        if (player->shout_cooldown > 0) {
            player->shout_cooldown--;
        }

        // Check if player has timed out.
        if (0 < player->drop_deadline_tick16 && player->drop_deadline_tick16 < g_Server->tick16) {
            // part_of_disconnect hook (534F4C): always save the character on
            // the 5-minute disconnect timeout (anti-dupe); the vanilla save
            // below is skipped (the hook jumps past it).
            if (player->main_unit != nullptr) {
                g_Server->SaveCharacter(player->main_unit);
            }
            if (player->is_in_world != 0) {
                g_QuestMap.RemovePlayerQuests(player->player_id);

                // Remove all units from map and move to dead pool.
                std::list<Unit*>* unit_list = nullptr;
                if (player->unit_list != nullptr) {
                    unit_list = &player->unit_list->unit_list;
                }

                if (unit_list != nullptr) {
                    auto upos = unit_list->begin();
                    Unit* unit = nullptr;
                    if (upos != unit_list->end()) {
                        unit = *upos++;
                    }

                    while (unit != nullptr) {
                        MapStuff_Instance->AddUnitToMap(unit);

                        // Remove from global active unit list (g_ServerUnits).
                        auto found = ListFind(g_ServerUnits->unit_list, unit);
                        if (found != g_ServerUnits->unit_list.end()) {
                            g_ServerUnits->unit_list.erase(found);
                        }

                        unit->pOwner = nullptr;
                        unit->hp = -600;
                        unit->decay = Unit::DECAY_REMOVED;
                        unit->summon_id = 0;
                        unit->exec_state = Unit::EXEC_DEAD;
                        unit->order_state = Unit::ORDER_DEAD;
                        unit->enchantments = 0;
                        while (!unit->_effects.empty()) {
                            delete ListPopFront(unit->_effects);
                        }
                        if (unit->building_id != 0) {
                            BldIdSet_Unset(unit->building_id);
                            unit->building_id = 0;
                        }
                        if (!ListContains(g_UnitPool->unit_list, unit)) {
                            g_UnitPool->AddTail(unit);
                        }

                        // Advance to next unit.
                        if (upos != unit_list->end()) {
                            unit = *upos++;
                        } else {
                            unit = nullptr;
                        }
                    }
                }

                // Clear all groups.
                player->group_list->groups.clear();

                // Remove main_unit from server's units_list.
                if (player->main_unit != nullptr) {
                    UnitList* srv_units = g_Server->object_lists->units_list;
                    auto found = ListFind(srv_units->unit_list, player->main_unit);
                    if (found != srv_units->unit_list.end()) {
                        srv_units->unit_list.erase(found);
                        if (player->main_unit->building_id != 0) {
                            BldIdSet_Unset(player->main_unit->building_id);
                            player->main_unit->building_id = 0;
                        }
                        if (!ListContains(g_UnitPool->unit_list, player->main_unit)) {
                            g_UnitPool->AddTail(player->main_unit);
                        }
                    }
                }
            }

            // Team mode: handle rune holder leaving.
            if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
                int32_t opposite_team = 1 - player->team;
                int32_t rune_holder = g_Server->ctf_carrying[opposite_team];
                if (rune_holder == player->player_id) {
                    g_Server->UpdateQuestRune(opposite_team, 0);
                    g_NetStru1_main.SendTeamState(0);
                    g_NetStru1_main.SendTeamNotify(0x101 - player->team, 0, nullptr);
                }
            }

            // Add login to FileList if not already present.
            uint32_t already_in_list = 0;
            for (int32_t i = 0; i < static_cast<int32_t>(g_Server->FileList.size()); i++) {
                if (strcmp(g_Server->FileList[i].c_str(), player->login.c_str()) == 0) {
                    already_in_list = 1;
                }
            }
            if (!already_in_list) {
                VecSetAtGrow(g_Server->FileList, static_cast<int32_t>(g_Server->FileList.size()), player->login);
            }

            g_Server->HatKeepaliveTick();
            g_NetStru1_main.SendInfoPacket(PLAYER_LEFT, player->player_id, 0, nullptr);
            // imp_PIdel hook (535439): drop the per-player info, so no record keeps
            // a dangling Player* (ServerTic walks the records every tick).
            PI_Delete(player);
            LogMessage("Player " + player->name + " has left the game");

            // Decrement next_player_id if this was the last assigned.
            if (player->player_id == this->next_player_id - 1) {
                this->next_player_id--;
            }

            // Remove and delete player.
            auto found = ListFind(this->list, player);
            if (found != this->list.end()) {
                this->list.erase(found);
            }
            DetachPlayerOwnedTokens(player);
            delete player;

            g_Server->UpdateHatAnnounce();

            // Team mode: check if either team is now empty.
            if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
                int32_t team_counts[2] = {0, 0};
                for (auto pp = this->list.begin(); pp != this->list.end();) {
                    Player* p = *pp++;
                    if (!p->is_ai) {
                        team_counts[p->team]++;
                    }
                }

                if (team_counts[0] == 0) {
                    g_Server->SignalGameStart(3);
                } else if (team_counts[1] == 0) {
                    g_Server->SignalGameStart(4);
                }
            }
        }

        // Advance to next player.
        if (pos != this->list.end()) {
            player = *pos++;
        } else {
            player = nullptr;
        }
    }
}
#else
// 534ddd (client: 51ff32)
void PlayersList::ProcessPlayerTimeouts() {
    for (auto pos = list.begin(); pos != list.end(); ) {
        Player* player = *pos++;

        // Decrement shout_cooldown if positive.
        if (player->shout_cooldown > 0) {
            player->shout_cooldown--;
        }

        // Check if player has timed out.
        if (0 < player->drop_deadline_tick16 && player->drop_deadline_tick16 < g_Server->tick16) {
            if (player->is_in_world != 0) {
                // Tournament mode: save player's main unit.
                if (g_Server->multiplayer != 0 && player->main_unit != nullptr) {
                    g_Server->SaveCharacter(player->main_unit);
                }

                g_QuestMap.RemovePlayerQuests(player->player_id);

                for (auto upos = player->unit_list->unit_list.begin(); upos != player->unit_list->unit_list.end(); ) {
                    Unit* unit = *upos++;
                    MapStuff_Instance->AddUnitToMap(unit);

                    auto found_it = ListFind(g_ServerUnits->unit_list, unit);
                    if (found_it != g_ServerUnits->unit_list.end()) {
                        g_ServerUnits->unit_list.erase(found_it);
                    }

                    unit->pOwner = nullptr;
                    unit->hp = -600;
                    unit->decay = Unit::DECAY_REMOVED;
                    g_UnitPool->AddTail(unit);
                }

                // Clear all groups.
                player->group_list->groups.clear();
            }

            if (!player->login.empty()) {
                char buf[260];
                sprintf(buf, "%schr\\%s\\lockflag", g_ServerConfig.chr_base.c_str(), player->login.c_str());

                std::error_code ec;
                std::filesystem::remove(buf, ec);
            }

            g_NetStru1_main.SendInfoPacket(PLAYER_LEFT, player->player_id, 0, nullptr);

            LogMessage("Player " + player->name + " disconnected.");

            // Decrement next_player_id if this was the last assigned.
            if (player->player_id == this->next_player_id - 1) {
                this->next_player_id--;
            }

            // Remove and delete player.
            auto found = ListFind(this->list, player);
            if (found != this->list.end()) {
                this->list.erase(found);
            }
            DetachPlayerOwnedTokens(player);
            delete player;

            g_Server->UpdateHatAnnounce();
        }
    }
}
#endif

// 5b70f0 (client: 585150) - stub that calls the body at 5a0100
Player* PlayersList::GetHead() {
    if (this->list.empty()) {
        return nullptr;
    }
    return this->list.front();
}

// 5B7110. Avoid this O(N^2) crap, use normal iteration over `list`.
// 5b7110 (client: 547970) - Avoid this O(N^2) crap, use normal iteration over `list`.
Player* PlayersList::GetNext(Player* player) {
    auto it = ListFind(this->list, player);
    if (it == this->list.end()) {
        return nullptr;
    }
    ++it;
    if (it == this->list.end()) {
        return nullptr;
    }
    return *it;
}

// 534c02 (client: 51feea)
PlayersList::~PlayersList() {
    for (auto it = this->list.begin(); it != this->list.end();) {
        Player* pl = *it++;
        if (pl) {
            delete pl;
        }
    }
    this->list.clear();
}

// 55afb3 (client: 536e8d) - Serialize
void PlayersList::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->next_player_id;
    } else {
        ar >> this->next_player_id;
    }

    g_Server->saved_ptr_map[nullptr] = nullptr;

    if (ar.IsStoring()) {
        ar << static_cast<int32_t>(this->list.size());
        for (auto it = this->list.begin(); it != this->list.end();) {
            Player* player = *it++;
            ar.WriteObject(player);
        }
    } else {
        this->list.clear();
        int32_t count;
        ar >> count;
        for (int32_t i = 0; i < count; i++) {
            Player* player = nullptr;
            ar >> player;
            this->list.push_back(player);
        }
    }
}
