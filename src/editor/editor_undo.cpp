#include "editor/editor_undo.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>

#include "editor/editor_templates.h"

namespace {

constexpr uint16_t kTileCompareMask = 0xBFFF;

bool StrEqualFixed(const char* a, const char* b, size_t max_len) {
    return std::strncmp(a, b, max_len) == 0;
}

CGameObject* CloneGameObject(const CGameObject* src) {
    if (src == nullptr) {
        return nullptr;
    }

    CGameObject* dst = nullptr;
    if (src->IsKindOf(RUNTIME_CLASS(CAirUnit))) {
        dst = new CAirUnit(*static_cast<const CAirUnit*>(src));
    } else if (src->IsKindOf(RUNTIME_CLASS(CUnit))) {
        dst = new CUnit(*static_cast<const CUnit*>(src));
    } else if (src->IsKindOf(RUNTIME_CLASS(CVerticalWoodenBridge))) {
        dst = new CVerticalWoodenBridge(*static_cast<const CVerticalWoodenBridge*>(src));
    } else if (src->IsKindOf(RUNTIME_CLASS(CHorisontalWoodenBridge))) {
        dst = new CHorisontalWoodenBridge(*static_cast<const CHorisontalWoodenBridge*>(src));
    } else if (src->IsKindOf(RUNTIME_CLASS(CStructure))) {
        dst = new CStructure(*static_cast<const CStructure*>(src));
    } else if (src->IsKindOf(RUNTIME_CLASS(CBackPack))) {
        dst = new CBackPack(*static_cast<const CBackPack*>(src));
    } else {
        dst = new CGameObject(*src);
    }

    if (src->word_array.GetSize() > 0) {
        dst->word_array.Copy(src->word_array);
    }
    return dst;
}

bool EditorItemEquals(const EditorItem* a, const EditorItem* b) {
    if (a == nullptr || b == nullptr) {
        return a == b;
    }
    return a->item_id == b->item_id &&
           a->count == b->count &&
           a->flags_08 == b->flags_08 &&
           a->flags_09 == b->flags_09 &&
           a->price == b->price &&
           a->effect1 == b->effect1 &&
           a->effect2 == b->effect2;
}

bool EntityEquals(const EntitySnapshot& a, const EntitySnapshot& b) {
    if (a.key != b.key || a.player_id != b.player_id) {
        return false;
    }
    const CGameObject* oa = a.obj.get();
    const CGameObject* ob = b.obj.get();
    if (oa == nullptr || ob == nullptr) {
        return oa == ob;
    }
    if (oa->GetRuntimeClass() != ob->GetRuntimeClass()) {
        return false;
    }

    if (oa->id != ob->id ||
        oa->x != ob->x ||
        oa->y != ob->y ||
        oa->z != ob->z ||
        oa->type_id != ob->type_id ||
        oa->face != ob->face ||
        oa->angle != ob->angle ||
        oa->group_id != ob->group_id ||
        oa->sack_idx != ob->sack_idx ||
        oa->hp != ob->hp ||
        oa->max_hp != ob->max_hp ||
        oa->speed != ob->speed ||
        oa->available_spell_mask != ob->available_spell_mask ||
        oa->spells != ob->spells ||
        oa->active_spell_effect_mask != ob->active_spell_effect_mask ||
        oa->walk_cycle_index != ob->walk_cycle_index ||
        oa->anim_frame != ob->anim_frame ||
        oa->state != ob->state ||
        oa->is_blocked != ob->is_blocked ||
        oa->is_selected != ob->is_selected ||
        oa->control_group_mask != ob->control_group_mask ||
        oa->action != ob->action ||
        oa->action_dir != ob->action_dir ||
        oa->action_target != ob->action_target ||
        oa->action_x != ob->action_x ||
        oa->action_y != ob->action_y ||
        oa->action_z != ob->action_z ||
        oa->action_phase != ob->action_phase ||
        oa->move_accum_x != ob->move_accum_x ||
        oa->move_accum_y != ob->move_accum_y ||
        oa->action_segments != ob->action_segments ||
        oa->action_spell != ob->action_spell ||
        oa->turn_angle != ob->turn_angle ||
        oa->hp_regen != ob->hp_regen ||
        oa->scan_range != ob->scan_range ||
        oa->carrying_weight_100g != ob->carrying_weight_100g ||
        !StrEqualFixed(oa->unit_name, ob->unit_name, sizeof(oa->unit_name)) ||
        !StrEqualFixed(oa->clan_name, ob->clan_name, sizeof(oa->clan_name))) {
        return false;
    }

    if (oa->word_array.GetSize() != ob->word_array.GetSize()) {
        return false;
    }
    for (int32_t i = 0; i < oa->word_array.GetSize(); ++i) {
        if (oa->word_array[i] != ob->word_array[i]) {
            return false;
        }
    }

    if (oa->items.GetSize() != ob->items.GetSize()) {
        return false;
    }
    for (int32_t i = 0; i < oa->items.GetSize(); ++i) {
        if (!EditorItemEquals(oa->items[i], ob->items[i])) {
            return false;
        }
    }

    if (oa->IsKindOf(RUNTIME_CLASS(CBridge))) {
        const CBridge* ba = static_cast<const CBridge*>(oa);
        const CBridge* bb = static_cast<const CBridge*>(ob);
        if (ba->bridge_width != bb->bridge_width || ba->bridge_height != bb->bridge_height) {
            return false;
        }
    }

    if (oa->IsKindOf(RUNTIME_CLASS(CUnit))) {
        const CUnit* ua = static_cast<const CUnit*>(oa);
        const CUnit* ub = static_cast<const CUnit*>(ob);
        if (ua->body != ub->body ||
            ua->reaction != ub->reaction ||
            ua->mind != ub->mind ||
            ua->spirit != ub->spirit ||
            ua->mana != ub->mana ||
            ua->max_mana != ub->max_mana ||
            ua->mana_regen != ub->mana_regen ||
            ua->absorb != ub->absorb ||
            ua->defence != ub->defence ||
            ua->attack != ub->attack ||
            ua->damage_min != ub->damage_min ||
            ua->damage_spread != ub->damage_spread ||
            ua->special_stat_kind != ub->special_stat_kind ||
            std::memcmp(ua->skill_levels, ub->skill_levels, sizeof(ua->skill_levels)) != 0 ||
            std::memcmp(ua->magic_protect, ub->magic_protect, sizeof(ua->magic_protect)) != 0 ||
            ua->unused_133 != ub->unused_133 ||
            ua->unused_134 != ub->unused_134 ||
            ua->unused_135 != ub->unused_135 ||
            ua->corpse_state != ub->corpse_state ||
            ua->unit_flags != ub->unit_flags ||
            ua->quest_flags != ub->quest_flags ||
            ua->server_id != ub->server_id ||
            ua->hero_armor_material != ub->hero_armor_material ||
            ua->legacy_server_id != ub->legacy_server_id ||
            ua->view_range != ub->view_range ||
            !StrEqualFixed(ua->hero_picture, ub->hero_picture, sizeof(ua->hero_picture))) {
            return false;
        }
        for (int32_t i = 0; i < 12; ++i) {
            if (!EditorItemEquals(ua->equipment[i], ub->equipment[i])) {
                return false;
            }
        }
    }

    return true;
}

bool HeaderEquals(const HeaderSnapshot& a, const HeaderSnapshot& b) {
    if (std::memcmp(&a.sun_angle, &b.sun_angle, sizeof(float)) != 0 ||
        a.time_in_minutes != b.time_in_minutes ||
        a.darkness != b.darkness ||
        a.contrast != b.contrast ||
        a.rec_players != b.rec_players ||
        a.map_flags != b.map_flags ||
        a.id0_unk2 != b.id0_unk2 ||
        !StrEqualFixed(a.map_name, b.map_name, sizeof(a.map_name)) ||
        !StrEqualFixed(a.author, b.author, sizeof(a.author))) {
        return false;
    }
    return std::memcmp(a.global_music, b.global_music, sizeof(a.global_music)) == 0;
}

bool PlayersEquals(const PlayersSnapshot& a, const PlayersSnapshot& b) {
    if (a.players.size() != b.players.size()) {
        return false;
    }
    for (size_t i = 0; i < a.players.size(); ++i) {
        const PlayerSnapshot& pa = a.players[i];
        const PlayerSnapshot& pb = b.players[i];
        if (pa.id != pb.id ||
            pa.color_idx != pb.color_idx ||
            pa.money != pb.money ||
            pa.flags != pb.flags ||
            !StrEqualFixed(pa.name, pb.name, sizeof(pa.name)) ||
            pa.diplomacy != pb.diplomacy) {
            return false;
        }
    }
    return true;
}

bool EntitiesEquals(const EntitiesSnapshot& a, const EntitiesSnapshot& b) {
    if (a.entities.size() != b.entities.size()) {
        return false;
    }
    for (size_t i = 0; i < a.entities.size(); ++i) {
        if (!EntityEquals(a.entities[i], b.entities[i])) {
            return false;
        }
    }
    return true;
}

bool LogicItemEquals(const LogicItem& a, const LogicItem& b) {
    if (!StrEqualFixed(a.name, b.name, sizeof(a.name)) ||
        a.type_id != b.type_id ||
        a.id != b.id ||
        a.run_once != b.run_once ||
        std::memcmp(a.values, b.values, sizeof(a.values)) != 0 ||
        std::memcmp(a.param_types, b.param_types, sizeof(a.param_types)) != 0) {
        return false;
    }
    for (int32_t i = 0; i < 10; ++i) {
        if (!StrEqualFixed(a.param_names[i], b.param_names[i], sizeof(a.param_names[i]))) {
            return false;
        }
    }
    return true;
}

bool TriggerEquals(const TriggerEntry& a, const TriggerEntry& b) {
    if (!StrEqualFixed(a.name, b.name, sizeof(a.name))) {
        return false;
    }
    return a.check1_a == b.check1_a &&
           a.check1_b == b.check1_b &&
           a.check2_a == b.check2_a &&
           a.check2_b == b.check2_b &&
           a.check3_a == b.check3_a &&
           a.check3_b == b.check3_b &&
           std::memcmp(a.inst_ids, b.inst_ids, sizeof(a.inst_ids)) == 0 &&
           a.op1 == b.op1 &&
           a.op2 == b.op2 &&
           a.op3 == b.op3 &&
           a.run_once == b.run_once;
}

bool LogicEquals(const LogicSnapshot& a, const LogicSnapshot& b) {
    if (a.checks.size() != b.checks.size() ||
        a.instances.size() != b.instances.size() ||
        a.triggers.size() != b.triggers.size()) {
        return false;
    }
    for (size_t i = 0; i < a.checks.size(); ++i) {
        if (!LogicItemEquals(a.checks[i], b.checks[i])) {
            return false;
        }
    }
    for (size_t i = 0; i < a.instances.size(); ++i) {
        if (!LogicItemEquals(a.instances[i], b.instances[i])) {
            return false;
        }
    }
    for (size_t i = 0; i < a.triggers.size(); ++i) {
        if (!TriggerEquals(a.triggers[i], b.triggers[i])) {
            return false;
        }
    }
    return true;
}

bool SacksAndEffectsEquals(const SacksAndEffectsSnapshot& a, const SacksAndEffectsSnapshot& b) {
    if (a.sacks.size() != b.sacks.size() || a.effects.size() != b.effects.size()) {
        return false;
    }
    for (size_t i = 0; i < a.sacks.size(); ++i) {
        const SackSnapshot& sa = a.sacks[i];
        const SackSnapshot& sb = b.sacks[i];
        if (sa.owner_id != sb.owner_id ||
            sa.x != sb.x ||
            sa.y != sb.y ||
            sa.money != sb.money ||
            sa.item_ids != sb.item_ids ||
            sa.effect_indices != sb.effect_indices ||
            sa.item_flags != sb.item_flags) {
            return false;
        }
    }
    for (size_t i = 0; i < a.effects.size(); ++i) {
        const EffectSnapshot& ea = a.effects[i];
        const EffectSnapshot& eb = b.effects[i];
        if (ea.item_idx != eb.item_idx ||
            ea.sack_index != eb.sack_index ||
            ea.x != eb.x ||
            ea.y != eb.y ||
            ea.type != eb.type ||
            ea.target_id != eb.target_id ||
            ea.spell_id != eb.spell_id ||
            ea.spell_strength != eb.spell_strength ||
            ea.sub_items.size() != eb.sub_items.size()) {
            return false;
        }
        for (size_t j = 0; j < ea.sub_items.size(); ++j) {
            if (ea.sub_items[j].w0 != eb.sub_items[j].w0 ||
                ea.sub_items[j].value != eb.sub_items[j].value) {
                return false;
            }
        }
    }
    return true;
}

bool GroupsEquals(const GroupsSnapshot& a, const GroupsSnapshot& b) {
    if (a.groups.size() != b.groups.size()) {
        return false;
    }
    for (size_t i = 0; i < a.groups.size(); ++i) {
        if (std::memcmp(&a.groups[i], &b.groups[i], sizeof(GroupData)) != 0) {
            return false;
        }
    }
    return true;
}

bool StructDataEquals(const StructDataSnapshot& a, const StructDataSnapshot& b) {
    if (a.shops.size() != b.shops.size() ||
        a.inns.size() != b.inns.size() ||
        a.pointers.size() != b.pointers.size()) {
        return false;
    }
    for (size_t i = 0; i < a.shops.size(); ++i) {
        if (std::memcmp(&a.shops[i], &b.shops[i], sizeof(ShopData)) != 0) {
            return false;
        }
    }
    for (size_t i = 0; i < a.inns.size(); ++i) {
        if (std::memcmp(&a.inns[i], &b.inns[i], sizeof(InnData)) != 0) {
            return false;
        }
    }
    for (size_t i = 0; i < a.pointers.size(); ++i) {
        if (std::memcmp(&a.pointers[i], &b.pointers[i], sizeof(PointerData)) != 0) {
            return false;
        }
    }
    return true;
}

bool MusicEquals(const MusicSnapshot& a, const MusicSnapshot& b) {
    if (a.music.size() != b.music.size()) {
        return false;
    }
    for (size_t i = 0; i < a.music.size(); ++i) {
        if (std::memcmp(&a.music[i], &b.music[i], sizeof(MusicData)) != 0) {
            return false;
        }
    }
    return true;
}

bool FullSnapshotsEqual(const MapFullSnapshot& a, const MapFullSnapshot& b) {
    if (a.width != b.width || a.height != b.height) {
        return false;
    }
    if (a.tiles != b.tiles || a.heights != b.heights || a.objects != b.objects) {
        return false;
    }
    if (a.header != b.header && !HeaderEquals(*a.header, *b.header)) {
        return false;
    }
    if (a.players != b.players && !PlayersEquals(*a.players, *b.players)) {
        return false;
    }
    if (a.entities != b.entities && !EntitiesEquals(*a.entities, *b.entities)) {
        return false;
    }
    if (a.logic != b.logic && !LogicEquals(*a.logic, *b.logic)) {
        return false;
    }
    if (a.sacks_effects != b.sacks_effects && !SacksAndEffectsEquals(*a.sacks_effects, *b.sacks_effects)) {
        return false;
    }
    if (a.groups != b.groups && !GroupsEquals(*a.groups, *b.groups)) {
        return false;
    }
    if (a.struct_data != b.struct_data && !StructDataEquals(*a.struct_data, *b.struct_data)) {
        return false;
    }
    if (a.music != b.music && !MusicEquals(*a.music, *b.music)) {
        return false;
    }
    return true;
}

std::shared_ptr<HeaderSnapshot> CaptureHeader(const MapData* map) {
    auto h = std::make_shared<HeaderSnapshot>();
    std::memset(h.get(), 0, sizeof(HeaderSnapshot));
    h->sun_angle = map->sun_angle;
    h->time_in_minutes = map->time_in_minutes;
    h->darkness = map->darkness;
    h->contrast = map->contrast;
    h->use_tiles = map->use_tiles;
    h->next_id = map->next_id;
    h->max_group_id = map->max_group_id;
    std::strncpy(h->map_name, map->map_name, sizeof(h->map_name) - 1);
    h->rec_players = map->rec_players;
    h->level = map->level;
    h->map_flags = map->map_flags;
    h->id0_unk2 = map->id0_unk2;
    std::strncpy(h->author, map->author, sizeof(h->author) - 1);
    std::memcpy(h->global_music, map->global_music, sizeof(h->global_music));
    return h;
}

std::shared_ptr<PlayersSnapshot> CapturePlayers(const MapData* map) {
    auto ps = std::make_shared<PlayersSnapshot>();
    int32_t count = map->players.GetSize();
    ps->players.reserve(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        const CPlayer* src = map->players[i];
        PlayerSnapshot snap;
        std::memset(snap.name, 0, sizeof(snap.name));
        snap.id = src->id;
        snap.color_idx = src->color_idx;
        snap.money = src->money;
        snap.flags = src->flags;
        std::strncpy(snap.name, src->name, sizeof(snap.name) - 1);
        int32_t dcnt = src->diplomacy.GetSize();
        snap.diplomacy.resize(static_cast<size_t>(dcnt));
        for (int32_t j = 0; j < dcnt; ++j) {
            snap.diplomacy[static_cast<size_t>(j)] = src->diplomacy[j];
        }
        ps->players.push_back(std::move(snap));
    }
    return ps;
}

std::shared_ptr<EntitiesSnapshot> CaptureEntities(const MapData* map) {
    auto es = std::make_shared<EntitiesSnapshot>();
    es->entities.reserve(static_cast<size_t>(map->objects_by_id.GetCount()));
    POSITION it = map->objects_by_id.GetStartPosition();
    while (it != nullptr) {
        uint16_t key = 0;
        CGameObject* obj = nullptr;
        map->objects_by_id.GetNextAssoc(it, key, obj);
        if (obj == nullptr) {
            continue;
        }
        EntitySnapshot snap;
        snap.key = key;
        snap.player_id = (obj->player != nullptr) ? obj->player->id : -1;
        snap.obj.reset(CloneGameObject(obj));
        es->entities.push_back(std::move(snap));
    }
    std::sort(es->entities.begin(), es->entities.end(),
              [](const EntitySnapshot& a, const EntitySnapshot& b) {
                  return a.key < b.key;
              });
    return es;
}

std::shared_ptr<LogicSnapshot> CaptureLogic(const MapData* map) {
    auto ls = std::make_shared<LogicSnapshot>();
    ls->checks.reserve(static_cast<size_t>(map->checks.GetCount()));
    POSITION it = map->checks.GetHeadPosition();
    while (it != nullptr) {
        const LogicItem* item = map->checks.GetNext(it);
        if (item != nullptr) {
            ls->checks.push_back(*item);
        }
    }
    ls->instances.reserve(static_cast<size_t>(map->instances.GetCount()));
    it = map->instances.GetHeadPosition();
    while (it != nullptr) {
        const LogicItem* item = map->instances.GetNext(it);
        if (item != nullptr) {
            ls->instances.push_back(*item);
        }
    }
    int32_t tcnt = map->triggers.GetSize();
    ls->triggers.reserve(static_cast<size_t>(tcnt));
    for (int32_t i = 0; i < tcnt; ++i) {
        ls->triggers.push_back(map->triggers[i]);
    }
    return ls;
}

std::shared_ptr<SacksAndEffectsSnapshot> CaptureSacksAndEffects(const MapData* map) {
    auto se = std::make_shared<SacksAndEffectsSnapshot>();
    int32_t scnt = map->sacks.GetSize();
    std::unordered_map<const SackData*, int32_t> sack_to_idx;
    sack_to_idx.reserve(static_cast<size_t>(scnt));
    se->sacks.reserve(static_cast<size_t>(scnt));
    for (int32_t i = 0; i < scnt; ++i) {
        const SackData* src = map->sacks[i];
        sack_to_idx[src] = i;
        SackSnapshot snap;
        snap.owner_id = src->owner_id;
        snap.x = src->x;
        snap.y = src->y;
        snap.money = src->money;
        int32_t icnt = src->item_ids.GetSize();
        snap.item_ids.resize(static_cast<size_t>(icnt));
        snap.effect_indices.resize(static_cast<size_t>(src->effect_indices.GetSize()));
        snap.item_flags.resize(static_cast<size_t>(src->item_flags.GetSize()));
        for (int32_t j = 0; j < icnt; ++j) {
            snap.item_ids[static_cast<size_t>(j)] = src->item_ids[j];
        }
        for (int32_t j = 0; j < src->effect_indices.GetSize(); ++j) {
            snap.effect_indices[static_cast<size_t>(j)] = src->effect_indices[j];
        }
        for (int32_t j = 0; j < src->item_flags.GetSize(); ++j) {
            snap.item_flags[static_cast<size_t>(j)] = src->item_flags[j];
        }
        se->sacks.push_back(std::move(snap));
    }

    int32_t ecnt = map->effects.GetSize();
    se->effects.reserve(static_cast<size_t>(ecnt));
    for (int32_t i = 0; i < ecnt; ++i) {
        const EffectData* src = map->effects[i];
        EffectSnapshot snap;
        snap.item_idx = src->item_idx;
        snap.sack_index = -1;
        if (src->sack_ptr != nullptr) {
            auto found = sack_to_idx.find(src->sack_ptr);
            if (found != sack_to_idx.end()) {
                snap.sack_index = found->second;
            }
        }
        snap.x = src->x;
        snap.y = src->y;
        snap.type = src->type;
        snap.target_id = src->target_id;
        snap.spell_id = src->spell_id;
        snap.spell_strength = src->spell_strength;
        int32_t sub_cnt = src->sub_items.GetSize();
        snap.sub_items.resize(static_cast<size_t>(sub_cnt));
        for (int32_t j = 0; j < sub_cnt; ++j) {
            snap.sub_items[static_cast<size_t>(j)] = src->sub_items[j];
        }
        se->effects.push_back(std::move(snap));
    }
    return se;
}

std::shared_ptr<GroupsSnapshot> CaptureGroups(const MapData* map) {
    auto gs = std::make_shared<GroupsSnapshot>();
    int32_t cnt = map->groups.GetSize();
    gs->groups.reserve(static_cast<size_t>(cnt));
    for (int32_t i = 0; i < cnt; ++i) {
        gs->groups.push_back(*map->groups[i]);
    }
    return gs;
}

std::shared_ptr<StructDataSnapshot> CaptureStructData(const MapData* map) {
    auto sd = std::make_shared<StructDataSnapshot>();
    sd->shops.reserve(static_cast<size_t>(map->shops.GetSize()));
    for (int32_t i = 0; i < map->shops.GetSize(); ++i) {
        sd->shops.push_back(*map->shops[i]);
    }
    sd->inns.reserve(static_cast<size_t>(map->inns.GetSize()));
    for (int32_t i = 0; i < map->inns.GetSize(); ++i) {
        sd->inns.push_back(*map->inns[i]);
    }
    sd->pointers.reserve(static_cast<size_t>(map->pointers.GetSize()));
    for (int32_t i = 0; i < map->pointers.GetSize(); ++i) {
        sd->pointers.push_back(*map->pointers[i]);
    }
    return sd;
}

std::shared_ptr<MusicSnapshot> CaptureMusic(const MapData* map) {
    auto ms = std::make_shared<MusicSnapshot>();
    int32_t cnt = map->music.GetSize();
    ms->music.reserve(static_cast<size_t>(cnt));
    for (int32_t i = 0; i < cnt; ++i) {
        ms->music.push_back(*map->music[i]);
    }
    return ms;
}

MapFullSnapshot CaptureFullSnapshot(const MapData* map) {
    MapFullSnapshot snap;
    if (map == nullptr || map->tiles == nullptr || map->heights == nullptr || map->objects == nullptr) {
        return snap;
    }
    snap.width = map->width;
    snap.height = map->height;
    size_t count = static_cast<size_t>(map->width) * static_cast<size_t>(map->height);
    snap.tiles.resize(count);
    snap.heights.resize(count);
    snap.objects.resize(count);
    for (size_t i = 0; i < count; ++i) {
        snap.tiles[i] = static_cast<uint16_t>(map->tiles[i] & kTileCompareMask);
    }
    std::memcpy(snap.heights.data(), map->heights, count);
    std::memcpy(snap.objects.data(), map->objects, count);

    snap.header = CaptureHeader(map);
    snap.players = CapturePlayers(map);
    snap.entities = CaptureEntities(map);
    snap.logic = CaptureLogic(map);
    snap.sacks_effects = CaptureSacksAndEffects(map);
    snap.groups = CaptureGroups(map);
    snap.struct_data = CaptureStructData(map);
    snap.music = CaptureMusic(map);
    return snap;
}

CPlayer* FindPlayerById(MapData* map, int32_t player_id) {
    if (map->players.GetSize() == 0) {
        return nullptr;
    }
    for (int32_t i = 0; i < map->players.GetSize(); ++i) {
        if (map->players[i]->id == player_id) {
            return map->players[i];
        }
    }
    return map->players[0];
}

void RestoreHeader(MapData* map, const HeaderSnapshot& h) {
    map->sun_angle = h.sun_angle;
    map->time_in_minutes = h.time_in_minutes;
    map->darkness = h.darkness;
    map->contrast = h.contrast;
    map->use_tiles = h.use_tiles;
    map->next_id = h.next_id;
    map->max_group_id = h.max_group_id;
    std::memcpy(map->map_name, h.map_name, sizeof(map->map_name));
    map->rec_players = h.rec_players;
    map->level = h.level;
    map->map_flags = h.map_flags;
    map->id0_unk2 = h.id0_unk2;
    std::memcpy(map->author, h.author, sizeof(map->author));
    std::memcpy(map->global_music, h.global_music, sizeof(map->global_music));
}

void RestorePlayers(MapData* map, const PlayersSnapshot& ps) {
    std::unordered_map<const CPlayer*, int32_t> old_ptr_to_id;
    for (int32_t i = 0; i < map->players.GetSize(); ++i) {
        old_ptr_to_id[map->players[i]] = map->players[i]->id;
    }

    int32_t unit_tmpl_pid = -1;
    bool remap_unit_tmpl = false;
    if (g_CurrentUnitTemplate != nullptr && g_CurrentUnitTemplate->player != nullptr) {
        auto found = old_ptr_to_id.find(g_CurrentUnitTemplate->player);
        if (found != old_ptr_to_id.end()) {
            unit_tmpl_pid = found->second;
            remap_unit_tmpl = true;
        }
    }

    int32_t struct_tmpl_pid = -1;
    bool remap_struct_tmpl = false;
    if (g_CurrentStructTemplate.player != nullptr) {
        auto found = old_ptr_to_id.find(g_CurrentStructTemplate.player);
        if (found != old_ptr_to_id.end()) {
            struct_tmpl_pid = found->second;
            remap_struct_tmpl = true;
        }
    }

    std::vector<std::pair<CGameObject*, int32_t>> obj_player_ids;
    obj_player_ids.reserve(static_cast<size_t>(map->objects_by_id.GetCount()));
    POSITION it = map->objects_by_id.GetStartPosition();
    while (it != nullptr) {
        uint16_t key = 0;
        CGameObject* obj = nullptr;
        map->objects_by_id.GetNextAssoc(it, key, obj);
        if (obj != nullptr && obj->player != nullptr) {
            auto found = old_ptr_to_id.find(obj->player);
            int32_t pid = (found != old_ptr_to_id.end()) ? found->second : -1;
            obj_player_ids.push_back({ obj, pid });
        }
    }

    for (int32_t i = 0; i < map->players.GetSize(); ++i) {
        delete map->players[i];
    }
    map->players.RemoveAll();
    map->self_player = nullptr;

    for (size_t i = 0; i < ps.players.size(); ++i) {
        const PlayerSnapshot& src = ps.players[i];
        CPlayer* p = new CPlayer();
        p->id = src.id;
        p->color_idx = src.color_idx;
        p->money = src.money;
        p->flags = src.flags;
        std::memcpy(p->name, src.name, sizeof(p->name));
        p->diplomacy.SetSize(static_cast<INT_PTR>(src.diplomacy.size()));
        for (size_t j = 0; j < src.diplomacy.size(); ++j) {
            p->diplomacy[static_cast<INT_PTR>(j)] = src.diplomacy[j];
        }
        map->players.Add(p);
    }

    if (map->players.GetSize() > 0) {
        map->self_player = map->players[0];
        if (map->light_dirty > map->players.GetSize()) {
            map->light_dirty = map->players.GetSize();
        }
    }

    for (size_t i = 0; i < obj_player_ids.size(); ++i) {
        obj_player_ids[i].first->player = FindPlayerById(map, obj_player_ids[i].second);
    }
    if (remap_unit_tmpl && g_CurrentUnitTemplate != nullptr) {
        g_CurrentUnitTemplate->player = FindPlayerById(map, unit_tmpl_pid);
    }
    if (remap_struct_tmpl) {
        g_CurrentStructTemplate.player = FindPlayerById(map, struct_tmpl_pid);
    }
}

void RestoreEntity(MapData* map, uint16_t key, const std::optional<EntitySnapshot>& target) {
    CGameObject* existing = nullptr;
    if (map->objects_by_id.Lookup(key, existing)) {
        delete existing;
        map->objects_by_id.RemoveKey(key);
    }
    if (target.has_value() && target->obj != nullptr) {
        CGameObject* cloned = CloneGameObject(target->obj.get());
        cloned->player = (target->player_id >= 0) ? FindPlayerById(map, target->player_id) : nullptr;
        map->objects_by_id[key] = cloned;
    }
}

void RestoreLogic(MapData* map, const LogicSnapshot& ls) {
    while (!map->checks.IsEmpty()) {
        delete map->checks.RemoveHead();
    }
    for (size_t i = 0; i < ls.checks.size(); ++i) {
        map->checks.AddTail(new LogicItem(ls.checks[i]));
    }

    while (!map->instances.IsEmpty()) {
        delete map->instances.RemoveHead();
    }
    for (size_t i = 0; i < ls.instances.size(); ++i) {
        map->instances.AddTail(new LogicItem(ls.instances[i]));
    }

    map->triggers.RemoveAll();
    for (size_t i = 0; i < ls.triggers.size(); ++i) {
        map->triggers.Add(ls.triggers[i]);
    }
}

void RestoreSacksAndEffects(MapData* map, const SacksAndEffectsSnapshot& se) {
    for (int32_t i = 0; i < map->sacks.GetSize(); ++i) {
        delete map->sacks[i];
    }
    map->sacks.RemoveAll();

    for (size_t i = 0; i < se.sacks.size(); ++i) {
        const SackSnapshot& src = se.sacks[i];
        SackData* dst = new SackData();
        dst->owner_id = src.owner_id;
        dst->x = src.x;
        dst->y = src.y;
        dst->money = src.money;
        for (size_t j = 0; j < src.item_ids.size(); ++j) {
            dst->item_ids.Add(src.item_ids[j]);
        }
        for (size_t j = 0; j < src.effect_indices.size(); ++j) {
            dst->effect_indices.Add(src.effect_indices[j]);
        }
        for (size_t j = 0; j < src.item_flags.size(); ++j) {
            dst->item_flags.Add(src.item_flags[j]);
        }
        map->sacks.Add(dst);
    }

    for (int32_t i = 0; i < map->effects.GetSize(); ++i) {
        delete map->effects[i];
    }
    map->effects.RemoveAll();

    for (size_t i = 0; i < se.effects.size(); ++i) {
        const EffectSnapshot& src = se.effects[i];
        EffectData* dst = new EffectData();
        dst->item_idx = src.item_idx;
        if (src.sack_index >= 0 && src.sack_index < map->sacks.GetSize()) {
            dst->sack_ptr = map->sacks[src.sack_index];
        } else {
            dst->sack_ptr = nullptr;
        }
        dst->x = src.x;
        dst->y = src.y;
        dst->type = src.type;
        dst->target_id = src.target_id;
        dst->spell_id = src.spell_id;
        dst->spell_strength = src.spell_strength;
        for (size_t j = 0; j < src.sub_items.size(); ++j) {
            dst->sub_items.Add(src.sub_items[j]);
        }
        map->effects.Add(dst);
    }

    if (g_CurrentUnitTemplate != nullptr && g_CurrentUnitTemplate->sack_idx >= map->sacks.GetSize()) {
        g_CurrentUnitTemplate->sack_idx = -1;
    }
}

void RestoreGroups(MapData* map, const GroupsSnapshot& gs) {
    for (int32_t i = 0; i < map->groups.GetSize(); ++i) {
        delete map->groups[i];
    }
    map->groups.RemoveAll();
    for (size_t i = 0; i < gs.groups.size(); ++i) {
        map->groups.Add(new GroupData(gs.groups[i]));
    }
}

void RestoreStructData(MapData* map, const StructDataSnapshot& sd) {
    for (int32_t i = 0; i < map->shops.GetSize(); ++i) {
        delete map->shops[i];
    }
    map->shops.RemoveAll();
    for (size_t i = 0; i < sd.shops.size(); ++i) {
        map->shops.Add(new ShopData(sd.shops[i]));
    }

    for (int32_t i = 0; i < map->inns.GetSize(); ++i) {
        delete map->inns[i];
    }
    map->inns.RemoveAll();
    for (size_t i = 0; i < sd.inns.size(); ++i) {
        map->inns.Add(new InnData(sd.inns[i]));
    }

    for (int32_t i = 0; i < map->pointers.GetSize(); ++i) {
        delete map->pointers[i];
    }
    map->pointers.RemoveAll();
    for (size_t i = 0; i < sd.pointers.size(); ++i) {
        map->pointers.Add(new PointerData(sd.pointers[i]));
    }
}

void RestoreMusic(MapData* map, const MusicSnapshot& ms) {
    for (int32_t i = 0; i < map->music.GetSize(); ++i) {
        delete map->music[i];
    }
    map->music.RemoveAll();
    for (size_t i = 0; i < ms.music.size(); ++i) {
        map->music.Add(new MusicData(ms.music[i]));
    }
}

std::vector<EntityChange> DiffEntities(const EntitiesSnapshot& before, const EntitiesSnapshot& after) {
    std::vector<EntityChange> changes;
    size_t i = 0;
    size_t j = 0;
    while (i < before.entities.size() || j < after.entities.size()) {
        if (j >= after.entities.size() ||
            (i < before.entities.size() && before.entities[i].key < after.entities[j].key)) {
            EntityChange ch;
            ch.key = before.entities[i].key;
            ch.before = before.entities[i];
            changes.push_back(std::move(ch));
            ++i;
        } else if (i >= before.entities.size() || after.entities[j].key < before.entities[i].key) {
            EntityChange ch;
            ch.key = after.entities[j].key;
            ch.after = after.entities[j];
            changes.push_back(std::move(ch));
            ++j;
        } else {
            if (!EntityEquals(before.entities[i], after.entities[j])) {
                EntityChange ch;
                ch.key = before.entities[i].key;
                ch.before = before.entities[i];
                ch.after = after.entities[j];
                changes.push_back(std::move(ch));
            }
            ++i;
            ++j;
        }
    }
    return changes;
}

std::shared_ptr<EntitiesSnapshot> ApplyEntityChangesToSnapshot(
    const EntitiesSnapshot& base,
    const std::vector<EntityChange>& changes,
    bool is_redo) {
    auto out = std::make_shared<EntitiesSnapshot>();
    out->entities.reserve(base.entities.size() + changes.size());

    size_t bi = 0;
    size_t ci = 0;
    while (bi < base.entities.size() || ci < changes.size()) {
        if (ci >= changes.size() ||
            (bi < base.entities.size() && base.entities[bi].key < changes[ci].key)) {
            out->entities.push_back(base.entities[bi]);
            ++bi;
        } else if (bi >= base.entities.size() || changes[ci].key < base.entities[bi].key) {
            const auto& target = is_redo ? changes[ci].after : changes[ci].before;
            if (target.has_value()) {
                out->entities.push_back(*target);
            }
            ++ci;
        } else {
            const auto& target = is_redo ? changes[ci].after : changes[ci].before;
            if (target.has_value()) {
                out->entities.push_back(*target);
            }
            ++bi;
            ++ci;
        }
    }
    return out;
}

} // namespace

EditorUndoHistory::EditorUndoHistory()
    : initialized(false)
    , transaction_active(false)
    , current_revision(0)
    , saved_revision(0)
    , next_revision(1) {
}

EditorUndoHistory::~EditorUndoHistory() {
    this->Clear();
}

void EditorUndoHistory::Init(const MapData* map) {
    this->Clear();
    if (map == nullptr || map->tiles == nullptr) {
        return;
    }
    this->current = CaptureFullSnapshot(map);
    this->saved = this->current;
    this->current_revision = 0;
    this->saved_revision = 0;
    this->next_revision = 1;
    this->initialized = true;
}

void EditorUndoHistory::Clear() {
    this->initialized = false;
    this->transaction_active = false;
    this->current_revision = 0;
    this->saved_revision = 0;
    this->next_revision = 1;
    this->undo_stack.clear();
    this->redo_stack.clear();
    this->current = MapFullSnapshot();
    this->saved = MapFullSnapshot();
}

void EditorUndoHistory::BeginTransaction(const MapData* map) {
    if (map == nullptr || map->tiles == nullptr) {
        return;
    }
    if (!this->initialized) {
        this->Init(map);
    } else if (this->transaction_active) {
        this->CommitTransaction(map);
    }
    this->transaction_active = true;
}

bool EditorUndoHistory::CommitTransaction(const MapData* map) {
    if (!this->initialized || map == nullptr || map->tiles == nullptr) {
        this->transaction_active = false;
        return false;
    }
    this->transaction_active = false;

    size_t count = static_cast<size_t>(map->width) * static_cast<size_t>(map->height);
    if (map->width != this->current.width || map->height != this->current.height) {
        this->Init(map);
        return true;
    }

    MapUndoStep step;
    for (size_t i = 0; i < count; ++i) {
        uint16_t cur_tile = static_cast<uint16_t>(map->tiles[i] & kTileCompareMask);
        if (cur_tile != this->current.tiles[i]) {
            step.tile_changes.push_back({ static_cast<uint32_t>(i), this->current.tiles[i], cur_tile });
        }
        if (map->heights[i] != this->current.heights[i]) {
            step.height_changes.push_back({ static_cast<uint32_t>(i), this->current.heights[i], map->heights[i] });
        }
        if (map->objects[i] != this->current.objects[i]) {
            step.object_changes.push_back({ static_cast<uint32_t>(i), this->current.objects[i], map->objects[i] });
        }
    }

    auto new_header = CaptureHeader(map);
    if (!HeaderEquals(*this->current.header, *new_header)) {
        step.before_header = this->current.header;
        step.after_header = new_header;
    }

    auto new_players = CapturePlayers(map);
    if (!PlayersEquals(*this->current.players, *new_players)) {
        step.before_players = this->current.players;
        step.after_players = new_players;
    }

    auto new_entities = CaptureEntities(map);
    step.entity_changes = DiffEntities(*this->current.entities, *new_entities);

    auto new_logic = CaptureLogic(map);
    if (!LogicEquals(*this->current.logic, *new_logic)) {
        step.before_logic = this->current.logic;
        step.after_logic = new_logic;
    }

    auto new_se = CaptureSacksAndEffects(map);
    if (!SacksAndEffectsEquals(*this->current.sacks_effects, *new_se)) {
        step.before_sacks_effects = this->current.sacks_effects;
        step.after_sacks_effects = new_se;
    }

    auto new_groups = CaptureGroups(map);
    if (!GroupsEquals(*this->current.groups, *new_groups)) {
        step.before_groups = this->current.groups;
        step.after_groups = new_groups;
    }

    auto new_sd = CaptureStructData(map);
    if (!StructDataEquals(*this->current.struct_data, *new_sd)) {
        step.before_struct_data = this->current.struct_data;
        step.after_struct_data = new_sd;
    }

    auto new_music = CaptureMusic(map);
    if (!MusicEquals(*this->current.music, *new_music)) {
        step.before_music = this->current.music;
        step.after_music = new_music;
    }

    bool any_change = !step.tile_changes.empty() ||
                      !step.height_changes.empty() ||
                      !step.object_changes.empty() ||
                      step.after_header != nullptr ||
                      step.after_players != nullptr ||
                      !step.entity_changes.empty() ||
                      step.after_logic != nullptr ||
                      step.after_sacks_effects != nullptr ||
                      step.after_groups != nullptr ||
                      step.after_struct_data != nullptr ||
                      step.after_music != nullptr;

    if (!any_change) {
        return false;
    }

    for (size_t i = 0; i < step.tile_changes.size(); ++i) {
        this->current.tiles[step.tile_changes[i].index] = step.tile_changes[i].after;
    }
    for (size_t i = 0; i < step.height_changes.size(); ++i) {
        this->current.heights[step.height_changes[i].index] = step.height_changes[i].after;
    }
    for (size_t i = 0; i < step.object_changes.size(); ++i) {
        this->current.objects[step.object_changes[i].index] = step.object_changes[i].after;
    }
    if (step.after_header != nullptr) {
        this->current.header = step.after_header;
    }
    if (step.after_players != nullptr) {
        this->current.players = step.after_players;
    }
    if (!step.entity_changes.empty()) {
        this->current.entities = new_entities;
    }
    if (step.after_logic != nullptr) {
        this->current.logic = step.after_logic;
    }
    if (step.after_sacks_effects != nullptr) {
        this->current.sacks_effects = step.after_sacks_effects;
    }
    if (step.after_groups != nullptr) {
        this->current.groups = step.after_groups;
    }
    if (step.after_struct_data != nullptr) {
        this->current.struct_data = step.after_struct_data;
    }
    if (step.after_music != nullptr) {
        this->current.music = step.after_music;
    }

    step.before_rev = this->current_revision;
    step.after_rev = this->next_revision++;
    this->current_revision = step.after_rev;

    this->undo_stack.push_back(std::move(step));
    this->redo_stack.clear();
    return true;
}

void EditorUndoHistory::CancelTransaction(MapData* map) {
    this->transaction_active = false;
    if (!this->initialized || map == nullptr || map->tiles == nullptr) {
        return;
    }
    if (map->width != this->current.width || map->height != this->current.height) {
        return;
    }

    size_t count = static_cast<size_t>(map->width) * static_cast<size_t>(map->height);
    for (size_t i = 0; i < count; ++i) {
        if ((map->tiles[i] & kTileCompareMask) != this->current.tiles[i]) {
            map->tiles[i] = this->current.tiles[i];
        }
    }
    std::memcpy(map->heights, this->current.heights.data(), count);
    std::memcpy(map->objects, this->current.objects.data(), count);

    auto cur_header = CaptureHeader(map);
    if (!HeaderEquals(*this->current.header, *cur_header)) {
        RestoreHeader(map, *this->current.header);
    }

    auto cur_players = CapturePlayers(map);
    if (!PlayersEquals(*this->current.players, *cur_players)) {
        RestorePlayers(map, *this->current.players);
    }

    auto cur_entities = CaptureEntities(map);
    auto entity_diffs = DiffEntities(*this->current.entities, *cur_entities);
    for (size_t i = 0; i < entity_diffs.size(); ++i) {
        RestoreEntity(map, entity_diffs[i].key, entity_diffs[i].before);
    }

    auto cur_logic = CaptureLogic(map);
    if (!LogicEquals(*this->current.logic, *cur_logic)) {
        RestoreLogic(map, *this->current.logic);
    }

    auto cur_se = CaptureSacksAndEffects(map);
    if (!SacksAndEffectsEquals(*this->current.sacks_effects, *cur_se)) {
        RestoreSacksAndEffects(map, *this->current.sacks_effects);
    }

    auto cur_groups = CaptureGroups(map);
    if (!GroupsEquals(*this->current.groups, *cur_groups)) {
        RestoreGroups(map, *this->current.groups);
    }

    auto cur_sd = CaptureStructData(map);
    if (!StructDataEquals(*this->current.struct_data, *cur_sd)) {
        RestoreStructData(map, *this->current.struct_data);
    }

    auto cur_music = CaptureMusic(map);
    if (!MusicEquals(*this->current.music, *cur_music)) {
        RestoreMusic(map, *this->current.music);
    }

    map->UpdateOccupancyFlags(1);
}

void EditorUndoHistory::MarkSaved(const MapData* map) {
    if (map == nullptr || map->tiles == nullptr) {
        return;
    }
    this->transaction_active = false;
    if (!this->initialized) {
        this->Init(map);
        return;
    }
    this->current = CaptureFullSnapshot(map);
    this->saved = this->current;
    this->saved_revision = this->current_revision;
}

bool EditorUndoHistory::CanUndo() const {
    return this->initialized && !this->undo_stack.empty();
}

bool EditorUndoHistory::CanRedo() const {
    return this->initialized && !this->redo_stack.empty();
}

void EditorUndoHistory::ApplyStep(MapData* map, const MapUndoStep& step, bool is_redo) {
    for (size_t i = 0; i < step.tile_changes.size(); ++i) {
        uint16_t val = is_redo ? step.tile_changes[i].after : step.tile_changes[i].before;
        map->tiles[step.tile_changes[i].index] = val;
        this->current.tiles[step.tile_changes[i].index] = val;
    }
    for (size_t i = 0; i < step.height_changes.size(); ++i) {
        int8_t val = is_redo ? step.height_changes[i].after : step.height_changes[i].before;
        map->heights[step.height_changes[i].index] = val;
        this->current.heights[step.height_changes[i].index] = val;
    }
    for (size_t i = 0; i < step.object_changes.size(); ++i) {
        uint8_t val = is_redo ? step.object_changes[i].after : step.object_changes[i].before;
        map->objects[step.object_changes[i].index] = val;
        this->current.objects[step.object_changes[i].index] = val;
    }

    const auto& hdr = is_redo ? step.after_header : step.before_header;
    if (hdr != nullptr) {
        RestoreHeader(map, *hdr);
        this->current.header = hdr;
    }

    const auto& pl = is_redo ? step.after_players : step.before_players;
    if (pl != nullptr) {
        RestorePlayers(map, *pl);
        this->current.players = pl;
    }

    if (!step.entity_changes.empty()) {
        for (size_t i = 0; i < step.entity_changes.size(); ++i) {
            const auto& target = is_redo ? step.entity_changes[i].after : step.entity_changes[i].before;
            RestoreEntity(map, step.entity_changes[i].key, target);
        }
        this->current.entities = ApplyEntityChangesToSnapshot(*this->current.entities, step.entity_changes, is_redo);
    }

    const auto& lg = is_redo ? step.after_logic : step.before_logic;
    if (lg != nullptr) {
        RestoreLogic(map, *lg);
        this->current.logic = lg;
    }

    const auto& se = is_redo ? step.after_sacks_effects : step.before_sacks_effects;
    if (se != nullptr) {
        RestoreSacksAndEffects(map, *se);
        this->current.sacks_effects = se;
    }

    const auto& gr = is_redo ? step.after_groups : step.before_groups;
    if (gr != nullptr) {
        RestoreGroups(map, *gr);
        this->current.groups = gr;
    }

    const auto& sd = is_redo ? step.after_struct_data : step.before_struct_data;
    if (sd != nullptr) {
        RestoreStructData(map, *sd);
        this->current.struct_data = sd;
    }

    const auto& ms = is_redo ? step.after_music : step.before_music;
    if (ms != nullptr) {
        RestoreMusic(map, *ms);
        this->current.music = ms;
    }

    map->UpdateOccupancyFlags(1);
    this->current_revision = is_redo ? step.after_rev : step.before_rev;
}

bool EditorUndoHistory::Undo(MapData* map) {
    if (!this->initialized || map == nullptr || map->tiles == nullptr) {
        return false;
    }
    if (this->transaction_active) {
        this->CommitTransaction(map);
    }
    if (this->undo_stack.empty()) {
        return false;
    }

    MapUndoStep step = std::move(this->undo_stack.back());
    this->undo_stack.pop_back();
    this->ApplyStep(map, step, false);
    this->redo_stack.push_back(std::move(step));
    return true;
}

bool EditorUndoHistory::Redo(MapData* map) {
    if (!this->initialized || map == nullptr || map->tiles == nullptr) {
        return false;
    }
    if (this->transaction_active) {
        this->CommitTransaction(map);
    }
    if (this->redo_stack.empty()) {
        return false;
    }

    MapUndoStep step = std::move(this->redo_stack.back());
    this->redo_stack.pop_back();
    this->ApplyStep(map, step, true);
    this->undo_stack.push_back(std::move(step));
    return true;
}

bool EditorUndoHistory::IsModified() const {
    if (!this->initialized) {
        return false;
    }
    if (this->current_revision == this->saved_revision) {
        return false;
    }
    return !FullSnapshotsEqual(this->current, this->saved);
}

bool EditorUndoHistory::IsInitialized() const {
    return this->initialized;
}

bool EditorUndoHistory::HasActiveTransaction() const {
    return this->transaction_active;
}

const int8_t* EditorUndoHistory::GetPendingHeights() const {
    if (!this->initialized || this->current.heights.empty()) {
        return nullptr;
    }
    return this->current.heights.data();
}
