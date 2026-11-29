#include "inventory.h"

// 551c0a (client: 5336d5)
Inventory::Inventory() {
    this->default_position = 0x7FFF;
    this->total_weight = 0;
}

// 551e55 (client: 533747)
Inventory::Inventory(const Inventory* src) {
    for (POSITION pos = src->items.GetHeadPosition(); pos != nullptr;) {
        Item* item = src->items.GetNext(pos);
        this->PutItemIntoBagAtDefault(item->Clone());
    }
    this->default_position = src->default_position;
    this->total_weight = src->total_weight;
}

// 551c7a (client: 5336ff)
Inventory::~Inventory() {
    for (POSITION pos = this->items.GetHeadPosition(); pos != nullptr;) {
        Item* item = this->items.GetNext(pos);
        delete item;
    }
    this->items.RemoveAll();
}

// 551fa3 (client: 5337e4)
void Inventory::PutItemIntoBagAtDefault(Item* item) {
    this->PutItemIntoBag(this->default_position, item);
}

// 551fc3 (client: 533804)
void Inventory::PutItemIntoBag(int32_t pos, Item* item) {
    if (!item) {
        return;
    }

    item->shelf_id = 0;

    // Check if item is stackable
    if (item->IsSimpleItem() != 0) {
        // Try to find an existing stackable item with the same item_id
        for (POSITION p = this->items.GetHeadPosition(); p != nullptr;) {
            Item* existing = this->items.GetNext(p);
            if (existing->item_id == item->item_id && existing->IsSimpleItem() != 0) {
                // Stack them together
                this->total_weight += item->weight * item->count;
                existing->count += item->count;
                existing->TokenID |= item->TokenID;
                delete item;
                return;
            }
        }
    }

    // Insert item at the specified position
    int32_t count = this->items.GetCount();
    if (pos >= count) {
        // Add at tail
        this->items.AddTail(item);
    } else {
        // Insert at position
        POSITION insert_pos = this->items.GetHeadPosition();
        for (int32_t i = 0; i < pos && insert_pos != nullptr; i++) {
            this->items.GetNext(insert_pos);
        }
        if (insert_pos != nullptr) {
            this->items.InsertBefore(insert_pos, item);
        } else {
            this->items.AddTail(item);
        }
    }

    // Update total weight
    this->total_weight += item->weight * item->count;
}

// 5524fa (client: 5339b8) - add item to inventory
void Inventory::AddItem(int32_t amount, Item* item) {
    if (!item) {
        return;
    }

    // Check if item is stackable
    if (item->IsSimpleItem() != 0) {
        // Try to find an existing stackable item with the same item_id and shelf id
        for (POSITION it = this->items.GetHeadPosition(); it != nullptr;) {
            Item* existing = this->items.GetNext(it);
            if (existing->item_id == item->item_id && existing->IsSimpleItem() != 0 && existing->shelf_id == item->shelf_id) {
                // Stack them together
                this->total_weight += item->weight * item->count;
                existing->count += item->count;
                existing->TokenID |= item->TokenID;
                delete item;
                return;
            }
        }
    }

    // Insert item at the specified position
    if (amount >= this->items.GetCount()) {
        // Add at tail
        this->items.AddTail(item);
    } else {
        // Insert at position
        POSITION insert_pos = this->items.GetHeadPosition();
        for (int32_t i = 0; i < amount; i++) {
            this->items.GetNext(insert_pos);
        }
        if (insert_pos != nullptr) {
            this->items.InsertBefore(insert_pos, item);
        } else {
            this->items.AddHead(item);
        }
    }

    // Update total weight
    this->total_weight += item->weight * item->count;
}

// 552a42 (client: 533b7d) - Transfer all items from src into this inventory
void Inventory::TransferFrom(Inventory* src) {
    if (!src || this->items.GetCount() >= 0x400) {
        return;
    }

    while (true) {
        Item* item = src->TakeItemAt(0, 1);
        if (!item) {
            break;
        }
        this->PutItemIntoBagAtDefault(item);
    }

    src->items.RemoveAll();
    src->~Inventory();
    delete src;
}

// 552b6b (client: 533c07) - Find item by item_id
Item* Inventory::FindItemById(uint16_t item_id) {
    for (POSITION pos = this->items.GetHeadPosition(); pos != nullptr;) {
        Item* item = this->items.GetNext(pos);
        if (item->item_id == item_id) {
            return item;
        }
    }
    return nullptr;
}

// 552c37 (client: 533c61) - Remove and return item matching item_id from inventory
Item* Inventory::TakeItemById(uint16_t item_id) {
    Item* item = this->FindItemById(item_id);
    if (!item) {
        return nullptr;
    }

    if (item->count > 1) {
        Item* taken = item->TakeOne();
        this->total_weight -= taken->weight * taken->count;
        return taken;
    }

    POSITION pos = this->items.Find(item);
    if (pos != nullptr) {
        this->items.RemoveAt(pos);
    }

    this->total_weight -= item->weight * item->count;
    return item;
}

// split from 552e42 (client: 533cd8)
Item* Inventory::PeekItemAt(int32_t item_number, POSITION* out_pos) {
    if (item_number < 0 || item_number >= this->items.GetCount()) {
        return nullptr;
    }

    POSITION it = this->items.FindIndex(item_number);
    if (it == nullptr) {
        return nullptr;
    }

    if (out_pos != nullptr) {
        *out_pos = it;
    }
    return this->items.GetAt(it);
}

// split from 552e42 (client: 533cd8)
Item* Inventory::TakeItemAtPos(POSITION it, int32_t count) {
    if (it == nullptr) {
        return nullptr;
    }
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH) || defined(A2TANGAR_HAT)
    // Patch-only hardening: the retail function has no test on count (552e42 tests only the
    // position), so count <= 0 takes the retail partial-take path.
    if (count <= 0) {
        return nullptr;
    }
#endif

    Item* item = this->items.GetAt(it);
    if (item == nullptr) {
        return nullptr;
    }

    if (item->count > count) {
        item->count -= (count - 1);
        Item* taken = item->TakeOne();
        taken->count = count;
        this->total_weight -= taken->weight * taken->count;
        return taken;
    }

    this->items.RemoveAt(it);
    this->total_weight -= item->weight * item->count;
    return item;
}

// 552e42 (client: 533cd8)
Item* Inventory::TakeItemAt(int32_t item_number, int32_t count) {
    POSITION it = nullptr;
    if (this->PeekItemAt(item_number, &it) == nullptr) {
        return nullptr;
    }
    return this->TakeItemAtPos(it, count);
}

// 5530a2 (client: none) - Find item by name, returns nullptr if not found
Item* Inventory::FindItemByName(const char* name) {
    for (POSITION pos = this->items.GetHeadPosition(); pos != nullptr;) {
        Item* item = this->items.GetNext(pos);
        if (item->item_id.slot == item_slot::magic_item) {
            if (item->world_equip->name == name) {
                return item;
            }
        }
    }
    return nullptr;
}

// split from 55cce4 (client: 53776f) - Serialize items list
void Inventory::SerializeItems(CArchive& ar) {
    uint32_t cnt;
    if (ar.IsStoring()) {
        cnt = this->items.GetCount();
        ar.Write(&cnt, 4);

        for (POSITION pos = this->items.GetHeadPosition(); pos != nullptr;) {
            Item* itm = this->items.GetNext(pos);
            ar.WriteObject(itm);
        }
    } else {
        this->items.RemoveAll();
        ar.Read(&cnt, 4);
        for (int i = 0; i < cnt; i++) {
            Item* itm = (Item*)ar.ReadObject(RUNTIME_CLASS(Item));
            this->items.AddTail(itm);
        }
    }
}

// 55cce4 (client: 53776f) - Serialize
void Inventory::Serialize(CArchive& ar) {
    this->SerializeItems(ar);

    if (ar.IsStoring()) {
        // Write default_position and total_weight
        ar << this->default_position;
        ar << this->total_weight;
    } else {
        // Read default_position and total_weight
        ar >> this->default_position;
        ar >> this->total_weight;
    }
}
