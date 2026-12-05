#include "table.h"
#ifdef A2TANGAR_HAT
#include "patch/config_new.h"
#include "patch/flags.h"
#endif

#include <cctype>
#include <cstdlib>
#include <cstring>

#include "core/text_file.h"
#include "game_app.h"
#include "file.h"
#include "item.h"
#include "resource.h"
#include "spell.h"
#include "unit.h"

CStringArray g_SpellDisplayNames;
CStringArray g_ArmorDisplayNames;
CStringArray g_MaterialDisplayNames;
CStringArray g_ShapeDisplayNames;
CStringArray g_MagicDisplayNames;
CStringArray g_WeaponDisplayNames;
CStringArray g_ShieldDisplayNames;
CStringArray g_MagicItemDisplayNames;


IMPLEMENT_SERIALIZABLE(TableLine, Serializable, 1); // 6362b0

// 512b33 (client: 50642b)
TableLine::TableLine() {
}

// 513a4f (client: 506f55)
void TableLine::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->name;
    } else {
        ar >> this->name;
    }
    SerializePodArray(ar, this->values);
}

// 512c4d (client: 5064df)
void TableLine::ParseValues(CString line, int32_t values_count, double* out_values) {
    CString sanitized;
    sanitized.Empty();

    for (int32_t i = 0; i < line.GetLength(); i++) {
        const char ch = line[i];
        if (ch != '"') {
            sanitized += ch;
        }
    }

    line = sanitized;
    line += '\t';

    this->values.SetSize(values_count);

    int32_t value_index = 0;
    int32_t tab_index = line.Find('\t');
    while (tab_index >= 0) {
        if (value_index == 0) {
            this->name = line.Left(tab_index);
        } else if (out_values != nullptr) {
            CString token = line.Left(tab_index);
            this->ParseValue(token, value_index, nullptr, &out_values[value_index - 1]);
        } else if (tab_index > 0) {
            CString token = line.Left(tab_index);
            int32_t* dst = &this->values[value_index - 1];
            this->ParseValue(token, value_index, dst, nullptr);
        } else {
            this->values[value_index - 1] = -1;
        }

        line = line.Mid(tab_index + 1);
        tab_index = line.Find('\t');
        value_index++;
        if (value_index > values_count) {
            break;
        }
    }
}

// 5131c1 (client: 506744)
void TableLine::ParseValue(CString str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (type_id == 0) {
        this->name = str;
        return;
    }

    if (out_double != nullptr) {
        *out_double = atof(str);
        return;
    }

    if (out_value == nullptr) {
        return;
    }

    if (str.GetLength() > 0) {
        *out_value = atoi(str);
    } else {
        *out_value = -1;
    }
}

// inlined in 510502 (client: 501c9e)
uint32_t AlphaMask(CString str) {
    str.TrimLeft();
    str.TrimRight();
    CString compact;
    for (int32_t i = 0; i < str.GetLength(); i++) {
        if (str[i] != ' ') {
            compact += str[i];
        }
    }
    str = compact;

    uint32_t mask = 0;
    int32_t length = str.GetLength();
    if (length > 31) {
        length = 31;
    }

    for (int32_t i = 1; i <= length; i++) {
        if (std::isalpha(str[i - 1])) {
            mask |= (1u << (i & 31));
        }
    }

    return mask;
}

// 571e50 (client: 5431e0)
WorldEquip::WorldEquip() {
    for (int32_t i = 0; i < 7; i++) {
        this->shape_material_matrix[i] = 0;
    }
}

// 5724b0 (client: 5433c0)
WorldEquip::~WorldEquip() {
}

// 513aa3 (client: 506fa3)
void WorldEquip::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        ar.Write(this->shape_material_matrix.data(), this->shape_material_matrix.size() * sizeof(uint16_t));
    } else {
        ar.Read(this->shape_material_matrix.data(), this->shape_material_matrix.size() * sizeof(uint16_t));
    }

    SerializeStringArray(ar, this->string_array);
}

// 513268 (client: 5067f2)
void WorldEquip::ParseValue(CString str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (type_id == 1) {
        *out_value = 0;
    } else if (type_id == 2) {
        *out_value = 0;
    } else if (type_id == 6) {
        if (str == "blade") {
            *out_value = weapon_attack::blade;
        } else if (str == "axe") {
            *out_value = weapon_attack::axe;
        } else if (str == "crush") {
            *out_value = weapon_attack::bludgeon;
        } else if (str == "pike") {
            *out_value = weapon_attack::pike;
        } else if (str == "shoot") {
            *out_value = weapon_attack::shooting;
        } else if (str == "fire") {
            *out_value = weapon_attack::staff_fire;
        } else if (str == "water") {
            *out_value = weapon_attack::staff_water;
        } else if (str == "air") {
            *out_value = weapon_attack::staff_air;
        } else if (str == "earth") {
            *out_value = weapon_attack::staff_earth;
        } else if (str == "astral") {
            *out_value = weapon_attack::staff_astral;
        } else {
            *out_value = weapon_attack::unarmed;
        }
    } else {
        TableLine::ParseValue(str, type_id, out_value, out_double);
    }
}

// 578040 (client: 548240)
void WorldEquip::ParseLine(CString line) {
    this->ParseValues(line, 0x11, nullptr);
}

// 513b68 (client: 50705c)
void MagicItem::ParseLine(CString line) {
    this->ParseValues(line, 2, nullptr);
    int32_t tabIndex = line.ReverseFind('\t');
    this->effect = line.Mid(tabIndex + 1);
}

// 572740 (client: 5435c0)
MagicItem::MagicItem() {
}

// 5728f0 (client: 5436c0)
MagicItem::~MagicItem() {
}

// 513c13 (client: 507107)
void MagicItem::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        ar.Write(this->shape_material_matrix.data(), 1); // WAT: writing only the first byte? Looks like a typo, but ok.
        ar << this->effect;
    } else {
        ar.Read(this->shape_material_matrix.data(), 1);
        ar >> this->effect;
    }
}

// 572850 (client: 543620)
void MagicItem::ParseValue(CString str, int32_t type_id, int32_t* out_value, double* out_double) {
    TableLine::ParseValue(str, type_id, out_value, out_double);
}

// 572590 (client: 543550)
MatShape::MatShape() {
}

// 572670 (client: 5435a0)
MatShape::~MatShape() {
}

// 5780b0 (client: 5482e0)
void MatShape::ParseLine(CString line) {
    this->ParseValues(line, 9, (double*)&this->data);
}

// 513b05 (client: 506fff)
void MatShape::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->name;
        ar.Write(&this->data, sizeof(this->data));
    } else {
        ar >> this->name;
        ar.Read(&this->data, sizeof(this->data));
    }
}

// 578120 (client: 5483b0)
void MagicInfo::ParseLine(CString line) {
    this->ParseValues(line, 0x1c, nullptr);
}

// 5729e0 (client: 543710)
MagicInfo::MagicInfo() {
}

// 572ac0 (client: 543760)
MagicInfo::~MagicInfo() {
}

// 514085 (client: 507515)
void __stdcall SplitCsvLine(CString line, int count, CStringArray* items) {
    static char quote_buf[0xA00];

    for (int32_t i = 0; i < count; i++) {
        items->ElementAt(i).Empty();
    }

    int32_t tab = line.ReverseFind('\t');
    line = line.Mid(tab + 1) + ',';
    line.TrimLeft();
    line.TrimRight();

    int32_t len = 0;
    for (int32_t i = 0; line[i] != '\0'; i++) {
        if (line[i] != '"') {
            quote_buf[len] = line[i];
            len = len + 1;
        }
    }
    quote_buf[len] = '\0';
    line = quote_buf;

    int32_t pos = 0;
    int32_t brace = line.Find('{');
    int32_t comma = line.Find(',');
    while ((brace != -1 || comma != -1) && pos < count) {
        if (comma < brace || brace == -1) {
            items->ElementAt(pos) = line.Left(comma);
            pos = pos + 1;
            line = line.Right(line.GetLength() - comma - 1);
        } else {
            brace = line.Find('}');
            items->ElementAt(pos) = line.Left(brace + 1);
            pos = pos + 1;
            line = line.Right(line.GetLength() - brace - 2);
        }
        line.TrimLeft();
        brace = line.Find('{');
        comma = line.Find(',');
    }
}

// 578190 (client: 548450)
void MonsterInfo::ParseLine(CString line) {
    this->ParseValues(line, 0x3e, nullptr);
    SplitCsvLine(line, 2, &this->equipped_items);
}

// 572b90 (client: 543780)
MonsterInfo::MonsterInfo() {
    this->equipped_items.SetSize(2, -1);
}

// 572ca0 (client: 543820)
MonsterInfo::~MonsterInfo() {
}

// 513c82 (client: 507170)
void MonsterInfo::ParseValue(CString str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (out_value == nullptr) {
        TableLine::ParseValue(str, type_id, out_value, out_double);
        return;
    }

    switch (type_id) {
    case 0xe:
        if (str.IsEmpty()) {
            *out_value = 0;
        } else if (str == "Poison") {
            *out_value = 1;
        } else if (str == "Cold") {
            *out_value = 2;
        } else if (str == "AP") {
            *out_value = 3;
        }
        break;
    case 0x31:
    case 0x33:
    case 0x35: {
        *out_value = 0;
        if (!str.IsEmpty()) {
            for (int32_t i = g_GameDataRes.spells.GetSize() - 1; i >= 1; i--) {
                if (g_GameDataRes.spells[i].name == str) {
                    *out_value = i;
                    break;
                }
            }
        }
        break;
    }
    case 0x39:
        *out_value = 0;
        if (str.GetLength() > 19) {
            *out_value = AlphaMask(str);
        }
        break;
    default:
        TableLine::ParseValue(str, type_id, out_value, out_double);
        break;
    }
}

// 513ff6 (client: 507486)
void MonsterInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        for (int32_t i = 0; i < 2; i++) {
            ar << this->equipped_items[i];
        }
    } else {
        for (int32_t i = 0; i < 2; i++) {
            ar >> this->equipped_items[i];
        }
    }
}

// 578220 (client: 548510)
void HumanInfo::ParseLine(CString line) {
    this->ParseValues(line, 0x1a, nullptr);
    SplitCsvLine(line, 10, &this->equipped_items);
}

// 572d80 (client: 543870)
HumanInfo::HumanInfo() {
    this->equipped_items.SetSize(10, -1);
}

// 572e90 (client: 543910)
HumanInfo::~HumanInfo() {
}

// 5143a6 (client: 50781d)
void HumanInfo::ParseValue(CString str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (type_id == 0x1A) {
        *out_value = 0;
        if (str.GetLength() > 19) {
            *out_value = AlphaMask(str);
        }
        return;
    }

    TableLine::ParseValue(str, type_id, out_value, out_double);
}

// 514a3a (client: 507d03)
void HumanInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        for (int32_t i = 0; i < 10; i++) {
            ar << this->equipped_items[i];
        }
    } else {
        for (int32_t i = 0; i < 10; i++) {
            ar >> this->equipped_items[i];
        }
    }
}

// 5782b0 (client: 5485d0)
void BuildingInfo::ParseLine(CString line) {
    this->ParseValues(line, 6, nullptr);
}

// 572f70 (client: 543960)
BuildingInfo::BuildingInfo() {
}

// 573050 (client: 5439b0)
BuildingInfo::~BuildingInfo() {
}

// 514ac9 (client: 507d92)
void BuildingInfo::ParseValue(CString str, int32_t type_id, int32_t* out_value, double* out_double) {
    if (5 <= type_id && type_id <= 6) {
        uint32_t mask = 0;
        int32_t length = str.GetLength();
        if (length > 32) {
            length = 32;
        }

        for (int32_t i = 0; i < length; i++) {
            if (str[i] == '1') {
                mask |= (1u << (i & 31));
            }
        }

        *out_value = mask;
        return;
    }

    TableLine::ParseValue(str, type_id, out_value, out_double);
}

// 514bce (client: 507e8e)
void BuildingInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);
}

// 578320 (client: 548670)
void SpellInfo::ParseLine(CString line) {
    this->ParseValues(line, 0x16, nullptr);
    int32_t tabIndex = line.ReverseFind('\t');
    this->effect = line.Mid(tabIndex + 1);
}

// 573120 (client: 5439d0)
SpellInfo::SpellInfo() {
}

// 573210 (client: 543a60)
SpellInfo::~SpellInfo() {
}

// 514f41 (client: 507fe7)
void SpellInfo::ParseValue(CString str, int32_t type_id, int32_t* out_value, double* out_double) {
    switch (type_id) {
    case 0:
        this->name = str;
        return;
    case 3:
        if (str.IsEmpty()) {
            *out_value = magic_sphere::none;
        } else {
            switch (str[0]) {
            case 'A':
                *out_value = magic_sphere::air;
                break;
            case 'F':
                *out_value = magic_sphere::fire;
                break;
            case 'G':
                *out_value = magic_sphere::earth;
                break;
            case 'I':
                *out_value = magic_sphere::astral;
                break;
            case 'W':
                *out_value = magic_sphere::water;
                break;
            default:
                *out_value = magic_sphere::none;
                break;
            }
        }
        break;
    case 5:
        *out_value = (_stricmp(str, "Unit") == 0) ? Spell::TARGET_UNIT : Spell::TARGET_AREA;
        break;
    case 6:
        *out_value = (_stricmp(str, "Spell Effect") == 0) ? Spell::DELIVERY_PROJECTILE : Spell::DELIVERY_INSTANT;
        break;
    case 9:
        if (str == "Point") {
            *out_value = Spell::DIST_POINT;
        } else if (str.Find("Round") > 0) {
            *out_value = Spell::DIST_ROUND;
        } else if (str.Find("Long") > 0) {
            *out_value = Spell::DIST_LONG_WALL;
        } else if (str.Find("Phase") > 0) {
            *out_value = Spell::DIST_PHASED_WAVE;
        } else {
            *out_value = Spell::DIST_DEFAULT_AREA;
        }
        break;
    case 0x0E:
        *out_value = (_stricmp(str, "Hang On Unit") == 0) ? Spell::APPLY_HANG_ON_UNIT : Spell::APPLY_INSTANT;
        break;          
    default:
        if (out_double == nullptr) {
            if (str.IsEmpty()) {
                *out_value = -1;
            } else {
                *out_value = atoi(str);
            }
        } else {
            *out_double = atof(str);
        }
        break;
    }
}

// 51520f (client: 508293)
void SpellInfo::Serialize(BinaryArchive& ar) {
    TableLine::Serialize(ar);

    if (ar.IsStoring()) {
        ar << this->effect;
    } else {
        ar >> this->effect;
    }
}

// 509e1a (client: 5019b3)
GameDataRes::GameDataRes() {
    this->loaded = 0;
}

// 56f280 (client: 540f70)
GameDataRes::~GameDataRes() = default;

// 50e0f0 (client: 503833)
void GameDataRes::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        SerializeStringArray(ar, g_MaterialDisplayNames);
        ar << this->shapes.GetSize();
        for (int32_t i = 0; i < this->shapes.GetSize(); i++) {
            this->shapes[i].Serialize(ar);
        }
        ar << this->materials.GetSize();
        for (int32_t i = 0; i < this->materials.GetSize(); i++) {
            this->materials[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_ShapeDisplayNames);
        ar << this->magics.GetSize();
        for (int32_t i = 0; i < this->magics.GetSize(); i++) {
            this->magics[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_ArmorDisplayNames);
        ar << this->armors.GetSize();
        for (int32_t i = 1; i < this->armors.GetSize(); i++) {
            this->armors[i].Serialize(ar);
        }
        ar << this->shields.GetSize();
        for (int32_t i = 1; i < this->shields.GetSize(); i++) {
            this->shields[i].Serialize(ar);
        }
        ar << this->weapons.GetSize();
        for (int32_t i = 1; i < this->weapons.GetSize(); i++) {
            this->weapons[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_MagicDisplayNames);
        ar << this->magic_items.GetSize();
        for (int32_t i = 1; i < this->magic_items.GetSize(); i++) {
            this->magic_items[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_WeaponDisplayNames);
        ar << this->monsters.GetSize();
        for (int32_t i = 1; i < this->monsters.GetSize(); i++) {
            this->monsters[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_ShieldDisplayNames);
        ar << this->humans.GetSize();
        for (int32_t i = 1; i < this->humans.GetSize(); i++) {
            this->humans[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_MagicItemDisplayNames);
        ar << this->buildings.GetSize();
        for (int32_t i = 1; i < this->buildings.GetSize(); i++) {
            this->buildings[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_SpellDisplayNames);
        ar << this->spells.GetSize();
        for (int32_t i = 1; i < this->spells.GetSize(); i++) {
            this->spells[i].Serialize(ar);
        }
    } else {
        SerializeStringArray(ar, g_MaterialDisplayNames);
        int32_t count = 0;
        ar >> count;
        this->shapes.SetSize(count, -1);
        for (int32_t i = 0; i < this->shapes.GetSize(); i++) {
            this->shapes[i].Serialize(ar);
        }
        ar >> count;
        this->materials.SetSize(count, -1);
        for (int32_t i = 0; i < this->materials.GetSize(); i++) {
            this->materials[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_ShapeDisplayNames);
        ar >> count;
        this->magics.SetSize(count, -1);
        for (int32_t i = 0; i < this->magics.GetSize(); i++) {
            this->magics[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_ArmorDisplayNames);
        ar >> count;
        this->armors.SetSize(count, -1);
        for (int32_t i = 1; i < this->armors.GetSize(); i++) {
            this->armors[i].Serialize(ar);
        }
        ar >> count;
        this->shields.SetSize(count, -1);
        for (int32_t i = 1; i < this->shields.GetSize(); i++) {
            this->shields[i].Serialize(ar);
        }
        ar >> count;
        this->weapons.SetSize(count, -1);
        for (int32_t i = 1; i < this->weapons.GetSize(); i++) {
            this->weapons[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_MagicDisplayNames);
        ar >> count;
        this->magic_items.SetSize(count, -1);
        for (int32_t i = 1; i < this->magic_items.GetSize(); i++) {
            this->magic_items[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_WeaponDisplayNames);
        ar >> count;
        this->monsters.SetSize(count, -1);
        for (int32_t i = 1; i < this->monsters.GetSize(); i++) {
            this->monsters[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_ShieldDisplayNames);
        ar >> count;
        this->humans.SetSize(count, -1);
        for (int32_t i = 1; i < this->humans.GetSize(); i++) {
            this->humans[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_MagicItemDisplayNames);
        ar >> count;
        this->buildings.SetSize(count, -1);
        for (int32_t i = 1; i < this->buildings.GetSize(); i++) {
            this->buildings[i].Serialize(ar);
        }

        SerializeStringArray(ar, g_SpellDisplayNames);
        ar >> count;
        this->spells.SetSize(count, -1);
        for (int32_t i = 1; i < this->spells.GetSize(); i++) {
            this->spells[i].Serialize(ar);
        }
    }
}

// 50d8ba (client: 502fe1) - Find shape index by item name string
uint8_t GameDataRes::FindShapeIndex(CString* name, CString* out) {
    for (int32_t i = this->shapes.GetSize() - 1; i >= 0; i--) {
        int32_t pos = name->Find(this->shapes[i].name);
        if (pos != -1) {
            if (out != nullptr) {
                *out = name->Left(pos) + name->Mid(this->shapes[i].name.GetLength() + 1);
            }
            return static_cast<uint8_t>(i);
        }
    }

    if (out != nullptr) {
        *out = *name;
    }
    return item_shape::common;
}

// 50da04 (client: 50312d) - Find material index by item name string
uint8_t GameDataRes::FindMaterialIndex(CString* name, CString* out) {
    for (int32_t i = this->materials.GetSize() - 1; i >= 0; i--) {
        int32_t pos = name->Find(this->materials[i].name);
        if (pos != -1) {
            if (out != nullptr) {
                *out = name->Left(pos) + name->Mid(this->materials[i].name.GetLength() + 1);
            }
            return static_cast<uint8_t>(i);
        }
    }

    if (out != nullptr) {
        *out = *name;
    }
    return material::none;
}

// 50db4e (client: 503270) - Extract base name and braced property from item name
CString* GameDataRes::SplitItemName(CString* out1, const CString* in_name, CString* base_name_out) {
    int32_t brace_open = in_name->Find('{');
    if (brace_open == -1) {
        *base_name_out = *in_name;
        *out1 = "";
        return out1;
    }

    *base_name_out = in_name->Left(brace_open);
    base_name_out->TrimRight();

    int32_t brace_close = in_name->Find('}');
    if (brace_close == -1) {
        brace_close = in_name->GetLength();
    }

    CString temp = in_name->Left(brace_close);
    *out1 = temp.Mid(brace_open + 1);
    return out1;
}

// 510502 (client: 504609) - Look up an item template by name
Item* GameDataRes::FindItemTemplate(CString* name) {
    CString base_name;
    CString extra;
    this->SplitItemName(&extra, name, &base_name);

    uint8_t shape_id = this->FindShapeIndex(&base_name, &base_name);
    uint8_t material_id = this->FindMaterialIndex(&base_name, &base_name);

    CString stripped_name = base_name;
    this->StripMaterialPrefix(material_id, &stripped_name);

    for (int32_t i = this->armors.GetSize() - 1; i >= 1; i--) {
        if (stripped_name == this->armors[i].name) {
            Item* item = new Armor(shape_id, material_id, (uint8_t)i);
            if (extra.GetLength() > 0) {
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    for (int32_t i = this->weapons.GetSize() - 1; i >= 1; i--) {
        if (base_name == this->weapons[i].name) {
            Item* item = new Weapon(shape_id, material_id, (uint8_t)i);
            if (extra.GetLength() > 0) {
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    int32_t shield_pos = base_name.Find(" Shield");
    if (shield_pos > 0) {
        stripped_name = base_name.Left(shield_pos);
    } else {
        stripped_name = base_name;
    }
    this->StripMaterialPrefix(material_id, &stripped_name);

    for (int32_t i = this->shields.GetSize() - 1; i >= 1; i--) {
        if (stripped_name == this->shields[i].name) {
            Item* item = new Shield(shape_id, material_id, (uint8_t)i);
            if (extra.GetLength() > 0) {
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    for (int32_t i = this->magic_items.GetSize() - 1; i >= 1; i--) {
        if (base_name == this->magic_items[i].name) {
            Item* item = new Item(item_slot::magic_item, (uint8_t)i);
            if (extra.GetLength() > 0) {
                item->_effects.RemoveAll();
                item->ApplyPropertyString(extra);
            }
            return item;
        }
    }

    LogMessage("Invalid item " + *name);
    return nullptr;
}

// 510f88 (client: 504b43) - Create an item.
Item* GameDataRes::CreateItem(uint8_t slot, uint8_t shape_id, uint8_t material_id, uint8_t item_data_id) {
    if (slot == item_slot::weapon) {
        return new Weapon(shape_id, material_id, item_data_id);
    }
    if (slot == item_slot::shield) {
        return new Shield(shape_id, material_id, item_data_id);
    }
    if (slot >= item_slot::unused_3 && slot <= item_slot::extra_13) {
        return new Armor(shape_id, material_id, item_data_id);
    }
    if (slot == item_slot::magic_item) {
        return new Item(item_slot::magic_item, item_data_id);
    }
    return nullptr;
}

// 510ee6 (client: 504aab) - Create a new item instance by item data ID
Item* GameDataRes::CreateItemById(uint16_t raw_item_id) {
    ItemId item_id = raw_item_id;

    if (item_id.slot == item_slot::magic_item) {
        return this->CreateItem(item_id.slot, 0, 0, item_id.magic_item_id);
    }

    return this->CreateItem(item_id.slot, item_id.shape_id, item_id.material_id, item_id.equip_id);
}

// 50dc69 (client: 50338b) - Strip material-specific prefix from item name
void GameDataRes::StripMaterialPrefix(int material_id, CString* name) {
    if (this->materials[material_id].name.Find("Leather") != -1) {
        name->TrimLeft();
        *name = "Soft " + *name;
    } else if (this->materials[material_id].name.Find("Wood") != -1) {
        name->TrimLeft();
        *name = "Wooden " + *name;
    }
}

// 50ddae (client: 5034d2) - Get monster data index from encoded item type/face
int GameDataRes::GetMonsterDataIndex(uint8_t type_id, uint8_t face) {
    if (type_id < unit_type::monster_first && type_id != unit_type::boss_a && type_id != unit_type::boss_b) {
        for (int32_t i = 1; i < this->humans.GetSize(); i++) {
            if (this->humans[i].name.GetLength() != 0 && this->humans[i].Values()[0].type_id == type_id) {
                return i;
            }
        }
    } else {
        for (int32_t i = 1; i < this->monsters.GetSize(); i++) {
            if (this->monsters[i].name.GetLength() != 0 && this->monsters[i].Values()[0].type_id == type_id && this->monsters[i].Values()[0].face == face) {
                return i;
            }
        }
    }

    return 0;
}

// 50df19 (client: 503646) - Get random recruitable monster index for inn reward
int GameDataRes::GetRandomRecruitIndex(int experience) {
    int result = 0;
    int best_exp = 1;

    for (int i = 1; i < this->monsters.GetSize(); i++) {
        MonsterInfo& monster = this->monsters[i];

        // Skip fake entries?
        if (monster.name.GetLength() == 0) {
            continue;
        }

        MonsterInfoData* data = monster.Values().GetData();

#ifdef A2TANGAR_HAT
        // change_inn_reward_mob hook (50DF19): wider type range with a
        // longer exclusion list (ghosts, flyers, casters, campaign mercs);
        // on quest maps only turtles (type 76) are allowed
        static const int excluded_type_ids[] = {
            unit_type::ghost,
            unit_type::bat,
            unit_type::dragon,
            unit_type::urd,
            unit_type::bee,
            unit_type::orc_shaman,
            unit_type::zombie,
            unit_type::skeleton,
            unit_type::skeleton_mage_a,
            unit_type::skeleton_mage_b,
            unit_type::necromancer,
            unit_type::druid,
            unit_type::catapult,
            unit_type::merc_troll,
            unit_type::spider,
            unit_type::succubus,
        };
        if (Config::ServerID >= QUEST_T1) {
            if (data->type_id != unit_type::summon_turtle) {
                continue;
            }
        } else {
            if (data->type_id <= unit_type::humanoid_last || data->type_id > unit_type::monster_last) {
                continue;
            }
            bool excluded = false;
            for (int ex : excluded_type_ids) {
                if (data->type_id == ex) {
                    excluded = true;
                    break;
                }
            }
            if (excluded) {
                continue;
            }
        }
#else
        // type_id must be in range [0x40, 0x62]
        if (data->type_id < unit_type::monster_first || data->type_id > unit_type::skeleton_mage_b) {
            continue;
        }

        // Skip type_id 0x45 with face == 1 (Ghost.1)
        if (data->type_id == unit_type::ghost && data->face == 1) {
            continue;
        }

        // Skip type_id 0x52 and 0x59 (F_Zombie.1 and F_Skeleton.1)
        if (data->type_id == unit_type::zombie || data->type_id == unit_type::skeleton) {
            continue;
        }
#endif

        // Skip level 5 mobs
        if (monster.name.Find(".5") != -1) {
            continue;
        }

        // Find monster with highest experience that's <= input experience
        if (data->experience <= experience && data->experience > best_exp) {
            result = i;
            best_exp = data->experience;
        }
    }

    return result;
}

// 5126a2 (client: 50625b) - Get monster table index by type and face
int GameDataRes::GetMonsterTableIndex(uint8_t type, uint8_t face) {
    for (int32_t i = this->monsters.GetSize() - 1; i > 0; i--) {
        if (this->monsters[i].values.GetSize() == 0) {
            continue;
        }

        MonsterInfoData* data = this->monsters[i].Values().GetData();
        if (data->type_id == type && data->face == face) {
            return i;
        }
    }

    return 0;
}

// 5125a8 (client: 506157)
int32_t GameDataRes::FindHumanByServerId(int32_t id) {
    for (int i = this->humans.GetSize() - 1; i > 0; i--) {
        if (this->humans[i].values.GetSize() && this->humans[i].Values()[0].server_id == id) {
            return i;
        }
    }
    return 0;
}

// 512625 (client: 5061d9)
int32_t GameDataRes::FindMonsterByServerId(int32_t id) {
    for (int i = this->monsters.GetSize() - 1; i > 0; i--) {
        if (this->monsters[i].values.GetSize() && this->monsters[i].Values()[0].server_id == id) {
            return i;
        }
    }
    return 0;
}

// 514be7 (client: 507ea7) - post-process magic data after parsing Magic.txt
void GameDataRes::PostProcessMagicData() {
    CArray<int32_t>& base_values = this->magics[0].values;
    base_values.SetSize(28, -1);

    for (int32_t i = 4; i < 28; i++) {
        base_values[i] = 0;
    }

    int32_t magic_count = this->magics.GetSize();
    for (int32_t col = 4; col < 28; col++) {
        for (int32_t row = 1; row < magic_count; row++) {
            int32_t& value = this->magics[row].values[col];
            if (value < 0) {
                value = 0;
            }
            value += this->magics[row - 1].values[col];
        }
    }
}

// The original returns an inverted convention (0 = ok, 1 = "not found"); the
// migrated callers check !OpenText instead. It also consumes the first (header)
// line via ReadString into a write-only global (006cf388 family), now a local.
// 50a26b (client: 501bbf)
int OpenText(const CString& path, TextFile& file) {
    bool success = file.Open(path, TextFile::kRead);
    if (!success) {
        LogMessage("Error - file " + path + " not found");
        return 0;
    }

    CString header_line;
    file.ReadString(header_line);
    return 1;
}

// 50a345 (client: 501c9e)
int GameDataRes::ParseTxtFiles(const CString& path) {
    CString line;
    TextFile file;

    if (!OpenText(path + "Spells.txt", file)) {
        return 1;
    }
    this->spells.SetSize(35, -1);

    // Vanilla code populates these from global strings via `5138ED`, and strings aren't written to, so it seems they're empty.
    g_SpellDisplayNames.SetSize(0, -1);
    g_SpellDisplayNames.SetAtGrow(0, "");

    int32_t index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (line.Find("rem") == 0) {
            index++;
            continue;
        }
        if (this->spells.GetSize() <= index) {
            this->spells.SetSize(index + 1, -1);
        }
        this->spells[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Armors.txt", file)) {
        return 1;
    }
    this->armors.SetSize(15, -1);
    g_ArmorDisplayNames.SetSize(0, -1);
    g_ArmorDisplayNames.SetAtGrow(0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (this->armors.GetSize() <= index) {
            this->armors.SetSize(index + 1, -1);
        }
        this->armors[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Materials.txt", file)) {
        return 1;
    }
    this->materials.SetSize(16, -1);
    g_MaterialDisplayNames.SetSize(0, -1);
    g_MaterialDisplayNames.SetAtGrow(0, "");
    index = 0;
    while (file.ReadString(line)) {
        if (line.GetLength() < 12 || line[0] == '\t') {
            continue;
        }
        if (this->materials.GetSize() <= index) {
            this->materials.SetSize(index + 1, -1);
        }
        this->materials[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Shapes.txt", file)) {
        return 1;
    }
    this->shapes.SetSize(7, -1);
    g_ShapeDisplayNames.SetSize(0, -1);
    g_ShapeDisplayNames.SetAtGrow(0, "");
    index = 0;
    while (file.ReadString(line)) {
        if (line.GetLength() < 12 || line[0] == '\t') {
            continue;
        }
        if (this->shapes.GetSize() <= index) {
            this->shapes.SetSize(index + 1, -1);
        }
        this->shapes[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Magic.txt", file)) {
        return 1;
    }
    this->magics.SetSize(24, -1);
    g_MagicDisplayNames.SetSize(0, -1);
    g_MagicDisplayNames.SetAtGrow(0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (line.Find("rem") == 0) {
            index++;
            continue;
        }
        if (this->magics.GetSize() <= index) {
            this->magics.SetSize(index + 1, -1);
        }
        this->magics[index].ParseLine(line);
        index++;
    }
    file.Close();
    this->PostProcessMagicData();

    if (!OpenText(path + "Weapons.txt", file)) {
        return 1;
    }
    this->weapons.SetSize(20, -1);
    g_WeaponDisplayNames.SetSize(0, -1);
    g_WeaponDisplayNames.SetAtGrow(0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (this->weapons.GetSize() <= index) {
            this->weapons.SetSize(index + 1, -1);
        }
        this->weapons[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Shields.txt", file)) {
        return 1;
    }
    this->shields.SetSize(4, -1);
    g_ShieldDisplayNames.SetSize(0, -1);
    g_ShieldDisplayNames.SetAtGrow(0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (this->shields.GetSize() <= index) {
            this->shields.SetSize(index + 1, -1);
        }
        this->shields[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Magic Items.txt", file)) {
        return 1;
    }
    this->magic_items.SetSize(10, -1);
    g_MagicItemDisplayNames.SetSize(0, -1);
    g_MagicItemDisplayNames.SetAtGrow(0, "");
    index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (this->magic_items.GetSize() <= index) {
            this->magic_items.SetSize(index + 1, -1);
        }
        this->magic_items[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Units.txt", file)) {
        return 1;
    }
    this->monsters.SetSize(64, -1);
    index = 64;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (line.Find("rem") == 0) {
            index++;
            continue;
        }
        if (line.Find("goto") == 0) {
            index = 26;
            continue;
        }
        if (this->monsters.GetSize() <= index) {
            this->monsters.SetSize(index + 1, -1);
        }
        this->monsters[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Humans.txt", file)) {
        return 1;
    }
    this->humans.SetSize(5, -1);
    index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (line.Find("rem") == 0) {
            index++;
            continue;
        }
        if (this->humans.GetSize() <= index) {
            this->humans.SetSize(index + 1, -1);
        }
        this->humans[index].ParseLine(line);
        index++;
    }
    file.Close();

    if (!OpenText(path + "Buildings.txt", file)) {
        return 1;
    }
    this->buildings.SetSize(20, -1);
    index = 1;
    while (file.ReadString(line)) {
        if (line.GetLength() < 2 || line[0] == '\t') {
            continue;
        }
        if (this->buildings.GetSize() <= index) {
            this->buildings.SetSize(index + 1, -1);
        }
        this->buildings[index].ParseLine(line);
        index++;
    }
    file.Close();

    return 0;
}

namespace {
// Temporary bridge so ResArchiveFile (still inheriting CFile until Commit 8)
// can feed BinaryArchive directly.
class CFileBinaryAdapter : public BinaryFile {
public:
    explicit CFileBinaryAdapter(CFile* f) : inner(f) {}
    bool IsOpen() const override { return this->inner != nullptr; }
    uint64_t GetPosition() const override { return this->inner->GetPosition(); }
    uint64_t GetLength() const override { return this->inner->GetLength(); }
    uint64_t Seek(int64_t offset, uint32_t origin) override { return this->inner->Seek(offset, origin); }
    uint32_t Read(void* buf, uint32_t count) override { return this->inner->Read(buf, count); }
    void Write(const void* buf, uint32_t count) override { this->inner->Write(buf, count); }
    void Flush() override { this->inner->Flush(); }
    void Close() override {}
private:
    CFile* inner;
};
} // namespace

// 50d421 (client: 502b5a)
int GameDataRes::ParseDataBin(const CString& path) {
    DiskFile file;
    CString filename = path + "Data.bin";

    if (!file.Open((const char*)filename, BinaryFile::kRead)) {
#ifndef A2CLIENT
        try {
            if (!Resources::TryStaticAddResFile("World_srv.res") && !Resources::TryStaticAddResFile("World.res")) {
                return 1;
            }
        } catch (CFileException* e) {
            e->Delete();
            return 1;
        }
#else
        // Retail: only World.res exists as a fallback (50d545).
        try {
            Resources::StaticAddResFile("World.res");
        } catch (CFileException* e) {
            e->Delete();
            return 1;
        }
#endif

        ResArchiveFile file2;
        if (!file2.Open("World\\Data\\Data.bin", CFile::modeRead | CFile::shareDenyWrite, nullptr)) {
            return 1;
        }

        CFileBinaryAdapter adapter(&file2);
        BinaryArchive ar(&adapter, BinaryArchive::kLoad);
        try {
            this->Serialize(ar);
        } catch (const ArchiveException&) {
            LogMessage("Invalid or outdated " + filename);
            ar.Close();
            return 2;
        }
        ar.Close();

        return 0;
    }

    BinaryArchive ar(&file, BinaryArchive::kLoad);
    try {
        this->Serialize(ar);
    } catch (const ArchiveException&) {
        LogMessage("Invalid or outdated " + filename);
        ar.Close();
        return 2;
    }
    ar.Close();

    return 0;
}

// 50d7c2 (client: 502eec)
void GameDataRes::WriteDataBin(const CString& path) {
    DiskFile file;
    CString filename = path + "Data.bin";

    if (!file.Open((const char*)filename, BinaryFile::kCreate | BinaryFile::kWrite)) {
        return;
    }

    BinaryArchive ar(&file, BinaryArchive::kStore);
    this->Serialize(ar);
    ar.Close();
    file.Close();
}

// 50a15f (client: 501ab3)
int GameDataRes::ParseWorldIn(const CString& path) {
    if (this->loaded != 0) {
        return 0;
    }

    int result = this->ParseDataBin(path);
    if (result != 0) {
        if (result != 1) {
            return 2;
        }

        LogMessage("StaticData files not found");
        LogMessage("Parsing .txt files");

        int txt_result = this->ParseTxtFiles(path);
        if (txt_result != 0) {
            LogMessage("Error loading .txt files");
            return 1;
        }

        LogMessage("Writing new .bin file");
        this->WriteDataBin(path);
    }

    this->loaded = 1;
    return 0;
}
