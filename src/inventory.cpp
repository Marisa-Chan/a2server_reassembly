#include "inventory.h"

// 551c0a (client: 5336d5)
Inventory::Inventory() {
    this->default_position = 0x7FFF;
    this->total_weight = 0;
}

// 551e55 (client: 533747)
Inventory::Inventory(const Inventory* src) {
    for (Item* item : src->items) {
        this->PutItemIntoBagAtDefault(item->Clone());
    }
    this->default_position = src->default_position;
    this->total_weight = src->total_weight;
}

// 551c7a (client: 5336ff)
Inventory::~Inventory() {
    for (auto* item : this->items) {
        delete item;
    }
    this->items.clear();
}

uint16_t MergeStackCount(uint16_t* count, uint16_t add) {
    uint32_t merged = static_cast<uint32_t>(*count) + add;
    if (merged <= 0xFFFFu) {
        *count = static_cast<uint16_t>(merged);
        return 0;
    }
    *count = 0xFFFF;
    return static_cast<uint16_t>(merged - 0xFFFFu);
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
        for (Item* existing : this->items) {
            if (existing->item_id == item->item_id && existing->IsSimpleItem() != 0) {
                // Deviation from vanilla: cap the stack to 65535 items and carry the rest to a new stack.
                uint16_t leftover = MergeStackCount(&existing->count, item->count);
                uint16_t moved = item->count - leftover;
                this->total_weight += item->weight * moved;
                if (moved != 0) {
                    existing->TokenID |= item->TokenID;
                }
                if (leftover == 0) {
                    delete item;
                    return;
                }
                item->count = leftover;
            }
        }
    }

    // Insert item at the specified position
    int32_t count = IntSize(this->items);
    if (pos >= count) {
        // Add at tail
        this->items.push_back(item);
    } else {
        // Insert at position
        auto insert_pos = this->items.begin();
        for (int32_t i = 0; i < pos && insert_pos != this->items.end(); i++) {
            ++insert_pos;
        }
        if (insert_pos != this->items.end()) {
            this->items.insert(insert_pos, item);
        } else {
            this->items.push_back(item);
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
        for (Item* existing : this->items) {
            if (existing->item_id == item->item_id && existing->IsSimpleItem() != 0 && existing->shelf_id == item->shelf_id) {
                uint16_t leftover = MergeStackCount(&existing->count, item->count);
                uint16_t moved = item->count - leftover;
                this->total_weight += item->weight * moved;
                if (moved != 0) {
                    existing->TokenID |= item->TokenID;
                }
                if (leftover == 0) {
                    delete item;
                    return;
                }
                item->count = leftover;
            }
        }
    }

    // Insert item at the specified position
    if (amount >= IntSize(this->items)) {
        // Add at tail
        this->items.push_back(item);
    } else {
        // Insert at position
        auto insert_pos = this->items.begin();
        for (int32_t i = 0; i < amount && insert_pos != this->items.end(); i++) {
            ++insert_pos;
        }
        if (insert_pos != this->items.end()) {
            this->items.insert(insert_pos, item);
        } else {
            this->items.push_front(item);
        }
    }

    // Update total weight
    this->total_weight += item->weight * item->count;
}

// 552a42 (client: 533b7d) - Transfer all items from src into this inventory
void Inventory::TransferFrom(Inventory* src) {
    if (!src) {
        return;
    }
    if (this->items.size() >= 0x400) {
        delete src;
        return;
    }

    while (true) {
        Item* next = src->PeekItemAt(0);
        if (next == nullptr) {
            break;
        }
        int32_t count = next->IsSimpleItem() ? 0xFFFF : 1;
        Item* item = src->TakeItemAt(0, count);
        if (!item) {
            break;
        }
        this->PutItemIntoBagAtDefault(item);
    }

    src->items.clear();
    delete src;
}

// 552b6b (client: 533c07) - Find item by item_id
Item* Inventory::FindItemById(uint16_t item_id) {
    for (Item* item : this->items) {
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

    ListRemoveFirst(this->items, item);

    this->total_weight -= item->weight * item->count;
    return item;
}

// split from 552e42 (client: 533cd8)
Item* Inventory::PeekItemAt(int32_t item_number, std::list<Item*>::iterator* out_pos) {
    if (item_number < 0 || item_number >= IntSize(this->items)) {
        return nullptr;
    }

    auto it = ListNth(this->items, item_number);
    if (it == this->items.end()) {
        return nullptr;
    }

    if (out_pos != nullptr) {
        *out_pos = it;
    }
    return *it;
}

// split from 552e42 (client: 533cd8)
Item* Inventory::TakeItemAtPos(std::list<Item*>::iterator it, int32_t count) {
    if (it == this->items.end()) {
        return nullptr;
    }
    // Patch-only hardening: the retail function has no test on count (552e42 tests only the
    // position), so count <= 0 takes the retail partial-take path.
    if (count <= 0) {
        return nullptr;
    }

    Item* item = *it;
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

    this->items.erase(it);
    this->total_weight -= item->weight * item->count;
    return item;
}

// 552e42 (client: 533cd8)
Item* Inventory::TakeItemAt(int32_t item_number, int32_t count) {
    auto it = this->items.end();
    if (this->PeekItemAt(item_number, &it) == nullptr) {
        return nullptr;
    }
    return this->TakeItemAtPos(it, count);
}

// 5530a2 (client: none) - Find item by name, returns nullptr if not found
Item* Inventory::FindItemByName(const char* name) {
    for (Item* item : this->items) {
        if (item->item_id.slot == item_slot::magic_item) {
            if (item->world_equip->name == name) {
                return item;
            }
        }
    }
    return nullptr;
}

// split from 55cce4 (client: 53776f) - Serialize items list
void Inventory::SerializeItems(BinaryArchive& ar) {
    uint32_t cnt;
    if (ar.IsStoring()) {
        cnt = static_cast<uint32_t>(this->items.size());
        ar.Write(&cnt, 4);

        for (Item* itm : this->items) {
            ar.WriteObject(itm);
        }
    } else {
        this->items.clear();
        ar.Read(&cnt, 4);
        for (uint32_t i = 0; i < cnt; i++) {
            Item* itm = (Item*)ar.ReadObject(SERIAL_CLASS(Item));
            this->items.push_back(itm);
        }
    }
}

// 55cce4 (client: 53776f) - Serialize
void Inventory::Serialize(BinaryArchive& ar) {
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
