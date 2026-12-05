#include "group.h"
#include "unit.h"
#include "game_app.h"
#include "server.h"
#include "util.h"
#include <cstring>

// 5A4F6E - GroupOrderState constructor
// 5a4f6e (client: 5730de)
GroupOrderState::GroupOrderState() {
    // Clear the entire structure to zeroes.
    memset(this, 0, sizeof(GroupOrderState));
    
    // Set specific fields (most are already 0 from memset).
    this->presence_detected = 1;
    
    this->list = new std::list<uint16_t>();
}

// 5a500c (client: 57317c)
GroupOrderState::~GroupOrderState() {
    if (this->list) {
        delete this->list;
    }
}

// 5b0429 (client: 57e599)
void GroupOrderState::Serialize(BinaryArchive& ar) {
    if (ar.IsLoading()) {
        ar.Read(this, 0x50);
        this->list = new std::list<uint16_t>();

        SerializePodList(ar, *this->list);
    } else {
        ar.Write(this, 0x50);

        SerializePodList(ar, *this->list);
    }
}


// 554D9E - Group constructor
// 554d9e (client: 534b65) - Constructor
Group::Group() {
    this->saved_ptr = 0;
    this->owner = nullptr;
    this->has_quest_kill = 0;
    this->has_quest_intercept = 0;
    
    this->order_state = new GroupOrderState();
}

// 554eea (client: 534c21)
Group::~Group() {
    while (!this->unit_list.empty()) {
        Unit* unit = ListPopFront(this->unit_list);
        if (unit) {
            delete unit;
        }
    }

    if (this->order_state) {
        delete this->order_state;
    }
}


// 55c94d (client: 537654)
void Group::Serialize(BinaryArchive& ar) {
    SerializePodList(ar, this->saved_positions);
    this->order_state->Serialize(ar);

    if (ar.IsLoading()) {
        this->unit_list.clear();
        uint32_t tmp;
        ar >> tmp;

        for (uint32_t i = 0; i < tmp; i++) {
            Unit* unit;
            ar >> unit;
            this->AddUnit(unit);
        }

        ar >> this->group_id;

        ar >> tmp;
        if (!MapLookup(g_Server->saved_ptr_map, (void *)tmp, *(void**)&this->saved_ptr)) {
            this->saved_ptr = 0;
        }

        ar >> tmp;
        if (!MapLookup(g_Server->saved_ptr_map, (void*)tmp, *(void**)&this->owner)) {
            this->owner = nullptr;
        }
    } else {
        ar << (uint32_t)static_cast<int32_t>(this->unit_list.size());

        for (auto pos = this->unit_list.begin(); pos != this->unit_list.end();) {
            Unit* obj = *pos++;
            ar << obj;
        }

        ar << this->group_id;

        ar << (uint32_t)this->saved_ptr;
        ar << (uint32_t)this->owner;
    }
}


// 5552e6 (client: 534cf4) - Remove unit from group
void Group::RemoveUnit(Unit* unit) {
    auto pos = ListFind(this->unit_list, unit);
    if (pos != this->unit_list.end()) {
        this->unit_list.erase(pos);
    }

    unit->group = nullptr;
}

// 555176 (client: 534cae) - Add unit to group
void Group::AddUnit(Unit* unit) {
    if (unit->group) {
        unit->group->RemoveUnit(unit);
    }

    this->unit_list.push_back(unit);

    unit->group = this;
    this->owner = unit->pOwner;
}


// 599f00 (client: 569210) - Avoid it, use `unit_list.front()` instead.
Unit* Group::GetHeadUnit() {
    if (this->unit_list.empty()) {
        return nullptr;
    }
    return this->unit_list.front();
}


// 599f20 (client: 547970) - Avoid it, use `unit_list.GetNext()` instead (this method is O(N) for no reason).
Unit* Group::GetNextUnit(Unit* unit) {
    auto it = ListFind(this->unit_list, unit);
    if (it == this->unit_list.end()) {
        return nullptr;
    }
    ++it;
    if (it == this->unit_list.end()) {
        return nullptr;
    }
    return *it;
}





// 5555f2 (client: 534d7b)
GroupList::GroupList() {
}

// 555874 (client: 534e74)
GroupList::~GroupList() {
    while (static_cast<int32_t>(this->groups.size())) {
        Group* grp = ListPopFront(this->groups);
        delete grp;
    }
}

// 55564e (client: 534d91)
Group* GroupList::AllocGroup() {
    
    auto pos = this->groups.begin();
    while (pos != this->groups.end()) {
        auto curpos = pos; //save current position for RemoveAt
        Group* grp = *pos++; //get data and iterate to next

        if (grp && static_cast<int32_t>(grp->unit_list.size()) == 0) {
            this->groups.erase(curpos);
            delete grp;
        }
    }

    //VERY STRANGE LOGIC
    return new Group();
}




// 558be1 (client: 536115)
void GroupList::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        int32_t count = static_cast<int32_t>(this->groups.size());
        ar.Write(&count, sizeof(count));
        for (auto pos = this->groups.begin(); pos != this->groups.end();) {
            Group* grp = *pos++;
            grp->Serialize(ar);
        }
    } else {
        int32_t count;
        ar.Read(&count, sizeof(count));
        for (int32_t i = 0; i < count; ++i) {
            Group* grp = new Group();
            grp->Serialize(ar);
            this->groups.push_back(grp);
        }
    }
}

Group group_instantiation_check;
