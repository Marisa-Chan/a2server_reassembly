#include "quest_glue.h"

#include "building.h"
#include "buildings_list.h"
#include "game_app.h"
#include "group.h"
#include "inventory.h"
#include "item.h"
#include "net.h"
#include "player.h"
#include "players_list.h"
#include "quest_map.h"
#include "server.h"
#include "unit.h"
#include "world.h"

// 5ba8e0 (client: 5885e0)
QuestInnGlue::QuestInnGlue(int32_t building_id, TokenPos* pos, World* world, int32_t max_dist) {
    this->building_id = building_id;
    this->position = pos;
    this->world = world;
    this->max_dist = max_dist;
}

// 5bb380 (client: 589080)
QuestInnGlue::~QuestInnGlue() {
}

// 55f589 (client: 5386f6)
void QuestInnGlue::ProcessQuests() {
    POSITION pos = this->map.GetStartPosition();
    while (pos != nullptr) {
        uint32_t key;
        Quest* quest;
        this->map.GetNextAssoc(pos, key, quest);
        this->current_quest_key = key;
        this->current_quest = quest;
        switch (quest->GetGlueEvent()) {
        case Quest::EVENT_UNIT_REACHED_INN:  this->ProcessEscortTarget(this->current_quest); break;
        case Quest::EVENT_ITEM_DELIVERED:    this->ProcessDeliverItem(this->current_quest); break;
        case Quest::EVENT_ZOMBIES_RAISED:    this->SpawnZombieMobs(this->current_quest); break;
        case Quest::EVENT_SKELETONS_RAISED:  this->SpawnSkeletonMobs(this->current_quest); break;
        case Quest::EVENT_GHOSTS_RAISED:     this->SpawnGhostMobs(this->current_quest); break;
        case Quest::EVENT_INTERCEPT_ESCAPED: this->ProcessInterceptGroup(this->current_quest); break;
        }
    }
}

// 5ba920 (client: 588620)
void QuestInnGlue::ProcessEscortTarget(Quest* quest) {
    int32_t inn_id = quest->GetGlueParam();
    if (quest->target_object == 0) {
        Unit* unit = this->world->map_stuff->all_units->FindById(inn_id);
        quest->target_object = unit;
    }
    Unit* unit = (Unit*)quest->target_object;
    if (unit == nullptr) {
        return;
    }
    uint16_t pos2 = this->position->GetYX();
    uint16_t pos1 = unit->position->GetYX();
    uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
    if (dist > this->max_dist) {
        return;
    }
    if (quest->Kind() == Quest::KIND_ESCORT) {
        Building* building = g_Server->object_lists->building_list->FindClosest(this->position);
        if (building != nullptr) {
            g_Server->object_lists->TransferUnitOwnership(unit, building->pOwner);
        }
    }
    this->quest_map->QueueEvent(Quest::EVENT_UNIT_REACHED_INN, inn_id, this->building_id << 16);
}

// 5baa38 (client: 588738)
void QuestInnGlue::ProcessDeliverItem(Quest* quest) {
    uint16_t item_type = (uint16_t)quest->GetGlueParam() | 0xE00;
    bool found = false;
    int32_t player_id = 0;
    for (POSITION pos = this->world->players_list->list.GetHeadPosition(); pos != nullptr;) {
        Player* player = this->world->players_list->list.GetNext(pos);
        if (player->is_ai != 0 || player->main_unit == nullptr) {
            continue;
        }
        uint16_t pos2 = this->position->GetYX();
        uint16_t pos1 = player->main_unit->position->GetYX();
        uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
        if (dist > this->max_dist) {
            continue;
        }
        if (!player->main_unit->inventory->FindItemById(item_type)) {
            continue;
        }
        found = true;
        Item* item = player->main_unit->inventory->TakeItemById(item_type);
        if (item != nullptr) {
            delete item;
        }
        g_NetStru1_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_INVENTORY_WEIGHT, EQUIP_SLOTS_ALL, 0, 0);
        player_id = (int32_t)player->player_id;
    }

    if (found) {
        int32_t item_id = quest->GetGlueParam();
        this->quest_map->QueueEvent(Quest::EVENT_ITEM_DELIVERED, item_id, (this->building_id << 16) | player_id);
    }
}

// 5babaa (client: 5888aa)
void QuestInnGlue::ProcessInterceptGroup(Quest* quest) {
    int32_t group_id = quest->GetGlueParam();
    bool found = false;
    if (quest->target_object == nullptr) {
        POSITION pos = this->world->players_list->list.GetHeadPosition();
        while (pos != nullptr && quest->target_object == nullptr) {
            Player* player = this->world->players_list->list.GetNext(pos);
            if (player->is_ai == 0) {
                continue;
            }

            POSITION gpos = player->group_list->groups.GetHeadPosition();
            while (gpos != nullptr) {
                Group* group = player->group_list->groups.GetNext(gpos);
                if (group->group_id == group_id) {
                    quest->target_object = group;
                    break;
                }
            }
        }
    }

    Group* group = (Group*)quest->target_object;
    if (group == nullptr) {
        return;
    }

    POSITION pos = group->unit_list.GetHeadPosition();
    while (pos != nullptr) {
        Unit* unit = group->unit_list.GetNext(pos);
        uint16_t pos2 = this->position->GetYX();
        uint16_t pos1 = unit->position->GetYX();
        uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
        if (dist <= this->max_dist) {
            found = true;
        }
    }

    if (found) {
        this->quest_map->QueueEvent(Quest::EVENT_INTERCEPT_ESCAPED, group_id, this->building_id << 16);
    }
}

// 5bacff (client: 5889ff)
void QuestInnGlue::SpawnZombieMobs(Quest* quest) {
    const uint16_t mob_type_id = 0x52; // F_Zombie.1

    int32_t player_id = quest->GetGlueParam() & 0xFFFF;
    int32_t count_needed = quest->GetGlueParam() >> 16;
    if (quest->target_object == nullptr) {
        quest->target_object = g_PlayersList->FindById(player_id);
    }

    Player* player = (Player*)quest->target_object;
    int32_t count = 0;
    int16_t hp_sum = 0;
    for (POSITION gpos = player->group_list->groups.GetHeadPosition(); gpos != nullptr;) {
        Group* group = player->group_list->groups.GetNext(gpos);
        for (POSITION upos = group->unit_list.GetHeadPosition(); upos != nullptr;) {
            Unit* unit = group->unit_list.GetNext(upos);
            if (unit->typeId != mob_type_id) {
                continue;
            }
            uint16_t pos2 = this->position->GetYX();
            uint16_t pos1 = unit->position->GetYX();
            uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
            if (dist > this->max_dist) {
                continue;
            }
            count++;
            hp_sum += unit->hp_max;
        }
    }

    if (count < count_needed) {
        return;
    }

    this->quest_map->QueueEvent(Quest::EVENT_ZOMBIES_RAISED, (hp_sum << 16) | count, (this->building_id << 16) | player_id);

    for (POSITION gpos = player->group_list->groups.GetHeadPosition(); gpos != nullptr;) {
        Group* group = player->group_list->groups.GetNext(gpos);
        for (POSITION upos = group->unit_list.GetHeadPosition(); upos != nullptr;) {
            Unit* unit = group->unit_list.GetNext(upos);
            if (unit->typeId != mob_type_id) {
                continue;
            }
            uint16_t pos2 = this->position->GetYX();
            uint16_t pos1 = unit->position->GetYX();
            uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
            if (dist <= this->max_dist) {
                unit->hp = -50;
            }
        }
    }
}

// 5baf04 (client: 588c04)
void QuestInnGlue::SpawnSkeletonMobs(Quest* quest) {
    const uint16_t mob_type_id = 0x59; // F_Skeleton.1
    
    int32_t player_id = quest->GetGlueParam() & 0xFFFF;
    int32_t count_needed = quest->GetGlueParam() >> 16;
    if (quest->target_object == nullptr) {
        quest->target_object = g_PlayersList->FindById(player_id);
    }

    Player* player = (Player*)quest->target_object;
    int32_t count = 0;
    int16_t hp_sum = 0;
    for (POSITION gpos = player->group_list->groups.GetHeadPosition(); gpos != nullptr;) {
        Group* group = player->group_list->groups.GetNext(gpos);
        for (POSITION upos = group->unit_list.GetHeadPosition(); upos != nullptr;) {
            Unit* unit = group->unit_list.GetNext(upos);
            if (unit->typeId != mob_type_id) {
                continue;
            }
            uint16_t pos2 = this->position->GetYX();
            uint16_t pos1 = unit->position->GetYX();
            uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
            if (dist > this->max_dist) {
                continue;
            }
            count++;
            hp_sum += unit->hp_max;
        }
    }

    if (count < count_needed) {
        return;
    }

    for (POSITION gpos = player->group_list->groups.GetHeadPosition(); gpos != nullptr;) {
        Group* group = player->group_list->groups.GetNext(gpos);
        for (POSITION upos = group->unit_list.GetHeadPosition(); upos != nullptr;) {
            Unit* unit = group->unit_list.GetNext(upos);
            if (unit->typeId != mob_type_id) {
                continue;
            }
            uint16_t pos2 = this->position->GetYX();
            uint16_t pos1 = unit->position->GetYX();
            uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
            if (dist <= this->max_dist) {
                unit->hp = -50;
            }
        }
    }
    this->quest_map->QueueEvent(Quest::EVENT_SKELETONS_RAISED, (hp_sum << 16) | count, (this->building_id << 16) | player_id);
}

// 5bb10a (client: 588e0a)
void QuestInnGlue::SpawnGhostMobs(Quest* quest) {
    const uint16_t mob_type_id = 0x45; // Ghost

    int32_t player_id = quest->GetGlueParam() & 0xFFFF;
    int32_t count_needed = quest->GetGlueParam() >> 16;
    if (quest->target_object == nullptr) {
        quest->target_object = g_PlayersList->FindById(player_id);
    }

    Player* player = (Player*)quest->target_object;
    int32_t count = 0;
    int16_t hp_sum = 0;
    for (POSITION gpos = player->group_list->groups.GetHeadPosition(); gpos != nullptr;) {
        Group* group = player->group_list->groups.GetNext(gpos);
        for (POSITION upos = group->unit_list.GetHeadPosition(); upos != nullptr;) {
            Unit* unit = group->unit_list.GetNext(upos);
            if (unit->typeId != mob_type_id) {
                continue;
            }
            uint16_t pos2 = this->position->GetYX();
            uint16_t pos1 = unit->position->GetYX();
            uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
            if (dist > this->max_dist) {
                continue;
            }
            count++;
            hp_sum += unit->hp_max;
        }
    }

    if (count < count_needed) {
        return;
    }

    for (POSITION gpos = player->group_list->groups.GetHeadPosition(); gpos != nullptr;) {
        Group* group = player->group_list->groups.GetNext(gpos);
        for (POSITION upos = group->unit_list.GetHeadPosition(); upos != nullptr;) {
            Unit* unit = group->unit_list.GetNext(upos);
            if (unit->typeId != mob_type_id) {
                continue;
            }
            uint16_t pos2 = this->position->GetYX();
            uint16_t pos1 = unit->position->GetYX();
            uint8_t dist = this->world->map_stuff->ChebyshevDistance(pos1, pos2);
            if (dist <= this->max_dist) {
                unit->hp = -50;
            }
        }
    }

    this->quest_map->QueueEvent(Quest::EVENT_GHOSTS_RAISED, (hp_sum << 16) | count, (this->building_id << 16) | player_id);
}

// 5bb310 (client: 589010)
uint8_t QuestInnGlue::GetX() {
    return this->position->GetX();
}

// 5bb32b (client: 58902b)
uint8_t QuestInnGlue::GetY() {
    return this->position->GetY();
}
