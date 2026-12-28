#include "shop_assortment.h"
#include "director.h"

#include <algorithm>
#include <cmath>

#include "constants.h"
#include "effect.h"
#include "game_app.h"
#include "inventory.h"
#include "item.h"
#include "server.h"
#include "table.h"
#include "patch/tangar_log.h"
#include "patch/config_new.h"
#include "patch/forbidden_items.h"

static const uint16_t warrior_spells[] = { spell::stone_curse, spell::drain_life };
static const uint16_t mage_spells[] = { spell::fire_arrow, spell::lightning, spell::prismatic_spray, spell::stone_curse, spell::drain_life, spell::ice_missile, spell::stone_missile };

// 54c6dd (client: 52f6d1)
void __cdecl StackItemInArray(std::vector<Item*>* arr, Item* item) {
    for (int32_t i = 0; i < IntSize(*arr); i++) {
        if (item->IsSimpleItem() != 0 && (*arr)[i]->IsSimilar(item)) {
            // Deviation from vanilla: cap the stack to 65535 items and carry the rest to a new stack.
            uint16_t leftover = MergeStackCount(&(*arr)[i]->count, item->count);
            if (leftover == 0) {
                delete item;
                return;
            }
            item->count = leftover;
        }
    }
    arr->push_back(item);
}

// 54c42a (client: 52f43e)
static int32_t __cdecl CompareItemsForSort(const void* a, const void* b) {
    Item* item_a = *(Item**)a;
    Item* item_b = *(Item**)b;

    int32_t warrior_a = 0;
    if (item_a->item_type == Item::WEAPON || item_a->item_type == Item::EQUIPMENT || item_a->item_type == ShopAssortment::ADD_SHIELD) {
        warrior_a = item_a->world_equip->Values()[0].suitable_for & equip_suitable::warrior;
    }

    // Deliberate deviation from the binary: its else branch for item b (54c4cd) stores 0 into
    // warrior_a instead of warrior_b and never initialises warrior_b, so every comparison whose
    // b is not equipment orders by an uninitialised stack value. This is the intended comparator.
    int32_t warrior_b = 0;
    if (item_b->item_type == Item::WEAPON || item_b->item_type == Item::EQUIPMENT || item_b->item_type == ShopAssortment::ADD_SHIELD) {
        warrior_b = item_b->world_equip->Values()[0].suitable_for & equip_suitable::warrior;
    }

    if (warrior_a < warrior_b) {
        return 1;
    }
    if (warrior_a > warrior_b) {
        return -1;
    }
    if ((uint16_t)item_a->itemDataID > (uint16_t)item_b->itemDataID) {
        return 1;
    }
    if ((uint16_t)item_a->itemDataID < (uint16_t)item_b->itemDataID) {
        return -1;
    }
    if (item_a->worth > item_b->worth) {
        return 1;
    }
    if (item_a->worth < item_b->worth) {
        return -1;
    }
    return 0;
}

// 54c556 (client: 52f566)
void __cdecl SortItems(std::vector<Item*>* arr) {
    qsort(arr->data(), IntSize(*arr), sizeof(Item*), CompareItemsForSort);
}

// 54f04f (client: 530e71)
Effect* __cdecl RollCastSpellEffect(int32_t is_warrior, int32_t magic_volume, int32_t budget, int32_t max_attempts) {
    Effect* effect = new Effect();
    effect->effect_id = modifier::castspell;

    int32_t attempts = 0;
    int32_t result = 0;

    while (attempts < max_attempts) {
        attempts++;
        if (is_warrior) {
            effect->spell_or_damage = warrior_spells[Random0N(1)];
        } else {
            effect->spell_or_damage = mage_spells[Random0N(6)];
        }
        result = effect->CalcEffectLevel(budget, magic_volume);
        if (result >= 0) {
            break;
        }
    }

    if (attempts >= max_attempts) {
        delete effect;
        return nullptr;
    }

    effect->RollStrength(result);
    return effect;
}

// 54a13b (client: 422960)
ShopAssortment::ShopAssortment() {
    this->min_cost = 0;
    this->max_cost = 0;
    this->Reset();
}

// 54a2dd (client: 422cd0)
ShopAssortment::~ShopAssortment() {
    this->ClearItems();
}

// 54ede9 (client: 530be6)
Effect* __cdecl RollItemEffect(int32_t is_warrior, int32_t item_type, int32_t sub_type, int32_t magic_volume, int32_t budget, int32_t exp, int32_t max_attempts) {
    if (budget <= 0 || magic_volume <= 0) {
        return nullptr;
    }

    int32_t column_index = sub_type - 1 + (1 - is_warrior) * 12;

    Effect* effect = new Effect();

    int32_t attempts = 0;
    int32_t found = -1;
    int32_t result = 0;

    while (attempts < max_attempts) {
        attempts++;

        int32_t last_index = IntSize(GetGameDataRes().magics) - 1;
        int32_t* last_slots = &GetGameDataRes().magics[last_index].Values()[0].in_warrior_weapon;
        int32_t total_weight = last_slots[column_index];

        int32_t roll = Random1N(total_weight);

        for (int32_t i = 1; i <= last_index; i++) {
            if (GetGameDataRes().magics[i].name.empty()) {
                continue;
            }

            int32_t* prev_slots = &GetGameDataRes().magics[i - 1].Values()[0].in_warrior_weapon;
            int32_t prev_weight = prev_slots[column_index];

            int32_t* curr_slots = &GetGameDataRes().magics[i].Values()[0].in_warrior_weapon;
            int32_t curr_weight = curr_slots[column_index];

            if (roll > prev_weight && roll <= curr_weight) {
                found = i;
                break;
            }
        }

        if (found != -1) {
            break;
        }
    }

    if (found != -1) {
        if (!is_warrior && item_type == Item::WEAPON) {
            found = modifier::castspell;
        }

        effect->effect_id = found;

        if (found == modifier::castspell) {
            if (is_warrior) {
                effect->spell_or_damage = warrior_spells[Random0N(1)];
            } else {
                effect->spell_or_damage = mage_spells[Random0N(6)];
            }
        }

        if (effect->effect_id == modifier::castspell) {
            if (is_warrior) {
                budget = exp * 10;
            } else {
                budget = exp * 100;
            }
        }

        result = effect->CalcEffectLevel(budget, magic_volume);
    }

    if (attempts == max_attempts || result == -1) {
        delete effect;
        return nullptr;
    }

    effect->RollStrength(result);
    return effect;
}

// 54bf6b (client: 52f209)
void ShopAssortment::GenerateAssortment(AssortGenParams* params) {
    this->ClearItems();
    this->min_cost = params->min_cost;
    this->max_cost = params->max_cost;
    this->flags = params->flags;
    if (this->flags.allow_warrior_weapons) {
        this->AddItemsFlags(&GetGameDataRes().weapons, (this->flags.raw & AssortFlags::EQUIP_TYPES_CLEAR_MASK) | AssortFlags::ALLOW_WARRIOR_WEAPONS);
    }
    if (this->flags.allow_mage_weapons) {
        this->AddItemsFlags(&GetGameDataRes().weapons, (this->flags.raw & AssortFlags::EQUIP_TYPES_CLEAR_MASK) | AssortFlags::ALLOW_MAGE_WEAPONS);
    }
    if (this->flags.allow_armors) {
        this->AddItemsFlags(&GetGameDataRes().armors, (this->flags.raw & AssortFlags::EQUIP_TYPES_CLEAR_MASK) | AssortFlags::ALLOW_ARMORS);
    }
    if (this->flags.allow_shields) {
        this->AddItemsFlags(&GetGameDataRes().shields, (this->flags.raw & AssortFlags::EQUIP_TYPES_CLEAR_MASK) | AssortFlags::ALLOW_SHIELDS);
    }
    if (this->flags.allow_consumables) {
        this->AddMagicItems(&GetGameDataRes().magic_items);
    }
}

// 54bc09 (client: 52f180) - ClearItemsArray: delete all items
void ShopAssortment::ClearItems() {
    for (auto* item : this->items) {
        delete item;
    }
    this->items.clear();
}

// 54c08a (client: 52f328) - reset fields
void ShopAssortment::Reset() {
    this->arr.resize(0x400);
    for (int32_t i = 0; i < IntSize(this->arr); i++) {
        double x = (3.2 / IntSize(this->arr)) * i + -1.6;
        this->arr[i] = 1.0 / std::exp(x * x);
    }
    this->edge_weight = 1.0 / std::exp(2.56);
}

// 54accb (client: 52e8ec) - AddItemsFlags
void ShopAssortment::AddItemsFlags(std::vector<WorldEquip>* items, AssortFlags flags) {
    uint32_t is_magic = flags.generate_magic;
    uint32_t material_flags = flags.material_mask;
    uint32_t shape_flags = flags.shape_mask;

    std::vector<uint32_t> shape_ids;
    std::vector<uint32_t> material_ids;

    int32_t index = 0;
    while (shape_flags != 0) {
        if ((shape_flags & 1) != 0) {
            shape_ids.push_back(index);
        }
        index++;
        shape_flags >>= 1;
    }

    index = 0;
    while (material_flags != 0) {
        if ((material_flags & 1) != 0) {
            material_ids.push_back(index);
        }
        index++;
        if (index == material::bone) {
            index++;
        }
        material_flags >>= 1;
    }

    for (int32_t i = 0; i < IntSize(shape_ids); i++) {
        for (int32_t j = 0; j < IntSize(material_ids); j++) {
            if (flags.allow_warrior_weapons) {
                this->AddItems(items, shape_ids[i], material_ids[j], ShopAssortment::ADD_WARRIOR_WEAPON, 0);
            }
            if (flags.allow_armors) {
                this->AddItems(items, shape_ids[i], material_ids[j], ShopAssortment::ADD_ARMOR, is_magic);
            }
            if (flags.allow_shields) {
                this->AddItems(items, shape_ids[i], material_ids[j], ShopAssortment::ADD_SHIELD, 0);
            }
            if (flags.allow_mage_weapons && is_magic) {
                this->AddItems(items, shape_ids[i], material_ids[j], ShopAssortment::ADD_MAGE_WEAPON, is_magic);
            }
        }
    }
}

// 54a420 (client: 52e4fd) - AddItems
void ShopAssortment::AddItems(std::vector<WorldEquip>* items, int32_t shape, int32_t mat, int32_t item_type, int32_t is_magic) {
    for (int32_t i = 1; i < IntSize(*items); i++) {
        if ((((*items)[i].shape_material_matrix[shape] >> mat) & 1) == 0) {
            continue;
        }

        double material_price = GetGameDataRes().materials[mat].data.price;
        double shape_price = GetGameDataRes().shapes[shape].data.price;

        int32_t cost = (int32_t)((*items)[i].Values()[0].price * material_price * shape_price);
        if ((cost < this->min_cost || cost > this->max_cost) && is_magic == 0) {
            continue;
        }

        Item* item = nullptr;
        switch (item_type) {
        case ShopAssortment::ADD_ARMOR:
            if ((shape != item_shape::common || mat != material::iron || i != 2) && (shape != item_shape::common || mat != material::bronze || i != 2) && (shape != item_shape::good || mat != material::gold || i != 6)) {
                item = new Armor(shape, mat, i);
            }
            break;
        case ShopAssortment::ADD_WARRIOR_WEAPON: {
                Weapon* weapon = new Weapon(shape, mat, i);
                if ((weapon->world_equip->Values()[0].suitable_for & equip_suitable::warrior) == 0) {
                    delete weapon;
                } else {
                    item = weapon;
                }
                break;
            }
        case ShopAssortment::ADD_SHIELD:
            item = new Shield(shape, mat, i);
            break;
        case ShopAssortment::ADD_MAGE_WEAPON: {
                Weapon* weapon = new Weapon(shape, mat, i);
                if ((weapon->world_equip->Values()[0].suitable_for & equip_suitable::warrior) != 0) {
                    delete weapon;
                } else {
                    item = weapon;
                }
                break;
            }
        }

        if (is_magic && item != nullptr && item->magic_volume < std::pow((double)this->min_cost, 0.4)) {
            delete item;
            item = nullptr;
        }

        if (item != nullptr) {
            int32_t size = IntSize(this->items);
            this->items.resize(size + 1);
            this->items[size] = item;
        }
    }
}

// 54af21 (client: 52eb53) - AddMagicItems
void ShopAssortment::AddMagicItems(std::vector<MagicItem>* items) {
    // First pass: spell books
    for (int32_t spell_id = 1; spell_id <= spell::max_spell_id; spell_id++) {
        if (spell_id == spell::acid_stream || spell_id == spell::darkness || spell_id == spell::light || spell_id == spell::curse || spell_id == spell::slow || spell_id == spell::heal) {
            continue;
        }

        Item* item = nullptr;
        if (spell_id >= spell::fire_arrow && spell_id <= spell::protection_from_fire) {
            item = new Item("Book Fire");
        } else if (spell_id >= spell::ice_missile && spell_id <= spell::protection_from_water) {
            item = new Item("Book Water");
        } else if (spell_id >= spell::lightning && spell_id <= spell::protection_from_air) {
            item = new Item("Book Air");
        } else if (spell_id >= spell::stone_missile && spell_id <= spell::protection_from_earth) {
            item = new Item("Book Earth");
        } else if (spell_id >= spell::bless && spell_id <= spell::shield) {
            item = new Item("Book Astral");
        }

        if (item == nullptr) {
            continue;
        }

        item->worth = GetGameDataRes().spells[spell_id].Values()[0].book_cost;
        if (item->worth < this->min_cost || item->worth > this->max_cost) {
            delete item;
            continue;
        }

        Effect* effect = new Effect();
        item->_effects.push_back(effect);
        effect->effect_id = modifier::teachspell;
        effect->spell_or_damage = (int16_t)spell_id;

        int32_t size = IntSize(this->items);
        this->items.resize(size + 1);
        this->items[size] = item;
    }

    // Second pass: scrolls and potions
    for (int32_t spell_id = 1; spell_id <= spell::max_spell_id; spell_id++) {
        Item* item = nullptr;
        if (Random1N(2) == 1) {
            item = new Item(item_slot::magic_item, (uint8_t)(spell_id + ItemId::SCROLL_OFFSET));
        } else {
            item = new Item(item_slot::magic_item, (uint8_t)(spell_id + ItemId::SUPERSCROLL_OFFSET));
        }
        item->CalcValue();

        if (item->worth < this->min_cost || item->worth > this->max_cost) {
            delete item;
            continue;
        }

        int32_t size = IntSize(this->items);
        this->items.resize(size + 1);
        this->items[size] = item;
    }
}

#ifdef A2TANGAR_HAT
static void AddStarterWeapons(std::vector<Item*>* item_array, int32_t max_same) {
    struct StarterWeapon {
        uint8_t material_id;
        uint8_t weapon_id;
        int32_t price; // 0 = take default price from data.bin
    };

    static const StarterWeapon starter_weapons[] = {
        { material::bronze, 2,  0  }, // Common Bronze Dagger
        { material::bronze, 6,  5 * 175 }, // Common Bronze Two Handed Sword
        { material::bronze, 8,  0  }, // Common Bronze Spiked Club
        { material::bronze, 12, 5 * 175 }, // Common Bronze War Hammer
        { material::bronze, 15, 0 }, // Common Bronze Pike
        { material::bronze, 18, 0 }, // Common Bronze Axe
        { material::bronze, 19, 5 * 195 }, // Common Bronze Two Handed Axe
        { material::wood,   20, 0 }, // Common Wood Short Bow
    };

    for (const StarterWeapon& entry : starter_weapons) {
        Weapon* weapon = new Weapon(item_shape::common, entry.material_id, entry.weapon_id);
        weapon->count = 1;
        if (entry.price > 0) {
            Effect* price_effect = new Effect();
            price_effect->effect_id = modifier::price;
            price_effect->full_magic_value = entry.price;
            weapon->_effects.push_back(price_effect);

            weapon->CalcValue();
        }
        StackItemInArray(item_array, weapon);
    }
}
#endif

// 54d423 (client: 52fc89)
Inventory* ShopAssortment::ArrangeShelfs(int32_t max_count, int32_t max_same, int32_t min_cost, int32_t max_cost, std::vector<Item*>* output) {
    std::vector<Item*> item_array;

#ifdef A2TANGAR_HAT
    const bool add_starter_weapons = (min_cost == 1 && this->flags.allow_warrior_weapons);
    if (this->items.empty() && !add_starter_weapons) {
        return nullptr;
    }
#else
    if (this->items.empty()) {
        return nullptr;
    }
#endif

    if (!this->items.empty() && this->flags.allow_consumables) {
        for (int32_t i = 0; i < IntSize(this->items); i++) {
            if (this->items[i]->item_type == Item::BOOK) {
                this->items[i]->count = 2;

                Item* item = this->items[i]->TakeOne();
                // imp_CheckItemExclusion hook (54DDBA): disabled item ids
                // never spawn in shops
                if (tangar_items::IsDisabled(item->item_id)) {
                    delete item;
                } else {
                    item_array.push_back(item);
                }
            }
        }

        if (g_Director->server_config.gameType != GAME_TYPE_ARENA) {
            Item* item;

            item = new Item("Potion Health Regeneration");
            item->count = Random1N(50) + 50;
            // imp_increase_potions_in_shops hook: scale the potion stack
            item->count = (int16_t)(item->count * g_Director->config.shop_potions_factor);
            item_array.push_back(item);

            item = new Item("Potion Medium Healing");
            item->count = Random1N(50) + 50;
            // imp_increase_potions_in_shops hook: scale the potion stack
            item->count = (int16_t)(item->count * g_Director->config.shop_potions_factor);
            item_array.push_back(item);

            item = new Item("Potion Big Healing");
            item->count = Random1N(50) + 50;
            // imp_increase_potions_in_shops hook: scale the potion stack
            item->count = (int16_t)(item->count * g_Director->config.shop_potions_factor);
            item_array.push_back(item);
        }

        Item* item;

        item = new Item("Potion Mana Regeneration");
        item->count = Random1N(50) + 50;
            // imp_increase_potions_in_shops hook: scale the potion stack
            item->count = (int16_t)(item->count * g_Director->config.shop_potions_factor);
        item_array.push_back(item);

        item = new Item("Potion Medium Mana");
        item->count = Random1N(50) + 50;
            // imp_increase_potions_in_shops hook: scale the potion stack
            item->count = (int16_t)(item->count * g_Director->config.shop_potions_factor);
        item_array.push_back(item);

        item = new Item("Potion Big Mana");
        item->count = Random1N(50) + 50;
            // imp_increase_potions_in_shops hook: scale the potion stack
            item->count = (int16_t)(item->count * g_Director->config.shop_potions_factor);
        item_array.push_back(item);
    }

#ifdef A2TANGAR_HAT
    if (add_starter_weapons) {
        AddStarterWeapons(&item_array, max_same);
    }
#endif

    if (max_count > 1000) {
        // imp_ShopError hook (54DBA1): log instead of a blocking message box
        Printf("Shop error: amount > 1000!");
    }

    if (!this->items.empty()) {
        int32_t retry_count = 0;
        for (int32_t i = 0; i < max_count && retry_count <= max_count * 10; i++) {
            int32_t attempts = 0;
            int32_t pick;
            do {
                attempts++;
                pick = Random0N(IntSize(this->items) - 1);
                if (this->items[pick]->item_type != Item::BOOK) {
                    break;
                }
            } while (attempts < 1000);

            if (attempts >= 1000) {
                break;
            }

            this->items[pick]->count = 2;
            Item* item = this->items[pick]->TakeOne();

            if (this->flags.generate_magic) {
                int32_t ok;
                if (this->flags.mixed_magic_50pct) {
                    if (Random0N(100) > 50) {
                        ok = this->AddMagicToItem(item);
                    } else {
                        ok = 1;
                    }
                } else {
                    ok = this->AddMagicToItem(item);
                }

                if (ok == 0 || item->worth < min_cost || item->worth > max_cost) {
                    i--;
                    retry_count++;
                    delete item;
                    continue;
                }
            }

            if (item->IsSimpleItem() != 0) {
                item->count = Random0N(max_same) + 1;
            } else {
                item->count = 1;
            }
            StackItemInArray(&item_array, item);
        }
    }

    SortItems(&item_array);

    if (output == nullptr) {
        Inventory* inv = new Inventory();
        for (int32_t i = 0; i < IntSize(item_array); i++) {
            inv->PutItemIntoBagAtDefault(item_array[i]);
        }
        return inv;
    }
    
    output->resize(IntSize(item_array));
    for (int32_t i = 0; i < IntSize(item_array); i++) {
        output->data()[i] = item_array[i];
    }
    return nullptr;
}

// 54ea76 (client: 53087f) - add magic to item
int32_t ShopAssortment::AddMagicToItem(Item* item) {
    int32_t is_warrior = (item->world_equip->Values()[0].suitable_for & equip_suitable::warrior) != 0;
    int32_t item_type = item->item_type;
    int32_t local_18 = item->item_id.slot;

    int32_t budget = this->max_cost * 2 - item->worth;

    if (!is_warrior && item->item_type == Item::WEAPON) {        
        int32_t cap = item->worth * 100;
        if (budget > cap) {
            budget = cap;
        }

        Effect* effect = RollCastSpellEffect(is_warrior, item->magic_volume, budget, 100);
        if (!effect) {
            return 0;
        }

        item->AddEffect(effect);
        item->CalcValue();
        return 1;
    }

    int32_t magic_volume = item->magic_volume;

    Effect* effect = RollItemEffect(is_warrior, item_type, local_18, magic_volume, budget, item->worth, 100);
    if (!effect) {
        return 0;
    }

    item->AddEffect(effect);
    item->CalcValue();

    if (effect->effect_id == modifier::castspell) {
        return 1;
    }

    // Second effect attempt (50% chance)
    budget = this->max_cost * 2 - item->worth;
    magic_volume = item->magic_volume - TotalEffectPrice(item);

    if (Random0N(100) < 50) {
        effect = RollItemEffect(is_warrior, item_type, local_18, magic_volume, budget, item->worth, 100);
        if (!effect) {
            return 1;
        }
        if (effect->effect_id == modifier::castspell) {
            delete effect;
            return 1;
        }
        item->AddEffect(effect);
        item->CalcValue();
    }

    // Third effect attempt (25% chance)
    budget = this->max_cost * 2 - item->worth;
    magic_volume = item->magic_volume - TotalEffectPrice(item);

    if (Random0N(100) < 25) {
        effect = RollItemEffect(is_warrior, item_type, local_18, magic_volume, budget, item->worth, 100);
        if (!effect) {
            return 1;
        }
        if (effect->effect_id == modifier::castspell) {
            delete effect;
            return 1;
        }
        item->AddEffect(effect);
        item->CalcValue();
    }

    item->magic_volume -= TotalEffectPrice(item);
    return 1;
}
