#include "quest_map.h"

#include "game_app.h"
#include "quest.h"
#include "quest_glue.h"

// 55d579 (client: 537b72)
QuestMap::QuestMap() {
    this->quest = nullptr;
    this->glue = nullptr;
    this->building_id = 0;
}

// 55d915 (client: 537c83)
QuestMap::~QuestMap() {
    this->Reset();
}

void QuestMap::Reset() {
    for (const auto& kv : this->quests_map) {
        delete kv.second;
    }
    this->quests_map.clear();

    this->DeleteGlues();

    auto sub_pos = this->substructs.begin();
    while (sub_pos != this->substructs.end()) {
        DeferredQuestEvent* sub = *sub_pos++;
        delete sub;
    }
    this->substructs.clear();
    this->flags.clear();

    this->quest = nullptr;
    this->glue = nullptr;
    this->building_id = 0;
}

// 55de84 (client: 537e01)
void QuestMap::ProcessQueuedEvents() {
    while (!this->substructs.empty()) {
        DeferredQuestEvent* sub = ListPopFront(this->substructs);
        if (this->substructs.empty()) {
            this->substructs.clear();
        }
        this->OnEvent(sub->event_type, sub->param_a, sub->param_b);
        delete sub;
    }
}

// 55e00c (client: 537e5f)
void QuestMap::ProcessDeferredEvents() {
    this->ProcessInnGlues();
    this->ProcessQueuedEvents();
}

// 55e027 (client: 537e7a)
void QuestMap::ProcessInnGlues() {
    for (const auto& kv : this->glues_map) {
        this->building_id = kv.first;
        this->glue = kv.second;
        kv.second->ProcessQuests();
    }
}

// 55d6f7 (client: 537bfe) - Reset quest state
void QuestMap::DeleteGlues() {
    for (const auto& kv : this->glues_map) {
        delete kv.second;
    }
    this->glues_map.clear();
}

// 55dd10 (client: 537dbb) - Fire a quest event
void QuestMap::QueueEvent(int32_t event_type, int32_t a, int32_t b) {
    DeferredQuestEvent* sub = new DeferredQuestEvent;
    sub->event_type = event_type;
    sub->param_a = a;
    sub->param_b = b;
    this->substructs.push_back(sub);
}

// 55e24a (client: 537f4f)
void QuestMap::RegisterQuest(Quest* quest) {
    auto existing = this->quests_map.find(quest->quest_data.quest_id);
    if (existing != this->quests_map.end() && existing->second != quest) {
        Quest* old_quest = existing->second;
        this->UnregisterQuest(old_quest);
        delete old_quest;
    }
    this->quests_map[quest->quest_data.quest_id] = quest;
    quest->quest_map = this;

    if (quest->quest_data.landmark_id != 0) {
        QuestInnGlue* glue = nullptr;
        if (MapLookup(this->glues_map, quest->quest_data.landmark_id, glue)) {
            this->glue = glue;
            glue->map[quest->quest_data.quest_id] = quest;
        }
    }
}

// 55e5fb (client: 537fba) - Remove quest from quest map flags
void QuestMap::UnregisterQuest(Quest* quest) {
    this->flags[quest->quest_data.player_id] |= QuestMap::FLAG_UNREGISTERED;
    this->quests_map.erase(quest->quest_data.quest_id);
    quest->quest_map = nullptr;

    if (quest->quest_data.landmark_id != 0) {
        QuestInnGlue* glue = nullptr;
        if (MapLookup(this->glues_map, quest->quest_data.landmark_id, glue)) {
            this->glue = glue;
            glue->map.erase(quest->quest_data.quest_id);
            if (glue->map.empty()) {
                glue->map.clear();
            }
        }
    }
}

// 55ea81 (client: 53805d) - Add QuestInnGlue to quest map
void QuestMap::AddInnGlue(QuestInnGlue* glue) {
    auto existing = this->glues_map.find(glue->building_id);
    if (existing != this->glues_map.end() && existing->second != glue) {
        delete existing->second;
    }
    this->glues_map[glue->building_id] = glue;
    glue->quest_map = this;
}

// 55ecfe (client: 538089)
void QuestMap::RemovePlayerQuests(int32_t player_id) {
    std::vector<std::pair<uint32_t, Quest*>> to_remove;
    for (const auto& kv : this->quests_map) {
        if (player_id == 0 || kv.second->quest_data.player_id == player_id) {
            to_remove.push_back(kv);
        }
    }
    for (const auto& kv : to_remove) {
        this->building_id = kv.first;
        this->quest = kv.second;
        this->UnregisterQuest(kv.second);
        delete kv.second;
    }
}

// 55e129 (client: 537ed5)
int32_t QuestMap::OnEvent(int32_t event_type, int32_t a, int32_t b) {
    for (auto it = this->quests_map.begin(); it != this->quests_map.end(); ) {
        auto cur = it++;
        uint32_t quest_id = cur->first;
        Quest* quest = cur->second;

        if (quest != nullptr && quest->OnEvent(event_type, a, b) != 0) {
            return static_cast<int32_t>(quest_id);
        }
    }

    return 0;
}

// 55ee42 (client: 538128)
Quest* QuestMap::CreateQuest(int quest_kind) {
    switch (quest_kind) {
    case Quest::KIND_KILL_MOB:
        return new QuestKillMob();
    case Quest::KIND_KILL_N:
        return new QuestKillN();
    case Quest::KIND_KILL_GROUP:
        return new QuestKillGroup();
    case Quest::KIND_ESCORT:
        return new QuestEscort();
    case Quest::KIND_DELIVER_ITEM:
        return new QuestDeliverItem();
    case Quest::KIND_DELIVER_MAIL:
        return new QuestDeliverMail();
    case Quest::KIND_RAISE_ZOMBIES:
        return new QuestRaiseZombies();
    case Quest::KIND_RAISE_SKELETONS:
        return new QuestRaiseSkeletons();
    case Quest::KIND_RAISE_GHOSTS:
        return new QuestRaiseGhosts();
    case Quest::KIND_INTERCEPT_UNIT:
        return new QuestInterceptUnit();
    case Quest::KIND_INTERCEPT_GROUP:
        return new QuestInterceptGroup();
    case Quest::KIND_KILL_INN_DEFENDERS:
        return new QuestKillInnDefenders();
    default: // KIND_NONE and KIND_FIND_ITEM are covered here.
        return new Quest();
    }
}

// 55f441 (client: 53865b)
int32_t QuestMap::PickRandomOtherInn(int32_t building_id_) {
    if (IntSize(this->glues_map) < 2) {
        return 0;
    }

    do {
        int32_t skip = Random0N(IntSize(this->glues_map) - 1);
        auto it = this->glues_map.begin();
        for (int32_t i = 0; i < skip; ++i) {
            ++it;
        }

        this->building_id = it->first;
        this->glue = it->second;
    } while (this->building_id == building_id_);

    return this->building_id;
}

// 4a47a0 (client: 4a7e90)
int32_t QuestMap::FindQuest(uint32_t id, Quest** out) {
    return MapLookup(this->quests_map, id, *out);
}

