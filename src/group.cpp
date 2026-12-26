#include "group.h"
#include "director.h"
#include "unit.h"
#include "game_app.h"
#include "server.h"
#include "util.h"
#include <cstddef>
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
    static_assert(offsetof(GroupOrderState, active) + sizeof(GroupOrderState::active) == 0x4C,
                  "GroupOrderState POD prefix must be 0x4C bytes");
    if (ar.IsLoading()) {
        delete this->list;
        this->list = nullptr;
        ar.Read(this, 0x4C);
        uint32_t ignored_list_ptr = 0;
        ar >> ignored_list_ptr;
        this->list = new std::list<uint16_t>();

        SerializePodList(ar, *this->list);
    } else {
        ar.Write(this, 0x4C);
        uint32_t list_ptr_placeholder = 0;
        ar << list_ptr_placeholder;

        SerializePodList(ar, *this->list);
    }
}


// 554D9E - Group constructor
// 554d9e (client: 534b65) - Constructor
Group::Group() {
    this->saved_ptr = nullptr;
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
        void* resolved_saved = nullptr;
        if (g_Director->server->TryResolveLoadedPtr(tmp, resolved_saved)) {
            this->saved_ptr = resolved_saved;
        } else {
            this->saved_ptr = nullptr;
        }

        ar >> tmp;
        Player* resolved_owner = nullptr;
        if (g_Director->server->TryResolveLoadedPtr(tmp, resolved_owner)) {
            this->owner = resolved_owner;
        } else {
            this->owner = nullptr;
        }
    } else {
        ar << (uint32_t)IntSize(this->unit_list);

        for (Unit* obj : this->unit_list) {
            ar << obj;
        }

        ar << this->group_id;

        ar << g_Director->server->GetSavePtrId(this->saved_ptr);
        ar << g_Director->server->GetSavePtrId(this->owner);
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
    while (IntSize(this->groups)) {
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

        if (grp && grp->unit_list.empty()) {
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
        int32_t count = IntSize(this->groups);
        ar.Write(&count, sizeof(count));
        for (Group* grp : this->groups) {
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
