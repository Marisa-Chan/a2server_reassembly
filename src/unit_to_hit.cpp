#include "unit_to_hit.h"

// 533c5c (client: 51f461)
UnitToHit::UnitToHit() {
    this->Clear(); 
}

// 533c72 (client: 51f477)
void UnitToHit::Clear() {
    this->skill_levels.fill(0);

    this->attack = 0;
    this->physical_damage_type = 0;
    this->physical_damage_min = 0;
    this->physical_damage_spread = 0;
    this->special_damage_min = 0;
    this->special_damage_spread = 0;
    this->magic_damage_min = 0;
    this->magic_damage_spread = 0;
    this->magic_sphere = 0;
}

// 533d0d (client: 51f512)
UnitToHit::UnitToHit(const UnitToHit&) = default;

UnitToHit::UnitToHit(UnitToHit&&) = default;

// 533e02 (client: 51f607) - copies everything except physical_damage_type (and the padding):
// the destination keeps its own damage type.
UnitToHit& UnitToHit::operator=(const UnitToHit& b) {
    for (int32_t i = 0; i < this->skill_levels.size(); i++) {
        this->skill_levels[i] = b.skill_levels[i];
    }
    this->attack = b.attack;
    this->physical_damage_min = b.physical_damage_min;
    this->physical_damage_spread = b.physical_damage_spread;
    this->special_damage_min = b.special_damage_min;
    this->special_damage_spread = b.special_damage_spread;
    this->magic_damage_min = b.magic_damage_min;
    this->magic_damage_spread = b.magic_damage_spread;
    this->magic_sphere = b.magic_sphere;
    return *this;
}

// 533d2c (client: 51f531)
UnitToHit& UnitToHit::operator+=(const UnitToHit &b) {
    for (int32_t i = 0; i < this->skill_levels.size(); i++) {
        this->skill_levels[i] += b.skill_levels[i];
    }
    this->attack += b.attack;
    this->physical_damage_min += b.physical_damage_min;
    this->physical_damage_spread += b.physical_damage_spread;
    this->special_damage_min += b.special_damage_min;
    this->special_damage_spread += b.special_damage_spread;
    this->magic_damage_min += b.magic_damage_min;
    this->magic_damage_spread += b.magic_damage_spread;
    this->magic_sphere = b.magic_sphere;
    return *this;
}

// 533f3a (client: 51f73f)
UnitToHit& UnitToHit::operator-=(const UnitToHit &b) {
    for (int32_t i = 0; i < this->skill_levels.size(); i++){
        this->skill_levels[i] -= b.skill_levels[i];
    }
    this->attack -= b.attack;
    this->physical_damage_min -= b.physical_damage_min;
    this->physical_damage_spread -= b.physical_damage_spread;
    this->special_damage_min -= b.special_damage_min;
    this->special_damage_spread -= b.special_damage_spread;
    this->magic_damage_min -= b.magic_damage_min;
    this->magic_damage_spread -= b.magic_damage_spread;

    if (this->magic_damage_min + this->magic_damage_spread != 0) {
        this->magic_sphere = 0;
    }
    return *this;
}

// 533ea3 (client: 51f6a8)
void UnitToHit::AddHits(const UnitToHit &b) {
    this->attack += b.attack;
    this->physical_damage_min += b.physical_damage_min;
    this->physical_damage_spread += b.physical_damage_spread;
    this->special_damage_min += b.special_damage_min;
    this->special_damage_spread += b.special_damage_spread;
    this->magic_damage_min += b.magic_damage_min;
    this->magic_damage_spread += b.magic_damage_spread;
    this->magic_sphere = b.magic_sphere;
}

// 534021 (client: 51f826)
void UnitToHit::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        //ar.Write(this, sizeof(UnitToHit));
        ar.Write(this, 0x18);
    } else {
        //ar.Read(this, sizeof(UnitToHit));
        ar.Read(this, 0x18);
    }
}
