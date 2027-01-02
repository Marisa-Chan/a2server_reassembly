#include <stdio.h>
#include "director.h"
#include <algorithm>
#include <bitset>
#include <stdlib.h>
#include <cmath>

#include "unit.h"

#include "building.h"
#include "buildings_list.h"
#include "constants.h"
#include "effect.h"
#include "eye.h"
#include "game_app.h"
#include "inn.h"
#include "inventory.h"
#include "item.h"
#include "map_stuff.h"
#include "net.h"
#include "player.h"
#include "sack.h"
#include "server.h"
#include "shop.h"
#include "shop_assortment.h"
#include "spell.h"
#include "table.h"
#include "virtual_caster.h"
#include "world.h"

#ifdef A2CLIENT
#include "main_window.h"
#else
#include "patch/tangar_log.h"
#include "patch/flags.h"
#endif

#ifdef A2TANGAR_HAT
#include "patch/config_new.h"
#include "patch/tangar_log.h"
#include "patch/circle.h"
#include "patch/damage_filter.h"
#include "patch/partial_drop.h"
#include "patch/player_info.h"
#include "patch/solo.h"
#endif

#include "patch/damage_filter.h"
#include "patch/player_info.h"
#include "patch/tangar_log.h"
#include "core/time_util.h"

// 6cdb98
std::array<std::string, 10> MALE_HUMAN_NAMES = {"", "Biker", "Vasya", "Duke Killer", "Samuil", "Danath", "Legolas", "Fat Sam", "Ragnar", "Sir Gerald"};

// 6d0768
std::array<std::string, 7> FEMALE_HUMAN_NAMES = {"", "Lady Moro", "Reniesta", "Scilla", "Red Hat", "Alice", "Khisanth"};

// 52e9e3 (client: 51aea2)
EquipmentExtra::EquipmentExtra() = default;
// 52eaa3 (client: 51af62)
EquipmentExtra& EquipmentExtra::operator=(const EquipmentExtra&) = default;

// 52ec3d (client: 51b0f8)
void EquipmentExtra::Serialize(BinaryArchive& ar) {
#ifndef A2TANGAR_HAT
    static_assert(sizeof(EquipmentExtra) == 0x40, "Vanilla EquipmentExtra must be 0x40 bytes");
#endif
    if (ar.IsStoring()) {
        ar.Write(this, sizeof(EquipmentExtra));
    } else {
        ar.Read(this, sizeof(EquipmentExtra));
    }
}

// 52ea17 (client: 51aed6)
void EquipmentExtra::SetToUnit(Unit *unit) {
    unit->speed = this->speed;
    unit->carrying_body_100g = this->carrying_body_100g;
    unit->hp_max = this->hp_max;
    unit->mp_max = this->mp_max;
    unit->scan_range = this->scan_range;
    // 52ea83 copies the whole UnitToHit (copy constructor); operator= alone leaves
    // physical_damage_type alone.
    unit->hit_values = this->hit_values;
    unit->hit_values.physical_damage_type = this->hit_values.physical_damage_type;
    unit->protections = this->protections;
}

// 52eb64 (client: 51b023)
void EquipmentExtra::AddToUnit(Unit *unit) {
    unit->speed += this->speed;

    if (unit->speed < 6) {
        unit->speed = 6;
    }

    unit->carrying_body_100g += this->carrying_body_100g;
    unit->hp_max += this->hp_max;
    unit->mp_max += this->mp_max;
    unit->scan_range += this->scan_range;

    unit->protections += this->protections;

    unit->hit_values.AddHits(this->hit_values);
}




/***************   Unit   *******************/
// 528aef (client: 51781c)
Unit::Unit() {
    this->InitDefaults("");
    this->last_hit_by = nullptr;
    this->last_hit_spell_id = 0;
    this->queued_spell = nullptr;
}

// 528c97 (client: 517932)
Unit::Unit(const std::string &str) {
    this->InitDefaults(str);
    this->last_hit_by = nullptr;
    this->last_hit_spell_id = 0;
    this->queued_spell = nullptr;
}

// 528e24 (client: 517a2b)
Unit::Unit(const std::string &str, const TokenPos *pos)
    : Token(pos) {
    this->InitDefaults(str);
    this->last_hit_by = nullptr;
    this->last_hit_spell_id = 0;
    this->queued_spell = nullptr;
}

// 528fb7 (client: 517b28)
Unit::Unit(const TokenPos *pos)
    : Token(pos) {
    this->InitDefaults("");
    this->last_hit_by = nullptr;
    this->last_hit_spell_id = 0;
    this->queued_spell = nullptr;
}

// 529167 (client: 517c44)
Unit::Unit(const TokenPos *pos, Player *player)
    : Token(pos, player) {
    this->InitDefaults("");
    this->last_hit_by = nullptr;
    this->last_hit_spell_id = 0;
    this->queued_spell = nullptr;
}

// 52a330 (client: 51897e)
Unit::~Unit() {
    Unit::ReleaseObjects();
}


// Free functions called from ProcessEffects.
// Distance to target in sub-cells (1/256), adjusted for both units' sizes.
// 5364d5 (client: 52061a)
int16_t __cdecl CalcMeleeDist(Unit* self, Unit* target) {
    int32_t dx = abs(self->GetRightXx() - target->GetRightXx());
    int32_t dy = abs(self->GetBottomYy() - target->GetBottomYy());
    int32_t dist = (std::max)(dx, dy);
    dist -= (self->GetTokenSize() + target->GetTokenSize()) * 0x80 - 0x100;
    if (dist <= 0x180) {
        return 1;
    }
    return (dist + 0x40) >> 8;
}

// Attack a unit.
// 53685b (client: 520927)
void __cdecl ExecuteMeleeAttack(Unit* self, Unit* target) {
    if (target == nullptr || target->pOwner == nullptr || self == nullptr || self->pOwner == nullptr) {
        return;
    }
    if (self->hp <= 0) {
        return;
    }
    if (CalcMeleeDist(self, target) > self->max_range) {
        return;
    }

    // Melee humanoid fighters cannot hit flying targets.
    if (self->IsHumanoid() && (self->unit_attrs & Unit::ATTR_MAGE) == 0 && self->hit_values.physical_damage_type != weapon_attack::shooting && target->movement_type == 3) {
        return;
    }

    bool was_alive = target->hp > 0;
    int32_t damage = target->RollDamage(&self->hit_values, self);
    target->hp -= damage;

    // On a hit, non-mage units trigger the weapon's imbued spell.
    if (self->weapon != nullptr && self->weapon->imbued_spell != nullptr && (self->unit_attrs & Unit::ATTR_MAGE) == 0) {
        uint8_t spell_id = self->weapon->imbued_spell->spell_id;
        if ((damage > 0 && (target->hp > 0 || spell_id == spell::prismatic_spray)) || spell_id == spell::fire_ball) {
            self->casting_spell = self->weapon->imbued_spell;
            self->casting_item = self->weapon;
            if (spell_id == spell::prismatic_spray) {
                Effect* cast_effect = self->weapon->FindCastSpellEffect();
                uint32_t power = (cast_effect != nullptr) ? cast_effect->spell_value : 0;
                self->casting_spell->SetPower(power);
                self->casting_spell->ExecuteRaySpell(self, target);
            } else {
                self->casting_spell->ExecuteOnTarget(self, target);
                if (spell_id == spell::lightning) {
                    g_Director->net_main.SendSpellCastFromUnitPos(self, self->casting_spell, target, 13);
                }
            }
            self->casting_spell = nullptr;
            self->casting_item = nullptr;
        }
    }

    if (was_alive || target->hp > -10) {
        g_Director->net_main.SendLevelUp(target, damage);
    }

    if (damage > 0 && was_alive && target->hp > -10) {
        self->AwardDamageExperience(target, damage, 0);
    }
}

// Attack a building.
// WAT: in vanilla they're actually passing a `Unit*` and force-cast it to `Building*`.
// 536a62 (client: 520b16)
void __cdecl ExecuteRangedAttack(Unit* self, Unit* target) {
    if (target == nullptr || self == nullptr || self->hp <= 0 || self->pOwner == nullptr) {
        return;
    }
    if (CalcMeleeDist(self, target) > self->max_range) {
        return;
    }

    Building* building = (Building*)target;
    bool was_alive = building->hp > 0;
    int32_t damage = building->RollDamage(&self->hit_values, self);
    building->hp -= damage;

    if (was_alive || building->hp > -10) {
        g_Director->net_main.SendLevelUp(target, damage);
    }
}

// Clamps experience gain to the max gain for the given skill level.
// 530dcb (client: 51cb80)
uint32_t __cdecl ClampExperienceGain(uint32_t experience, int32_t skill_level) {
    int32_t max_gain = ExperienceTable::GetExp(skill_level + 1) - ExperienceTable::GetExp(skill_level);
    if (g_Director->server->multiplayer != 0) {
        max_gain /= 5;
    }
    if (max_gain < (int32_t)experience) {
        return max_gain;
    }
    return experience;
}

// Start attack.
// 536630 (client: 52076b)
void __cdecl CalcAttackCharge(Unit* self, Unit* target, int32_t* out_charge) {
    *out_charge = 0;
    if (target == nullptr || target->pOwner == nullptr || self == nullptr || self->pOwner == nullptr || self->hp <= 0) {
        return;
    }

    int16_t dist = CalcMeleeDist(self, target);
    if (self->HasEnchantment(spell::invisibility)) {
        // Attacker is invisible: reset its spell_value to 1 so the invisibility finishes.
        for (Effect* effect : self->_effects) {
            if (effect->itemDataID == spell::invisibility) {
                effect->spell_value = 1;
            }
        }
    }

    if (dist > 1) {
        *out_charge = (dist * 256 + 0x80) / 200;
    }

    g_Director->net_main.SendUnitTurn(self, target);
}

// Execute attack.
// 53678f (client: 52085b)
void __cdecl ExecuteAttack(Unit* self, Unit* target) {
    if (target == nullptr) {
        return;
    }
    if (target->IsUnit()) { // IsUnit
        ExecuteMeleeAttack(self, target);
        return;
    }
    if (target->IsBuilding()) { // IsBuilding
        ExecuteRangedAttack(self, target);
        return;
    }
    LogMessage(std::string("I don't know how to attack ") + target->GetRuntimeClass()->class_name);
}


// 5593b6 (client: 53633a)
void Unit::Serialize(BinaryArchive& ar) {
    Token::Serialize(ar);

    // Serialize effects.
    if (ar.IsStoring()) {
        ar << IntSize(this->_effects);
        for (Effect* effect : this->_effects) {
            ar.WriteObject(effect);
        }
    } else {
        this->_effects.clear();
        int32_t count;
        ar >> count;
        for (int32_t i = 0; i < count; i++) {
            Effect* effect = nullptr;
            ar >> effect;
            this->_effects.push_back(effect);
        }
    }

    SerializePodList(ar, this->coarse_path);
    SerializePodList(ar, this->local_path);

    this->hit_values.Serialize(ar);
    this->protections.Serialize(ar);
    this->base_hit_values.Serialize(ar);
    this->equipment_extra.Serialize(ar);

    this->eye->Serialize(ar);

    this->ai_state->Serialize(ar);

    if (ar.IsStoring()) {
        ar.Write(&this->token_size, 1);
        ar.Write(&this->movement_type, 1);
        ar.Write(&this->face, 1);
        ar.Write(&this->unit_attrs, 1);
        ar.Write(&this->order_state, 4);
        ar.Write(&this->exec_state, 4);
        ar.Write(&this->swing_phase, 4);
        ar.Write(&this->area_cast_x, 1);
        ar.Write(&this->area_cast_y, 1);
        ar.Write(&this->charge_countdown, 1);
        ar.WriteObject(this->weapon);
        ar.WriteObject(this->shield);
        ar << this->name;
        ar << this->body;
        ar << this->reaction;
        ar << this->mind;
        ar << this->spirit;
        ar << this->speed;
        ar << this->equipped_weight_100g;
        ar << this->carrying_weight_100g;
        ar << this->carrying_body_100g;
        ar << this->hp;
        ar << this->hp_max;
        ar << this->hp_regen;
        ar << this->mp;
        ar << this->mp_max;
        ar << this->mp_regen;
        ar << this->hp_regen_carry;
        ar << this->mp_regen_carry;
        ar << this->mana_threshold;
        ar << this->scan_range;
        ar << this->max_range;
        ar << this->experience;
        ar << this->charge;
        ar << this->relax;
        ar << this->attack_ready;
        ar << this->last_action_tick;
        ar << this->decay;
        UnitSaveFlags packed;
        packed.server_id = this->server_id;
        packed.ownership_changed = static_cast<uint8_t>(this->ownership_changed);
        packed.summoned = static_cast<uint8_t>(this->summoned);
        ar << packed.raw;
        ar << this->enchantments;
        ar.WriteObject(this->casting_item);
        if (this->inventory != nullptr) {
            ar << (uint8_t)1;
            this->inventory->Serialize(ar);
        } else {
            ar << (uint8_t)0;
        }
        if (this->spell_book != nullptr) {
            ar << (uint8_t)1;
            this->spell_book->Serialize(ar);
        } else {
            ar << (uint8_t)0;
        }
        ar << g_Director->server->GetSavePtrId(this->cast_target);
        ar << g_Director->server->GetSavePtrId(this->casting_spell);
        ar << g_Director->server->GetSavePtrId(this->queued_spell);
        ar << g_Director->server->GetSavePtrId(this->last_hit_by);
        ar.Write(&this->last_hit_spell_id, 1);
    } else {
        ar.Read(&this->token_size, 1);
        ar.Read(&this->movement_type, 1);
        ar.Read(&this->face, 1);
        ar.Read(&this->unit_attrs, 1);
        ar.Read(&this->order_state, 4);
        ar.Read(&this->exec_state, 4);
        ar.Read(&this->swing_phase, 4);
        ar.Read(&this->area_cast_x, 1);
        ar.Read(&this->area_cast_y, 1);
        ar.Read(&this->charge_countdown, 1);
        this->weapon = (Weapon*)ar.ReadObject(SERIAL_CLASS(Item));
        this->shield = (Shield*)ar.ReadObject(SERIAL_CLASS(Item));
        ar >> this->name;
        ar >> this->body;
        ar >> this->reaction;
        ar >> this->mind;
        ar >> this->spirit;
        ar >> this->speed;
        ar >> this->equipped_weight_100g;
        ar >> this->carrying_weight_100g;
        ar >> this->carrying_body_100g;
        ar >> this->hp;
        ar >> this->hp_max;
        ar >> this->hp_regen;
        ar >> this->mp;
        ar >> this->mp_max;
        ar.Read(&this->mp_regen, 2);
        ar >> this->hp_regen_carry;
        ar >> this->mp_regen_carry;
        ar.Read(&this->mana_threshold, 2);
        ar.Read(&this->scan_range, 2);
        ar >> this->max_range;
        ar.Read(&this->experience, 4);
        ar >> this->charge;
        ar >> this->relax;
        ar >> this->attack_ready;
        ar.Read(&this->last_action_tick, 4);
        ar >> this->decay;
        UnitSaveFlags packed;
        ar.Read(&packed.raw, 4);
        ar.Read(&this->enchantments, 4);
        this->casting_item = (Item*)ar.ReadObject(SERIAL_CLASS(Item));
        uint8_t has_inventory;
        ar >> has_inventory;
        if (has_inventory) {
            this->inventory->Serialize(ar);
        }
        uint8_t has_spell_book;
        ar >> has_spell_book;
        if (has_spell_book) {
            this->spell_book = new SpellBook();
            this->spell_book->Serialize(ar);
        }
        uint32_t ptr_id = 0;
        ar >> ptr_id;
        this->cast_target = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar >> ptr_id;
        this->casting_spell = Server::SavedKeyToPtr<Spell>(ptr_id);
        ar >> ptr_id;
        this->queued_spell = Server::SavedKeyToPtr<Spell>(ptr_id);
        ar >> ptr_id;
        this->last_hit_by = Server::SavedKeyToPtr<Unit>(ptr_id);
        ar.Read(&this->last_hit_spell_id, 1);
        this->server_id = packed.server_id;
        this->ownership_changed = packed.ownership_changed != 0 ? 1 : 0;
        this->summoned = packed.summoned != 0 ? 1 : 0;
        if (!this->IsHumanoid()) {
            this->monster_info = &GetGameDataRes().monsters[this->itemDataID];
        } else {
            this->monster_info = nullptr;
        }
    }
}


// 55a9c5 (client: 536c19)
void Unit::FixupPointers() {
    Token::FixupPointers();

    Unit* remapped_unit = nullptr;
    Spell* remapped_spell = nullptr;
    Building* remapped_building = nullptr;

    if (g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->cast_target), remapped_unit)) {
        this->cast_target = remapped_unit;
    } else {
        this->cast_target = nullptr;
    }

    if (g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->casting_spell), remapped_spell)) {
        this->casting_spell = remapped_spell;
    } else {
        this->casting_spell = nullptr;
    }

    if (g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->queued_spell), remapped_spell)) {
        this->queued_spell = remapped_spell;
    } else {
        this->queued_spell = nullptr;
    }

    uintptr_t casting_item_raw = reinterpret_cast<uintptr_t>(this->casting_item);
    Item* remapped_item = nullptr;
    if (casting_item_raw <= UINT32_MAX &&
        g_Director->server->TryResolveLoadedPtr(static_cast<uint32_t>(casting_item_raw), remapped_item)) {
        this->casting_item = remapped_item;
    } else {
        if (this->casting_item != nullptr && this->casting_item->item_id.slot == item_slot::magic_item) {
            delete this->casting_item;
        }
        this->casting_item = nullptr;
    }

    if (g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->last_hit_by), remapped_unit)) {
        this->last_hit_by = remapped_unit;
    } else {
        this->last_hit_by = nullptr;
    }

    // UnitEye pointer fixup (5941C1)
    if (this->eye->target_unit != nullptr) {
        if (g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->eye->target_unit), remapped_unit)) {
            this->eye->target_unit = remapped_unit;
        }
    }

    // UnitAiState pointer fixups (5B2BC9)
    if (this->ai_state->attack_target != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->attack_target), remapped_unit)) {
        this->ai_state->attack_target = remapped_unit;
    }
    if (this->ai_state->follow_target != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->follow_target), remapped_unit)) {
        this->ai_state->follow_target = remapped_unit;
    }
    if (this->ai_state->approach_target != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->approach_target), remapped_unit)) {
        this->ai_state->approach_target = remapped_unit;
    }
    if (this->ai_state->auto_target != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->auto_target), remapped_unit)) {
        this->ai_state->auto_target = remapped_unit;
    }
    if (this->ai_state->cast_target != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->cast_target), remapped_unit)) {
        this->ai_state->cast_target = remapped_unit;
    }
    if (this->ai_state->spell != nullptr &&
        g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->spell), remapped_spell)) {
        this->ai_state->spell = remapped_spell;
    }
    if (this->ai_state->enter_building != nullptr) {
        if (g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->enter_building), remapped_building)) {
            this->ai_state->enter_building = remapped_building;
        }
    }
    if (this->ai_state->last_attacker != nullptr) {
        if (g_Director->server->TryResolveLoadedPtr(Server::PtrToSavedKey(this->ai_state->last_attacker), remapped_unit)) {
            this->ai_state->last_attacker = remapped_unit;
        } else {
            this->ai_state->last_attacker = nullptr;
        }
    }
}


// 52963b (client: 51807f)
void Unit::CopyFrom(Unit* unit) {
    // Copy Token base fields
    this->building_id = unit->building_id;
    this->TokenID = unit->TokenID;
    this->itemDataID = unit->itemDataID;
    this->typeId = unit->typeId;

    // Deep-copy Token::position
    if (this->position != nullptr) {
        delete this->position;
        this->position = nullptr;
    }
    if (unit->position != nullptr) {
        this->position = new TokenPos(*unit->position);
    }

    this->pOwner = unit->pOwner;
    this->sent_to_mask = 0;
    this->worth = unit->worth;

    while (!this->_effects.empty()) {
        Effect* e = ListPopFront(this->_effects);
        delete e;
    }

    // Copy Unit fields
    this->monster_info = unit->monster_info;
    this->last_hit_by = nullptr;
    this->queued_spell = nullptr;
    this->last_hit_spell_id = 0;
    this->token_size = unit->token_size;
    this->movement_type = unit->movement_type;
    this->face = unit->face;
    this->unit_attrs = unit->unit_attrs;
    this->order_state = unit->order_state;
    this->exec_state = unit->exec_state;
    this->swing_phase = unit->swing_phase;
    this->cast_target = nullptr;
    this->area_cast_x = 0;
    this->area_cast_y = 0;
    this->casting_spell = nullptr;
    this->casting_item = nullptr;
    this->DiscardPendingScroll(false);
    this->charge_countdown = unit->charge_countdown;
    this->group = nullptr;

    // Deep-copy weapon
    if (this->weapon != nullptr) {
        delete this->weapon;
        this->weapon = nullptr;
    }
    if (unit->weapon != nullptr) {
        this->weapon = new Weapon(unit->weapon);
    }

    // Deep-copy shield
    if (this->shield != nullptr) {
        delete this->shield;
        this->shield = nullptr;
    }
    if (unit->shield != nullptr) {
        this->shield = new Shield(unit->shield);
    }

    // Deep-copy inventory
    if (this->inventory != nullptr) {
        delete this->inventory;
        this->inventory = nullptr;
    }
    if (unit->inventory != nullptr) {
        this->inventory = new Inventory(unit->inventory);
    }

    this->name = unit->name;
    this->body = unit->body;
    this->reaction = unit->reaction;
    this->mind = unit->mind;
    this->spirit = unit->spirit;
    this->speed = unit->speed;
    this->equipped_weight_100g = unit->equipped_weight_100g;
    this->carrying_weight_100g = unit->carrying_weight_100g;
    this->carrying_body_100g = unit->carrying_body_100g;
    this->hp = unit->hp;
    this->hp_max = unit->hp_max;
    this->hp_regen = unit->hp_regen;
    this->mp = unit->mp;
    this->mp_max = unit->mp_max;
    this->mp_regen = unit->mp_regen;
    this->mana_threshold = unit->mana_threshold;
    this->hp_regen_carry = unit->hp_regen_carry;
    this->mp_regen_carry = unit->mp_regen_carry;
    this->scan_range = unit->scan_range;
    this->hit_values = unit->hit_values;
    this->protections = unit->protections;
    this->equipment_extra = unit->equipment_extra;
    this->base_hit_values = unit->base_hit_values;
    this->max_range = unit->max_range;
    this->experience = unit->experience;
    this->charge = unit->charge;
    this->relax = unit->relax;
    this->attack_ready = unit->attack_ready;
    this->last_action_tick = unit->last_action_tick;
    this->decay = unit->decay;
    this->enchantments = 0;
    this->summon_id = this->summon_id;
    this->server_id = unit->server_id;
    this->item_op_dirty_flags = 0;
    memset(this->pending_update_mask, 0, sizeof(this->pending_update_mask));

    // Replace eye and ai_state with fresh instances.
    delete this->eye;
    this->eye = new UnitEye();
#ifdef A2TANGAR_HAT
    if (unit->eye != nullptr) {
        this->eye->rotation_speed = unit->eye->rotation_speed;
    }
#endif
    delete this->ai_state;
    this->ai_state = new UnitAiState();
    this->eye->SetPathMaskByMovement(this);

    // Clear list1 and list2
    this->coarse_path.clear();
    this->local_path.clear();

    // Deep-copy token_pos (create new empty if source has one)
    if (this->token_pos != nullptr) {
        delete this->token_pos;
        this->token_pos = nullptr;
    }
    if (unit->token_pos != nullptr) {
        this->token_pos = new TokenPos();
    }

    this->quest_kill_mark = unit->quest_kill_mark;
    this->quest_escort_mark = unit->quest_escort_mark;
    this->quest_intercept_mark = unit->quest_intercept_mark;
    this->ownership_changed = unit->ownership_changed;
}


// 52bad9 (client: 51985d)
void Unit::RegenTick() {
    if (this->exec_state == EXEC_DEAD) {
        return;
    }

    if (this->hp < 0) {
        // Fallen or dead unit: decrement HP periodically.
        if (g_Director->server->tick16 % 4 == 0) {
            this->hp -= 1;
            g_Director->net_main.SendUnitUpdate(this, this->pOwner, UNIT_UPD_HP, EQUIP_SLOTS_ALL, 0, 0);
        }
    } else if (this->hp > 0) {
        // Alive unit: HP and MP regeneration
        int32_t regen_mult = 1;

        // Higher regen for units "at rest".
        if (this->GetTicksSinceAction() > 80) {
            regen_mult = 3;
        }

        // HP regeneration
        if (this->hp < this->hp_max && this->hp_regen != 0) {
            if (g_Director->server->tick16 % 4 == this->building_id % 4) {
                int32_t hp_accum = this->hp * 100 + this->hp_regen_carry;
                hp_accum += (this->hp_max * 2 * (this->equipment_extra.hp_regen + 100) * regen_mult) / this->hp_regen;
                this->hp_regen_carry = hp_accum % 100;
                this->hp = hp_accum / 100;
                if (this->hp > this->hp_max) {
                    this->hp = this->hp_max;
                }
                g_Director->net_main.SendUnitUpdate(this, nullptr, UNIT_UPD_HP, EQUIP_SLOTS_ALL, 0, 0);
            }
        }

        // MP regeneration
        if (this->mp < this->mp_max) {
            if (this->mp_regen == 0) {
                this->mp_max = 0;
                this->mp = 0;
            } else {
                int32_t mp_accum = this->mp * 100 + this->mp_regen_carry;
                mp_accum += (this->mp_max * (this->equipment_extra.mp_regen + 100) * regen_mult) / this->mp_regen;
                this->mp_regen_carry = mp_accum % 100;
                this->mp = mp_accum / 100;
                if (this->mp > this->mp_max) {
                    this->mp = this->mp_max;
                }
                g_Director->net_main.SendUnitUpdate(this, nullptr, UNIT_UPD_MP, EQUIP_SLOTS_ALL, 0, 0);
            }
        }
    }
}

// 52a857 (client: 518d2f)
void Unit::ProcessEffects() {
    if (this->exec_state == EXEC_DEAD) {
        return;
    }

    // --- Effect processing ---
    {
        auto pos = this->_effects.begin();
        while (pos != this->_effects.end()) {
            auto cur_pos = pos;
            Effect* effect = *pos++; // returns cur, advances pos to next

            effect->TickOnUnit(this);

            if (effect->usage_type & Effect::USAGE_EXPIRED) {
                this->_effects.erase(cur_pos);
                delete effect;
            }
        }
    }

    // Decay.
#ifdef A2TANGAR_HAT
    // check_health hook (52BD75): prevent a unit idling at exactly 0 HP from staying in limbo forever.
    // Disabled in campaign (single-player and co-op) where 0-HP unconscious units are used by mission scripts.
    if (g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN &&
        (g_Director->server == nullptr || g_Director->server->multiplayer != 0) &&
        this->hp == 0 && this->hp_regen > 0 && (time(nullptr) % 60) == 0) {
        this->hp = -1;
    }
#endif
    if (this->hp < 1) {
        this->order_state = ORDER_IDLE;
        this->exec_state = EXEC_IDLE;
        if (this->decay == DECAY_ALIVE) {
            this->decay = DECAY_UNCONSCIOUS;
            this->CancelQueuedSpell();
            this->protections.defense /= 2;
            this->charge_countdown = (int8_t)(this->GetCorpseDecayTime() - 1);
            g_Director->net_main.SendUnitUpdate(this, nullptr, (UNIT_UPD_HP | UNIT_UPD_DEFENSE), EQUIP_SLOTS_ALL, 0, 0);
        } else if (this->charge_countdown < 1) {
            if (this->movement_type > 1) {
                this->hp = -1000;
            }
            if (this->hp < -9) {
                this->exec_state = EXEC_DEAD;
                this->Die(); // Kill the unit.
            }
        } else {
            this->charge_countdown--;
        }
        return;
    }

    if (g_Director->server && g_Director->server->multiplayer) {
        if (this->pOwner && this == this->pOwner->main_unit && this->GetTicksSinceAction() == 0x50) {
            g_Director->net_main.SendUnitUpdate(this, nullptr, UNIT_UPD_DIR_POS, EQUIP_SLOTS_ALL, 0, 0);
        }
    }

    uint16_t x_wide = this->position->GetXx();
    uint16_t y_wide = this->position->GetYy();
    uint8_t eye_f0 = this->eye->facing;
    uint8_t eye_f1 = this->eye->target_facing;

    if (this->monster_info) {
        g_Director->world->MonsterAiTick(this);
    }

    switch (this->exec_state) {
    case EXEC_STEP: // Move?
        this->ProcessMoveStep(x_wide, y_wide, eye_f0, eye_f1);
        this->swing_phase = SWING_READY;
        break;

    case EXEC_PICKUP: { // Pick up sack.
            Sack* sack = g_Director->map->GetSackAtPos(this->position);
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
            if (sack && !PrepareUnitSackPickup(this, sack)) {
                sack = nullptr;
            }
#endif
            if (sack) {
                g_Director->server->PrepareSackPickup(sack);
                g_Director->map->RemoveSack(sack);
                auto pos = ListFind(g_Director->server->object_lists->sack_list->list, sack);
                if (pos != g_Director->server->object_lists->sack_list->list.end()) {
                    g_Director->server->object_lists->sack_list->list.erase(pos);
                }
                this->PickUpSack(sack);
            }
            break;
        }

    case EXEC_ATTACK: // Attack.
    case EXEC_CAST_UNIT: // Spell cast.
    case EXEC_CAST_POS: { // Area spell cast.
            if (this->swing_phase == SWING_READY) {
                int32_t charge_extra = 0;
                if (this->exec_state == EXEC_ATTACK) {
                    if (!this->weapon || !this->weapon->imbued_spell || !(this->unit_attrs & Unit::ATTR_MAGE)) {
                        CalcAttackCharge(this, this->cast_target, &charge_extra);
                    } else {
                        this->casting_spell = this->weapon->imbued_spell;
                        this->casting_item  = static_cast<Item*>(this->weapon);
                        this->exec_state = EXEC_CAST_UNIT;
                    }
                }
                if (this->exec_state == EXEC_CAST_UNIT || this->exec_state == EXEC_CAST_POS) {
                    int32_t ok = 0;

                    if (this->casting_spell != nullptr) {
                        if (this->exec_state == EXEC_CAST_UNIT) {
                            ok = this->casting_spell->StartCast(this, this->cast_target, 0, 0);
                        } else {
                            ok = this->casting_spell->StartCast(this, nullptr, this->area_cast_x, this->area_cast_y);
                        }
                    }

                    if (ok) {
                        this->attack_ready = 0;
                        this->swing_phase = SWING_WINDUP;
                        this->charge_countdown = this->charge;
                    }
                } else {
                    this->attack_ready = 0;
                    this->swing_phase = SWING_WINDUP;
                    this->charge_countdown = (int8_t)(this->charge + charge_extra);
                }
            } else if (this->swing_phase == SWING_WINDUP) { // Countdown to attack or spell execution.
                this->charge_countdown--;
                if (this->charge_countdown == 0) {
                    if (this->exec_state == EXEC_ATTACK) {
                        if (!this->weapon || !this->weapon->imbued_spell || !(this->unit_attrs & Unit::ATTR_MAGE)) {
                            ExecuteAttack(this, this->cast_target);
                        } else {
                            this->casting_spell = this->weapon->imbued_spell;
                            this->casting_item  = static_cast<Item*>(this->weapon);
                            this->exec_state = EXEC_CAST_UNIT;
                        }
                    }
                    if (this->exec_state == EXEC_CAST_UNIT || this->exec_state == EXEC_CAST_POS) {
                        if (this->casting_spell == nullptr) {
                            this->swing_phase = SWING_READY;
                            this->attack_ready = 1;
                            break;
                        }
                        uint8_t sid = this->casting_spell->spell_id;
                        if (sid == 0 || sid >= 30 || sid >= GetGameDataRes().spells.size()) {
                            LogMessage(std::string("Bad spell data, casting rejected"));
                            this->swing_phase = SWING_READY;
                            this->attack_ready = 1;
                            break;
                        }
                        SpellInfo* expected = &GetGameDataRes().spells[sid];
                        if (this->casting_spell->spell_info != expected) {
                            LogMessage(std::string("Bad spell data, restoring spell"));
                            this->casting_spell->spell_info = expected;
                        }
                        if (this->exec_state == EXEC_CAST_UNIT) {
                            this->casting_spell->ExecuteOnTarget(this, this->cast_target);
                        } else {
                            this->casting_spell->ExecuteAtArea(this, nullptr, this->area_cast_x, this->area_cast_y);
                        }

                        if (this->casting_item != nullptr) {
                            if (this->casting_item->item_id.slot == item_slot::magic_item) {
                                delete this->casting_item;
                                bool owned_by_book = (this->spell_book != nullptr && this->casting_spell != nullptr &&
                                    this->spell_book->GetSpell(this->casting_spell->spell_id) == this->casting_spell);
                                bool owned_by_weapon = (this->weapon != nullptr && this->weapon->imbued_spell == this->casting_spell);
                                if (!owned_by_book && !owned_by_weapon && this->casting_spell != nullptr) {
                                    if (this->ai_state != nullptr && this->ai_state->spell == this->casting_spell) {
                                        this->ai_state->spell = nullptr;
                                    }
                                    #ifndef A2CLIENT
                                    // bug_0005: some_spell can be a zombie (zeroed
                                    // vtable) - skip the delete instead of crashing
                                    if (*reinterpret_cast<void**>(this->casting_spell) != nullptr) {
                                        delete this->casting_spell;
                                    }
                                    #else
                                    delete this->casting_spell;
                                    #endif
                                }
                            }
                            this->casting_item = nullptr;
                            this->casting_spell = nullptr;
                        }
                    }

                    this->swing_phase = SWING_RECOVERY;
                    int32_t relax_extra = 0;
                    if (this->weapon && this->IsHumanoid()) {
                        relax_extra = (this->weapon->weight + (30 - (int)this->reaction) * 5) / 12;
                        if (relax_extra < 0) {
                            relax_extra = 0;
                        } else if (relax_extra > 12) {
                            relax_extra = 12;
                        }
                    }
                    this->charge_countdown = (int8_t)(this->relax + relax_extra + Random0N(3));
                    if ((this->exec_state == EXEC_CAST_UNIT || this->exec_state == EXEC_CAST_POS) && this->casting_spell != nullptr) {
                        #ifndef A2CLIENT
                        // bug_0006: spell values array can be empty (null
                        // m_pData) - skip the add instead of crashing
                        if (!this->casting_spell->spell_info->Values().empty()) {
                            this->charge_countdown += (int8_t)this->casting_spell->spell_info->Values()[0].level;
                        }
                        #else
                        this->charge_countdown += (int8_t)this->casting_spell->spell_info->Values()[0].level;
                        #endif
                    }
                    if ((this->exec_state == EXEC_CAST_UNIT || this->exec_state == EXEC_CAST_POS) &&
                        this->casting_item == nullptr && this->pending_scroll_item != nullptr) {
                        this->PromotePendingScrollCast();
                    }
                }
            } else if (this->swing_phase == SWING_RECOVERY) { // Countdown after attack or spell execution.
                this->charge_countdown--;
                if (this->charge_countdown == 0) {
                    this->swing_phase = SWING_READY;
                    this->attack_ready = 1;
                }
            }
            break;
        }

    case EXEC_INTERACT_BUILDING: { // Interact with building
            BuildingsList* building_list = g_Director->server->object_lists->building_list;

            // Prefer the building the player actually clicked; fall back to scanning an adjacent building.
            Building* clicked = this->ai_state != nullptr ? this->ai_state->enter_building : nullptr;
            if (clicked != nullptr) {
                this->ai_state->enter_building = nullptr;
                if (!ListContains(*building_list, clicked)) {
                    clicked = nullptr;
                }
            }
            Building* building = clicked != nullptr ? clicked : building_list->FindNearby(this->position);
            if (building) {
                if (dynamic_cast<const Shop*>(building) != nullptr) { // Shop
                    g_Director->net_main.SendInfoPacket(OPEN_SHOP, building->object_info_id, 0, this->pOwner);
                    break;
                }
                if (dynamic_cast<const Inn*>(building) != nullptr) { // Inn
                    if (g_Director->server != nullptr && g_Director->server->IsCampaignMode() && g_Director->campaign.is_city) {
                        g_Director->net_main.SendScenarioState(this->pOwner);
                        g_Director->server->SendCampaignInnPreviewUnits(this->pOwner, ScenarioTownIdFromBuildingType(building->object_info_id));
                    }
                    g_Director->net_main.SendInfoPacket(OPEN_INN, building->object_info_id, building->building_id, this->pOwner);
                    break;
                }
                if (dynamic_cast<const Pointer*>(building) != nullptr) { // Pointer
                    Pointer* ptr = static_cast<Pointer*>(building);
#ifndef A2CLIENT
                    if (ptr->script_instance_id >= 0) {
                        g_Director->world->DoScriptInstID(ptr->script_instance_id, this->pOwner);
                    }
#else
                    if (ptr->script_instance_id > 0) {
                        g_Director->world->DoScriptInstID(ptr->script_instance_id);
                    }
#endif
                    break;
                }
                if (building->typeId == Building::TYPE_HAT_PORTAL) {
                    if (g_Director->server != nullptr && g_Director->server->IsCampaignMode() && g_Director->campaign.is_city) {
                        int32_t town_id = g_Director->campaign.current_town_id;
                        if (building->pOwner != nullptr) {
                            if (building->pOwner->name == "Plagat") {
                                town_id = 1;
                            } else if (building->pOwner->name == "Kaarg") {
                                town_id = 2;
                            } else if (building->pOwner->name == "Druids") {
                                town_id = 3;
                            }
                        }
                        g_Director->net_main.SendScenarioState(this->pOwner);
                        g_Director->net_main.SendInfoPacket(OPEN_GLOBAL_MAP, town_id, 0, this->pOwner);
                        break;
                    }
                    if (g_Director->ll_driver.provider == PROVIDER_HAT_TCP) {
                        NetClientPeer* ns2 = g_Director->net_main.GetClientByPlayerID(this->pOwner->player_id);
                        if (ns2) {
                            g_Director->net_main.DisconnectClient(ns2);
                        }
                        g_Director->net_main.ProcessConnections();
                        this->pOwner->drop_deadline_tick16 = (uint32_t)g_Director->server->tick16;
                    }
                }
                // Toggles.
                if (building->typeId == Building::TYPE_GATE_A || building->typeId == Building::TYPE_GATE_B || building->typeId == Building::TYPE_GATE_C || building->typeId == Building::TYPE_GATE_D) {
                    building->hp = (building->hp == 0) ? 1 : 0;
                    g_Director->net_main.BroadcastTokenState(building, nullptr, 0);
                }
            }

            // Use the clicked building if available, otherwise retail behavior - first building within 2 tiles of the unit.
            Building* near_building = clicked != nullptr ? clicked : building_list->FindNearbyExact(this->position);
            if (near_building) {
                if (near_building->object_info_id == Building::TYPE_MAGIC_WELL_HP && near_building->hp > 0) {
                    near_building->hp--;
                    g_Director->net_main.BroadcastTokenState(near_building, nullptr, 0);
                    this->UseItemOrStash(new Item(std::string("Potion Big Healing")));
                } else if (near_building->object_info_id == Building::TYPE_MAGIC_WELL_MP && near_building->hp > 0) {
                    near_building->hp--;
                    g_Director->net_main.BroadcastTokenState(near_building, nullptr, 0);
                    this->UseItemOrStash(new Item(std::string("Potion Big Mana")));
                }
            }
            break;
        }
    }
}

// 57b790 (client: 54c350) - TokenSize
uint8_t Unit::GetTokenSize() {
    return this->token_size;
}

// 57b7b0 (client: 54c370) - MovementType
uint8_t Unit::GetMovementType() {
    return this->movement_type;
}

// 57b840 (client: 54c400) - IsUnit
int32_t Unit::IsUnit() {
    return 1;
}

// 57b850 (client: 54c410) - IsHumanoid
int32_t Unit::IsHumanoid() {
    return 0;
}

// 52a504 (client: 518a17)
void Unit::ReleaseObjects() {
    this->DiscardPendingScroll(false);
    if (this->casting_item && this->casting_item->item_id.slot == item_slot::magic_item) {
        bool item_owned_elsewhere = (this->casting_item == static_cast<Item*>(this->weapon)) ||
                                    (this->casting_item == static_cast<Item*>(this->shield)) ||
                                    (this->inventory != nullptr && ListContains(this->inventory->items, this->casting_item));
        if (!item_owned_elsewhere) {
            #ifndef A2CLIENT
            // bug_0002: some_item can be a zombie (destroyed earlier, zeroed
            // vtable) - skip the delete instead of crashing on virtual dispatch
            if (*reinterpret_cast<void**>(this->casting_item) != nullptr) {
                delete this->casting_item;
            }
            #else
            delete this->casting_item;
            #endif
        }
        this->casting_item = nullptr;
        if (this->casting_spell) {
            bool owned_by_book = false;
            if (this->spell_book != nullptr && this->spell_book->spells.data() != nullptr) {
                for (Spell* s : this->spell_book->spells) {
                    if (s == this->casting_spell) {
                        owned_by_book = true;
                        break;
                    }
                }
            }
            bool owned_by_weapon = (this->weapon != nullptr && this->weapon->imbued_spell == this->casting_spell);
            bool owned_by_server = false;
            if (g_Director != nullptr && g_Director->server != nullptr) {
                for (Spell* s : g_Director->server->spells) {
                    if (s == this->casting_spell) {
                        owned_by_server = true;
                        break;
                    }
                }
            }
            if (!owned_by_book && !owned_by_weapon && !owned_by_server) {
                if (this->ai_state != nullptr && this->ai_state->spell == this->casting_spell) {
                    this->ai_state->spell = nullptr;
                }
                #ifndef A2CLIENT
                // bug_0003: same zombie guard for some_spell
                if (*reinterpret_cast<void**>(this->casting_spell) != nullptr) {
                    delete this->casting_spell;
                }
                #else
                delete this->casting_spell;
                #endif
            }
        }
        this->casting_spell = nullptr;
    }

    if (this->eye) {
        delete this->eye;
        this->eye = nullptr;
    }

    if (this->token_pos) {
        delete this->token_pos;
        this->token_pos = nullptr;
    }

    if (this->ai_state) {
        delete this->ai_state;
        this->ai_state = nullptr;
    }

    if (this->inventory) {
        delete this->inventory;
        this->inventory = nullptr;
    }

    if (this->shield) {
        delete this->shield;
        this->shield = nullptr;
    }

    if (this->weapon) {
        delete this->weapon;
        this->weapon = nullptr;
    }

    this->queued_spell = nullptr;

    if (this->spell_book) {
        delete this->spell_book;
        this->spell_book = nullptr;
    }

    while (!this->_effects.empty()) {
        delete ListPopFront(this->_effects);
    }
}

// 52c8e5 (client: 51a457)
Item *Unit::UseItem(Item *item) {
    Item *itm = item->Equip(this);
    this->RecalcExperience();
    return itm;
}

// 52c914 (client: 51a486)
void Unit::UseItemOrStash(Item *item) {
    Item* itm = item->Equip(this);
    if (itm) {
        this->inventory->PutItemIntoBagAtDefault(itm);
        this->RecalcExperience();
    }
}

// 52c957 (client: 51a4c9)
Item* Unit::Unequip(Item* item) {
    if (item) {
        item->Unequip(this);
        this->RecalcExperience();
    }
    return item;
}

// 57b7d0 (client: 54c390)
void Unit::UnequipAll()
{}

// 57b7e0 (client: 54c3a0)
void Unit::AwardKillMoney(Unit*)
{}

// 536b31 (client: 520be5)
uint32_t Unit::RollDamage(UnitToHit* unit_to_hit, Unit* attacker) {
    if (this->pOwner) {
        this->pOwner->ResetAfkTimer();
    }

    if (unit_to_hit == nullptr || (this->unit_attrs & ATTR_PHASED_OUT)) {
        return 0;
    }

    int32_t dmg_min = unit_to_hit->physical_damage_min;
    int32_t dmg_spread = unit_to_hit->physical_damage_spread;

    // Top bit of `physical_damage_min` marks 15x scaled monster physical damage.
    if ((dmg_min & PHYSICAL_DAMAGE_15X_FLAG) && attacker->IsHumanoid() == 0) {
        dmg_min = (dmg_min & PHYSICAL_DAMAGE_VALUE_MASK) * PHYSICAL_DAMAGE_15X_MULT;
        dmg_spread = dmg_spread * PHYSICAL_DAMAGE_15X_MULT;
    }

    // Target has bless AND is a humanoid -> damage x4??
    if (g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH || g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
        if ((attacker->enchantments & (1u << 0x14)) && attacker->IsHumanoid() != 0) {
            dmg_min *= 4;
            dmg_spread *= 4;
        }
    }

    // Protection / evasion enchantment checks (only for player-owned targets).
    bool randomize = true;
    if (attacker != nullptr && attacker->pOwner != nullptr) {
        // Bless: chance to deal max damage.
        const uint32_t bless_mask = (1u << 0x14);
        if (attacker->enchantments & bless_mask) {
            Effect* effect = attacker->FindEnchantment(0x14);
            if (effect == nullptr) {
                attacker->enchantments &= ~bless_mask;
            } else {
                if (Random0N(100) < effect->spell_or_damage) {
                    dmg_min += dmg_spread;
                    randomize = false;
                }
            }
        }

        // Curse: chance to deal minimum damage.
        const uint32_t curse_mask = (1u << 0x1C);
        if (attacker->enchantments & curse_mask) {
            Effect* effect = attacker->FindEnchantment(0x1C);
            if (effect == nullptr) {
                attacker->enchantments &= ~curse_mask;
            } else {
                if (Random0N(100) < effect->spell_or_damage) {
                    randomize = false;
                }
            }
        }
    }

    int32_t preliminary_damage = dmg_min;
    if (randomize) {
        preliminary_damage += Random0N(dmg_spread);
    }

    int32_t cumulative = 0;

    // Attack roll.
    int32_t attack_roll = (int16_t)unit_to_hit->attack;
    int32_t rand_roll = Random0N(200) - 100;
    attack_roll += rand_roll;
    int32_t defense = this->protections.defense;

    // Check if attack hits.
    int32_t damage = 0;
    if (attack_roll > defense || (attacker != nullptr && (attacker->unit_attrs & ATTR_PIERCING))) {
        damage = preliminary_damage;
    } else if (rand_roll >= 90) {
        damage = preliminary_damage;
    }

    // Absorption and weapon-type resistance.
    if (damage > 0) {
#ifdef A2TANGAR_HAT
        // circle_damage_regular hook (536D81): circle members take scaled
        // damage from monsters
        damage = circle::IncreaseDamage(attacker, this, damage);
#endif
        if (attacker == nullptr || !(attacker->unit_attrs & ATTR_PIERCING)) {
            damage -= this->protections.absorption;
            if (damage < 0) {
                damage = 0;
            }
        }
        uint8_t protection = this->protections.weapon_protections[unit_to_hit->physical_damage_type];
        if (protection != 0) {
            damage = (int32_t)((100.0 - protection) * (double)damage / 100.0 + 0.75);
        }
        cumulative += damage;
    }

    // Add magic damage.
    if ((int32_t)unit_to_hit->special_damage_spread + unit_to_hit->special_damage_min != 0) {
        int32_t some_dmg = (int32_t)Random0N(unit_to_hit->special_damage_spread) + unit_to_hit->special_damage_min;
#ifdef A2TANGAR_HAT
        // circle_damage_special hook (536E1E)
        some_dmg = circle::IncreaseDamage(attacker, this, some_dmg);
#endif
        int16_t protection = this->protections.magic_protections[2];
        if (protection != 0) {
            some_dmg = (int32_t)((100.0 - protection) * (double)some_dmg / 100.0 + 0.75);
            if (some_dmg < 0) {
                some_dmg = 0;
            }
        }
        cumulative += some_dmg;
    }

    // Spell damage?
    bool no_phys = (unit_to_hit->physical_damage_min + unit_to_hit->physical_damage_spread == 0);
    if ((unit_to_hit->magic_damage_spread + unit_to_hit->magic_damage_min) != 0 && (attack_roll > defense || no_phys)) {
        int32_t spell_dmg = (int32_t)Random0N(unit_to_hit->magic_damage_spread) + unit_to_hit->magic_damage_min;
#ifdef A2TANGAR_HAT
        // circle_damage_magic hook (536ED8)
        spell_dmg = circle::IncreaseDamage(attacker, this, spell_dmg);
#endif
        uint8_t sphere = unit_to_hit->magic_sphere;
        if (sphere >= 1 && sphere <= 5) {
            int16_t protection = this->protections.magic_protections[sphere];
            if (protection != 0) {
                spell_dmg = (int32_t)((100.0 - protection) * (double)spell_dmg / 100.0 + 0.75);
                // srv_pvm.xck + verify_damage hook (536F42..537087 -> 504033)
                spell_dmg = TangarOnDamage(attacker, this, static_cast<int16_t>(spell_dmg));
            }
        } else {
            LogMessage(std::string("Unknown magic damage type"));
        }
        if (spell_dmg > 0) {
            cumulative += spell_dmg;
        }
    }

    // Update last-attacker and notify the world.
    if (attacker != nullptr && attacker->monster_info != nullptr) {
        if (attacker->pOwner == nullptr) {
            this->last_hit_by = nullptr;
#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
        // prevent_suicide_regular hook (5370ED): self-damage must not
        // overwrite the kill attribution
        } else if (this != attacker) {
#else
        } else {
#endif
            this->last_hit_by = attacker;
            if (attacker->unit_attrs & Unit::ATTR_MAGE) {
                this->last_hit_spell_id = (int8_t)unit_to_hit->magic_sphere;
            } else {
                this->last_hit_spell_id = 0;
            }
        }
        if (attacker->pOwner != nullptr && this->pOwner != nullptr) {
            if (g_Director->server->multiplayer == 0 || attacker->pOwner->is_ai == 0 || this->pOwner->is_ai != 0) {
                g_Director->world->RecordUnitHit(attacker, this, 0);
            }
        }
    }

    // srv_pvm.xck + verify_damage hook (537171 -> 504033)
    return TangarOnDamage(attacker, this, static_cast<int16_t>(cumulative));
}

// 52f566 (client: 51b4fa)
void Unit::RecalcStats() {
    if (!this->pOwner) {
        this->mana_threshold = this->mp_max;
    } else {
        this->mana_threshold = (this->pOwner->mana_percent * mp_max) / 100;
    }
}

// 57b7f0 (client: 54c3b0)
uint32_t Unit::RecalcExperience() {
    return this->worth;
}

// 52fed7 (client: 51bcab)
void Unit::GiveLevelReward()
{}

// 5371f7 (client: 52124c)
void Unit::AddExperience(uint32_t newExp, Unit *target, int32_t sphere) {
    this->experience += newExp;
    if (target && target->hp < 0) {
        this->pOwner->monster_kills += 1;
    }
}

// 57b810 (client: 54c3d0)
void Unit::AwardKillExperience(Unit*, int32_t)
{}

// 57b820 (client: 54c3e0)
void Unit::AwardDamageExperience(Unit*, uint32_t, int32_t)
{}

// 57b830 (client: 54c3f0)
void Unit::AwardCastExperience(Unit*, int32_t)
{}

// 52a771 (client: 518c4b)
int32_t Unit::GetCorpseDecayTime() {
    #ifndef A2CLIENT
    // bug_0004: monster_info may be null (guards the whole deref chain)
    if (this->monster_info == nullptr) {
        return 0;
    }
    #endif
    return this->monster_info->Values()[0].dying_time;
}

// 52c757 (client: 51a2f7) - Find first Effect in _effects list matching the given itemDataID.
Effect* Unit::FindEnchantment(uint16_t effect_id) {
    for (Effect* e : this->_effects) {
        if ((uint16_t)e->itemDataID == effect_id) {
            return e;
        }
    }
    return nullptr;
}

// 52a215 (client: 518863) - Initialize default unit stats (for newly created units)
void Unit::InitDefaultStats() {
    this->order_state = ORDER_GUARD_POSITION;
    this->body = 30;
    this->reaction = 30;
    this->mind = 20;
    this->spirit = 20;
    this->speed = 10;
    this->eye->rotation_speed = 8;
    this->scan_range = 5 * 0x100;
    this->equipped_weight_100g = 0;
    this->carrying_weight_100g = 0;

    this->carrying_body_100g = this->body * 10;
#ifdef A2TANGAR_HAT
    // replace_unit_carrying_body_with_reaction hook (52A29E): circle witches carry by reaction, not body
    if (this->pOwner != nullptr && circle::Circle(this) > 0 && (this->unit_attrs & Unit::ATTR_MAGE) != 0 && (this->typeId == unit_type::hero_fighter_female || this->typeId == unit_type::hero_mage_female)) {
        this->carrying_body_100g = this->reaction * 10;
    }
#endif
    this->hp_max = 30;
    this->hp = 30;
    this->hp_regen = 100;
    this->mp = 0;
    this->mp_max = 0;
    this->mana_threshold = this->mp_max;
    this->mp_regen = 50;
    this->charge = 8;
    this->relax = 4;
    this->max_range = 1;
}

// 52c409 (client: 519fb1) - Return unit to map.
int32_t Unit::ReturnToMap() {
    // add_player_to_map hook (52C409): skip if already on the map ((unit_attrs & 8) == 0)
    // to prevent duplicate g_ServerUnits insertions (speed-hack exploit).
    if ((this->unit_attrs & ATTR_PHASED_OUT) == 0) {
        return 0;
    }
    // First try to place unit at the exact position.
    uint8_t y = this->position->GetY();
    uint8_t x = this->position->GetX();
    if (!this->PlaceOnMap(x, y, 0)) {
        // If that fails, try to find a nearby free position (at max distance 3).
        y = this->position->GetY();
        x = this->position->GetX();
        if (!this->PlaceOnMap(x, y, 3)) {
            // imp_ReturnFail hook (52C45E): schedule forced-return retry for main unit.
            if (this->pOwner != nullptr && this == this->pOwner->main_unit) {
                if (PlayerInfo* pi = PI_Get(this->pOwner)) {
                    pi->ShouldReturn = true;
                    pi->LastReturn = GetTicksMs();
                    Printf("Warning: unit of player %s couldn't return to map.", this->pOwner->name.c_str());
                }
            }
            return 0;
        }
    }
    if (this->pOwner != nullptr && this == this->pOwner->main_unit) {
        if (PlayerInfo* pi = PI_Get(this->pOwner)) {
            pi->ShouldReturn = false;
        }
    }
    if (!ListContains(g_Director->server_units->unit_list, this)) {
        g_Director->server_units->AddTail(this);
    }
    this->unit_attrs &= ~ATTR_PHASED_OUT;
    g_Director->net_main.BroadcastUnitState(this);
    g_Director->net_main.SendUnitUpdate(this, nullptr, UNIT_UPD_DIR_POS, EQUIP_SLOTS_ALL, 0, 0);
    g_Director->net_main.SendUnitVisibility(this, 0, nullptr);
    return 1;
}

// 52c98b (client: 51a4fd) - Pick up a sack into this unit's bag
void Unit::PickUpSack(Sack* sack) {
    if (sack == nullptr) {
        return;
    }

    uint32_t update_mask = 0;

    // Give gold to owner.
    if (sack->money > 0) {
        this->pOwner->AddMoney(sack->money, 0);
    }

    if (sack->inventory != nullptr) {
        // Safe iteration: cache next pointer before processing, in case node is removed.

        //while (item != nullptr) {
        for (auto next_node = sack->inventory->items.begin(); next_node != sack->inventory->items.end();) {
            auto cur_node = next_node;
            Item* item = *next_node++;

            if (g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH || g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
                bool apply_buff = false;

                // Check for consumable buff scrolls.
                if (StrFind(item->world_equip->name, "Scroll Protection") != -1 ||
                        StrFind(item->world_equip->name, "Scroll Bless") != -1 ||
                        StrFind(item->world_equip->name, "Scroll Shield") != -1 ||
                        StrFind(item->world_equip->name, "Scroll Haste") != -1 ||
                        StrFind(item->world_equip->name, "Scroll Invisibility") != -1) {
                    sack->inventory->items.erase(cur_node);
                    apply_buff = true;
                } else if (this->IsHumanoid() != 0 && StrFind(item->world_equip->name, "Quest Meta") == 0) {
                    // "Quest Meta X": digit at name[10] gives per-sphere skill boost.
                    int16_t boost = (item->world_equip->name[10] - '0') * 5;
                    sack->inventory->items.erase(cur_node);
                    delete item;
                    item = nullptr;

                    Humanoid* human = static_cast<Humanoid*>(this);
                    human->experience = 0;
#ifdef A2TANGAR_HAT
                    // imp_Experience4 hook (52CD2D): raise skill cap to MAX_SKILL.
                    const int max_skill = static_cast<int>(g_Director->config.max_skill);
#else
                    const int max_skill = 100;
#endif
                    for (int sphere = 1; sphere < 6; ++sphere) {
                        int16_t new_lvl = static_cast<int16_t>((std::min)(static_cast<int>(human->hit_values.skill_levels[sphere]) + boost, max_skill));
                        human->hit_values.skill_levels[sphere] = new_lvl;
                        human->base_hit_values.skill_levels[sphere] = new_lvl;
                        int32_t exp_val = ExperienceTable::GetExp(new_lvl);
                        human->experience_per_sphere[sphere - 1] = exp_val;
                        human->experience += exp_val;
                    }
                    human->RecalcStats();
                    update_mask = UNIT_UPD_STAT_BOOST;
                    g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_STAT_BOOST, boost, human->pOwner);
                } else {
                    item->TokenID = 1;
                }

                // In team mode, discard buff if this player is the current rune-holder.
                if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY && apply_buff && item != nullptr) {
                    uint32_t player_id = g_Director->server->ctf_carrying[1 - this->pOwner->team];
                    if (player_id == this->pOwner->player_id) {
                        apply_buff = false;
                        delete item;
                        item = nullptr;
                    }
                }

                // Apply buff scroll effect to self.
                if (apply_buff && item != nullptr) {
                    Effect* effect = !item->_effects.empty() ? item->_effects.front() : nullptr;
                    if (effect != nullptr) {
                        this->casting_item = item;
                        Spell* spl = new Spell(static_cast<uint8_t>(effect->spell_or_damage));
                        spl->SetPower(static_cast<uint8_t>(effect->spell_value));
                        spl->ExecuteAtArea(this, this, 0, 0);
                        delete spl;
                        if (this->casting_item != nullptr) {
                            delete this->casting_item;
                            this->casting_item = nullptr;
                        }
                    } else {
                        delete item;
                    }
                    item = nullptr;
                }

                // Quest rune logic (team deathmatch only).
                if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY && item != nullptr) {
                    bool rune_scored = false;

                    if (StrFind(item->world_equip->name, "Quest RuneF") != -1) {
                        // Original logic: remove item from inventory and call `57b990`. Looks equivalent to calling `items.RemoveAt`.
                        sack->inventory->items.erase(cur_node);

                        delete item;
                        item = nullptr;

                        if (this->pOwner->team == 0) {
                            g_Director->server->UpdateQuestRune(0, 0);
                            g_Director->net_main.SendTeamNotify(0x100, 0, nullptr);
                        } else {
                            rune_scored = true;
                            g_Director->server->ctf_carrying[0] = this->pOwner->player_id;
                            g_Director->server->ctf_dropped[0] = 0;
                            g_Director->net_main.SendTeamState(0);
                            g_Director->net_main.SendTeamNotify(0x102, this->pOwner->player_id, nullptr);
                        }
                    } else if (StrFind(item->world_equip->name, "Quest RuneA") != -1) {
                        sack->inventory->items.erase(cur_node);
                        delete item;
                        item = nullptr;
                        if (this->pOwner->team == 1) {
                            g_Director->server->UpdateQuestRune(1, 0);
                            g_Director->net_main.SendTeamNotify(0x101, 0, nullptr);
                        } else {
                            rune_scored = true;
                            g_Director->server->ctf_carrying[1] = this->pOwner->player_id;
                            g_Director->server->ctf_dropped[1] = 0;
                            g_Director->net_main.SendTeamState(0);
                            g_Director->net_main.SendTeamNotify(0x103, this->pOwner->player_id, nullptr);
                        }
                    }

                    // Rune scored: flush all active effects on this unit.
                    if (rune_scored) {
                        auto effect_pos = this->_effects.begin();
                        while (effect_pos != this->_effects.end()) {
                            auto cur_pos = effect_pos;
                            Effect* effect = *effect_pos++;

                            effect->spell_value = 1;
                            effect->caster = 0;
                            effect->TickOnUnit(this);

                            if (effect->usage_type & Effect::USAGE_EXPIRED) {
                                this->_effects.erase(cur_pos);
                                delete effect;
                            }
                        }
                    }
                }
            } else {
                // Co-op/arena: mark every item as just picked up so the owner's
                // client prints the "picked up" message for it (0x76 flg 0x40).
                item->TokenID = 1;
            }
        } // end item loop

        // Transfer all remaining items from sack to this unit's inventory.
        this->inventory->TransferFrom(sack->inventory);
        sack->inventory = nullptr;
        this->AddCarriedWeight(0); // Add weight.
    } // end if sack->inventory

    g_Director->net_main.UntrackToken(sack);
    delete sack;

    g_Director->net_main.SendUnitUpdate(this, nullptr, update_mask | UNIT_UPD_INVENTORY_WEIGHT_SPEED, EQUIP_SLOTS_ALL, 0, 0);
}

// 52d94e (client: 51a673) - Kill this unit (sets some_state to 0x10 and runs death cleanup)
void Unit::Die() {
    // Summoned units: remove completely, don't leave a corpse.
    if (this->summon_id != 0) {
        this->hp = -10000;
        this->summon_id = 0;
    }

    this->exec_state = EXEC_DEAD;
    this->order_state = ORDER_DEAD;

    g_Director->map->AddUnitToMap(this);

    // Inline 58FD16: reset subcell position to cell center.
    this->position->x_subcell = 0x80;
    this->position->y_subcell = 0x80;
    if (this->ai_state != nullptr && this->ai_state->ai_state == 3) {
        this->ai_state->ai_state = 0;
    }
    if (this->eye != nullptr) {
        this->eye->move_speed = 0;
        this->eye->move_step_total = 0;
        this->eye->move_step_index = 0;
    }
    this->local_path.clear();

#ifndef A2CLIENT
    if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE ||
        (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && (this->pOwner == nullptr || this->pOwner->is_ai != 0)) ||
        (g_Director->server_config.gameType == GAME_TYPE_ARENA && this->typeId >= unit_type::monster_first)) {
#else
    {
#endif
#if !defined(A2TANGAR_HAT) || defined(A2CLIENT)
        const bool should_undress = true;
#else
        // partial_drop_skip_undress hook (52DA11): skipped in Tangar server build
        // for regular MP (equipped items are rolled individually in DropPartially),
        // but kept for AI units in co-op campaign so mission humanoids drop their gear.
        const bool should_undress = (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN &&
            (this->pOwner == nullptr || this->pOwner->is_ai != 0));
#endif
        if (should_undress && this->inventory != nullptr) {
            if (this->shield != nullptr) {
                this->inventory->PutItemIntoBagAtDefault(this->Unequip(this->shield));
            }

            // Unequip weapon only if it is player-equippable (natural monster weapons have suitable_for == 0).
            if (this->weapon != nullptr &&
                this->weapon->world_equip != nullptr &&
                !this->weapon->world_equip->Values().empty() &&
                this->weapon->world_equip->Values().data()[0].suitable_for != equip_suitable::none) {
                this->inventory->PutItemIntoBagAtDefault(this->Unequip(this->weapon));
            }

            // UnequipAll: unequip all remaining equipped items.
            this->UnequipAll();
        }

        bool is_npc = (StrFind(this->monster_info->name, "NPC") != -1);
        bool should_drop = false;

#ifndef A2CLIENT
        if (this->typeId >= unit_type::monster_first &&
            g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN) {
            int roll = Random0N(99); // [0, 99]
            should_drop = (roll < 100 - g_Director->server_config.treasure_probability);
        }
#endif

        // Reset inventory if NPC, summoned, or flagged for drop.
        if (is_npc || this->summoned != 0 || should_drop) {
            delete this->inventory;
            this->inventory = new Inventory();
        }

        int32_t gold = 0;

        if (this->typeId >= unit_type::monster_first && this->summoned == 0) {
            MonsterInfoData& monster_data = this->monster_info->Values().data()[0];

            // Gold drop.
            if (Random0N(100) < monster_data.treasure_gold) {
                gold = monster_data.treasure_gold_min + Random0N(monster_data.treasure_gold_max);
            }

            // Item drop.
            if (Random0N(100) < monster_data.treasure_item) {
                ShopAssortment assort;

                AssortGenParams params;
                params.min_cost = monster_data.treasure_item_min;
                params.max_cost = monster_data.treasure_item_max;
                params.max_count = 100;
                params.max_same_count = 1;
                params.flags = monster_data.treasure_item_mask;

                assort.GenerateAssortment(&params);

                std::vector<Item*> result;
                assort.ArrangeShelfs(100, 1, params.min_cost, params.max_cost, &result);

                if (!result.empty()) {
                    int idx = Random0N(IntSize(result) - 1); // [0, m_nSize-1]
                    Item* item = result[idx];
                    item->count = 1;
                    this->inventory->PutItemIntoBagAtDefault(item);
                    for (int32_t i = 0; i < IntSize(result); ++i) {
                        if (i != idx) {
                            delete result[i];
                        }
                    }
                }
            }
        }

        // Create sack if inventory has items or gold was dropped.
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
        if ((IntSize(this->inventory->items) >= 0 || gold > 0) && this->pOwner != nullptr) {
            int is_main = (this->pOwner->main_unit == this) ? 1 : 0;
            // imp_drop_partially hook (52DEEF)
            DropPartially(this, this->inventory, gold, is_main);
        }
#else
        if ((!this->inventory->items.empty() || gold > 0) && this->pOwner != nullptr) {
            int is_main = (this->pOwner->main_unit == this) ? 1 : 0;
            // Inline CreateSackFromInventory: drop inventory as a sack on the map.
            Inventory* sack_items = this->DetachInventory();
            g_Director->server->object_lists->sack_list->DropInventoryAt(this->position, sack_items, gold, is_main);
        }
#endif
    } 
#ifndef A2CLIENT
    else if (this->pOwner != nullptr && g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && this->pOwner->is_ai == 0) {
        // Campaign rule: dead heroes keep all gear/gold/XP, dropping only mission-critical quest items at their feet.
        // Hired mercenaries (non-main units) never drop any loot on death.
        this->DiscardPendingScroll(true);
        if (this->pOwner->main_unit == this && this->IsHumanoid()) {
            g_Director->server->DropCampaignQuestItems(static_cast<Humanoid*>(this));
        }
    }
    else if (this->pOwner != nullptr && g_Director->server_config.gameType != GAME_TYPE_ARENA) {
        if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
            // Check if this unit's player is holding the opposing team's rune.
            int32_t opposite_team = 1 - this->pOwner->team;
            int32_t rune_holder = g_Director->server->ctf_carrying[opposite_team];

            if (rune_holder == this->pOwner->player_id) {
                // Drop the appropriate rune item.
                Item* rune;
                if (this->pOwner->team == 0) {
                    // Blue team was holding red's rune.
                    rune = new Item(std::string("Quest RuneA"));
                } else {
                    // Red team was holding blue's rune.
                    rune = new Item(std::string("Quest RuneF"));
                }
                this->inventory->PutItemIntoBagAtDefault(rune);

                // Clear rune-holder state and flag rune as on the ground.
                g_Director->server->ctf_carrying[opposite_team] = 0;
                g_Director->server->ctf_dropped[opposite_team] = 1;

                g_Director->net_main.SendTeamNotify(this->pOwner->team ? 0x104 : 0x105, this->pOwner->player_id, nullptr);
                g_Director->net_main.SendTeamState(0);
            }
        }

        // Return any buffered scroll to inventory before dropping/saving on death.
        this->DiscardPendingScroll(true);

        // Create sack if inventory has items.
        if (!this->inventory->items.empty()) {
            int is_main = (this->pOwner->main_unit == this) ? 1 : 0;
#ifdef A2TANGAR_HAT
            // imp_drop_partially hook (52E264)
            DropPartially(this, this->inventory, 0, is_main);
#else
            Inventory* sack_inventory = this->DetachInventory();
            g_Director->server->object_lists->sack_list->DropInventoryAt(this->position, sack_inventory, 0, is_main);
#endif
        }
    }
#endif

    {
        auto pos = this->_effects.begin();
        while (pos != this->_effects.end()) {
            auto cur_pos = pos;
            Effect* effect = *pos++;

            // Inline 53EE08: check `usage_type & 3`.
            if (effect->usage_type & Effect::USAGE_TICKING_MASK) {
                effect->spell_value = 1;
                effect->TickOnUnit(this);

                if (effect->usage_type & Effect::USAGE_EXPIRED) {
                    this->_effects.erase(cur_pos);
                    delete effect;
                }
            }
        }
    }

    // Hero-death: increment death counter and notify clients.
    if (this->pOwner != nullptr && this->pOwner->main_unit == this) {
        this->pOwner->deaths += 1;
        g_Director->net_main.SendUnitUpdate(this, this->pOwner, (UNIT_UPD_KILL_STATS | UNIT_UPD_SEND_EQUIPMENT), EQUIP_SLOTS_ALL, 0, 0);
        if (!(g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && g_Director->campaign.in_mission)) {
            g_Director->server->SaveCharacter(this->pOwner->main_unit);
        }
        this->hp = -50;
    }

    // Respawn notification for player character types (typeId 0x21-0x3F).
    if (!g_Director->server->multiplayer && this->pOwner != nullptr && !this->pOwner->is_ai && unit_type::hero_fighter_male <= this->typeId && this->typeId <= unit_type::humanoid_last) {
        this->pOwner->mission_result = (uint8_t)(this->server_id - 0x13);
        g_Director->net_main.SendInfoPacket(MISSION_RESULT, this->pOwner->mission_result, 0, this->pOwner);
    }

    this->DecayTick();
}

// 52babd (client: 519841) - last_action_tick
int32_t Unit::GetTicksSinceAction() {
    return g_Director->server->tick - this->last_action_tick;
}

// 59a030 (client: 569320) - Returns movement type.
int32_t Unit::MovementType() {
    return this->GetMovementType();
}

// 5b6fb0 (client: 5444d0) - IsMage.
int32_t Unit::IsMage() {
    return this->unit_attrs & ATTR_MAGE;
}

// 528725 (client: 517475) - Returns x bottom-right extent (sub-cell units).
uint16_t Unit::GetRightXx() {
    return this->position->GetXx() + ((this->GetTokenSize() & 0xFF) - 1) * 0x80;
}

// 528763 (client: 5174b1) - Returns y bottom-right extent (sub-cell units).
uint16_t Unit::GetBottomYy() {
    return this->position->GetYy() + ((this->GetTokenSize() & 0xFF) - 1) * 0x80;
}

// 5287c4 (client: 517510) - Check if this unit needs a refresh for the given player.
int Unit::NeedsRefreshFor(Player* player) {
    return (this->sent_to_mask & player->vision_sharing_id) == 0;
}

// 5287ec (client: 517538) - Mark this unit as not needing the refresh for the given player.
void Unit::ClearRefreshFor(Player* player) {
    this->sent_to_mask |= player->vision_sharing_id;
}

// 52d904 (client: 51a629) - Defense value for quests. Flyers get +25, mages get +50.
int32_t Unit::GetQuestDefense() {
    int32_t result = this->protections.defense;
    if (this->movement_type == 3) {
        result += 25;
    }
    if (this->mp_max != 0) {
        result += 50;
    }
    return result;
}

// 52a790 (client: 518c68) - Add inventory weight and notify clients after item change.
void Unit::AddCarriedWeight(int32_t delta_weight) {
    int32_t old_ratio = this->carrying_weight_100g / this->carrying_body_100g;

    this->equipped_weight_100g += delta_weight;
    this->carrying_weight_100g = this->equipped_weight_100g;
    if (this->inventory != nullptr) {
        if (this->inventory->total_weight < 64000) {
            this->carrying_weight_100g += this->inventory->total_weight / 2;
        } else {
            this->carrying_weight_100g = 32000;
        }
    }

    if (this->carrying_weight_100g / this->carrying_body_100g != old_ratio) {
        this->RecalcStats();
    }
}

// 52c4df (client: 51a087) - Add HP (clamped to hp_max, triggers regen if newly positive)
void Unit::AddHp(int16_t amount) {
    this->item_op_dirty_flags |= UNIT_UPD_HP;
    int16_t old_hp = this->hp;
    // Clamp before narrowing:
    // Drain Life with GMF_MAXDAMAGE restores up to 32767 HP
    int32_t new_hp = this->hp + amount;
    this->hp = (new_hp < this->hp_max) ? new_hp : this->hp_max;
    if (old_hp < 1 && this->hp > 0) {
        this->Revive();
    }
}

// 52c58f (client: 51a137) - Revive unit (set flags, reset subcell, call RecalcStats, notify world)
void Unit::Revive() {
    this->item_op_dirty_flags |= UNIT_UPD_HP | UNIT_UPD_DIR_POS | UNIT_UPD_DEFENSE;
    // Inline 58FD16: reset subcell position to cell center.
    this->position->x_subcell = 0x80;
    this->position->y_subcell = 0x80;
    if (this->ai_state != nullptr && this->ai_state->ai_state == 3) {
        this->ai_state->ai_state = 0;
    }
    if (this->eye != nullptr) {
        this->eye->move_speed = 0;
        this->eye->move_step_total = 0;
        this->eye->move_step_index = 0;
    }
    this->local_path.clear();
    this->decay = DECAY_ALIVE;
    this->swing_phase = SWING_READY;
    this->attack_ready = 1;
    this->protections.defense <<= 1;
    this->RecalcStats();
    this->hp = (this->hp < 1) ? 1 : this->hp;
    g_Director->world->ResetUnitToHold(this);
}

// 52c641 (client: 51a1e9)
void Unit::ResetActionState() {
    this->CancelQueuedSpell();
    this->DiscardPendingScroll(false);
    if (this->attack_ready == 0 && this->casting_item != nullptr && this->casting_item->item_id.slot == item_slot::magic_item) {
        delete this->casting_item;
        this->casting_item = nullptr;
        bool owned_by_book = (this->spell_book != nullptr && this->casting_spell != nullptr &&
            this->spell_book->GetSpell(this->casting_spell->spell_id) == this->casting_spell);
        bool owned_by_weapon = (this->weapon != nullptr && this->weapon->imbued_spell == this->casting_spell);
        if (!owned_by_book && !owned_by_weapon && this->casting_spell != nullptr) {
            if (this->ai_state != nullptr && this->ai_state->spell == this->casting_spell) {
                this->ai_state->spell = nullptr;
            }
            delete this->casting_spell;
        }
        this->casting_spell = nullptr;
    }
    this->casting_spell = nullptr;
    this->swing_phase = SWING_READY;
    this->attack_ready = 1;
    this->exec_state = EXEC_IDLE;
    this->order_state = ORDER_IDLE;
}

bool Unit::IsCastInFlight() const {
    if (this->ai_state == nullptr || this->ai_state->ai_state != 2) {
        return false;
    }
    if (this->swing_phase == SWING_WINDUP) {
        return true;
    }
    return this->swing_phase == SWING_READY && this->ai_state->action_ticks == 0 && this->casting_spell != nullptr;
}

bool Unit::DiscardPendingScroll(bool return_to_inventory) {
    if (this->pending_scroll_item == nullptr && this->pending_scroll_spell == nullptr) {
        return false;
    }

    delete this->pending_scroll_spell;
    this->pending_scroll_spell = nullptr;
    this->pending_scroll_target = nullptr;
    this->pending_scroll_x = 0;
    this->pending_scroll_y = 0;
    this->pending_scroll_is_area = 0;

    bool returned = false;
    if (this->pending_scroll_item != nullptr) {
        if (return_to_inventory && this->inventory != nullptr) {
            this->inventory->PutItemIntoBagAtDefault(this->pending_scroll_item);
            returned = true;
        } else {
            delete this->pending_scroll_item;
        }
        this->pending_scroll_item = nullptr;
    }
    return returned;
}

void Unit::PromotePendingScrollCast() {
    if (this->pending_scroll_item == nullptr || this->pending_scroll_spell == nullptr) {
        return;
    }

    Item* item = this->pending_scroll_item;
    Spell* spell = this->pending_scroll_spell;
    Token* target = this->pending_scroll_target;
    uint8_t x = this->pending_scroll_x;
    uint8_t y = this->pending_scroll_y;
    bool is_area = (this->pending_scroll_is_area != 0);

    this->pending_scroll_item = nullptr;
    this->pending_scroll_spell = nullptr;
    this->pending_scroll_target = nullptr;
    this->pending_scroll_x = 0;
    this->pending_scroll_y = 0;
    this->pending_scroll_is_area = 0;

    if (!is_area) {
        bool target_valid = false;
        if (target == this) {
            target_valid = (this->exec_state != EXEC_DEAD && this->hp > 0);
        } else if (target != nullptr) {
            if (g_Director->server_units != nullptr &&
                ListContains(g_Director->server_units->unit_list, static_cast<Unit*>(target))) {
                Unit* target_unit = static_cast<Unit*>(target);
                target_valid = (target_unit->exec_state != EXEC_DEAD && (target_unit->unit_attrs & ATTR_PHASED_OUT) == 0);
            } else if (g_Director->server != nullptr &&
                       g_Director->server->object_lists != nullptr &&
                       g_Director->server->object_lists->building_list != nullptr &&
                       ListContains(*g_Director->server->object_lists->building_list, static_cast<Building*>(target))) {
                Building* target_bldg = static_cast<Building*>(target);
                target_valid = (target_bldg->hp > 0);
            }
        }

        if (!target_valid) {
            delete spell;
            if (this->inventory != nullptr) {
                this->inventory->PutItemIntoBagAtDefault(item);
                if (this->pOwner != nullptr) {
                    g_Director->net_main.SendUnitUpdate(this, this->pOwner, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                }
            } else {
                delete item;
            }
            return;
        }
    }

    if (g_Director->world == nullptr) {
        delete spell;
        if (this->inventory != nullptr) {
            this->inventory->PutItemIntoBagAtDefault(item);
        } else {
            delete item;
        }
        return;
    }

    this->casting_item = item;
    if (!is_area) {
        g_Director->world->OrderCastAtUnit(this, static_cast<Unit*>(target), spell);
        g_Director->world->BeginAutobuffCast(this, static_cast<Unit*>(target), spell);
    } else {
        g_Director->world->OrderAreaCast(this, x, y, spell);
        g_Director->world->BeginPositionCast(this, PosYX(x, y).val, spell);
    }
}

bool Unit::CancelPendingScrollCast(bool return_to_inventory) {
    if (this->casting_item == nullptr || this->casting_item->item_id.slot != item_slot::magic_item) {
        return false;
    }

    auto delete_scroll_spell = [this](Spell* doomed) {
        if (doomed == nullptr) {
            return;
        }
        if (this->spell_book != nullptr && this->spell_book->GetSpell(doomed->spell_id) == doomed) {
            return;
        }
        if (this->weapon != nullptr && this->weapon->imbued_spell == doomed) {
            return;
        }
        if (this->casting_spell == doomed) {
            this->casting_spell = nullptr;
        }
        if (this->queued_spell == doomed) {
            this->queued_spell = nullptr;
        }
        if (this->ai_state != nullptr && this->ai_state->spell == doomed) {
            this->ai_state->spell = nullptr;
        }
        delete doomed;
    };

    delete_scroll_spell(this->queued_spell);
    delete_scroll_spell(this->casting_spell);
    if (this->ai_state != nullptr) {
        delete_scroll_spell(this->ai_state->spell);
    }

    bool returned = false;
    if (return_to_inventory && this->inventory != nullptr) {
        this->inventory->PutItemIntoBagAtDefault(this->casting_item);
        returned = true;
    } else {
        delete this->casting_item;
    }
    this->casting_item = nullptr;
    return returned;
}

// 52e7fa (client: 51acbb) - Corpse: decrement HP and recalculate decay.
void Unit::DecayTick() {
    if (this->hp < -10000) {
        return;
    }
    uint8_t old_decay = this->decay;

    // Clamp HP for player character types (typeId 0x21-0x24) to leave dried bones forever.
    if (unit_type::hero_fighter_male <= this->typeId && this->typeId <= unit_type::hero_mage_female && this->hp < -61) {
        this->hp = -61;
    }

    // Decrement HP on every even tick16.
    if ((g_Director->server->tick16 & 1) == 0) {
        if (unit_type::hero_fighter_male <= this->typeId && this->typeId <= unit_type::hero_mage_female) {
            if (this->hp > -61) {
                this->hp -= 1;
            }
        } else {
            this->hp -= 1;
        }
    }

    // Update decay state based on HP thresholds.
    if (this->hp < -10) {
        this->decay = DECAY_CORPSE;
    }
    if (this->hp < -20) {
        this->decay = DECAY_BONES;
    }
    if (this->hp < -40) {
        this->decay = DECAY_OLD_BONES;
    }
    if (this->hp < -600) {
        this->decay = DECAY_REMOVED;
        this->hp = -10001;
        if (old_decay != this->decay) {
            g_Director->net_main.SendUnitUpdate(this, nullptr, UNIT_UPD_HP, EQUIP_SLOTS_ALL, 0, 0);
        }
        if (this->building_id != 0 && this->movement_type < 2) {
            if (this->building_id < 0x6000) {
                g_Director->net_main.UntrackToken(this);
                this->sent_to_mask = 0;
            }
            BldIdSet_Unset(this->building_id);
            this->building_id = 0;
        }
    } else if (old_decay != this->decay) {
        g_Director->net_main.SendUnitUpdate(this, nullptr, UNIT_UPD_HP, EQUIP_SLOTS_ALL, 0, 0);
    }
}

// 52931b (client: 517d64)
void Unit::InitDefaults(const std::string& str) {
    this->last_hit_by = nullptr;
    this->last_hit_spell_id = 0;
    this->queued_spell = nullptr;
    this->has_flagged_item = 0;
    this->monster_info = nullptr;
    this->typeId = 0;
    this->decay = DECAY_ALIVE;
    this->token_size = 1;
    this->movement_type = 1;
    this->unit_attrs = 0;
    this->server_id = 0;
    this->face = 1;
    this->enchantments = 0;
    this->eye = new UnitEye();
    this->ai_state = new UnitAiState();
    this->token_pos = nullptr;
    this->eye->facing = Random0N(0x80) + 0x40;
    this->eye->target_facing = this->eye->facing;
    this->group = nullptr;
    this->order_state = ORDER_IDLE;
    this->exec_state = EXEC_IDLE;
    this->swing_phase = SWING_READY;
    this->attack_ready = 1;
    this->cast_target = nullptr;
    this->area_cast_x = 0;
    this->area_cast_y = 0;
    this->casting_spell = nullptr;
    this->casting_item = nullptr;
    this->pending_scroll_item = nullptr;
    this->pending_scroll_spell = nullptr;
    this->pending_scroll_target = nullptr;
    this->pending_scroll_x = 0;
    this->pending_scroll_y = 0;
    this->pending_scroll_is_area = 0;
    this->spell_book = nullptr;
    this->inventory = new Inventory();
    this->weapon = nullptr;
    this->shield = nullptr;
    this->experience = 0;
    this->hp_regen_carry = 0;
    this->mp_regen_carry = 0;
    this->name = ""; // Originally it was set to `70B460`, which was never populated, so it's always an empty string.
    this->last_action_tick = 0;
    this->summon_id = 0;
    this->quest_kill_mark = 0;
    this->quest_escort_mark = 0;
    this->quest_intercept_mark = 0;
    this->summoned = 0;
    this->seen_by_mask = 0;
    this->seen_by_mask_prev = 0;
    this->ownership_changed = 0;
    this->sent_to_mask = 0;
    this->coarse_path.clear();
    this->local_path.clear();
    memset(this->pending_update_mask, 0, 0x40);
    this->InitDefaultStats();
    if (!str.empty()) {
        this->InitFromMonsterName(str);
    }
}

// 537251 (client: 52129d) - Apply invincibility (god-mode) enchantments to unit
void Unit::ApplyInvincibility() {
    this->equipment_extra.protections.magic_protections.fill(100);
    this->equipment_extra.protections.weapon_protections.fill(100);
    this->RecalcStats();
}

// 52c813 (client: 51a348)
void Unit::CancelQueuedSpell() {
    if (this->casting_item == nullptr || this->casting_item->item_type == Item::ItemType::WEAPON) {
        return;
    }

    Effect* effect = this->casting_item->_effects.empty() ? nullptr : this->casting_item->_effects.front();
    if (effect == nullptr || effect->effect_id != modifier::castspell) {
        return;
    }

    if ((this->exec_state == EXEC_CAST_UNIT || this->exec_state == EXEC_CAST_POS) && this->attack_ready == 0) {
        return;
    }

    if (this->casting_spell == nullptr || this->casting_spell->spell_id == effect->spell_or_damage) {
        return;
    }

    LogMessage("Unit: Canceling wrong spell from item(scroll?)");
}

// 52d8d3 (client: 51a5f8) - Create a sack from this unit's inventory and money.
void Unit::CreateSackFromInventory(Inventory* inventory, int32_t money, int32_t is_main_player_unit) {
    g_Director->server->object_lists->sack_list->DropInventoryAt(this->position, inventory, money, is_main_player_unit);
}

// 52c163 (client: 519ea6)
void Unit::RemoveFromMap() {
    if ((this->unit_attrs & ATTR_PHASED_OUT) != 0) {
        return;
    }

    g_Director->map->AddUnitToMap(this);
    this->unit_attrs |= ATTR_PHASED_OUT;
    auto pos = ListFind(g_Director->server_units->unit_list, this);
    if (pos != g_Director->server_units->unit_list.end()) {
        g_Director->server_units->unit_list.erase(pos);
    }
    g_Director->net_main.SendUnitVisibility(this, 1, nullptr);
    g_Director->net_main.SendUnitVisibility(this, 0, this->pOwner);
}

// 52c36d (client: 519f1b)
bool Unit::AddToMap(uint8_t x, uint8_t y, uint8_t flags) {
    if (!this->PlaceOnMap(x, y, flags)) {
        std::string msg("Unit can't enter map - no free place");
        LogMessage(msg);
        return false;
    }
    if (!ListContains(g_Director->server_units->unit_list, this)) {
        g_Director->server_units->AddTail(this);
    }
    this->unit_attrs &= ~ATTR_PHASED_OUT;
    g_Director->net_main.SendUnitUpdate(this, nullptr, UNIT_UPD_DIR_POS, EQUIP_SLOTS_ALL, 0, 0);
    g_Director->net_main.SendUnitVisibility(this, 0, nullptr);
    return true;
}

// 52bf3d (client: 519c8c) - Place unit on map; returns nonzero on success
int Unit::PlaceOnMap(uint8_t x, uint8_t y, uint8_t size) {
    uint32_t size_u32 = size;
    int32_t max_tries = size_u32 * size_u32 / 2 + 1;
    uint8_t radius = size / 2;
    bool placed = false;

    this->position->Set(x, y, g_Director->map);

    auto is_allowed_pos = [&]() -> bool {
        if (g_Director->server->multiplayer == 0) {
            return true;
        }
        return g_Director->map->IsCellVisibleFromTop(this->position->GetX(), this->position->GetY(), 5);
    };

    for (int i = 0; i <= max_tries; i++) {
        uint8_t try_y = y - radius + Random0N(size);
        uint8_t try_x = x - radius + Random0N(size);
        this->position->ClampToMap(try_x, try_y);
        if (is_allowed_pos()) {
            if (g_Director->map->CanPlaceUnit(this)) {
                placed = true;
                break;
            }
        }
    }

    if (!placed && size != 0) {
        int32_t x_start = x - radius;
        int32_t x_end = x + radius;
        int32_t y_start = y - radius;
        int32_t y_end = y + radius;
        for (int32_t tx = x_start; tx <= x_end; tx++) {
            int32_t clamped_x = (std::max)(0, (std::min)(tx, 255));
            for (int32_t ty = y_start; ty <= y_end; ty++) {
                int32_t clamped_y = (std::max)(0, (std::min)(ty, 255));
                this->position->ClampToMap(clamped_x, clamped_y);
                if (is_allowed_pos()) {
                    if (g_Director->map->CanPlaceUnit(this)) {
                        placed = true;
                        break;
                    }
                }
            }
            if (placed) {
                break;
            }
        }
    }

    if (!placed) {
        return 0;
    }

    return g_Director->map->PlaceUnit(this);
}

// 52bdd7 (client: 519b30) - Process movement step
void Unit::ProcessMoveStep(uint16_t xx, uint16_t yy, uint8_t eye0, uint8_t eye1) {
    uint16_t cur_xx = this->position->GetXx();
    uint16_t cur_yy = this->position->GetYy();
    if (cur_xx == xx && cur_yy == yy) {
        uint8_t out_dir = 0;
        if (this->eye->CheckRotation(this, &out_dir, eye0, eye1)) {
            uint8_t angle = (this->eye->target_facing + 8) / 16;
            g_Director->net_main.SendUnitActionPacket(this, angle, out_dir, 'm');
        }
        return;
    }

    if ((xx & 0xFF) == 0x80 && (yy & 0xFF) == 0x80) {
        uint8_t dir = this->eye->move_dir * 2;
        uint16_t total_steps = this->eye->move_step_total;
        if (total_steps < 1) {
            total_steps = 1;
        } else if (total_steps > 255) {
            total_steps = 255;
        }
        uint8_t step_dir = total_steps;
        g_Director->net_main.SendUnitActionPacket(this, dir, step_dir, 0);
    }
}

// 52ec7a (client: 51b12f)
void Unit::ApplyMonsterInfo(TableValuesView<const MonsterInfoData> values) {
    const MonsterInfoData& data = values[0];

    if (data.body != -1) {
        this->body = (uint16_t)data.body;
    }
    if (data.reaction != -1) {
        this->reaction = (uint16_t)data.reaction;
    }
    if (data.mind != -1) {
        this->mind = (uint16_t)data.mind;
    }
    if (data.spirit != -1) {
        this->spirit = (uint16_t)data.spirit;
    }
    if (data.health_max != -1) {
        this->hp_max = (int16_t)data.health_max;
    }
    this->hp = this->hp_max;
    if (data.health_regeneration != -1) {
        this->hp_regen = (int16_t)data.health_regeneration;
    }
    if (data.mana_max != -1) {
        this->mp_max = (int16_t)data.mana_max;
    }
    this->mp = this->mp_max;
    this->mana_threshold = this->mp;
    if (data.mana_regeneration != -1) {
        this->mp_regen = (int16_t)data.mana_regeneration;
    }
    if (data.speed != -1) {
        this->speed = (uint16_t)data.speed;
    }
    if (data.rotation_speed != -1) {
        this->eye->rotation_speed = (uint8_t)data.rotation_speed;
    }
    if (data.scan_range != -1) {
        this->scan_range = (uint16_t)((uint8_t)data.scan_range << 8);
    }

    int32_t attack_min = 0, attack_delta = 0, attack_type = 0;
    if (data.physical_min != -1) {
        attack_min = data.physical_min;
    }
    if (data.physical_max != -1) {
        attack_delta = data.physical_max;
    }
    attack_delta -= attack_min;
    if (data.attack_type != -1) {
        attack_type = data.attack_type;
    }
    if (attack_type < 1) {
        if (attack_min < 128 && attack_delta <= attack_min + 255) {
            this->hit_values.physical_damage_min = (uint8_t)attack_min;
            this->hit_values.physical_damage_spread = (uint8_t)attack_delta;
        } else {
            this->hit_values.physical_damage_min = (uint8_t)(attack_min / PHYSICAL_DAMAGE_15X_MULT < PHYSICAL_DAMAGE_VALUE_MASK ? attack_min / PHYSICAL_DAMAGE_15X_MULT : PHYSICAL_DAMAGE_VALUE_MASK) | PHYSICAL_DAMAGE_15X_FLAG;
            this->hit_values.physical_damage_spread = (uint8_t)(attack_delta / PHYSICAL_DAMAGE_15X_MULT < 0xff ? attack_delta / PHYSICAL_DAMAGE_15X_MULT : 0xff);
        }
    } else if (attack_type == 1) {
        this->hit_values.special_damage_min = (uint8_t)attack_min;
        this->hit_values.special_damage_spread = (uint8_t)attack_delta;
    } else if (attack_type == 2) {
        this->hit_values.magic_damage_min = (uint8_t)(-attack_min);
        this->hit_values.magic_damage_spread = (uint8_t)(-attack_delta);
    } else if (attack_type == 3) {
        this->unit_attrs |= ATTR_PIERCING;
        this->hit_values.physical_damage_min = (uint8_t)attack_min;
        this->hit_values.physical_damage_spread = (uint8_t)attack_delta;
    }
    if (data.attack != -1) {
        this->hit_values.attack = (int16_t)data.attack;
    }
    this->hit_values.skill_levels[0] = this->hit_values.attack;
    if (data.defence != -1) {
        this->protections.defense = (int16_t)data.defence;
    }
    if (data.absorption != -1) {
        this->protections.absorption = (int16_t)data.absorption;
    }
    if (data.charge != -1) {
        this->charge = (uint8_t)data.charge;
    }
    if (data.relax != -1) {
        this->relax = (uint8_t)data.relax;
    }
    for (int32_t i = 1; i < 6; i++) {
        int32_t prot = data.protection_magic[i-1];
        if (prot != -1) {
            this->protections.magic_protections[i] = (int16_t)prot;
        }
    }
    for (int32_t i = 1; i < 6; i++) {
        int32_t prot = data.protection_physical[i-1];
        if (prot != -1) {
            this->protections.weapon_protections[i] = (uint8_t)prot;
        }
    }
    if (data.type_id != -1) {
        this->typeId = (uint16_t)data.type_id;
    }
    if (data.face != -1) {
        this->face = (int8_t)data.face;
    }
    if (data.token_size != -1) {
        this->token_size = (int8_t)data.token_size;
    }
    if (data.movement_type != -1) {
        this->movement_type = (int8_t)data.movement_type;
    }
    if (data.withdraw != -1) {
        this->ai_state->withdraw = (uint32_t)data.withdraw;
    }
    if (data.wimpy != -1) {
        this->ai_state->wimpy = (uint32_t)data.wimpy;
    }
    if (data.see_invisible != -1) {
        this->ai_state->seeInvisible = (uint8_t)data.see_invisible;
    }
    if (data.experience != -1) {
        this->worth = data.experience;
    }
}

// HasEnchantment.
// 52c735 (client: 51a2d5) - HasEnchantment.
int32_t Unit::HasEnchantment(uint8_t spell_id) {
    return (this->enchantments & (1 << spell_id));
}

// 52f5bb (client: 51b54f) - clamped spell power for sphere: max(0, skill_levels[sphere] + mind - 30)
uint8_t Unit::GetSpellPower(uint8_t sphere) {
    // Both operands are read signed (52f5cf / 52f5da MOVSX); -1 is the "no skill" value.
    int32_t power = this->hit_values.skill_levels[sphere & 0xFF] + this->mind - 30;
    if (power < 0) {
        power = 0;
    }
    return power;
}

// 52f601 (client: 51b595)
void Unit::InitFromMonsterName(const std::string& name) {
    this->typeId = 0;

    // Search for monster by name in GetGameDataRes().monsters array
    int32_t idx = 26;
    while (idx < IntSize(GetGameDataRes().monsters)) {
        if (idx == 30) { // Skip index 30 and jump to 63.
            idx = 63;
        }
        if (name == GetGameDataRes().monsters[idx].name) {
            break;
        }
        idx++;
    }

    if (idx >= IntSize(GetGameDataRes().monsters)) {
        LogMessage("Invalid unit " + name + " created");
        return;
    }

    // Found monster - initialize unit
    this->itemDataID = idx;
    this->monster_info = &GetGameDataRes().monsters[idx];

    // Set base stats from monster data
    this->ApplyMonsterInfo(this->monster_info->Values());

    // Set server_id if extended data exists
    if (IntSize(this->monster_info->Values()) > 55) {
        const MonsterInfoData& data = this->monster_info->Values()[0];
        this->server_id = (uint16_t)data.server_id;
    }

    // Equip weapon and shield.
    for (int32_t i = 0; i < 2; i++) {
        if (i < IntSize(this->monster_info->equipped_items)) {
            const std::string& item_name = this->monster_info->equipped_items[i];
            if (!item_name.empty()) {
                if (StrFind(item_name, "Shield") != -1) {
                    this->UseItemOrStash(new Shield(item_name));
                } else {
                    this->UseItemOrStash(new Weapon(item_name));
                }
            }
        }
    }

    // Create spell book and add known spells
    const MonsterInfoData& data = this->monster_info->Values()[0];
    if (data.spell1_id > 0) {
        this->unit_attrs |= ATTR_HAS_SPELLBOOK;
        this->spell_book = new SpellBook();
    }

    for (int32_t i = 0; i < 3; i++) {
        int32_t spell_id = i == 0 ? data.spell1_id : i == 1 ? data.spell2_id : data.spell3_id;
        if (spell_id > 0) {
            Spell* spell = new Spell(spell_id);
            this->spell_book->SetSpell(spell_id, spell);
            this->ai_state->known_spells[i] = spell_id;
            
            int32_t probability = i == 0 ? data.spell_probability1 : i == 1 ? data.spell_probability2 : data.spell_probability3;
            this->ai_state->known_spell_probabilities[i] = probability * 0x147;
        }
    }

    // Set default skill level
    for (int32_t i = 1; i < 6; i++) {
        this->hit_values.skill_levels[i] = data.spell_power;
    }

    // Create full spell book with bitmask if extended data exists
    if (IntSize(this->monster_info->Values()) > 56) {
        uint32_t spell_mask = (uint32_t)data.known_spells_mask;
        if (spell_mask != 0 && spell_mask != 0xFFFFFFFF) {
            this->unit_attrs |= ATTR_HAS_SPELLBOOK | ATTR_MAGE;
            delete this->spell_book;
            this->spell_book = new SpellBook();

            // Add all spells matching bitmask
            for (int32_t spell_id = 1; spell_id <= spell::max_spell_id; spell_id++) {
                if ((spell_mask & (1 << spell_id)) != 0) {
                    Spell* spell = new Spell(spell_id);
                    this->spell_book->SetSpell(spell_id, spell);
                }
            }

            this->hit_values.skill_levels[1] = data.skill_fire;
            this->hit_values.skill_levels[2] = data.skill_water;
            this->hit_values.skill_levels[3] = data.skill_air;
            this->hit_values.skill_levels[4] = data.skill_earth;
            this->hit_values.skill_levels[5] = data.skill_astral;
        }
    }

    this->equipment_extra.AddToUnit(this);

    this->RecalcExperience();

    if (data.experience > 0) {
        this->worth = data.experience;
    }

    // Initialize eye and world state
    this->eye->SetPathMaskByMovement(this);
    g_Director->world->InitUnitCombatProfile(this);
}

// split from 52d94e (client: 51a673)
Inventory* Unit::DetachInventory() {
    Inventory* tmp = this->inventory;
    this->inventory = new Inventory();
    return tmp;
}


// 6363e8.
IMPLEMENT_SERIALIZABLE(Unit, Token, 1);

/*  Created by IMPLEMENT_SERIAL
// 6363e8
AFX_DATA CRuntimeClass Unit::classUnit =
{ "Unit", sizeof(Unit), 1, &Unit::CreateObject, &Token::classCObject, NULL };

CObject* PASCAL Unit::CreateObject() // 528a35
CRuntimeClass* Unit::GetRuntimeClass() const //528aa5

BinaryArchive& AFXAPI operator>>(BinaryArchive& ar, Unit* &pOb) //528ad3

//528ab5
static const AFX_CLASSINIT _init_Unit((CRuntimeClass*)&Unit::classUnit);
*/







/***************   Humanoid   *******************/

IMPLEMENT_SERIALIZABLE(Humanoid, Unit, 1);
/*
* Humanoid::classHumanoid   636400
* CreateObject     52fee4
* GetRuntimeClass  52ff54
* _init_Humanoid   52ff64
* operator>>       52ff82
*/


// 55c760 (client: 5374ea)
void Humanoid::Serialize(BinaryArchive& ar) {
    Unit::Serialize(ar);
    if (ar.IsStoring()) {
        ar.Write(&this->main_sphere, 0x18);
        for (int32_t i = 1; i < 13; i++) {
            ar.WriteObject(this->equipment[i]);
        }
    } else {
        ar.Read(&this->main_sphere, 0x18);
        for (int32_t i = 1; i < 13; i++) {
            this->equipment[i] = (Item*)ar.ReadObject(SERIAL_CLASS(Item));
        }
    }
}

// 52ff9e (client: 51bd6f)
Humanoid::Humanoid() {
    this->InitStats();
}

// 52fff2 (client: 51bdc3)
Humanoid::Humanoid(const TokenPos *tpos)
 :Unit(tpos) {
    this->InitStats();
}

// 53004c (client: 51be1d)
void Humanoid::InitStats() {
    for (int32_t i = 0; i < 13; i++) {
        this->equipment[i] = nullptr;
    }

    this->main_sphere = 0;

    for (int32_t i = 0; i < 5; i++) {
        this->experience_per_sphere[i] = 0;
    }

    this->body = 30;
    this->mind = 30;
    this->reaction = 30;
    this->spirit = 30;
    this->hp_max = 50;
    this->hp = 50;
    this->speed = 16;
    this->eye->rotation_speed = 8;
    this->charge = 8;
    this->relax = 4;
    this->hit_values.physical_damage_min = 1;
    this->hit_values.physical_damage_spread = 2 - this->hit_values.physical_damage_min;

    this->eye->SetPathMaskByMovement(this);
}

// 53015b (client: 51bf2c)
Humanoid::~Humanoid() {
    Humanoid::ReleaseObjects();
}

// 55ab26 (client: 536c9c)
void Humanoid::FixupPointers() {
    Unit::FixupPointers();
}

// 57bb50 (client: 54c710)
int32_t Humanoid::IsUnit() {
    return 1;
}

// 57bb60 (client: 54c720)
int32_t Humanoid::IsHumanoid() {
    return 1;
}

// 5301ac (client: 51bf7d)
void Humanoid::ReleaseObjects() {
    Unit::ReleaseObjects();
    for (int i = 1; i < this->equipment.size(); i++) {
        Item*& rEq = this->equipment[i];
        if (rEq) {
            delete rEq;
            rEq = nullptr;
        }
    }
}

// 5303e3 (client: 51c1af)
Item* Humanoid::UseItem(Item* item) {
    if (dynamic_cast<const Armor*>(item) != nullptr || dynamic_cast<const Weapon*>(item) != nullptr || dynamic_cast<const Shield*>(item) != nullptr) {
        int32_t suitable_for = item->world_equip->Values().data()->suitable_for;
        if ((suitable_for & equip_suitable::warrior) == 0 && (this->unit_attrs & Unit::ATTR_MAGE) == 0) {
            return item;
        }
        if ((suitable_for & equip_suitable::mage) == 0 && (this->unit_attrs & Unit::ATTR_MAGE) != 0) {
            return item;
        }
    }
    return item->Equip(this);
}

// 5304b2 (client: 51c274)
void Humanoid::UseItemOrStash(Item *item) {
    Item *itm = this->UseItem(item);
    if (itm) {
        this->inventory->PutItemIntoBagAtDefault(itm);
    }
}

// 5304e8 (client: 51c2aa)
Item *Humanoid::Unequip(Item* item) {
    if (item) {
        item->Unequip(this);
    }
    return item;
}


// 530511 (client: 51c2d3)
void Humanoid::UnequipAll() {
    for (int i = 1; i < this->equipment.size(); i++) {
        Item *itm = this->equipment[i];
        this->Unequip(itm);
        this->inventory->PutItemIntoBagAtDefault(itm);
    }
}

// 53111b (client: 51ceb7)
void Humanoid::AwardKillMoney(Unit* unit) {
    if (g_Director->server->multiplayer == 0) {
        return;
    }
    if (unit->IsHumanoid() != 0) {
        return;
    }
    if (this->hp < 0) {
        return;
    }
    this->pOwner->AddMoney(unit->worth, 1);
}

// 5315ec (client: 51d2a7)
void Humanoid::RecalcStats() {
    const bool fighter = (this->unit_attrs & Unit::ATTR_MAGE) == 0;
    const bool female = (this->typeId == unit_type::hero_fighter_female || this->typeId == unit_type::hero_mage_female);

    uint16_t max_body, max_reaction, max_mind, max_spirit;

#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    // set_*_max_parameters hooks (531650/53166C/531696/5316B8): the
    // class/gender stat caps come from config (defaults = retail values)
    const MainCharacterParameters& caps = fighter
        ? (female ? g_Director->config.WarriorFemaleMaxParameters : g_Director->config.WarriorMaleMaxParameters)
        : (female ? g_Director->config.MageFemaleMaxParameters : g_Director->config.MageMaleMaxParameters);
    max_body = caps.Body;
    max_reaction = caps.Reaction;
    max_mind = caps.Mind;
    max_spirit = caps.Spirit;
#elif defined(A2CLIENT) && defined(A2TANGAR_HAT)
    // character_stats hook (client 51D2D8): stat ceiling 100 for all
    // stats on the Tangar client (Tangar balance change)
    max_body = 100;
    max_reaction = 100;
    max_mind = 100;
    max_spirit = 100;
#else
    if (fighter) {
        if (female) {
            max_body = 50;
            max_reaction = 52;
            max_mind = 46;
            max_spirit = 48;
        } else {
            max_body = 52;
            max_reaction = 50;
            max_mind = 48;
            max_spirit = 46;
        }
    } else {
        if (female) {
            max_body = 46;
            max_reaction = 48;
            max_mind = 50;
            max_spirit = 52;
        } else {
            max_body = 48;
            max_reaction = 46;
            max_mind = 52;
            max_spirit = 50;
        }
    }
#endif

    this->body = (std::min)(static_cast<int32_t>(this->body), max_body + this->equipment_extra.body);
    this->reaction = (std::min)(static_cast<int32_t>(this->reaction), max_reaction + this->equipment_extra.reaction);
    this->mind = (std::min)(static_cast<int32_t>(this->mind), max_mind + this->equipment_extra.mind);
    this->spirit = (std::min)(static_cast<int32_t>(this->spirit), max_spirit + this->equipment_extra.spirit);

    this->hp_max = static_cast<int16_t>(this->body * (fighter ? 2 : 1));
    if (this->hp_max > 0) {
        const double exp_factor = std::log(static_cast<double>(this->experience) / 5000.0 + 1.0) / std::log(1.1);
        this->hp_max = static_cast<int16_t>(this->hp_max + (fighter ? 2.0 : 1.0) * exp_factor);
        const double body_factor = std::pow(1.1, static_cast<double>(this->body)) / 100.0 + 1.0;
        this->hp_max = static_cast<int16_t>(this->hp_max * body_factor);
    }

    if (this->mp_max == 0) {
        this->mp = 0;
    } else {
        this->mp_max = static_cast<int16_t>(this->spirit * 2);
        const double exp_factor = std::log(static_cast<double>(this->experience) / 5000.0 + 1.0) / std::log(1.1);
        this->mp_max = static_cast<int16_t>(this->mp_max + (fighter ? 1.0 : 2.0) * exp_factor);
        const double spirit_factor = std::pow(1.1, static_cast<double>(this->spirit)) / 100.0 + 1.0;
        this->mp_max = static_cast<int16_t>(this->mp_max * spirit_factor);
    }

    this->scan_range = static_cast<uint16_t>(((this->mind + this->reaction) / 25.0 + 4.0) * 256.0);
    int capacity_100g = this->body * 10;
#ifdef A2TANGAR_HAT
    // replace_human_carrying_body_with_reaction hook (531A0B): circle witches carry by reaction, not body
    if (this->pOwner != nullptr && circle::Circle(this) > 0 && (this->unit_attrs & Unit::ATTR_MAGE) != 0 && (this->typeId == unit_type::hero_fighter_female || this->typeId == unit_type::hero_mage_female)) {
        capacity_100g = this->reaction * 10;
    }

    // Each completed circle adds 5% of base carrying capacity, in any order (+35% for all seven).
    if (g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN && this->pOwner != nullptr && this->pOwner->main_unit == this) {
        if (const PlayerInfo* pi = PI_Get(this->pOwner)) {
            const int completed = static_cast<int>(std::bitset<7>(pi->CompletedCircles).count());
            capacity_100g += capacity_100g * 5 * completed / 100;
        }
    }
#endif
    // The speed penalty starts 100 g above the weight the character can carry.
    this->carrying_body_100g = static_cast<int16_t>(capacity_100g + 1);

    this->speed = (this->reaction < 12) ? this->reaction : this->reaction / 5 + 12;
    if (this->typeId == unit_type::cavalry_a || this->typeId == unit_type::cavalry_b) { // Horse-riders, with sword and with lance.
        this->speed += 10;
    }

    this->carrying_weight_100g = this->equipped_weight_100g;
    if (this->inventory) {
        if (this->inventory->total_weight < 64000) {
            this->carrying_weight_100g = static_cast<uint16_t>(this->carrying_weight_100g + (this->inventory->total_weight / 2));
        }  else {
            this->carrying_weight_100g = 32000;
        }
    }

    if (this->carrying_body_100g != 0 && this->carrying_body_100g <= this->carrying_weight_100g) {
        const uint16_t penalty = this->carrying_weight_100g / this->carrying_body_100g;
        const int16_t adjusted = static_cast<int16_t>(this->speed) - penalty;
        this->speed = static_cast<uint16_t>(adjusted < 6 ? 6 : adjusted);
    }

#ifdef A2TANGAR_HAT
    // set_char_min_speed hook (531B72): clamp the computed speed into the
    // ServerID-dependent range (EASY 15..15 ... beyond HARD 8..35)
    {
        uint16_t min_speed = 8, max_speed = 35;
        switch (g_Director->config.ServerID) {
            case EASY: min_speed = 15; max_speed = 15; break;
            case KIDS: min_speed = 12; max_speed = 21; break;
            case NIVAL: min_speed = 11; max_speed = 23; break;
            case MEDIUM: min_speed = 10; max_speed = 25; break;
            case HARD: min_speed = 9; max_speed = 30; break;
            default: break;
        }
        if (this->speed < min_speed) {
            this->speed = min_speed;
        }
        if (this->speed > max_speed) {
            this->speed = max_speed;
        }
    }
#endif

    const double body_pow = std::pow(1.1, static_cast<double>(this->body));
    this->hit_values.physical_damage_spread = static_cast<uint8_t>(body_pow / 20.0);
    this->hit_values.physical_damage_min = this->hit_values.physical_damage_spread;

    const double reaction_pow = std::pow(1.1, static_cast<double>(this->reaction));
    this->hit_values.attack = static_cast<uint16_t>((body_pow + reaction_pow) / 5.0);

    for (int i = 1; i < static_cast<int>(this->hit_values.skill_levels.size()); i++) {
        this->hit_values.skill_levels[i] = this->base_hit_values.skill_levels[i];
    }

#ifdef A2TANGAR_HAT
    // imp_Experience5 (531C52) & imp_Experience6 (531D03): raise skill cap to MAX_SKILL.
    const int16_t max_skill = static_cast<int16_t>(g_Director->config.max_skill);
#else
    const int16_t max_skill = 100;
#endif
    for (int i = 1; i < static_cast<int>(this->hit_values.skill_levels.size()); i++) {
        if (this->hit_values.skill_levels[i] > max_skill) {
            this->hit_values.skill_levels[i] = max_skill;
        }
        if (this->hit_values.skill_levels[i] < 0) {
            this->hit_values.skill_levels[i] = 0;
        }
    }

    for (int i = 1; i < static_cast<int>(this->hit_values.skill_levels.size()); i++) {
        const int16_t base = (this->hit_values.skill_levels[i] > max_skill)
            ? max_skill
            : this->hit_values.skill_levels[i];
        this->hit_values.skill_levels[i] = base + this->equipment_extra.hit_values.skill_levels[i];
    }

    if (this->hit_values.physical_damage_type != 0 && this->hit_values.physical_damage_type < this->hit_values.skill_levels.size()) {
        const int16_t lvl = this->hit_values.skill_levels[this->hit_values.physical_damage_type];
        this->hit_values.attack = this->hit_values.attack + lvl * 3;
        this->hit_values.physical_damage_min = static_cast<uint8_t>(this->hit_values.physical_damage_min + (lvl / 5));
    }

    this->hit_values.special_damage_min = 0;
    this->hit_values.special_damage_spread = 0;
    this->hit_values.magic_damage_min = 0;
    this->hit_values.magic_damage_spread = 0;

    this->protections.Clear();
    this->protections.defense = this->reaction / 3;
    for (size_t i = 1; i < this->protections.magic_protections.size(); i++) {
        this->protections.magic_protections[i] = this->spirit / 2;
    }

    this->equipment_extra.AddToUnit(this);

    if (this->hp > this->hp_max) {
        this->hp = this->hp_max;
    }

    if (this->mp > this->mp_max) {
        this->mp = this->mp_max;
    }
    if (this->mp < 0) {
        this->mp = 0;
    }

    if (!this->pOwner) {
        this->mana_threshold = this->mp_max;
    } else {
        this->mana_threshold = static_cast<int16_t>((this->pOwner->mana_percent * mp_max) / 100);
    }

#ifdef A2TANGAR_HAT
    if (this->eye != nullptr) {
        int32_t rot = this->speed + this->equipment_extra.rotation_speed;
        this->eye->rotation_speed = (std::max)(1, (std::min)(255, rot));
    }
#else
    if (this->eye) {
        this->eye->rotation_speed = static_cast<uint8_t>(this->speed);
    }
#endif

    this->protections.defense = (std::max)(int32_t{0}, static_cast<int32_t>(this->protections.defense));
    this->protections.absorption = (std::max)(int32_t{0}, static_cast<int32_t>(this->protections.absorption));
    this->carrying_weight_100g = (std::max)(int32_t{0}, static_cast<int32_t>(this->carrying_weight_100g));

    const uint16_t max_magic = this->spirit / 2 + 70;
    const uint16_t ceiling = (std::min)(uint16_t{100}, max_magic);
    for (size_t i = 1; i < this->protections.magic_protections.size(); i++) {
        uint16_t value = this->protections.magic_protections[i];
#ifdef A2TANGAR_HAT
        // imp_limit_magic_resist_wrapper hook (532243): per-class/gender
        // resist caps from config clamp the retail spirit-based ceiling more
        const MainCharacterParameters& resist_caps = fighter
            ? (female ? g_Director->config.WarriorFemaleMaxParameters : g_Director->config.WarriorMaleMaxParameters)
            : (female ? g_Director->config.MageFemaleMaxParameters : g_Director->config.MageMaleMaxParameters);
        uint16_t resist_limit = 100;
        switch (i) {
            case 1: resist_limit = resist_caps.ResistFire; break;
            case 2: resist_limit = resist_caps.ResistWater; break;
            case 3: resist_limit = resist_caps.ResistAir; break;
            case 4: resist_limit = resist_caps.ResistEarth; break;
            case 5: resist_limit = resist_caps.ResistAstral; break;
        }
        this->protections.magic_protections[i] = (std::min)((std::min)(value, ceiling), resist_limit);
#else
        this->protections.magic_protections[i] = (std::min)(value, ceiling);
#endif
    }

    if (this->spell_book != nullptr) {
        this->spell_book->RefreshForHumanoid(this);
    }
}

// 537199 (client: 5211ee)
uint32_t Humanoid::RecalcExperience() {
    uint32_t exps = 0;
    for (uint32_t ex : this->experience_per_sphere) {
        exps += ex;
    }

    this->worth = (exps * 0.01);
    return this->worth;
}

#ifdef A2TANGAR_HAT
// Bonus for every completed circle, in any order:
// 1st +10%, 2nd +15%, 3rd +20% ... 7th +40% (+175% for all seven).
static int CompletedCircleBonusPercent(const Unit* unit) {
    const PlayerInfo* pi = PI_Get(unit->pOwner);
    if (pi == nullptr) {
        return 0;
    }

    int percent = 0;
    for (int i = 1; i <= 7; ++i) {
        if ((pi->CompletedCircles & (1u << (i - 1))) != 0) {
            percent += 5 + 5 * i;
        }
    }
    return percent;
}

// Weapon XP per hit for a warrior/amazon.
// Weapon numbers: 1 sword, 2 axe, 3 bludgeon, 4 pike, 5 bow.
static uint32_t FighterWeaponExperience(const Unit* unit, uint32_t exp, int weapon, int main_weapon, const int (&skills)[6]) {
    const bool warrior = unit->typeId == unit_type::hero_fighter_male;
    const bool amazon = unit->typeId == unit_type::hero_fighter_female;

    // Does weapon w get the x1.5 bonus: skill above 100 and a bonus weapon
    const auto has_bonus = [&](int w) {
        // warrior: axe or bludgeon; amazon: pike or bow
        return skills[w] > 100 &&
            ((warrior && (w == weapon_attack::axe || w == weapon_attack::bludgeon)) || (amazon && (w == weapon_attack::pike || w == weapon_attack::shooting)));
    };

    // Circle steps: current circle (0..7) plus completed circles (0..7), 50/50
    uint32_t circle_steps = circle::Circle(unit);
    // Player data that stores completed circles
    const PlayerInfo* info = (g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN && unit->pOwner != nullptr)
        ? PI_Get(unit->pOwner)
        : nullptr;
    // Skip if the unit has no player data
    if (info != nullptr) {
        // Check circles 1..7
        for (int i = 0; i < 7; ++i) {
            // One step for each completed circle, any order
            if ((info->CompletedCircles & (1u << i)) != 0) ++circle_steps;
        }
    }
    // Circle bonus: +10% per step, up to x2.4 (10000 = x1)
    const uint64_t circle_mult = 10000 + 1000 * circle_steps;

    // XP of this hit for a non-main melee weapon w
    const auto non_main_exp = [&](int w) {
        // Base part of the XP (10000 = 100%): sword 45%
        uint64_t share = 4500;
        // axe: 32.5%
        if (w == 2) share = 3250;
        // bludgeon: 33.75%
        if (w == 3) share = 3375;
        // pike: 30%
        if (w == 4) share = 3000;
        // x1.5 for a bonus weapon above skill 100
        if (has_bonus(w)) share = share * 3 / 2;
        // base part times the circle bonus, rounded up
        return static_cast<uint32_t>((exp * circle_mult * share + 99999999) / 100000000);
    };

    // Hit with a non-main weapon
    if (weapon != main_weapon) {
        // bow: full XP, no penalty and no bonuses
        if (weapon == weapon_attack::shooting) return exp;
        // melee: its part of the XP plus the circle bonus
        return non_main_exp(weapon);
    }

    // Main weapon: no circle bonus by itself, only its own x1.5
    const uint32_t main_exp = has_bonus(weapon) ? exp + (exp + 1) / 2 : exp;

    // Find the strongest non-main melee weapon of this character
    uint64_t best_non_main = 0;
    for (int w = 1; w <= 4; ++w) {
        // the main weapon does not compete with itself
        if (w != main_weapon) best_non_main = (std::max)(best_non_main, static_cast<uint64_t>(non_main_exp(w)));
    }

    // Main weapon grows only when a non-main weapon would pass it
    return (std::max)(main_exp, static_cast<uint32_t>(best_non_main));
}
#endif

// 530745 (client: 51c507)
void Humanoid::AddExperience(uint32_t new_exp, Unit* target, int32_t sphere) {
    if (this->pOwner == nullptr) {
        return;
    }
    #ifndef A2CLIENT
    // imp_GMNoLevelUp hook (530745): full GMs (GMF_ANY) don't level up
    if ((this->pOwner->flags & GMF_ANY) == GMF_ANY) {
        return;
    }
    #endif
    if (g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE &&
        g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN) {
        return;
    }

    if (this->typeId < unit_type::hero_fighter_male || this->typeId >= unit_type::monster_first) {
        return;
    }

    if (target != nullptr && target->summoned != 0) {
        return;
    }

    new_exp = static_cast<uint32_t>(new_exp * ((double)this->mind / 30.0 + 0.25));
#ifdef A2TANGAR_HAT
    // Tier 5 monsters already give a lot of XP: skip mage circle and server bonuses.
    bool tier5_target = false;
    if (target != nullptr && target->monster_info != nullptr) {
        // Tier 5 names end with "5": "Dragon.5", "Necro_Male5"
        const std::string& monster_name = target->monster_info->name;
        tier5_target = !monster_name.empty() && monster_name.back() == '5';
    }

    // circle_experience hook (5307A3): off-sphere experience is scaled up
    // for circle members
    // No circle or server bonuses for tier 5 monsters or co-op campaign
    if (!tier5_target && g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN) {
        int32_t eff_sphere = sphere;
        if ((this->unit_attrs & Unit::ATTR_MAGE) == 0) {
            eff_sphere = this->hit_values.physical_damage_type;
        }
        // Circle multiplier: now mages only, on non-main spheres
        if ((this->unit_attrs & Unit::ATTR_MAGE) != 0 && eff_sphere != this->main_sphere && eff_sphere != 5 && eff_sphere != 0 && circle::Circle(this) != 0) {
            // Current circle bonus plus the completed circles bonus.
            const double circle_mult = circle::ExperienceMultiplier(this) + CompletedCircleBonusPercent(this) / 100.0;
            new_exp = static_cast<uint32_t>(new_exp * circle_mult);
        }

        const int32_t server_id = g_Director->config.ServerID;
        const bool is_mage = (this->unit_attrs & Unit::ATTR_MAGE) != 0;
        if (server_id >= EASY && this->pOwner != nullptr && !this->pOwner->is_ai &&
            eff_sphere >= 1 && eff_sphere <= 5 && (server_id <= NIVAL || (is_mage && eff_sphere == 5))) {
            // Skill for the server bonus: mage - trained sphere; fighter - main weapon
            const int16_t skill = this->base_hit_values.skill_levels[is_mage ? eff_sphere : this->main_sphere];
            uint32_t bonus_pct = 0;

            // Boost low-skill combat experience on servers with ServerID <= 3 (EASY..NIVAL).
            if (server_id <= NIVAL) {
                const bool is_solo = IsSoloPlayer(this);
                if (server_id == EASY) {
                    bonus_pct += 30;
                    if (is_mage) bonus_pct += 20;
                    if (!is_solo) bonus_pct += 25;
                } else if (server_id == KIDS) {
                    if (skill < 10) bonus_pct += 50;
                    else if (skill < 20) bonus_pct += 40;
                    else if (skill < 30) bonus_pct += 30;
                    else if (skill < 40) bonus_pct += 20;
                    else if (skill < 50) bonus_pct += 10;

                    if (is_mage) {
                        if (skill < 10) bonus_pct += 20;
                        else if (skill < 20) bonus_pct += 15;
                        else if (skill < 30) bonus_pct += 10;
                        else if (skill < 40) bonus_pct += 5;
                    }
                    if (!is_solo) bonus_pct += 15;
                } else if (server_id == NIVAL) {
                    uint32_t tier = 0;
                    if (skill < 10) tier = 30;
                    else if (skill < 20) tier = 20;
                    else if (skill < 30) tier = 10;
                    else if (skill < 40) tier = 5;

                    bonus_pct += tier;            // everyone
                    if (is_mage) bonus_pct += tier; // mages: same table on top
                    if (!is_solo) bonus_pct += 10;
                }
            }

            // Sphere 5 is Astral for mages and Shooting for fighters.
            // (only mages receive this bonus)
            if (is_mage && eff_sphere == 5) {
                // Add 50% on #1, then 25 percentage points per server up to 150% on #5.
                if (server_id < NIGHTMARE) {
                    bonus_pct += 50 + 25 * (server_id - EASY);
                } else {
                    // #6+: flat 150%
                    bonus_pct += 150;
                }
            }

            if (bonus_pct != 0) {
                new_exp = static_cast<uint32_t>(static_cast<uint64_t>(new_exp) * (100 + bonus_pct) / 100);
            }
        }
    }
#endif

    // Diminishing returns: reduce XP if this unit was killed multiple times this session.
    if (target != nullptr) {
        for (int i = 0; i < IntSize(this->mob_kills_in_session); i++) {
            if (this->mob_kills_in_session[i].server_id == target->server_id) {
                new_exp = (new_exp * 10) / (this->mob_kills_in_session[i].kills + 10);
                break;
            }
        }
    }

    if (target != nullptr && target->hp >= 0) {
        if (target->pOwner == nullptr || target->pOwner == this->pOwner) {
            return;
        }
        if (g_Director->world != nullptr && (g_Director->world->diplomacy.diplomacy[target->pOwner->player_id][this->pOwner->player_id] & DIPLO_ALLIANCE) != 0) {
            return;
        }
    }

    // Sync current active skill levels from the base values before processing.
    for (int i = 1; i <= 5; i++) {
        this->hit_values.skill_levels[i] = this->base_hit_values.skill_levels[i];
    }

    bool leveled_up = false;
    uint32_t update_mask = 0;
#ifdef A2TANGAR_HAT
    // imp_Experience1 (530D47), imp_Experience2 (530AEA), imp_Experience3 (530918):
    // raise skill cap from 100 to MAX_SKILL.
    const int16_t max_skill = static_cast<int16_t>(g_Director->config.max_skill);
#else
    const int16_t max_skill = 100;
#endif

    if ((this->unit_attrs & Unit::ATTR_MAGE) == 0) {
        // Fighter: physical attack XP goes to the weapon combat sphere.
        int phys_sphere = this->hit_values.physical_damage_type;
        if (sphere == 0 && phys_sphere != weapon_attack::unarmed && this->hit_values.skill_levels[phys_sphere] < max_skill) {
#ifdef A2TANGAR_HAT
            // Apply the weapon rules to the XP of this hit (including tier 5 monsters)
            // Skill levels by weapon number 1..5 (0 is unused)
            const int skills[6] = {0, this->hit_values.skill_levels[1], this->hit_values.skill_levels[2],
                                   this->hit_values.skill_levels[3], this->hit_values.skill_levels[4],
                                   this->hit_values.skill_levels[5]};
            new_exp = FighterWeaponExperience(this, new_exp, phys_sphere, this->main_sphere, skills);
#else
            // Secondary spheres gain XP at 1/8 the normal rate.
            if (phys_sphere != this->main_sphere && phys_sphere != weapon_attack::shooting) {
                new_exp = (new_exp + 7) / 8;
            }
#endif

            new_exp = ClampExperienceGain(new_exp, this->hit_values.skill_levels[phys_sphere]);
            this->experience_per_sphere[phys_sphere - 1] += new_exp;
            this->experience += new_exp;

            leveled_up = ExperienceTable::GetExp(this->hit_values.skill_levels[phys_sphere] + 1) <= this->experience_per_sphere[phys_sphere - 1];
            update_mask = 0x100u << (phys_sphere - 1);

            if (leveled_up) {
                for (int i = 1; i <= 5; i++) {
                    this->hit_values.skill_levels[i] = this->base_hit_values.skill_levels[i];
                }
                this->hit_values.skill_levels[phys_sphere]++;
                for (int i = 1; i <= 5; i++) {
                    this->base_hit_values.skill_levels[i] = this->hit_values.skill_levels[i];
                }
                if (this->pOwner->is_ai == 0) {
                    g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_SPHERE_LEVELUP, phys_sphere | ((uint32_t)this->server_id << 16), this->pOwner);
                }
            }
        }
    } else {
        // Mage: XP goes to the specified sphere.
        if (sphere > 0 && this->hit_values.skill_levels[sphere] < max_skill) {
            // Secondary spheres gain XP at 1/8 the normal rate.
            if (sphere != this->main_sphere && sphere != 5) {
                new_exp = (new_exp + 7) / 8;
            }

            new_exp = ClampExperienceGain(new_exp, this->hit_values.skill_levels[sphere]);
            this->experience_per_sphere[sphere - 1] += new_exp;
            this->experience += new_exp;

            leveled_up = ExperienceTable::GetExp(this->hit_values.skill_levels[sphere] + 1) <= this->experience_per_sphere[sphere - 1];
            update_mask = 0x100u << (sphere - 1);

            if (leveled_up) {
                for (int i = 1; i <= 5; i++) {
                    this->hit_values.skill_levels[i] = this->base_hit_values.skill_levels[i];
                }
                this->hit_values.skill_levels[sphere]++;
                if (this->pOwner->is_ai == 0) {
                    g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_SPHERE_LEVELUP, sphere | ((uint32_t)this->server_id << 16), this->pOwner);
                }
                for (int i = 1; i <= 5; i++) {
                    this->base_hit_values.skill_levels[i] = this->hit_values.skill_levels[i];
                }
                this->spell_book->RefreshForHumanoid(this);
            }
        }
    }

    // Post-processing: recalculate stats and notify clients.
    if (leveled_up) {
        this->RecalcStats();
        g_Director->net_main.SendUnitUpdate(this, nullptr, update_mask | UNIT_UPD_COMBAT_STATS, EQUIP_SLOTS_ALL, 0, 0);
    } else {
        if (new_exp != 0) {
            g_Director->net_main.SendUnitUpdate(this, nullptr, update_mask, EQUIP_SLOTS_ALL, 0, 0);
        }
        // Apply equipment bonuses on top of base skill levels.
        for (int i = 1; i <= 5; i++) {
            int16_t base = (this->hit_values.skill_levels[i] < max_skill) ? this->hit_values.skill_levels[i] : max_skill;
            this->hit_values.skill_levels[i] = base + this->equipment_extra.hit_values.skill_levels[i];
        }
    }

    // Trigger periodic save when XP is gained in tournament mode (suppressed mid-mission in campaign).
    if (new_exp != 0 && g_Director->server->multiplayer != 0 && GetTicksMs() - this->pOwner->last_save_tick > 15000 &&
        !(g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && g_Director->campaign.in_mission)) {
        g_Director->server->SaveCharacter(this);
    }
}

// 530e52 (client: 51cc07)
void Humanoid::AwardKillExperience(Unit* unit, int32_t spell_id) {
    if (unit == nullptr) {
        return;
    }
    if (spell_id != 0 && (this->unit_attrs & Unit::ATTR_MAGE) == 0) {
        return;
    }
    int32_t sphere = 0;
    if (spell_id != 0 && (this->unit_attrs & Unit::ATTR_MAGE) != 0) {
        sphere = GetGameDataRes().spells[spell_id].Values().data()->sphere;
    }
    this->AddExperience((int32_t)(unit->worth * 0.5), unit, sphere);
    bool found = false;
    for (int32_t i = 0; i < IntSize(this->mob_kills_in_session); i++) {
        if (this->mob_kills_in_session[i].server_id == unit->server_id) {
            this->mob_kills_in_session[i].kills++;
            found = true;
            break;
        }
    }
    if (!found) {
        if (IntSize(this->mob_kills_in_session) >= 5) {
            VecRemoveAt(this->mob_kills_in_session, 0);
        }
        SessionMobKill entry;
        entry.server_id = unit->server_id;
        entry.kills = 0;
        this->mob_kills_in_session.push_back(entry);
    }
}

// 530fc1 (client: 51cd64)
void Humanoid::AwardDamageExperience(Unit* unit, uint32_t damage, int32_t spell_id) {
    if (spell_id != 0 && (this->unit_attrs & Unit::ATTR_MAGE) == 0) {
        return;
    }
    int32_t sphere = 0;
    if (spell_id != 0 && (this->unit_attrs & Unit::ATTR_MAGE) != 0) {
        sphere = GetGameDataRes().spells[spell_id].Values().data()->sphere;
    }
    if (unit != nullptr && unit->hp_max > 0 && unit->pOwner != nullptr && unit->pOwner->is_ai) {
        int32_t xp = (int32_t)(unit->worth * 0.5 * damage / unit->hp_max + 1.0);
        this->AddExperience(xp, unit, sphere);
    }
}

// 531090 (client: 51ce2b)
void Humanoid::AwardCastExperience(Unit*, int32_t spell_id) {
    int32_t sphere = 0;
    if (spell_id != 0 && (this->unit_attrs & Unit::ATTR_MAGE) != 0) {
        sphere = GetGameDataRes().spells[spell_id].Values().data()->sphere;
    }
    if (sphere == 0) {
        return;
    }
    int32_t mana_cost = GetGameDataRes().spells[spell_id].Values().data()->mana_cost;
    int32_t xp = (int32_t)(mana_cost * 0.5 + 0.5);
    this->AddExperience(xp, nullptr, sphere);
}

// 530394 (client: 51c162)
int32_t Humanoid::GetCorpseDecayTime() {
    if (this->monster_info->Values().empty()) {
        return 8;
    }
    int32_t val = this->monster_info->Values().data()->protection_magic[4];
    if (val == -1) {
        return 8;
    }
    return val;
}

// Copy stats and equipment from another humanoid.
// 530231 (client: 51c002) - Copy stats and equipment from another humanoid.
void Humanoid::CopyFrom(Humanoid* other) {
    this->Unit::CopyFrom(other);

    for (int32_t i = 0; i < this->equipment.size(); i++) {
        delete this->equipment[i];
        if (other->equipment[i] != nullptr) {
            this->equipment[i] = new Armor((Armor*)other->equipment[i]);
        } else {
            this->equipment[i] = nullptr;
        }
    }

    this->main_sphere = other->main_sphere;
    for (int32_t i = 0; i < this->experience_per_sphere.size(); i++) {
        this->experience_per_sphere[i] = other->experience_per_sphere[i];
    }
}

#ifdef A2TANGAR_HAT
bool Humanoid::IsRegularCharacter() const {
    return !this->name.empty() && !IsSoloPlayer(this) && circle::CircleFromName(this->name) == 0;
}

// Apply one death or respawn penalty to a single weapon skill or magic sphere.
// mult is the fraction of XP kept (0.9 keeps 90%). The caller sums the updated XP.
void Humanoid::ApplyDeathPenaltyToSphere(uint32_t sphere, double mult) {
    // Skill IDs run from 1 to 5, but the XP array starts at 0.
    uint32_t& exp = this->experience_per_sphere[sphere - 1];
    exp = static_cast<uint32_t>(exp * mult);

    // Both death and respawn can reduce XP. Keep the starter skill at level 1 on EASY.
    // Without this check at both stages, respawning could still drop 100 XP to 90.
    if (sphere == this->main_sphere && g_Director->config.ServerID == EASY &&
        this->pOwner != nullptr && this->pOwner->main_unit == this && this->IsRegularCharacter()) {
        exp = std::max<uint32_t>(exp, ExperienceTable::GetExp(1));
    }
}
#endif

// 53116b (client: 51cefe) - Reduce humanoid's skills and revive the unit.
void Humanoid::ReviveWithPenalty() {
    #ifndef A2CLIENT
    // player_respawned_init hook (53118A)
    if (this->pOwner != nullptr) {
        Printf("Player %s respawned.\n", this->pOwner->name.c_str());
    }
    #endif
    this->experience = 0;
    #ifndef A2CLIENT
    // imp_GMNoLevelDown hook (53126B): full GMs (GMF_ANY) skip the
    // respawn experience penalty
    if (!(this->pOwner != nullptr && (this->pOwner->flags & GMF_ANY) == GMF_ANY))
    #endif
    for (int32_t i = 1; i < 6; i++) {
        if (g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH || g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
            this->hit_values.skill_levels[i] = 70;
            this->experience_per_sphere[i - 1] = ExperienceTable::GetExp(this->hit_values.skill_levels[i]);
            this->experience += this->experience_per_sphere[i - 1];
        } else if (g_Director->server_config.gameType == GAME_TYPE_ARENA || g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
            this->experience += this->experience_per_sphere[i - 1];
            this->hit_values.skill_levels[i] = ExperienceTable::GetLevel(this->experience_per_sphere[i - 1]);
        } else {
            #ifdef A2TANGAR_HAT
            // player_respawned hook (531278): respawn experience multiplier
            // from config (retail: integer *9/10)
            this->ApplyDeathPenaltyToSphere(i, g_Director->config.RespawnExpMult2);
            #else
            this->experience_per_sphere[i - 1] = (this->experience_per_sphere[i - 1] * 9) / 10;
            #endif
            this->experience += this->experience_per_sphere[i - 1];
            this->hit_values.skill_levels[i] = ExperienceTable::GetLevel(this->experience_per_sphere[i - 1]);
        }
        this->base_hit_values.skill_levels[i] = this->hit_values.skill_levels[i];
    }

    delete(this->eye);
    this->eye = new UnitEye();
    if (this->ai_state != nullptr) {
        delete this->ai_state;
    }
    this->ai_state = new UnitAiState();
    this->Revive();
}

// 531418 (client: 51d0d3) - Recalculate experience from skills.
void Humanoid::RecalcExperienceFromSkills() {
    this->experience = 0;
    for (int32_t i = 0; i < this->experience_per_sphere.size(); i++) {
        this->experience_per_sphere[i] = ExperienceTable::GetExp(this->hit_values.skill_levels[i+1]);
        this->experience += this->experience_per_sphere[i];
    }
    for (int32_t i = 1; i < this->base_hit_values.skill_levels.size(); i++) {
        this->base_hit_values.skill_levels[i] = this->hit_values.skill_levels[i];
    }
}

// 533345 (client: 51eb95) - Character creation: set skills and give initial weapon.
void Humanoid::InitCreationSkills(uint8_t main_skill, uint8_t skill_level) {
    std::string m;
    m = StrFormat("InitCreationSkills: (main skill %d, level %d)", main_skill, skill_level);
    LogMessage(m);
    // Unequip and delete current weapon.
    Item* old_weapon = this->Unequip(this->weapon);
    delete old_weapon;

    // Zero all combat skill levels.
    for (int32_t i = 1; i < 6; i++) {
        this->hit_values.skill_levels[i] = 0;
    }

    // Set skills for main sphere and astral/shooting.
    this->hit_values.skill_levels[main_skill] = skill_level;
    this->hit_values.skill_levels[5] = skill_level / 2;

    // Recalculate experience from skills (inline RecalcExperienceFromSkills).
    this->experience = 0;
    for (int32_t i = 1; i < 6; i++) {
        this->experience_per_sphere[i - 1] = ExperienceTable::GetExp(this->hit_values.skill_levels[i]);
        this->experience += this->experience_per_sphere[i - 1];
        
        this->base_hit_values.skill_levels[i] = this->hit_values.skill_levels[i];
    }

    // Set main sphere.
    this->main_sphere = main_skill;

#ifdef A2TANGAR_HAT
    bool use_campaign_starter = false;
#ifdef A2CLIENT
    if (MainWindow* mwnd = GetMainWindow()) {
        use_campaign_starter = (mwnd->sessionMode == SESSION_LOCAL_BATTLE) ||
            (mwnd->net_session.internet_game != 0 && mwnd->hat_settings.ishat != 0 &&
             mwnd->hat_settings.deathmatch == GAME_TYPE_CAMPAIGN);
    }
#else
    use_campaign_starter = (g_Director != nullptr && g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN);
#endif
    if (!use_campaign_starter) {
        // Regular MP: mages get their chosen sphere starter spell in their spellbook (no staff);
        // fighters get their starter weapon from GiveStarterWeapon() once the character's name is known.
        if ((this->unit_attrs & Unit::ATTR_MAGE) != 0 && this->spell_book != nullptr) {
            int32_t spell_id = 0;
            switch (main_skill) {
                case 1: spell_id = spell::fire_arrow; break;
                case 2: spell_id = spell::ice_missile; break;
                case 3: spell_id = spell::lightning; break;
                case 4: spell_id = spell::stone_missile; break;
            }
            if (spell_id != 0 && this->spell_book->GetSpell(spell_id) == nullptr) {
                this->spell_book->SetSpell(spell_id, new Spell(static_cast<uint8_t>(spell_id)));
            }
        }
        return;
    }
#endif
    if (this->unit_attrs & Unit::ATTR_MAGE) {
        // Mage: create a staff with cast spell.
        std::string spell_name;
        switch (main_skill) {
            case 1: spell_name = "Fire_Arrow"; break;
            case 2: spell_name = "Ice_Missile"; break;
            case 3: spell_name = "Lightning"; break;
            case 4: spell_name = "Diamond_Dust"; break;
            case 5: spell_name = "Drain_Life"; break;
        }

        std::string weapon_name;
        if (this->typeId == unit_type::hero_fighter_female || this->typeId == unit_type::hero_mage_female) {
            weapon_name = "Wood Staff {castSpell=" + spell_name + ":20}";
        } else {
            weapon_name = "Uncommon Wood Staff {castSpell=" + spell_name + ":20}";
        }

        this->UseItemOrStash(new Weapon(weapon_name));
    } else {
        // Fighter: create appropriate weapon.
        Weapon* weapon = nullptr;
        switch (main_skill) {
            case 1: weapon = new Weapon("Iron Long Sword"); break;
            case 2: weapon = new Weapon("Iron Axe"); break;
            case 3: weapon = new Weapon("Iron Mace"); break;
            case 4: weapon = new Weapon("Iron Pike"); break;
            case 5: weapon = new Weapon("Uncommon Wood Long Bow"); break;
        }
        if (weapon != nullptr) {
            this->UseItemOrStash(weapon);
        }
    }

#ifdef A2TANGAR_HAT
    if (use_campaign_starter) {
        // Retail campaign starter clothes/armor (Tangar's MP data.bin strips Start_XX equipped_items).
        bool has_armor = false;
        for (size_t slot = 3; slot < this->equipment.size(); slot++) {
            if (this->equipment[slot] != nullptr) {
                has_armor = true;
                break;
            }
        }
        if (!has_armor) {
            if ((this->unit_attrs & Unit::ATTR_MAGE) != 0) {
                this->UseItemOrStash(new Armor(std::string("Uncommon Robe")));
                this->UseItemOrStash(new Armor(std::string("Uncommon Cloak")));
            } else {
                this->UseItemOrStash(new Armor(std::string("Iron Plate Cuirass")));
                this->UseItemOrStash(new Armor(std::string("Iron Plate Boots")));
                this->UseItemOrStash(new Armor(std::string("Iron Plate Bracers")));
                this->UseItemOrStash(new Armor(std::string("Iron Scale Gauntlets")));
                this->UseItemOrStash(new Armor(std::string("Hard Leather Mail")));
            }
        }
    }
#endif
}

#ifdef A2TANGAR_HAT
// Common Fighters (not '@', '_' or '!') get a starter weapon
void GiveStarterWeapon(Humanoid* hero) {
    if (hero == nullptr || (hero->unit_attrs & Unit::ATTR_MAGE) || hero->weapon != nullptr) {
        return;
    }
    // Circle players start without a weapon.
    if (!hero->IsRegularCharacter()) {
        return;
    }

    const char* weapon_name = nullptr;
    switch (hero->main_sphere) {
        case 1: weapon_name = "Bronze Long Sword {price=2}"; break;
        case 2: weapon_name = "Bronze Axe {price=2}"; break;
        case 3: weapon_name = "Bronze Mace {price=2}"; break;
        case 4: weapon_name = "Bronze Pike {price=2}"; break;
        case 5: weapon_name = "Wood Short Bow {price=2}"; break;
    }
    if (weapon_name == nullptr) {
        return;
    }

    Weapon* weapon = new Weapon(weapon_name);
    if (weapon->itemDataID == 0 || weapon->world_equip == nullptr) {
        LogMessage(StrFormat("GiveStarterWeapon: failed to create '%s'", weapon_name));
        delete weapon;
        return;
    }

    LogMessage(StrFormat("GiveStarterWeapon: giving '%s' (id=%d, price=%d) to '%s'",
                         weapon_name, (int)weapon->item_id, (int)weapon->worth,
                         hero->name.c_str()));
    hero->UseItemOrStash(weapon);
}
#endif

// 532dde (client: 51e92e)
void Humanoid::ApplyHumanInfo(TableValuesView<const HumanInfoData> data) {
    #ifndef A2CLIENT
    // bug_0007: empty human info array (null m_pData) - skip applying the data
    if (data.data() == nullptr) {
        return;
    }
    #endif
    const HumanInfoData& d = data.data()[0];

    if (d.body != -1) {
        this->body = static_cast<uint16_t>(d.body);
    }
    if (d.reaction != -1) {
        this->reaction = static_cast<uint16_t>(d.reaction);
    }
    if (d.mind != -1) {
        this->mind = static_cast<uint16_t>(d.mind);
    }
    if (d.spirit != -1) {
        this->spirit = static_cast<uint16_t>(d.spirit);
    }
    if (d.health_max != -1) {
        this->hp_max = static_cast<int16_t>(d.health_max);
    }
    this->hp = this->hp_max;
    if (d.mana_max != -1) {
        this->mp_max = static_cast<int16_t>(d.mana_max);
    }
    this->mp = this->mp_max;
    if (d.speed != -1) {
        this->speed = static_cast<uint16_t>(d.speed);
    }
    if (d.rotation_speed != -1) {
        this->eye->rotation_speed = static_cast<uint8_t>(d.rotation_speed);
    }
    if (d.scan_range != -1) {
        *((uint8_t*)&this->scan_range + 1) = static_cast<uint8_t>(d.scan_range);
    }
    if (d.defence != -1) {
        this->protections.defense = static_cast<int16_t>(d.defence);
    }

    for (int i = 0; i < 6; i++) {
        if (d.skills[i] != -1) {
            this->hit_values.skill_levels[i] = static_cast<uint16_t>(d.skills[i]);
        }
    }
    this->hit_values.attack = 0;

    bool is_hero = StrFind(this->monster_info->name, "_Hero") != -1 || StrFind(this->monster_info->name, "Start_") != -1;

    int best_sphere = 0;
    int best_val = 0;
    for (int i = 1; i <= 5; i++) {
        this->base_hit_values.skill_levels[i] = this->hit_values.skill_levels[i];
        int sl = static_cast<int16_t>(this->hit_values.skill_levels[i]);
        if (sl > best_val) {
            best_sphere = i;
            best_val = sl;
        }
    }
    if (is_hero) {
        this->main_sphere = best_sphere;
    }

    if (d.type_id != -1) {
        this->typeId = static_cast<uint16_t>(d.type_id);
    }
    if (d.face != -1) {
        this->face = static_cast<int8_t>(d.face);
    }
    // d.gender is not assigned to any field
    if (d.charge != -1) {
        this->charge = static_cast<uint8_t>(d.charge);
    }
    if (d.relax != -1) {
        this->relax = static_cast<uint8_t>(d.relax);
    }
    if (d.token_size != -1) {
        this->token_size = static_cast<int8_t>(d.token_size);
    }
    if (d.movement_type != -1) {
        this->movement_type = static_cast<int8_t>(d.movement_type);
    }
}


/***************   Human   *******************/

IMPLEMENT_SERIALIZABLE(Human, Humanoid, 1);
/*
* Human::classHuman   636418
* CreateObject     532273
* GetRuntimeClass  5322e3
* _init_Human      5322f3
* operator>>       532311
*/

// 53232d (client: 51dfb3)
Human::Human() {
    this->InitFromName(std::string("Man_Unarmed"), 0, nullptr);
}

// 53239a (client: 51e020)
Human::Human(const std::string& hname, int32_t t, const char* unk) {
    this->InitFromName(hname, t, unk);
}

// 532587 (client: 51e20d)
void Human::InitFromName(std::string hname, int32_t is_hero, const char* unk) {
    this->typeId = 0;
    bool load_equipment = (unk == nullptr);
    int32_t face_index = -1;
    int32_t is_female = 1;

    int32_t dot_pos = StrReverseFind(hname, '.');
    if (dot_pos != -1) {
        face_index = atoi(StrMid(hname, dot_pos + 2).c_str());
        is_female = (hname[dot_pos + 1] == 'f') ? 1 : 0;
        hname = StrLeft(hname, dot_pos);
    }

    if (StrFind(hname, "Hero") == 0) {
        is_hero = 1;
        load_equipment = false;
        hname = StrMid(hname, 5);
        if (StrFind(hname, "Man") != 0) {
            hname = "Man_" + hname;
        }
        this->name = "Unknown";
        if (is_female == 0) {
            if (face_index < MALE_HUMAN_NAMES.size()) {
                this->name = MALE_HUMAN_NAMES[face_index];
            }
        } else {
            if (face_index < FEMALE_HUMAN_NAMES.size()) {
                this->name = FEMALE_HUMAN_NAMES[face_index];
            }
        }
    }

    for (int i = 1; i < IntSize(GetGameDataRes().humans); ++i) {
        if (hname != GetGameDataRes().humans[i].name) {
            continue;
        }

        this->itemDataID = static_cast<int16_t>(i);
        this->monster_info = reinterpret_cast<MonsterInfo*>(&GetGameDataRes().humans[i]);
        this->ApplyHumanInfo(GetGameDataRes().humans[i].Values());
        const HumanInfoData& data = GetGameDataRes().humans[i].Values()[0];

        if (data.gender != -1) {
            is_female = data.gender;
        }

        if (IntSize(GetGameDataRes().humans[i].Values()) > 24) {
            uint16_t sid = static_cast<uint16_t>(data.server_id);
            if (sid > 10000) {
                sid = static_cast<uint16_t>((sid / 10) % 1000);
            }
            this->server_id = sid;
        }

        if (this->mp_max > 0) {
            this->unit_attrs |= ATTR_HAS_SPELLBOOK | ATTR_MAGE;
        }

        if (load_equipment) {
            for (int32_t slot = 0; slot < 10; slot++) {
                if (slot < IntSize(GetGameDataRes().humans[i].equipped_items)) {
                    const std::string& item_name = GetGameDataRes().humans[i].equipped_items[slot];
                    if (!item_name.empty()) {
                        if (slot == 0) {
                            this->UseItemOrStash(new Weapon(item_name));
                        } else if (slot == 1) {
                            this->UseItemOrStash(new Shield(item_name));
                        } else {
                            this->UseItemOrStash(new Armor(item_name));
                        }
                    }
                }
            }
        }
        break;
    }

    if (this->mp_max > 0) {
        this->unit_attrs |= ATTR_HAS_SPELLBOOK | ATTR_MAGE;
        this->spell_book = new SpellBook();
        const HumanInfoData& data = reinterpret_cast<HumanInfo*>(this->monster_info)->Values()[0];
        int32_t known_spells_mask = data.known_spells_mask;
        for (uint8_t spell_id = 1; spell_id < 30; spell_id++) {
            if (known_spells_mask & (1 << spell_id)) {
                Spell* spell = new Spell(spell_id);
                this->spell_book->SetSpell(spell_id, spell);
            }
        }
    }

    if (face_index > 0) {
        this->face = static_cast<int8_t>(face_index);
    }

    if (is_hero == 0) {
        this->face = static_cast<int8_t>(this->face | (is_female << 7));
    } else {
        if ((this->unit_attrs & Unit::ATTR_MAGE) == 0) {
            this->typeId = static_cast<uint16_t>(is_female + unit_type::hero_fighter_male);
        } else {
            this->typeId = static_cast<uint16_t>(is_female + unit_type::hero_mage_male);
        }
    }

    this->RecalcExperienceFromSkills();
    this->RecalcStats();
    this->hp = this->hp_max;
    this->mp = this->mp_max;
    this->RecalcExperience();

    if (this->typeId == 0) {
        LogMessage("Invalid human " + hname + " created");
    }
}

// 57bbd0 (client: 54c7b0)
Human::~Human()
{}

// 55c81c (client: 53759d)
void Human::Serialize(BinaryArchive& ar) {
    Humanoid::Serialize(ar);
    if (!ar.IsStoring()) {
        if (this->typeId < unit_type::hero_fighter_male) {
            this->monster_info = reinterpret_cast<MonsterInfo*>(&GetGameDataRes().humans[this->itemDataID]);
        } else {
            this->monster_info = reinterpret_cast<MonsterInfo*>(&GetGameDataRes().humans[5]);
        }
    }
}

// 5339a6 (client: 51f1b1)
void Human::GiveLevelReward() {
    int32_t level = (this->worth > 1000) ? (this->worth / 10) : 0;
    Item* item = RollRandomItem(level, this->worth);
    this->inventory->PutItemIntoBagAtDefault(item);
}
