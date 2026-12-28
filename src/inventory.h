#ifndef INVENTORY_H
#define INVENTORY_H

#include <cstdint>

#include "core/list_util.h"
#include "item.h"

// Merges `add` items into a stack `count`. Item counts are 16-bit in Item, in
// saves and on the wire, so a stack holds at most 0xFFFF units. Returns the
// number of items that did not fit.
uint16_t MergeStackCount(uint16_t* count, uint16_t add);

struct Inventory {
public:
    Inventory(); // 551c0a (client: 5336d5)
    Inventory(const Inventory* src); // 551e55 (client: 533747)
    ~Inventory(); // 551c7a (client: 5336ff)

public:
    void PutItemIntoBagAtDefault(Item *item); // 551fa3 (client: 5337e4)
    void PutItemIntoBag(int32_t pos, Item *item); // 551fc3 (client: 533804)
    Item* PeekItemAt(int32_t item_number, std::list<Item*>::iterator* out_pos = nullptr); // split from 552e42 (client: 533cd8)
    Item* TakeItemAtPos(std::list<Item*>::iterator it, int32_t count = 1); // split from 552e42 (client: 533cd8)
    Item* TakeItemAt(int32_t item_number, int32_t count); // 552e42 (client: 533cd8)
    void AddItem(int32_t amount, Item* item); // 5524fa (client: 5339b8) - add item to inventory
    void TransferFrom(Inventory* src); // 552a42 (client: 533b7d) - Transfer all items from src into this inventory
    Item* FindItemById(uint16_t item_id); // 552b6b (client: 533c07) - Find item by item_id
    Item* TakeItemById(uint16_t item_id); // 552c37 (client: 533c61) - Remove and return item matching item_id from inventory
    Item* FindItemByName(const char* name); // 5530a2 (client: none) - Find item by name, returns nullptr if not found
    void Serialize(BinaryArchive& ar); // 55cce4 (client: 53776f) - Serialize

    void SerializeItems(BinaryArchive& ar); // split from 55cce4 (client: 53776f) - Serialize items list

public:
    std::list<Item*> items;
    int32_t default_position;
    uint32_t total_weight;
};



#endif
