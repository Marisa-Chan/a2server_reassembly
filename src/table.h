#ifndef TABLE_H
#define TABLE_H

#include <array>
#include <cstdint>
#include <type_traits>

#include <afx.h>
#include <afxtempl.h>
#include "core/str_util.h"
#include "core/vec_util.h"

#include "core/binary_archive.h"


class Item;


template <typename T>
struct TableValuesView {
    using RawPtr = typename std::conditional<std::is_const<T>::value, const int32_t*, int32_t*>::type;

    RawPtr raw_data = nullptr;
    int32_t raw_count = 0;

    TableValuesView() = default;
    TableValuesView(RawPtr data, int32_t count) : raw_data(data), raw_count(count) {}

    template <typename U, typename std::enable_if<std::is_same<T, const U>::value, int>::type = 0>
    TableValuesView(const TableValuesView<U>& other) : raw_data(other.raw_data), raw_count(other.raw_count) {}

    T* data() const {
        return (this->raw_count > 0) ? reinterpret_cast<T*>(this->raw_data) : nullptr;
    }

    int32_t size() const {
        return this->raw_count;
    }

    bool empty() const {
        return this->raw_count == 0;
    }

    T& operator[](int32_t index) const {
        return this->data()[index];
    }
};

class TableLine : public Serializable {
public:
    DECLARE_SERIALIZABLE(TableLine); // Runtime class definition at 6362b0.

public:
    TableLine(); // 512b33 (client: 50642b)

public: // VTable at 60eae8.
    virtual void Serialize(BinaryArchive& ar) override; // 513a4f (client: 506f55)
    virtual void ParseValues(std::string line, int32_t values_count, double* out_values); // 512c4d (client: 5064df)
    virtual void ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double); // 5131c1 (client: 506744)

public:
    std::string name;
    std::vector<int32_t> values;

public:
    template <typename T>
    TableValuesView<T> ValuesAs() {
        return TableValuesView<T>(this->values.empty() ? nullptr : this->values.data(), static_cast<int32_t>(this->values.size()));
    }

    template <typename T>
    TableValuesView<const T> ValuesAs() const {
        return TableValuesView<const T>(this->values.empty() ? nullptr : this->values.data(), static_cast<int32_t>(this->values.size()));
    }
};

struct MatShapeData {
    uint8_t gap_0x0[0x10];
    double price;
    double weight;
    double damage;
    double attack;
    double defense;
    double absorption;
    double magic_volume;
};

struct EquipData;

class WorldEquip: public TableLine {
public: // VTable at 60eac8.
    virtual ~WorldEquip() override; // 5724b0 (client: 5433c0)
    virtual void Serialize(BinaryArchive& ar) override; // 513aa3 (client: 506fa3)
    virtual void ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) override; // 513268 (client: 5067f2)

public:
    WorldEquip(); // 571e50 (client: 5431e0)

    void ParseLine(std::string line); // 578040 (client: 548240)

    TableValuesView<EquipData> Values() {
        return this->ValuesAs<EquipData>();
    }

    TableValuesView<const EquipData> Values() const {
        return this->ValuesAs<EquipData>();
    }

    std::array<uint16_t, 7> shape_material_matrix;
    uint8_t gap_0x2a[2];
    std::vector<std::string> string_array;
};

class MagicItem : public WorldEquip { // Inherits from `WorldEquip` at 005727e1.
public: // VTable at 60eb40.
    virtual ~MagicItem() override; // 5728f0 (client: 5436c0)
    virtual void Serialize(BinaryArchive& ar) override; // 513c13 (client: 507107)
    virtual void ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) override; // 572850 (client: 543620)

public:
    MagicItem(); // 572740 (client: 5435c0)

    void ParseLine(std::string line); // 513b68 (client: 50705c)

public:
    std::string effect;
};

class MatShape : public TableLine {
public: // VTable at 60eb20.
    virtual ~MatShape() override; // 572670 (client: 5435a0)
    virtual void Serialize(BinaryArchive& ar) override; // 513b05 (client: 506fff)

public:
    MatShape(); // 572590 (client: 543550)

    void ParseLine(std::string line); // 5780b0 (client: 5482e0)

    std::vector<int32_t>& Values() {
        return this->values;
    }

    const std::vector<int32_t>& Values() const {
        return this->values;
    }

public:
    uint32_t gap_0x1c;
    MatShapeData data;
};

struct BuildingInfoData {
    int32_t width;
    int32_t height;
    int32_t scan_range;
    int32_t health_max;
    uint32_t unpassable_mask;
    uint32_t tiles_mask;
};

class BuildingInfo : public TableLine {
public: // VTable at 60ebc0.
    virtual ~BuildingInfo() override; // 573050 (client: 5439b0)
    virtual void Serialize(BinaryArchive& ar) override; // 514bce (client: 507e8e)
    virtual void ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) override; // 514ac9 (client: 507d92)

public:
    BuildingInfo(); // 572f70 (client: 543960)

    void ParseLine(std::string line); // 5782b0 (client: 5485d0)

    TableValuesView<BuildingInfoData> Values() {
        return this->ValuesAs<BuildingInfoData>();
    }

    TableValuesView<const BuildingInfoData> Values() const {
        return this->ValuesAs<BuildingInfoData>();
    }
};

namespace equip_suitable {
    enum : uint8_t {
        none    = 0,
        warrior = 1,
        mage    = 2,
        both    = warrior | mage,
    };
}

namespace weapon_attack {
    enum : uint8_t {
        unarmed         = 0,
        blade           = 1,
        axe             = 2,
        bludgeon        = 3,
        pike            = 4,
        shooting        = 5,
        staff_threshold = 10,
        staff_fire      = 11,
        staff_water     = 12,
        staff_air       = 13,
        staff_earth     = 14,
        staff_astral    = 15,
    };
}

struct EquipData {
    int32_t shape;
    int32_t material;
    int32_t price;
    int32_t weight;
    int32_t slot;
    int32_t attack_type;
    int32_t damage_min;
    int32_t damage_max;
    int32_t attack;
    int32_t defense;
    int32_t absorption;
    int32_t range;
    int32_t charge;
    int32_t relax;
    int32_t two_handed;
    int32_t suitable_for;
    int32_t shapes_allowed;
};


struct MagicInfoData {
    int32_t mana_cost;
    int32_t affect_min;
    int32_t affect_max;
    int32_t usable_by;
    int32_t in_warrior_weapon;
    int32_t in_warrior_shield;
    int32_t in_warrior_not_used_3;
    int32_t in_warrior_ring;
    int32_t in_warrior_amulet;
    int32_t in_warrior_helm;
    int32_t in_warrior_mail;
    int32_t in_warrior_cuirass;
    int32_t in_warrior_bracers;
    int32_t in_warrior_gauntlets;
    int32_t in_warrior_not_used_11;
    int32_t in_warrior_boots;
    int32_t in_mage_weapon;
    int32_t in_mage_not_used_2;
    int32_t in_mage_not_used_3;
    int32_t in_mage_ring;
    int32_t in_mage_amulet;
    int32_t in_mage_hat;
    int32_t in_mage_robe;
    int32_t in_mage_cloak;
    int32_t in_mage_not_used_9;
    int32_t in_mage_gloves;
    int32_t in_mage_not_used_11;
    int32_t in_mage_shoes;
};

class MagicInfo: public TableLine {
public: // VTable at 60eb60.
    virtual ~MagicInfo() override; // 572ac0 (client: 543760)

public:
    MagicInfo(); // 5729e0 (client: 543710)

    void ParseLine(std::string line); // 578120 (client: 5483b0)

    TableValuesView<MagicInfoData> Values() {
        return this->ValuesAs<MagicInfoData>();
    }

    TableValuesView<const MagicInfoData> Values() const {
        return this->ValuesAs<MagicInfoData>();
    }
};

struct MonsterTypeFace {
    union {
        uint16_t raw;
        struct {
            uint16_t type_id : 8;
            uint16_t face    : 8;
        };
    };

    constexpr MonsterTypeFace(uint16_t v = 0) : raw(v) {}
    constexpr operator uint16_t() const { return this->raw; }

    static constexpr MonsterTypeFace Make(uint8_t tid, uint8_t f) {
        return MonsterTypeFace(static_cast<uint16_t>((static_cast<uint16_t>(f) << 8) | tid));
    }
};

struct MonsterInfoData {
    int32_t body;
    int32_t reaction;
    int32_t mind;
    int32_t spirit;
    int32_t health_max;
    int32_t health_regeneration;
    int32_t mana_max;
    int32_t mana_regeneration;
    int32_t speed;
    int32_t rotation_speed;
    int32_t scan_range;
    int32_t physical_min;
    int32_t physical_max;
    int32_t attack_type;
    int32_t attack;
    int32_t defence;
    int32_t absorption;
    int32_t charge;
    int32_t relax;
    std::array<int32_t, 5> protection_magic; // fire, water, air, earth, astral
    std::array<int32_t, 5> protection_physical; // blade, axe, bludgeon, pike, shooting
    int32_t type_id;
    int32_t face;
    int32_t token_size;
    int32_t movement_type;
    int32_t dying_time;
    int32_t withdraw;
    int32_t wimpy;
    int32_t see_invisible;
    int32_t experience;
    int32_t treasure_gold;
    int32_t treasure_gold_min;
    int32_t treasure_gold_max;
    int32_t treasure_item;
    int32_t treasure_item_min;
    int32_t treasure_item_max;
    int32_t treasure_item_mask;
    int32_t not_used_0;
    int32_t not_used_1;
    int32_t power;
    int32_t spell1_id;
    int32_t spell_probability1;
    int32_t spell2_id;
    int32_t spell_probability2;
    int32_t spell3_id;
    int32_t spell_probability3;
    int32_t spell_power;
    int32_t server_id;
    int32_t known_spells_mask;
    int32_t skill_fire;
    int32_t skill_water;
    int32_t skill_air;
    int32_t skill_earth;
    int32_t skill_astral;
};

class MonsterInfo: public TableLine {
public: // VTable at 60eb80.
    virtual ~MonsterInfo() override; // 572ca0 (client: 543820)
    virtual void Serialize(BinaryArchive& ar) override; // 513ff6 (client: 507486)
    virtual void ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) override; // 513c82 (client: 507170)

public:
    MonsterInfo(); // 572b90 (client: 543780)

    void ParseLine(std::string line); // 578190 (client: 548450)

    TableValuesView<MonsterInfoData> Values() {
        return this->ValuesAs<MonsterInfoData>();
    }

    TableValuesView<const MonsterInfoData> Values() const {
        return this->ValuesAs<MonsterInfoData>();
    }

public:
    std::vector<std::string> equipped_items;
};

struct HumanInfoData {
    int32_t body;
    int32_t reaction;
    int32_t mind;
    int32_t spirit;
    int32_t health_max;
    int32_t mana_max;
    int32_t speed;
    int32_t rotation_speed;
    int32_t scan_range;
    int32_t defence;
    std::array<int32_t, 6> skills;
    int32_t type_id;
    int32_t face;
    int32_t gender;
    int32_t charge;
    int32_t relax;
    int32_t token_size;
    int32_t movement_type;
    int32_t dying_time;
    int32_t server_id;
    int32_t known_spells_mask;
};

class HumanInfo: public TableLine {
public: // VTable at 60eba0.
    virtual ~HumanInfo() override; // 572e90 (client: 543910)
    virtual void Serialize(BinaryArchive& ar) override; // 514a3a (client: 507d03)
    virtual void ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) override; // 5143a6 (client: 50781d)

public:
    HumanInfo(); // 572d80 (client: 543870)

    void ParseLine(std::string line); // 578220 (client: 548510)

    TableValuesView<HumanInfoData> Values() {
        return this->ValuesAs<HumanInfoData>();
    }

    TableValuesView<const HumanInfoData> Values() const {
        return this->ValuesAs<HumanInfoData>();
    }

public:
    std::vector<std::string> equipped_items;
};

struct SpellInfoData {
    int32_t level;
    int32_t mana_cost;
    int32_t sphere;
    int32_t item;
    int32_t spell_target;
    int32_t delivery_system;
    int32_t max_range;
    int32_t effect_speed;
    int32_t distribution;
    int32_t radius;
    int32_t area_effect;
    int32_t area_duration;
    int32_t area_frequency;
    int32_t unit_apply_method;
    int32_t duration;
    int32_t frequency;
    int32_t damage_min;
    int32_t damage_max;
    int32_t defensive;
    int32_t skill_offset;
    int32_t scroll_cost;
    int32_t book_cost;
};

class SpellInfo: public TableLine {
public: // VTable at 60ebe0.
    virtual ~SpellInfo() override; // 573210 (client: 543a60)
    virtual void Serialize(BinaryArchive& ar) override; // 51520f (client: 508293)
    virtual void ParseValue(std::string str, int32_t type_id, int32_t* out_value, double* out_double) override; // 514f41 (client: 507fe7)

public:
    SpellInfo(); // 573120 (client: 5439d0)

    void ParseLine(std::string line); // 578320 (client: 548670)

    TableValuesView<SpellInfoData> Values() {
        return this->ValuesAs<SpellInfoData>();
    }

    TableValuesView<const SpellInfoData> Values() const {
        return this->ValuesAs<SpellInfoData>();
    }

public:
    std::string effect;
};


struct GameDataRes {
    std::vector<MatShape> materials;
    std::vector<MatShape> shapes;
    std::vector<WorldEquip> shields;
    std::vector<WorldEquip> armors;
    std::vector<WorldEquip> weapons;
    std::vector<MagicItem> magic_items;
    std::vector<MagicInfo> magics;
    std::vector<MonsterInfo> monsters;
    std::vector<HumanInfo> humans;
    std::vector<HumanInfo> gap_0xb4;
    std::vector<BuildingInfo> buildings;
    std::vector<SpellInfo> spells;
    int loaded;

public:
    GameDataRes(); // 509e1a (client: 5019b3)
    ~GameDataRes(); // 56f280 (client: 540f70)

    int ParseWorldIn(const std::string& str); // 50a15f (client: 501ab3)
    int ParseDataBin(const std::string& path); // 50d421 (client: 502b5a)
    int ParseTxtFiles(const std::string& path); // 50a345 (client: 501c9e)
    void WriteDataBin(const std::string& path); // 50d7c2 (client: 502eec)
    void Serialize(BinaryArchive& ar); // 50e0f0 (client: 503833)
    Item* FindItemTemplate(std::string* name); // 510502 (client: 504609) - Look up an item template by name
    int GetMonsterTableIndex(uint8_t type, uint8_t face); // 5126a2 (client: 50625b) - Get monster table index by type and face
    Item* CreateItem(uint8_t slot, uint8_t shape_id, uint8_t material_id, uint8_t item_data_id); // 510f88 (client: 504b43) - Create an item.
    Item* CreateItemById(uint16_t item_id); // 510ee6 (client: 504aab) - Create a new item instance by item data ID
    int GetRandomRecruitIndex(int experience); // 50df19 (client: 503646) - Get random recruitable monster index for inn reward
    int GetMonsterDataIndex(uint8_t type_id, uint8_t face); // 50ddae (client: 5034d2) - Get monster data index from encoded item type/face

    uint8_t FindShapeIndex(std::string* name, std::string* out); // 50d8ba (client: 502fe1) - Find shape index by item name string
    uint8_t FindMaterialIndex(std::string* name, std::string* out); // 50da04 (client: 50312d) - Find material index by item name string
    std::string* SplitItemName(std::string* out1, const std::string* in_name, std::string* base_name_out); // 50db4e (client: 503270) - Extract base name and braced property from item name
    void StripMaterialPrefix(int material_id, std::string* name); // 50dc69 (client: 50338b) - Strip material-specific prefix from item name

    void PostProcessMagicData(); // 514be7 (client: 507ea7) - post-process magic data after parsing Magic.txt

    int32_t FindHumanByServerId(int32_t id); // 5125a8 (client: 506157)
    int32_t FindMonsterByServerId(int32_t id); // 512625 (client: 5061d9)
};

void __stdcall SplitCsvLine(std::string line, int count, std::vector<std::string>* items); // 514085 (client: 507515)

#endif
