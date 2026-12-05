#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "editor/editor_mapdata.h"

struct TileChange {
    uint32_t index;
    uint16_t before;
    uint16_t after;
};

struct HeightChange {
    uint32_t index;
    int8_t before;
    int8_t after;
};

struct ObjectChange {
    uint32_t index;
    uint8_t before;
    uint8_t after;
};

struct HeaderSnapshot {
    float sun_angle;
    int32_t time_in_minutes;
    int32_t darkness;
    int32_t contrast;
    uint32_t use_tiles;
    uint32_t next_id;
    uint32_t max_group_id;
    char map_name[64];
    int32_t rec_players;
    int32_t level;
    int32_t map_flags;
    int32_t id0_unk2;
    char author[512];
    int32_t global_music[7];
};

struct PlayerSnapshot {
    int32_t id;
    int32_t color_idx;
    int32_t money;
    char name[32];
    int32_t flags;
    std::vector<uint16_t> diplomacy;
};

struct PlayersSnapshot {
    std::vector<PlayerSnapshot> players;
};

struct EntitySnapshot {
    uint16_t key;
    int32_t player_id;
    std::shared_ptr<const CGameObject> obj;
};

struct EntitiesSnapshot {
    std::vector<EntitySnapshot> entities; // sorted by key
};

struct EntityChange {
    uint16_t key;
    std::optional<EntitySnapshot> before;
    std::optional<EntitySnapshot> after;
};

struct LogicSnapshot {
    std::vector<LogicItem> checks;
    std::vector<LogicItem> instances;
    std::vector<TriggerEntry> triggers;
};

struct SackSnapshot {
    uint32_t owner_id;
    int32_t x;
    int32_t y;
    int32_t money;
    std::vector<uint32_t> item_ids;
    std::vector<uint32_t> effect_indices;
    std::vector<uint16_t> item_flags;
};

struct EffectSnapshot {
    uint32_t item_idx;
    int32_t sack_index; // -1 if sack_ptr == nullptr
    int32_t x;
    int32_t y;
    uint16_t type;
    uint32_t target_id;
    uint16_t spell_id;
    uint16_t spell_strength;
    std::vector<EffectSubItem> sub_items;
};

struct SacksAndEffectsSnapshot {
    std::vector<SackSnapshot> sacks;
    std::vector<EffectSnapshot> effects;
};

struct GroupsSnapshot {
    std::vector<GroupData> groups;
};

struct StructDataSnapshot {
    std::vector<ShopData> shops;
    std::vector<InnData> inns;
    std::vector<PointerData> pointers;
};

struct MusicSnapshot {
    std::vector<MusicData> music;
};

struct MapFullSnapshot {
    int32_t width = 0;
    int32_t height = 0;
    std::vector<uint16_t> tiles; // bit 0x4000 masked out
    std::vector<int8_t> heights;
    std::vector<uint8_t> objects;
    std::shared_ptr<const HeaderSnapshot> header;
    std::shared_ptr<const PlayersSnapshot> players;
    std::shared_ptr<const EntitiesSnapshot> entities;
    std::shared_ptr<const LogicSnapshot> logic;
    std::shared_ptr<const SacksAndEffectsSnapshot> sacks_effects;
    std::shared_ptr<const GroupsSnapshot> groups;
    std::shared_ptr<const StructDataSnapshot> struct_data;
    std::shared_ptr<const MusicSnapshot> music;
};

struct MapUndoStep {
    std::vector<TileChange> tile_changes;
    std::vector<HeightChange> height_changes;
    std::vector<ObjectChange> object_changes;
    std::shared_ptr<const HeaderSnapshot> before_header;
    std::shared_ptr<const HeaderSnapshot> after_header;
    std::shared_ptr<const PlayersSnapshot> before_players;
    std::shared_ptr<const PlayersSnapshot> after_players;
    std::vector<EntityChange> entity_changes;
    std::shared_ptr<const LogicSnapshot> before_logic;
    std::shared_ptr<const LogicSnapshot> after_logic;
    std::shared_ptr<const SacksAndEffectsSnapshot> before_sacks_effects;
    std::shared_ptr<const SacksAndEffectsSnapshot> after_sacks_effects;
    std::shared_ptr<const GroupsSnapshot> before_groups;
    std::shared_ptr<const GroupsSnapshot> after_groups;
    std::shared_ptr<const StructDataSnapshot> before_struct_data;
    std::shared_ptr<const StructDataSnapshot> after_struct_data;
    std::shared_ptr<const MusicSnapshot> before_music;
    std::shared_ptr<const MusicSnapshot> after_music;
    uint64_t before_rev = 0;
    uint64_t after_rev = 0;
};

class EditorUndoHistory {
public:
    EditorUndoHistory();
    ~EditorUndoHistory();

    void Init(const MapData* map);
    void Clear();

    void BeginTransaction(const MapData* map);
    bool CommitTransaction(const MapData* map);
    void CancelTransaction(MapData* map);

    void MarkSaved(const MapData* map);

    bool CanUndo() const;
    bool CanRedo() const;
    bool Undo(MapData* map);
    bool Redo(MapData* map);

    bool IsModified() const;
    bool IsInitialized() const;
    bool HasActiveTransaction() const;
    const int8_t* GetPendingHeights() const;

private:
    void ApplyStep(MapData* map, const MapUndoStep& step, bool is_redo);

private:
    bool initialized;
    bool transaction_active;
    uint64_t current_revision;
    uint64_t saved_revision;
    uint64_t next_revision;
    MapFullSnapshot current;
    MapFullSnapshot saved;
    std::vector<MapUndoStep> undo_stack;
    std::vector<MapUndoStep> redo_stack;
};
