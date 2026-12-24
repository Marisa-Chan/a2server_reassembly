#include "editor/editor_mapdata.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "editor/editor_assets.h"
#include "editor/editor_headless.h"
#include "editor/editor_tile_tables.h"
#include "file.h"

int32_t g_BrushRadius = 6;        // editor: 47d75c
int32_t g_RandomTiles = 1;        // editor: 47afc4
int32_t g_SmoothBrush = 1;        // editor: 47afd0
int32_t g_FlattenUnderStruct = 0; // editor: 4a4a1c

InnData g_DefaultInn = { 0, 0, 0 };         // editor: 4a3838
PointerData g_DefaultPointer = { 0, 0, 0 }; // editor: 4a3848
ShopData g_DefaultShop = { 0, {} };         // editor: 4a3858

// editor: 412840
SackData::SackData() {
    this->money = 0;
    this->y = 0;
    this->x = 0;
    this->owner_id = 0;
}

// editor: 4128a0
SackData::SackData(const SackData& other) {
    this->owner_id = other.owner_id;
    this->x = other.x;
    this->y = other.y;
    this->money = other.money;
    for (int32_t i = 0; i < other.item_ids.GetSize(); ++i) {
        this->item_ids.Add(other.item_ids[i]);
        this->item_flags.Add(other.item_flags[i]);
        this->effect_indices.Add(other.effect_indices[i]);
    }
}

// editor: 412970
SackData::~SackData() {
    this->item_ids.RemoveAll();
    this->item_flags.RemoveAll();
    this->effect_indices.RemoveAll();
}

// editor: 412a00
EffectData::EffectData() {
    this->spell_strength = 0;
    this->spell_id = 0;
    this->target_id = 0;
    this->type = 0;
    this->y = 0;
    this->x = 0;
    this->item_idx = 0;
    this->sack_ptr = nullptr;
}

// editor: 412a40
EffectData::EffectData(const EffectData& other) {
    this->item_idx = other.item_idx;
    this->x = other.x;
    this->y = other.y;
    this->type = other.type;
    this->target_id = other.target_id;
    this->spell_id = other.spell_id;
    this->spell_strength = other.spell_strength;
    this->sack_ptr = other.sack_ptr;
    for (int32_t i = 0; i < other.sub_items.GetSize(); ++i) {
        this->sub_items.Add(other.sub_items[i]);
    }
}

EffectData::~EffectData() {
    this->sub_items.RemoveAll();
}

// editor: 421dd0
MapDataBase::MapDataBase(int32_t width, int32_t height, uint16_t default_tile, int8_t default_height) {
    this->width = width;
    this->height = height;
    int32_t count = width * height;
    this->heights = new int8_t[count];
    this->tiles = new uint16_t[count];
    this->objects = new uint8_t[count];
    this->sun_angle = 0.785398185f; // 0x3f490fda
    this->time_in_minutes = 360;
    this->darkness = 21;
    this->contrast = 63;
    this->next_id = 1;
    this->use_tiles = 0;
    this->max_group_id = 0;

    CPlayer* player = new CPlayer(1, 1);
    this->self_player = player;
    this->players.Add(player);

    this->level = 1;
    this->rec_players = 1;
    this->map_name[0] = '\0';
    this->author[0] = '\0';
    this->map_flags = 0;
    this->id0_unk2 = 60000000;

    for (int32_t i = 0; i < count; ++i) {
        this->heights[i] = default_height;
        this->tiles[i] = default_tile;
        this->objects[i] = 0;
    }

    this->global_music[0] = 0;
    this->global_music[1] = 0;
    this->global_music[2] = 0;
    this->global_music[3] = -1;
    this->global_music[4] = -1;
    this->global_music[5] = -1;
    this->global_music[6] = -1;
    this->version = 5;
}

// editor: 4220e0
MapDataBase::MapDataBase(const MapDataBase& other) {
    this->width = other.width;
    this->height = other.height;
    int32_t count = this->width * this->height;
    this->heights = new int8_t[count];
    this->tiles = new uint16_t[count];
    this->objects = new uint8_t[count];

    this->sun_angle = other.sun_angle;
    this->max_group_id = other.max_group_id;
    this->darkness = other.darkness;
    this->contrast = other.contrast;
    this->time_in_minutes = other.time_in_minutes;
    strcpy(this->map_name, other.map_name);
    strcpy(this->author, other.author);
    this->level = other.level;
    this->rec_players = other.rec_players;
    this->map_flags = other.map_flags;
    this->id0_unk2 = other.id0_unk2;
    this->next_id = other.next_id;
    this->use_tiles = other.use_tiles;

    CPlayer* p0 = new CPlayer(*other.self_player);
    this->self_player = p0;
    this->players.Add(p0);
    for (int32_t i = 1; i < other.players.GetSize(); ++i) {
        CPlayer* p = new CPlayer(*other.players[i]);
        this->players.Add(p);
    }

    POSITION pos = other.objects_by_id.GetStartPosition();
    while (pos != nullptr) {
        uint16_t key = 0;
        CGameObject* src_obj = nullptr;
        other.objects_by_id.GetNextAssoc(pos, key, src_obj);

        int32_t player_idx = 0;
        if (src_obj->player != nullptr) {
            for (int32_t i = 0; i < other.players.GetSize(); ++i) {
                if (other.players[i]->id == src_obj->player->id) {
                    player_idx = i;
                }
            }
        }

        if (src_obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
            CGameObject* dst = nullptr;
            if (src_obj->IsKindOf(RUNTIME_CLASS(CVerticalWoodenBridge))) {
                dst = new CVerticalWoodenBridge(*static_cast<CVerticalWoodenBridge*>(src_obj));
            } else if (src_obj->IsKindOf(RUNTIME_CLASS(CHorisontalWoodenBridge))) {
                dst = new CHorisontalWoodenBridge(*static_cast<CHorisontalWoodenBridge*>(src_obj));
            } else {
                dst = new CStructure(*static_cast<CStructure*>(src_obj));
            }
            dst->player = this->players[player_idx];
            this->objects_by_id[key] = dst;
        }
        if (src_obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
            CUnit* dst = new CUnit(*static_cast<CUnit*>(src_obj));
            dst->player = this->players[player_idx];
            this->objects_by_id[key] = dst;
        }
        if (src_obj->IsKindOf(RUNTIME_CLASS(CBackPack))) {
            CBackPack* dst = new CBackPack(*static_cast<CBackPack*>(src_obj));
            dst->player = this->players[player_idx];
            this->objects_by_id[key] = dst;
        }
    }

    POSITION lpos = other.instances.GetHeadPosition();
    while (lpos != nullptr) {
        LogicItem* item = other.instances.GetNext(lpos);
        this->instances.AddTail(new LogicItem(*item));
    }

    lpos = other.checks.GetHeadPosition();
    while (lpos != nullptr) {
        LogicItem* item = other.checks.GetNext(lpos);
        this->checks.AddTail(new LogicItem(*item));
    }

    for (int32_t i = 0; i < other.triggers.GetSize(); ++i) {
        this->triggers.Add(other.triggers[i]);
    }

    for (int32_t i = 0; i < other.sacks.GetSize(); ++i) {
        this->sacks.Add(new SackData(*other.sacks[i]));
    }

    for (int32_t i = 0; i < other.effects.GetSize(); ++i) {
        EffectData* eff = new EffectData(*other.effects[i]);
        if (eff->sack_ptr != nullptr) {
            SackData* remapped = nullptr;
            for (int32_t j = 0; j < other.sacks.GetSize(); ++j) {
                if (other.sacks[j] == eff->sack_ptr) {
                    remapped = this->sacks[j];
                    break;
                }
            }
            eff->sack_ptr = remapped;
        }
        this->effects.Add(eff);
    }

    for (int32_t i = 0; i < other.groups.GetSize(); ++i) {
        GroupData* g = new GroupData(*other.groups[i]);
        this->groups.Add(g);
    }

    for (int32_t i = 0; i < other.pointers.GetSize(); ++i) {
        PointerData* p = new PointerData(*other.pointers[i]);
        this->pointers.Add(p);
    }

    for (int32_t i = 0; i < other.inns.GetSize(); ++i) {
        InnData* inn = new InnData(*other.inns[i]);
        this->inns.Add(inn);
    }

    for (int32_t i = 0; i < other.shops.GetSize(); ++i) {
        ShopData* shop = new ShopData(*other.shops[i]);
        this->shops.Add(shop);
    }

    memcpy(this->global_music, other.global_music, sizeof(this->global_music));
    for (int32_t i = 0; i < other.music.GetSize(); ++i) {
        MusicData* m = new MusicData(*other.music[i]);
        this->music.Add(m);
    }

    memcpy(this->heights, other.heights, count);
    memcpy(this->tiles, other.tiles, count * sizeof(uint16_t));
    memcpy(this->objects, other.objects, count);
    this->version = 7;
}

// editor: 422db0
uint16_t MapDataBase::GetTile(int32_t x, int32_t y) const {
    if (this->tiles == nullptr || x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return 0;
    }
    return this->tiles[this->width * y + x];
}

// editor: 422dd0
MapDataBase::MapDataBase(const char* filename) {
    this->width = 16;
    this->height = 16;
    this->sun_angle = 0.0f;
    this->time_in_minutes = 0;
    this->next_id = 1;
    this->max_group_id = 0;
    this->use_tiles = 0;
    this->contrast = 32;
    this->darkness = 32;
    this->rec_players = 1;
    this->level = 1;
    this->map_flags = 0;
    this->id0_unk2 = 0;
    this->map_name[0] = '\0';
    this->author[0] = '\0';
    this->tiles = nullptr;
    this->heights = nullptr;
    this->objects = nullptr;
    this->global_music[0] = 0;
    this->global_music[1] = 0;
    this->global_music[2] = 0;
    this->global_music[3] = -1;
    this->global_music[4] = -1;
    this->global_music[5] = -1;
    this->global_music[6] = -1;
    this->self_player = nullptr;

    int32_t has_header = 0;
    int32_t num_players = 0;
    int32_t num_structures = 0;
    int32_t num_units = 0;
    int32_t num_triggers_hdr = 0;
    int32_t num_sacks = 0;
    int32_t num_groups = 0;
    int32_t num_inns = 0;
    int32_t num_shops = 0;
    int32_t num_pointers = 0;
    int32_t num_music = 0;
    int32_t heights_size = 0;

    BinaryFile* file = nullptr;
    DiskFile* disk_file = new DiskFile();
    if (disk_file->Open(filename, BinaryFile::kRead, nullptr)) {
        file = disk_file;
    } else {
        delete disk_file;
        ResArchiveFile* res_file = new ResArchiveFile();
        if (res_file->Open(filename, BinaryFile::kRead, nullptr)) {
            file = res_file;
        } else {
            delete res_file;
            this->next_id = 1;
            return;
        }
    }

    if (file != nullptr) {
        struct AlmFileHeader {
            char magic[4];
            uint32_t header_size;
            uint32_t body_size;
            uint32_t block_count;
            uint32_t file_version;
        };
        AlmFileHeader hdr;
        file->Read(&hdr, sizeof(hdr));
        if (strcmp(hdr.magic, "M7R") != 0) {
            AfxMessageBox("Incorrect map - not a map file", MB_ICONSTOP, 0);
            return;
        }
        if (hdr.block_count < 3) {
            AfxMessageBox("Incorrect map - block counter incorrect", MB_ICONSTOP, 0);
            return;
        }
        if (hdr.file_version > 0x640) {
            AfxMessageBox("Incorrect map - newest Map Editor REQUARED", MB_ICONSTOP, 0);
            return;
        }

        for (uint32_t b = 0; b < hdr.block_count; ++b) {
            struct AlmBlockHeader {
                uint32_t block_ver;
                uint32_t header_size;
                uint32_t data_size;
                uint32_t block_type;
                uint32_t extra;
            };
            AlmBlockHeader bh;
            if (hdr.file_version == 0x3E8) {
                file->Read(&bh.data_size, 4);
                file->Read(&bh.extra, 4);
                file->Read(&bh.block_ver, 4);
                file->Read(&bh.block_type, 4);
                file->Read(&bh.data_size, 4);
            } else {
                file->Read(&bh, sizeof(bh));
            }

            switch (bh.block_type) {
                case 0: {
                    has_header = 1;
                    file->Read(&this->width, 4);
                    file->Read(&this->height, 4);
                    file->Read(&this->sun_angle, 4);
                    file->Read(&this->time_in_minutes, 4);
                    file->Read(&this->darkness, 4);
                    file->Read(&this->contrast, 4);
                    file->Read(&this->use_tiles, 4);
                    file->Read(&num_players, 4);
                    file->Read(&num_structures, 4);
                    file->Read(&num_units, 4);
                    file->Read(&num_triggers_hdr, 4);
                    file->Read(&num_sacks, 4);
                    if (hdr.file_version >= 0x47E) {
                        file->Read(&num_groups, 4);
                    }
                    if (hdr.file_version >= 0x4CE) {
                        file->Read(&num_inns, 4);
                        file->Read(&num_shops, 4);
                        file->Read(&num_pointers, 4);
                    }
                    if (hdr.file_version >= 0x514) {
                        file->Read(&num_music, 4);
                    }
                    file->Read(this->map_name, 0x40);
                    file->Read(&this->rec_players, 4);
                    file->Read(&this->level, 4);
                    if (hdr.file_version >= 0x488) {
                        file->Read(&this->map_flags, 4);
                        file->Read(&this->id0_unk2, 4);
                    }
                    file->Read(this->author, 0x200);
                    break;
                }
                case 1: {
                    this->version = bh.block_ver;
                    int32_t cnt = this->width * this->height;
                    this->tiles = new uint16_t[cnt];
                    file->Read(this->tiles, cnt * 2);
                    break;
                }
                case 2: {
                    heights_size = static_cast<int32_t>(bh.data_size);
                    this->heights = new int8_t[heights_size];
                    file->Read(this->heights, heights_size);
                    break;
                }
                case 3: {
                    this->objects = new uint8_t[heights_size];
                    file->Read(this->objects, heights_size);
                    break;
                }
                case 4: {
                    for (int32_t i = 0; i < num_structures; ++i) {
                        int32_t sx = 0;
                        int32_t sy = 0;
                        int32_t stype = 0;
                        int16_t shp = 0;
                        int32_t splayer = 0;
                        int16_t sid = 0;
                        file->Read(&sx, 4);
                        file->Read(&sy, 4);
                        file->Read(&stype, 4);
                        file->Read(&shp, 2);
                        file->Read(&splayer, 4);
                        file->Read(&sid, 2);
                        if (stype == 0x21 || (stype & 0x1000000) != 0) {
                            int32_t bsize[2] = { 0, 0 };
                            stype = 0x21;
                            file->Read(bsize, 8);
                            this->AddBridge((sx - 128) / 256, (sy - 128) / 256, shp, splayer, bsize[0], bsize[1], stype);
                        } else {
                            this->AddStructureFromLoad((sx - 128) / 256, (sy - 128) / 256, stype, shp, splayer, static_cast<uint16_t>(sid));
                        }
                    }
                    break;
                }
                case 5: {
                    for (int32_t i = 0; i < num_players; ++i) {
                        CPlayer* p = new CPlayer();
                        file->Read(&p->color_idx, 4);
                        file->Read(&p->flags, 4);
                        file->Read(&p->money, 4);
                        file->Read(p->name, 0x20);
                        p->id = i + 1;
                        for (int32_t j = 0; j < 16; ++j) {
                            file->Read(&p->diplomacy[j], 2);
                        }
                        this->players.Add(p);
                    }
                    if (this->players.GetSize() > 0) {
                        this->self_player = this->players[0];
                    }
                    break;
                }
                case 6: {
                    CUnit* u = new CUnit();
                    for (int32_t i = 0; i < num_units; ++i) {
                        file->Read(&u->x, 4);
                        file->Read(&u->y, 4);
                        int16_t utype = 0;
                        int16_t uface = 0;
                        file->Read(&utype, 2);
                        file->Read(&uface, 2);
                        u->type_id = utype;
                        u->face = uface;
                        file->Read(&u->unit_flags, 4);
                        if (hdr.file_version >= 0x47E) {
                            file->Read(&u->quest_flags, 4);
                        } else {
                            u->quest_flags = 0;
                        }
                        if (hdr.file_version >= 0x3DB) {
                            file->Read(&u->server_id, 4);
                        } else {
                            u->server_id = 0;
                        }
                        int32_t pid = 0;
                        file->Read(&pid, 4);
                        int32_t found = 0;
                        while (found < this->players.GetSize()) {
                            if (this->players[found]->id == pid) {
                                break;
                            }
                            ++found;
                        }
                        if (found < this->players.GetSize()) {
                            u->player = this->players[found];
                        } else {
                            u->player = this->self_player;
                        }
                        file->Read(&u->sack_idx, 4);
                        u->sack_idx = -1;
                        file->Read(&u->angle, 4);
                        file->Read(&u->hp, 2);
                        file->Read(&u->max_hp, 2);
                        if (hdr.file_version < 0x44C) {
                            file->Read(&u->mana, 2);
                            file->Read(&u->max_mana, 2);
                            if (hdr.file_version >= 0x3B7) {
                                file->Read(&u->hp_regen, 2);
                                file->Read(&u->mana_regen, 2);
                            }
                            file->Read(&u->body, 1);
                            file->Read(&u->reaction, 1);
                            file->Read(&u->mind, 1);
                            file->Read(&u->spirit, 1);
                            file->Read(&u->attack, 1);
                            file->Read(&u->defence, 1);
                            if (hdr.file_version >= 0x3D9) {
                                file->Read(&u->absorb, 1);
                            }
                            file->Read(&u->damage_min, 1);
                            file->Read(&u->damage_spread, 1);
                            file->Read(&u->special_stat_kind, 1);
                            file->Read(u->skill_levels, 5);
                            file->Read(u->magic_protect, 5);
                        }
                        if (hdr.file_version >= 0x456) {
                            // Matches binary: reads 4 bytes starting at +0x04 (id + low 2 bytes of x)
                            file->Read(&u->id, 4);
                        } else {
                            file->Read(&u->id, 2);
                        }
                        file->Read(&u->group_id, 4);
                        if (static_cast<uint32_t>(u->group_id) > this->max_group_id) {
                            this->max_group_id = static_cast<uint32_t>(u->group_id);
                        }
                        if (u->sack_idx != -1 && u->sack_idx < num_sacks) {
                            this->sacks[u->sack_idx]->owner_id = u->id;
                        } else {
                            u->sack_idx = -1;
                        }
                        this->AddUnitFromLoad(u);
                    }
                    delete u;
                    break;
                }
                case 7: {
                    int32_t cnt = 0;
                    file->Read(&cnt, 4);
                    for (int32_t i = 0; i < cnt; ++i) {
                        LogicItem* item = new LogicItem();
                        file->Read(item->name, 0x40);
                        file->Read(&item->type_id, 4);
                        file->Read(&item->id, 4);
                        file->Read(&item->run_once, 4);
                        file->Read(item->values, 0x28);
                        file->Read(item->param_types, 0x28);
                        file->Read(item->param_names, 0x280);
                        this->instances.AddTail(item);
                    }
                    file->Read(&cnt, 4);
                    for (int32_t i = 0; i < cnt; ++i) {
                        LogicItem* item = new LogicItem();
                        file->Read(item->name, 0x40);
                        file->Read(&item->type_id, 4);
                        file->Read(&item->id, 4);
                        file->Read(&item->run_once, 4);
                        file->Read(item->values, 0x28);
                        file->Read(item->param_types, 0x28);
                        file->Read(item->param_names, 0x280);
                        this->checks.AddTail(item);
                    }
                    file->Read(&cnt, 4);
                    this->triggers.SetSize(cnt);
                    for (int32_t i = 0; i < cnt; ++i) {
                        file->Read(&this->triggers[i], sizeof(TriggerEntry));
                    }
                    break;
                }
                case 8: {
                    for (int32_t i = 0; i < num_sacks; ++i) {
                        SackData* sack = new SackData();
                        int32_t item_count = 0;
                        file->Read(&item_count, 4);
                        file->Read(&sack->owner_id, 4);
                        file->Read(&sack->x, 4);
                        file->Read(&sack->y, 4);
                        if (hdr.file_version >= 0x3DD) {
                            file->Read(&sack->money, 4);
                        } else {
                            sack->money = 0;
                        }
                        for (int32_t j = 0; j < item_count; ++j) {
                            uint32_t item_id = 0;
                            uint16_t item_flag = 0;
                            int32_t eff_idx = 0;
                            file->Read(&item_id, 4);
                            file->Read(&item_flag, 2);
                            file->Read(&eff_idx, 4);
                            sack->item_ids.Add(item_id);
                            sack->item_flags.Add(item_flag);
                            if (eff_idx != 0 && eff_idx <= this->effects.GetSize()) {
                                this->effects[eff_idx - 1]->item_idx = static_cast<uint32_t>(j);
                                this->effects[eff_idx - 1]->sack_ptr = sack;
                            } else {
                                eff_idx = 0;
                            }
                            sack->effect_indices.Add(static_cast<uint32_t>(eff_idx));
                        }
                        this->sacks.Add(sack);
                    }
                    break;
                }
                case 9: {
                    int32_t eff_count = 0;
                    file->Read(&eff_count, 4);
                    for (int32_t i = 0; i < eff_count; ++i) {
                        EffectData* eff = new EffectData();
                        if (hdr.file_version >= 0x3DE) {
                            file->Read(&eff->item_idx, 4);
                        }
                        file->Read(&eff->x, 4);
                        file->Read(&eff->y, 4);
                        file->Read(&eff->type, 6);
                        file->Read(&eff->spell_id, 4);
                        int32_t sub_count = 0;
                        file->Read(&sub_count, 4);
                        for (int32_t j = 0; j < sub_count; ++j) {
                            EffectSubItem sub;
                            file->Read(&sub, sizeof(EffectSubItem));
                            eff->sub_items.Add(sub);
                        }
                        if (eff->x != 0 && eff->y != 0 && eff->type == 4) {
                            uint32_t obj_id = this->FindObjectAtTile(eff->x, eff->y);
                            if (obj_id != 0) {
                                CGameObject* obj = nullptr;
                                if (this->objects_by_id.Lookup(static_cast<uint16_t>(obj_id), obj) && obj != nullptr) {
                                    eff->target_id = obj->id;
                                }
                            }
                        }
                        this->effects.Add(eff);
                    }
                    break;
                }
                case 10: {
                    for (int32_t i = 0; i < num_groups; ++i) {
                        GroupData* g = new GroupData();
                        file->Read(g, sizeof(GroupData));
                        this->groups.Add(g);
                    }
                    break;
                }
                case 11: {
                    for (int32_t i = 0; i < num_inns; ++i) {
                        InnData* inn = new InnData();
                        file->Read(inn, sizeof(InnData));
                        this->inns.Add(inn);
                    }
                    for (int32_t i = 0; i < num_shops; ++i) {
                        ShopData* shop = new ShopData();
                        file->Read(shop, sizeof(ShopData));
                        this->shops.Add(shop);
                    }
                    for (int32_t i = 0; i < num_pointers; ++i) {
                        PointerData* ptr = new PointerData();
                        file->Read(ptr, sizeof(PointerData));
                        this->pointers.Add(ptr);
                    }
                    break;
                }
                case 12: {
                    file->Read(this->global_music, sizeof(this->global_music));
                    for (int32_t i = 0; i < num_music; ++i) {
                        MusicData* m = new MusicData();
                        file->Read(m, sizeof(MusicData));
                        this->music.Add(m);
                    }
                    break;
                }
                default: {
                    file->Seek(static_cast<int64_t>(bh.data_size), BinaryFile::kCurrent);
                    break;
                }
            }
        }
        delete file;
    }

    if (this->tiles == nullptr) {
        AfxMessageBox("ERROR: Tiles Map NOT FOUND!", MB_ICONSTOP, 0);
        return;
    }
    if (this->heights == nullptr) {
        AfxMessageBox("ERROR: Altitude Map NOT FOUND!", MB_ICONSTOP, 0);
        return;
    }

    if (this->objects == nullptr) {
        this->objects = new uint8_t[heights_size];
        for (int32_t i = 0; i < heights_size; ++i) {
            this->objects[i] = 0;
        }
    }

    if (this->self_player == nullptr) {
        CPlayer* p = new CPlayer(1, 1);
        this->self_player = p;
        p->money = 5000;
        p->flags = 0;
        this->players.Add(p);
    }

    if (has_header == 0) {
        this->map_name[0] = '\0';
        this->author[0] = '\0';
        this->level = 1;
        this->rec_players = 1;
    }

    if (num_sacks > 0) {
        for (int32_t i = 0; i < this->sacks.GetSize(); ++i) {
            uint32_t owner_id = this->sacks[i]->owner_id;
            if (owner_id == 0) {
                CBackPack* bp = new CBackPack();
                uint32_t bp_id = this->FindFreeId();
                bp->Init(static_cast<uint16_t>(bp_id), 3, this->sacks[i]->x, this->sacks[i]->y, 0, 0, 0, 0, 0);
                if (this->self_player == nullptr) {
                    CPlayer* p = new CPlayer(1, 1);
                    this->self_player = p;
                    this->players.Add(p);
                }
                bp->player = this->self_player;
                bp->sack_idx = i;
                this->sacks[i]->owner_id = bp_id;

                uint32_t map_key = 1;
                CGameObject* existing = nullptr;
                while (this->objects_by_id.Lookup(static_cast<uint16_t>(map_key), existing)) {
                    ++map_key;
                }
                if (this->next_id <= map_key) {
                    this->next_id = map_key + 1;
                }
                this->objects_by_id[static_cast<uint16_t>(map_key)] = bp;
            } else {
                CGameObject* owner = this->FindObjectById(owner_id);
                if (owner != nullptr) {
                    owner->sack_idx = i;
                }
            }
        }
    }

    this->UpdateOccupancyFlags(1);
}

// editor: 424a40
int8_t MapDataBase::GetHeight(int32_t x, int32_t y) const {
    if (this->heights == nullptr || x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return 0;
    }
    return this->heights[this->width * y + x];
}

// editor: 424a60
uint8_t MapDataBase::GetObject(int32_t x, int32_t y) const {
    if (this->objects == nullptr || x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return 0;
    }
    return this->objects[this->width * y + x];
}

// editor: 424a80
void MapDataBase::SetHeight(int32_t x, int32_t y, int8_t h) {
    if (this->heights == nullptr || x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return;
    }
    this->heights[this->width * y + x] = h;
}

// editor: 424aa0
void MapDataBase::SetObject(int32_t x, int32_t y, uint8_t obj) {
    if (this->objects == nullptr || x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return;
    }
    this->objects[this->width * y + x] = obj;
}

// editor: 424ac0
void MapDataBase::AddStructureFromTemplate(CGameObject tmpl) {
    CStructure* st = new CStructure();
    if (g_FlattenUnderStruct != 0) {
        int32_t saved_radius = g_BrushRadius;
        g_BrushRadius = 1;
        StructureInfo* info = g_StructureInfos[tmpl.type_id];
        int32_t base_x = tmpl.x;
        int32_t base_y = tmpl.y;
        for (int32_t yy = base_y; yy <= base_y + info->tile_height; ++yy) {
            for (int32_t xx = base_x; xx <= base_x + info->tile_width; ++xx) {
                this->SetHeight(xx, yy, this->heights[this->width * base_y + base_x]);
            }
        }
        g_BrushRadius = saved_radius;
    }

    uint32_t assign_id = 0;
    if (tmpl.id == 0xFFFF) {
        uint32_t k = 1;
        CGameObject* existing = nullptr;
        while (this->objects_by_id.Lookup(static_cast<uint16_t>(k), existing)) {
            ++k;
        }
        if (this->next_id <= k) {
            this->next_id = k + 1;
        }
        assign_id = k;
    } else {
        assign_id = tmpl.id;
    }

    st->Init(static_cast<uint16_t>(assign_id), tmpl.type_id, tmpl.x, tmpl.y, 0, 0, 0, 0, tmpl.hp);
    st->player = tmpl.player;
    this->objects_by_id[static_cast<uint16_t>(assign_id)] = st;

    if (st->IsInn()) {
        InnData* inn = new InnData(g_DefaultInn);
        inn->struct_id = assign_id;
        bool replaced = false;
        for (int32_t i = 0; i < this->inns.GetSize() && !replaced; ++i) {
            if (this->inns[i]->struct_id == assign_id) {
                delete this->inns[i];
                this->inns[i] = inn;
                replaced = true;
            }
        }
        if (!replaced) {
            this->inns.Add(inn);
        }
    } else if (st->IsShop()) {
        ShopData* shop = new ShopData(g_DefaultShop);
        shop->struct_id = assign_id;
        bool replaced = false;
        for (int32_t i = 0; i < this->shops.GetSize() && !replaced; ++i) {
            if (this->shops[i]->struct_id == assign_id) {
                delete this->shops[i];
                this->shops[i] = shop;
                replaced = true;
            }
        }
        if (!replaced) {
            this->shops.Add(shop);
        }
    } else if (st->IsPointer()) {
        PointerData* ptr = new PointerData(g_DefaultPointer);
        ptr->struct_id = assign_id;
        bool replaced = false;
        for (int32_t i = 0; i < this->pointers.GetSize() && !replaced; ++i) {
            if (this->pointers[i]->struct_id == assign_id) {
                delete this->pointers[i];
                this->pointers[i] = ptr;
                replaced = true;
            }
        }
        if (!replaced) {
            this->pointers.Add(ptr);
        }
    } else {
        for (int32_t i = 0; i < this->inns.GetSize(); ++i) {
            if (this->inns[i]->struct_id == assign_id) {
                this->inns.RemoveAt(i);
                --i;
            }
        }
        for (int32_t i = 0; i < this->shops.GetSize(); ++i) {
            if (this->shops[i]->struct_id == assign_id) {
                this->shops.RemoveAt(i);
                --i;
            }
        }
        for (int32_t i = 0; i < this->pointers.GetSize(); ++i) {
            if (this->pointers[i]->struct_id == assign_id) {
                this->pointers.RemoveAt(i);
                --i;
            }
        }
    }

    this->UpdateOccupancyFlags(1);
}

// editor: 424f80
void MapDataBase::AddStructureFromLoad(int32_t tx, int32_t ty, int32_t type_id, int16_t hp, int32_t player_id, uint16_t id) {
    if (tx < 8 || ty < 8) {
        return;
    }
    StructureInfo* info = g_StructureInfos[type_id];
    if (static_cast<uint32_t>(tx + info->tile_width) >= static_cast<uint32_t>(this->width - 8)) {
        return;
    }
    if (static_cast<uint32_t>(ty + info->tile_height) >= static_cast<uint32_t>(this->height - 8)) {
        return;
    }

    CStructure* st = new CStructure();
    st->Init(id, type_id, tx * 256 + 128, ty * 256 + 128, 0, 0, 0, 0, hp);

    if (player_id > this->players.GetSize() || player_id < 1) {
        if (this->self_player == nullptr) {
            CPlayer* p = new CPlayer(1, 1);
            this->self_player = p;
            this->players.Add(p);
        }
        st->player = this->self_player;
    } else {
        st->player = this->players[player_id - 1];
    }

    this->objects_by_id[id] = st;
}

// editor: 4251f0
void MapDataBase::AddBackpack(uint32_t id, int32_t tx, int32_t ty, SackData* sack) {
    CBackPack* bp = new CBackPack();
    int32_t wx = tx * 256 + 128;
    int32_t wy = ty * 256 + 128;
    bp->Init(static_cast<uint16_t>(id), 3, wx, wy, 0, 0, 0, 0, 0);

    if (this->self_player == nullptr) {
        CPlayer* p = new CPlayer(1, 1);
        this->self_player = p;
        this->players.Add(p);
    }
    bp->player = this->self_player;

    int32_t idx = this->sacks.Add(sack);
    bp->sack_idx = idx;
    sack->owner_id = id;
    sack->x = wx;
    sack->y = wy;

    uint32_t map_key = 1;
    CGameObject* existing = nullptr;
    while (this->objects_by_id.Lookup(static_cast<uint16_t>(map_key), existing)) {
        ++map_key;
    }
    if (this->next_id <= map_key) {
        this->next_id = map_key + 1;
    }
    this->objects_by_id[static_cast<uint16_t>(map_key)] = bp;
}

// editor: 425410
uint32_t MapDataBase::FindFreeId() {
    uint32_t candidate = 1;
    while (true) {
        bool free_id = true;
        POSITION pos = this->objects_by_id.GetStartPosition();
        while (pos != nullptr && free_id) {
            uint16_t key = 0;
            CGameObject* obj = nullptr;
            this->objects_by_id.GetNextAssoc(pos, key, obj);
            if (obj->id == candidate) {
                free_id = false;
            }
        }
        if (free_id) {
            return candidate;
        }
        ++candidate;
    }
}

// editor: 4254e0
void MapDataBase::AddUnit(CUnit* unit) {
    unit->draw_x = unit->x;
    unit->draw_y = unit->y;
    unit->anim_frame = 0;
    unit->z = 0;
    unit->action = 0;
    unit->state = 0;

    CUnit* copy = new CUnit(*unit);
    uint32_t map_key = 1;
    CGameObject* existing = nullptr;
    while (this->objects_by_id.Lookup(static_cast<uint16_t>(map_key), existing)) {
        ++map_key;
    }
    if (this->next_id <= map_key) {
        this->next_id = map_key + 1;
    }
    copy->id = static_cast<uint16_t>(map_key);
    this->objects_by_id[static_cast<uint16_t>(map_key)] = copy;
    this->UpdateOccupancyFlags(1);
}

// editor: 4256d0
void MapDataBase::AddUnitFromLoad(CUnit* unit) {
    unit->draw_x = unit->x;
    unit->draw_y = unit->y;
    unit->anim_frame = 0;
    unit->z = 0;
    unit->action = 0;
    unit->state = 0;

    CUnit* copy = new CUnit(*unit);
    CGameObject* existing = nullptr;
    if (this->objects_by_id.Lookup(unit->id, existing)) {
        char buf[256];
        sprintf(buf, "Duplicate ID=%d Found at (%d, %d)\nUnit will be turnicated.",
                static_cast<int32_t>(unit->id), unit->x / 256, unit->y / 256);
        AfxMessageBox(buf, 0, 0);
        delete copy;
        return;
    }

    if (copy->server_id == 0) {
        for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); ++i) {
            MonsterTemplate* mt = g_MonsterTemplates[i];
            if (mt->face == copy->face && mt->type_id == copy->type_id) {
                copy->server_id = mt->server_id;
                copy->view_range = mt->vision;
                break;
            }
        }
    } else if ((copy->unit_flags & 0x10) == 0 && copy->type_id < 64) {
        copy->view_range = 5;
        for (int32_t i = 0; i < g_HumanTemplates.GetSize(); ++i) {
            HumanTemplate* ht = g_HumanTemplates[i];
            if (ht->type_id == copy->type_id && ht->server_id >= 100 && ht->server_id < 2000) {
                copy->server_id = ht->server_id;
                if (ht->mind == static_cast<int32_t>(0xAAAAAAAA)) {
                    copy->view_range = ht->scan_range;
                } else {
                    copy->view_range = static_cast<int32_t>((ht->reaction + ht->mind) * 0.04 + 4.0);
                }
                copy->unit_flags |= 0x10;
                break;
            }
        }
    } else {
        copy->view_range = 5;
        for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); ++i) {
            MonsterTemplate* mt = g_MonsterTemplates[i];
            if (mt->server_id == copy->server_id) {
                copy->view_range = mt->vision;
                break;
            }
        }
        for (int32_t i = 0; i < g_HumanTemplates.GetSize(); ++i) {
            HumanTemplate* ht = g_HumanTemplates[i];
            if (ht->server_id == copy->server_id) {
                copy->view_range = static_cast<int32_t>((ht->mind + ht->reaction) * 0.04 + 4.0);
                break;
            }
        }
    }

    this->objects_by_id[unit->id] = copy;
}

// editor: 425ab0
CBridge* MapDataBase::AddBridge(int32_t tx, int32_t ty, int16_t hp, int32_t player_id, int32_t bw, int32_t bh, int32_t type_id) {
    if (tx < 8 || ty < 8 ||
        static_cast<uint32_t>(tx + bw) >= static_cast<uint32_t>(this->width - 8) ||
        static_cast<uint32_t>(ty + bh) >= static_cast<uint32_t>(this->height - 8)) {
        return nullptr;
    }

    CBridge* bridge = nullptr;
    int32_t actual_type = 0;
    if (bw < bh || type_id == 0x21) {
        bridge = new CVerticalWoodenBridge(bw, bh);
        actual_type = 0x21;
    } else {
        bridge = new CHorisontalWoodenBridge(bw, bh);
        actual_type = 0x25;
    }

    uint32_t obj_id = this->FindFreeId();
    bridge->Init(static_cast<uint16_t>(obj_id), actual_type, tx * 256 + 128, ty * 256 + 128, 0, 0, 0, 0, hp);

    if (player_id > this->players.GetSize()) {
        if (this->self_player == nullptr) {
            CPlayer* p = new CPlayer(1, 1);
            this->self_player = p;
            this->players.Add(p);
        }
        bridge->player = this->self_player;
    } else {
        bridge->player = this->players[player_id - 1];
    }

    uint32_t map_key = 1;
    CGameObject* existing = nullptr;
    while (this->objects_by_id.Lookup(static_cast<uint16_t>(map_key), existing)) {
        ++map_key;
    }
    if (this->next_id <= map_key) {
        this->next_id = map_key + 1;
    }
    this->objects_by_id[static_cast<uint16_t>(map_key)] = bridge;
    return bridge;
}

// editor: 425e40
void MapDataBase::RemoveStructureAt(int32_t tx, int32_t ty) {
    uint32_t key = this->FindObjectAtTile(tx, ty);
    if (key == 0) {
        return;
    }
    CGameObject* obj = nullptr;
    if (!this->objects_by_id.Lookup(static_cast<uint16_t>(key), obj) || obj == nullptr) {
        return;
    }
    if (!obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
        return;
    }

    CStructure* st = static_cast<CStructure*>(obj);
    for (int32_t i = 0; i < this->effects.GetSize(); ++i) {
        EffectData* eff = this->effects[i];
        if (eff->sack_ptr == nullptr && eff->type == 4 && eff->target_id == st->id) {
            this->effects.RemoveAt(i);
            for (int32_t j = i; j < this->effects.GetSize(); ++j) {
                EffectData* e2 = this->effects[j];
                if (e2->sack_ptr != nullptr) {
                    e2->sack_ptr->effect_indices[e2->item_idx] = static_cast<uint32_t>(j + 1);
                }
            }
            --i;
        }
    }

    if (st->IsInn()) {
        for (int32_t i = 0; i < this->inns.GetSize(); ++i) {
            if (this->inns[i]->struct_id == key) {
                this->inns.RemoveAt(i);
                --i;
            }
        }
    }
    if (st->IsShop()) {
        for (int32_t i = 0; i < this->shops.GetSize(); ++i) {
            if (this->shops[i]->struct_id == key) {
                this->shops.RemoveAt(i);
                --i;
            }
        }
    }
    if (st->IsPointer()) {
        for (int32_t i = 0; i < this->pointers.GetSize(); ++i) {
            if (this->pointers[i]->struct_id == key) {
                this->pointers.RemoveAt(i);
                --i;
            }
        }
    }

    delete st;
    this->objects_by_id.RemoveKey(static_cast<uint16_t>(key));
}

// editor: 426110
void MapDataBase::RemoveUnitAt(int32_t tx, int32_t ty) {
    uint32_t key = this->FindObjectAtTile(tx, ty);
    if (key == 0) {
        return;
    }
    CGameObject* obj = nullptr;
    if (!this->objects_by_id.Lookup(static_cast<uint16_t>(key), obj) || obj == nullptr) {
        return;
    }
    if (!obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
        return;
    }

    CUnit* u = static_cast<CUnit*>(obj);
    if (u->sack_idx != -1 && this->sacks[u->sack_idx]->owner_id == u->id) {
        SackData* sack = this->sacks[u->sack_idx];
        sack->item_ids.RemoveAll();
        sack->item_flags.RemoveAll();
        for (int32_t j = 0; j < sack->effect_indices.GetSize(); ++j) {
            uint32_t eidx = sack->effect_indices[j];
            if (eidx != 0) {
                int32_t idx = static_cast<int32_t>(eidx) - 1;
                this->effects.RemoveAt(idx);
                for (int32_t k = idx; k < this->effects.GetSize(); ++k) {
                    EffectData* e2 = this->effects[k];
                    if (e2->sack_ptr != nullptr) {
                        e2->sack_ptr->effect_indices[e2->item_idx] = static_cast<uint32_t>(k + 1);
                    }
                }
            }
        }
        sack->effect_indices.RemoveAll();
        this->sacks.RemoveAt(u->sack_idx);
    }

    for (int32_t i = 0; i < this->sacks.GetSize(); ++i) {
        CGameObject* owner = this->FindObjectById(this->sacks[i]->owner_id);
        if (owner != nullptr) {
            owner->sack_idx = i;
        }
    }

    for (int32_t i = 0; i < this->effects.GetSize(); ++i) {
        EffectData* eff = this->effects[i];
        if (eff->sack_ptr == nullptr && eff->type == 8 && eff->target_id == u->id) {
            this->effects.RemoveAt(i);
            for (int32_t j = i; j < this->effects.GetSize(); ++j) {
                EffectData* e2 = this->effects[j];
                if (e2->sack_ptr != nullptr) {
                    e2->sack_ptr->effect_indices[e2->item_idx] = static_cast<uint32_t>(j + 1);
                }
            }
            --i;
        }
    }

    delete u;
    this->objects_by_id.RemoveKey(static_cast<uint16_t>(key));
    this->UpdateOccupancyFlags(1);
}

// editor: 426470
void MapDataBase::UpdateOccupancyFlags(uint32_t mark_occupied) {
    int32_t count = this->width * this->height;
    for (int32_t i = 0; i < count; ++i) {
        this->tiles[i] &= 0xBFFF;
    }

    if (mark_occupied == 0) {
        return;
    }

    POSITION pos = this->objects_by_id.GetStartPosition();
    while (pos != nullptr) {
        uint16_t key = 0;
        CGameObject* obj = nullptr;
        this->objects_by_id.GetNextAssoc(pos, key, obj);

        if (obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
            StructureInfo* info = g_StructureInfos[obj->type_id];
            int32_t ox = obj->x / 256;
            int32_t oy = obj->y / 256;
            for (int32_t dx = 0; dx < info->tile_width; ++dx) {
                for (int32_t dy = 0; dy < info->tile_height; ++dy) {
                    this->tiles[(oy + dy) * this->width + (ox + dx)] |= 0x4000;
                }
            }
        }
        if (obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
            CUnit* u = static_cast<CUnit*>(obj);
            int32_t ux = u->x / 256;
            int32_t uy = u->y / 256;
            int32_t rad = u->view_range;
            for (int32_t dx = -rad; dx <= rad; ++dx) {
                for (int32_t dy = -rad; dy <= rad; ++dy) {
                    int32_t nx = ux + dx;
                    int32_t ny = uy + dy;
                    if (nx > 0 && ny > 0 && nx < this->width && ny < this->height) {
                        this->tiles[ny * this->width + nx] |= 0x4000;
                    }
                }
            }
        }
    }
}

// editor: 426690
CGameObject* MapDataBase::FindObjectById(uint32_t id) {
    POSITION pos = this->objects_by_id.GetStartPosition();
    while (pos != nullptr) {
        uint16_t key = 0;
        CGameObject* obj = nullptr;
        this->objects_by_id.GetNextAssoc(pos, key, obj);
        if (obj->id == id) {
            return obj;
        }
    }
    return nullptr;
}

// editor: 426730
void MapDataBase::RemoveBackpackAt(int32_t tx, int32_t ty) {
    uint32_t key = this->FindObjectAtTile(tx, ty);
    if (key == 0) {
        return;
    }
    CGameObject* obj = nullptr;
    if (!this->objects_by_id.Lookup(static_cast<uint16_t>(key), obj) || obj == nullptr) {
        return;
    }
    if (!obj->IsKindOf(RUNTIME_CLASS(CBackPack))) {
        return;
    }

    int32_t sack_idx = obj->sack_idx;
    SackData* sack = this->sacks[sack_idx];
    sack->item_ids.RemoveAll();
    sack->item_flags.RemoveAll();
    for (int32_t j = 0; j < sack->effect_indices.GetSize(); ++j) {
        uint32_t eidx = sack->effect_indices[j];
        if (eidx != 0) {
            int32_t idx = static_cast<int32_t>(eidx) - 1;
            this->effects.RemoveAt(idx);
            for (int32_t k = idx; k < this->effects.GetSize(); ++k) {
                EffectData* e2 = this->effects[k];
                if (e2->sack_ptr != nullptr) {
                    e2->sack_ptr->effect_indices[e2->item_idx] = static_cast<uint32_t>(k + 1);
                }
            }
        }
    }
    sack->effect_indices.RemoveAll();
    this->sacks.RemoveAt(sack_idx);

    for (int32_t i = sack_idx; i < this->sacks.GetSize(); ++i) {
        CGameObject* owner = this->FindObjectById(this->sacks[i]->owner_id);
        if (owner != nullptr) {
            owner->sack_idx = i;
        }
    }

    delete obj;
    this->objects_by_id.RemoveKey(static_cast<uint16_t>(key));
}

// editor: 4269f0
uint32_t MapDataBase::FindObjectAtTile(int32_t tx, int32_t ty) {
    int32_t wx = tx * 256 + 129;
    int32_t wy = ty * 256 + 129;
    int32_t total = this->objects_by_id.GetCount();
    if (total == 0) {
        return 0;
    }
    int32_t seen = 0;
    uint32_t key = 0;
    while (seen < total) {
        CGameObject* obj = nullptr;
        if (this->objects_by_id.Lookup(static_cast<uint16_t>(key), obj) && obj != nullptr) {
            ++seen;
            if (obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                StructureInfo* info = g_StructureInfos[obj->type_id];
                if (wx >= obj->x && wy >= obj->y &&
                    wx <= obj->x + info->tile_width * 256 &&
                    wy <= obj->y + info->tile_height * 256) {
                    return key;
                }
            }
            if (obj->IsKindOf(RUNTIME_CLASS(CBridge))) {
                int32_t bw = obj->GetTileWidth();
                int32_t bh = obj->GetTileHeight();
                if (wx >= obj->x && wy >= obj->y &&
                    wx <= obj->x + bw * 256 &&
                    wy <= obj->y + bh * 256) {
                    return key;
                }
            }
            if (obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                int32_t sz = g_UnitInfos[obj->type_id]->tile_size * 256;
                if (wx >= obj->x && wy >= obj->y &&
                    wx <= obj->x + sz &&
                    wy <= obj->y + sz) {
                    return key;
                }
            }
            if (obj->IsKindOf(RUNTIME_CLASS(CBackPack))) {
                if (wx >= obj->x && wy >= obj->y &&
                    wx <= obj->x + 256 &&
                    wy <= obj->y + 256) {
                    return key;
                }
            }
        }
        ++key;
    }
    return 0;
}

// editor: 426be0
void MapDataBase::SetTile(int32_t x, int32_t y, uint16_t tile) {
    if (this->tiles == nullptr || x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return;
    }
    this->tiles[this->width * y + x] = tile;
}

// editor: 426c00
void MapDataBase::SmoothHeights(int32_t cx, int32_t cy) {
    if (this->heights == nullptr || cx < 0 || cx >= this->width || cy < 0 || cy >= this->height) {
        return;
    }
    int32_t center_idx = this->width * cy + cx;
    for (int32_t ring = 1; ring <= ((g_BrushRadius < 1) ? 1 : g_BrushRadius); ++ring) {
        for (int32_t dx = -ring; dx <= ring; ++dx) {
            int32_t nx = cx + dx;
            if (nx < 0 || nx >= this->width) {
                continue;
            }
            for (int32_t dy = 0; dy >= -ring - 4; --dy) {
                int32_t ny = cy + dy;
                if (ny < 0 || ny >= this->height) {
                    continue;
                }
                int32_t idx = center_idx + this->width * dy + dx;
                int32_t d2 = dy * dy + dx * dx;
                if (g_SmoothBrush != 0 && d2 <= ring * ring && d2 > (ring - 1) * (ring - 1)) {
                    double cur_h = static_cast<double>(this->heights[idx]);
                    double cen_h = static_cast<double>(this->heights[center_idx]);
                    double factor = cos(sqrt(static_cast<double>(d2)) * 3.1415926 / static_cast<double>(g_BrushRadius * 2));
                    this->heights[idx] = static_cast<int8_t>(static_cast<int32_t>(cur_h + (cen_h - cur_h) * factor));
                }
                if (abs(dx) < abs(dy) && dy < 0) {
                    if (ny + 1 < this->height) {
                        int8_t below = this->heights[idx + this->width];
                        if (static_cast<int32_t>(below) - static_cast<int32_t>(this->heights[idx]) > 30) {
                            this->heights[idx] = static_cast<int8_t>(below - 31);
                        }
                    }
                }
            }
            for (int32_t dy = 1; dy <= ring + 4; ++dy) {
                int32_t ny = cy + dy;
                if (ny < 0 || ny >= this->height) {
                    continue;
                }
                int32_t idx = center_idx + this->width * dy + dx;
                int32_t d2 = dx * dx + dy * dy;
                if (g_SmoothBrush != 0 && d2 <= ring * ring && d2 > (ring - 1) * (ring - 1)) {
                    double cur_h = static_cast<double>(this->heights[idx]);
                    double cen_h = static_cast<double>(this->heights[center_idx]);
                    double factor = cos(sqrt(static_cast<double>(d2)) * 3.1415926 / static_cast<double>(g_BrushRadius * 2));
                    this->heights[idx] = static_cast<int8_t>(static_cast<int32_t>(cur_h + (cen_h - cur_h) * factor));
                }
                if (abs(dx) < abs(dy)) {
                    if (ny - 1 >= 0) {
                        int8_t above = this->heights[idx - this->width];
                        if (static_cast<int32_t>(this->heights[idx]) - static_cast<int32_t>(above) > 30) {
                            this->heights[idx] = static_cast<int8_t>(above + 31);
                        }
                    }
                }
            }
        }
    }
}

// editor: 426e80
void MapDataBase::FlattenStructuresNear(int32_t cx, int32_t cy) {
    for (int32_t ring = 1; ring <= ((g_BrushRadius < 1) ? 1 : g_BrushRadius); ++ring) {
        for (int32_t dx = -ring; dx <= ring; ++dx) {
            for (int32_t dy = ring + 4; dy >= -ring - 4; --dy) {
                uint32_t key = this->FindObjectAtTile(cx + dx, cy + dy);
                if (key == 0) {
                    continue;
                }
                CGameObject* obj = nullptr;
                if (!this->objects_by_id.Lookup(static_cast<uint16_t>(key), obj) || obj == nullptr) {
                    continue;
                }
                if (obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                    StructureInfo* info = g_StructureInfos[obj->type_id];
                    int32_t ox = (obj->x - 128) >> 8;
                    int32_t oy = (obj->y - 128) >> 8;
                    int8_t base_h = this->heights[this->width * oy + ox];
                    for (int32_t yy = oy; yy <= oy + info->tile_height; ++yy) {
                        for (int32_t xx = ox; xx <= ox + info->tile_width; ++xx) {
                            this->heights[this->width * yy + xx] = base_h;
                        }
                    }
                }
            }
        }
    }
}

// editor: 427050
uint16_t MapTileSpecial(uint16_t tile, int32_t randomize) {
    int32_t found_row = -1;
    int32_t found_col = -1;
    for (int32_t r = 0; r < 3 && found_row < 0; ++r) {
        for (int32_t c = 0; c < 7 && found_row < 0; ++c) {
            if (g_TileSpecialTable[r][c] == static_cast<int16_t>(tile)) {
                found_row = r;
                found_col = c;
            }
        }
    }
    if (found_row >= 0) {
        if (g_RandomTiles != 0 && randomize != 0) {
            int32_t r = rand();
            return static_cast<uint16_t>(g_TileSpecialTable[found_row][(r * 6) / 0x7FFF]);
        }
        if (found_col < 6 && randomize != 0) {
            return static_cast<uint16_t>(g_TileSpecialTable[found_row][found_col + 1]);
        }
        return static_cast<uint16_t>(g_TileSpecialTable[found_row][0]);
    }
    return tile;
}

// editor: 427120
uint16_t NormalizeTile(uint16_t tile, int32_t remap_road) {
    uint16_t t = MapTileSpecial(tile & 0x0FFF, 0);
    if (remap_road != 0) {
        bool remapped = false;
        for (int32_t r = 0; r < 8 && !remapped; ++r) {
            for (int32_t c = 1; c < 10; ++c) {
                if (static_cast<int16_t>(t) == g_TileRoadMask2[r][c]) {
                    t = static_cast<uint16_t>(g_TileRoadMask1[r][c]);
                    remapped = true;
                    break;
                }
            }
        }
    }
    for (int32_t r = 0; r < 130; ++r) {
        for (int32_t c = 0; c < 7; ++c) {
            if (g_TileVariantGroups[r][c] == -1) {
                break;
            }
            if (g_TileVariantGroups[r][c] == static_cast<int16_t>(t)) {
                return static_cast<uint16_t>(g_TileVariantGroups[r][0]);
            }
        }
    }
    if ((t & 0x1000) != 0 || t == 0x35) {
        t = 0x11;
    }
    return t;
}

// editor: 4271d0
uint16_t RandomizeTileVariant(uint16_t tile) {
    uint16_t masked = tile & 0x0FFF;
    int32_t row = 0;
    while (row < 130 && static_cast<uint16_t>(g_TileVariantGroups[row][0]) != masked) {
        ++row;
    }
    int32_t cnt = 0;
    if (row < 130) {
        while (cnt < 7 && g_TileVariantGroups[row][cnt] != -1) {
            ++cnt;
        }
    }
    if (row == 130 || static_cast<uint16_t>(g_TileVariantGroups[row][0]) != masked) {
        return 0x11;
    }
    if (g_RandomTiles != 0) {
        if (cnt == 7) {
            cnt = 6;
        }
        int32_t pick = 0;
        do {
            pick = (rand() * cnt) / 0x7FFF;
        } while (g_TileVariantGroups[row][pick] == -1);
        return static_cast<uint16_t>(g_TileVariantGroups[row][pick]);
    }
    return static_cast<uint16_t>(g_TileVariantGroups[row][0]);
}

// editor: 4272a0
uint16_t* MapDataBase::CycleTileVariant(int32_t x, int32_t y) {
    if (this->tiles == nullptr || x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return nullptr;
    }
    int32_t idx = this->width * y + x;
    uint16_t orig = this->tiles[idx];
    uint16_t flag_2000 = orig & 0x2000;
    this->tiles[idx] = orig & 0x0FFF;

    bool found = false;
    int32_t found_row = 0;
    int32_t found_col = 0;
    for (int32_t r = 0; r < 130 && !found; ++r) {
        for (int32_t c = 0; c < 7; ++c) {
            if (g_TileVariantGroups[r][c] == static_cast<int16_t>(this->tiles[idx])) {
                found = true;
                found_row = r;
                found_col = c;
            }
        }
    }
    if (found) {
        if (g_RandomTiles == 0) {
            int32_t next_col = (found_col < 6 && g_TileVariantGroups[found_row][found_col + 1] != -1)
                                   ? (found_col + 1)
                                   : 0;
            this->tiles[idx] = static_cast<uint16_t>(g_TileVariantGroups[found_row][next_col]);
        } else {
            this->tiles[idx] = RandomizeTileVariant(static_cast<uint16_t>(g_TileVariantGroups[found_row][0]));
        }
    }
    this->tiles[idx] |= flag_2000;
    return &this->tiles[idx];
}

// editor: 4273b0
void MapDataBase::ApplyRoadPattern(int32_t x, int32_t y) {
    if (this->tiles == nullptr || x < 1 || x >= this->width - 1 || y < 1 || y >= this->height - 1) {
        return;
    }
    int32_t idx = this->width * y + x;
    uint16_t orig = this->tiles[idx];
    this->tiles[idx] = MapTileSpecial(orig, 1);
    if (this->tiles[idx] == orig) {
        uint16_t norm = NormalizeTile(orig, 1);
        this->tiles[idx] = MapTileSpecial(norm, 1);
    }

    uint16_t norm0 = NormalizeTile(orig, 0);
    uint16_t low6 = norm0 & 0x3F;
    uint16_t hi_bits = norm0 & 0xFFC0;

    int32_t row = 0;
    for (; row < 8; ++row) {
        if (static_cast<uint16_t>(g_TileRoadMask1[row][0]) == low6 ||
            static_cast<uint16_t>(g_TileRoadMask2[row][0]) == low6) {
            break;
        }
    }

    if (row < 8 && (orig < 0x201 || orig > 0x2FF)) {
        bool is_mask2 = (static_cast<uint16_t>(g_TileRoadMask2[row][0]) == low6);
        if (!is_mask2) {
            for (int32_t dy = -1; dy <= 1; ++dy) {
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    int32_t pat_idx = (dy + 1) * 3 + (dx + 1) + 1;
                    int16_t expected = g_TileRoadMask1[row][pat_idx];
                    if (expected != -1) {
                        uint16_t n = NormalizeTile(this->tiles[idx + this->width * dy + dx], 0);
                        if ((n & 0x3F) != static_cast<uint16_t>(expected)) {
                            return;
                        }
                    }
                }
            }
        }

        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                int32_t pat_idx = (dy + 1) * 3 + (dx + 1) + 1;
                if (is_mask2) {
                    if (g_TileRoadMask2[row][pat_idx] != -1) {
                        this->tiles[idx + this->width * dy + dx] =
                            RandomizeTileVariant(static_cast<uint16_t>(g_TileRoadMask1[row][pat_idx] + hi_bits));
                    }
                } else {
                    if (g_TileRoadMask1[row][pat_idx] != -1) {
                        this->tiles[idx + this->width * dy + dx] =
                            static_cast<uint16_t>(g_TileRoadMask2[row][pat_idx] + hi_bits);
                    }
                }
            }
        }
    }
}

static uint16_t LookupTransitionCell(uint16_t from_tile, uint16_t to_tile, int32_t col) {
    for (int32_t r = 0; r < 317; ++r) {
        if (g_TileTransitions[r][0] == from_tile && g_TileTransitions[r][1] == to_tile) {
            return g_TileTransitions[r][col];
        }
    }
    return 0xFFFF;
}

// editor: 427610
void MapDataBase::AutoTile(int32_t x, int32_t y) {
    if (x < 2 || y < 2 || x > this->width - 2 || y > this->height - 2) {
        return;
    }

    int32_t center_idx = this->width * y + x;
    uint16_t center_norm = NormalizeTile(this->tiles[center_idx], 1);

    uint16_t saved_3x3[9];
    uint16_t pending[9];
    for (int32_t i = 0; i < 9; ++i) {
        saved_3x3[i] = 0xFFFF;
        pending[i] = 0xFFFF;
    }

    bool any_deferred = false;
    int32_t col = 2;
    for (int32_t dy = -1; dy <= 1; ++dy) {
        for (int32_t dx = -1; dx <= 1; ++dx, ++col) {
            int32_t nidx = center_idx + this->width * dy + dx;
            uint16_t n_norm = NormalizeTile(this->tiles[nidx], 1);
            if (center_norm == n_norm) {
                continue;
            }

            uint16_t n_masked = NormalizeTile(this->tiles[nidx] & 0x0FFF, 1);
            uint16_t trans = LookupTransitionCell(center_norm & 0x0FFF, n_masked & 0x0FFF, col);
            if (trans != 0xFFFF) {
                this->tiles[nidx] = RandomizeTileVariant(trans & 0x0FFF);
                if ((trans & 0x1000) != 0) {
                    this->AutoTile(x + dx, y + dy);
                }
                continue;
            }

            uint16_t fallback = 0x14;
            if (center_norm == 0x14 || center_norm == 0x1D1) {
                fallback = 0x111;
            } else if (center_norm == 0x191) {
                fallback = 0x11;
            }

            int32_t cell_idx = (dy + 1) * 3 + (dx + 1);
            pending[cell_idx] = fallback;
            uint16_t fb_trans = LookupTransitionCell(center_norm & 0x0FFF, fallback, col);
            if (fb_trans == 0xFFFF) {
                char buf[256];
                sprintf(buf, "Unresolved Jump at (%d,%d): %x to %x!", x, y,
                        static_cast<uint32_t>(center_norm & 0x0FFF),
                        static_cast<uint32_t>(fallback));
                AfxMessageBox(buf, 0, 0);
                continue;
            }

            if (col == 3 || col == 5 || col == 7 || col == 9) {
                this->tiles[nidx] = RandomizeTileVariant(fb_trans & 0x0FFF);
                pending[cell_idx] = 0xFFFF;
            } else if (col == 2 || col == 4 || col == 8 || col == 10) {
                int32_t h_col = (col == 2 || col == 8) ? 5 : 7;
                int32_t v_col = (col == 2 || col == 4) ? 3 : 9;
                uint16_t h_tile = NormalizeTile(this->tiles[center_idx + this->width * dy + dx * 2] & 0x0FFF, 1);
                uint16_t h_res = LookupTransitionCell(fallback, h_tile & 0x0FFF, h_col);
                bool matches_both = false;
                if (h_res == fb_trans) {
                    uint16_t v_tile = NormalizeTile(this->tiles[center_idx + this->width * dy * 2 + dx] & 0x0FFF, 1);
                    uint16_t v_res = LookupTransitionCell(fallback, v_tile & 0x0FFF, v_col);
                    if (v_res == fb_trans) {
                        matches_both = true;
                    }
                }
                this->tiles[nidx] = RandomizeTileVariant(fb_trans & 0x0FFF);
                if (matches_both) {
                    pending[cell_idx] = 0xFFFF;
                } else {
                    any_deferred = true;
                    pending[cell_idx] = (fb_trans & 0x1000) | fallback;
                }
            } else {
                this->tiles[nidx] = RandomizeTileVariant(fb_trans & 0x0FFF);
                any_deferred = true;
                pending[cell_idx] = (fb_trans & 0x1000) | fallback;
            }
        }
    }

    if (any_deferred) {
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                saved_3x3[(dy + 1) * 3 + (dx + 1)] =
                    this->tiles[center_idx + this->width * dy + dx] & 0x0FFF;
            }
        }

        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                int32_t cell_idx = (dy + 1) * 3 + (dx + 1);
                if (abs(dx) > 0 && abs(dy) > 0 && pending[cell_idx] != 0xFFFF) {
                    int32_t nidx = center_idx + this->width * dy + dx;
                    uint16_t orig_n = NormalizeTile(this->tiles[nidx], 1);
                    for (int32_t yy = -1; yy <= 1; ++yy) {
                        for (int32_t xx = -1; xx <= 1; ++xx) {
                            uint16_t pv = pending[(yy + 1) * 3 + (xx + 1)];
                            if (pv != 0xFFFF) {
                                this->tiles[center_idx + this->width * yy + xx] = pv & 0x0FFF;
                            }
                        }
                    }
                    this->AutoTile(x + dx, y + dy);
                    this->tiles[nidx] = orig_n;
                }
            }
        }

        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                this->tiles[center_idx + this->width * dy + dx] =
                    saved_3x3[(dy + 1) * 3 + (dx + 1)] & 0x0FFF;
            }
        }

        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                uint16_t pv = pending[(dy + 1) * 3 + (dx + 1)];
                if (pv != 0xFFFF && (pv & 0x1000) != 0) {
                    this->AutoTile(x + dx, y + dy);
                }
            }
        }
    }

    this->tiles[center_idx] = RandomizeTileVariant(center_norm);
}

// editor: 428070
void MapDataBase::SaveMapSimple(const char* filename) {
    FILE* f = fopen(filename, "wb");
    if (f == nullptr) {
        AfxMessageBox("Can't write file! (Sharing violation?)", MB_ICONSTOP, 0);
        return;
    }

    uint32_t count = static_cast<uint32_t>(this->width * this->height);
    struct AlmFileHeader {
        char magic[4];
        uint32_t header_size;
        uint32_t body_size;
        uint32_t block_count;
        uint32_t file_version;
    };
    AlmFileHeader hdr;
    strcpy(hdr.magic, "M7R");
    hdr.header_size = 0x14;
    hdr.body_size = count * 4 + 0x48;
    hdr.block_count = 4;
    hdr.file_version = 0x640;
    fwrite(&hdr, sizeof(hdr), 1, f);

    uint32_t border_count = static_cast<uint32_t>(this->width * 8);
    for (uint32_t i = 0; i < border_count; ++i) {
        this->tiles[i] = this->tiles[count - 1];
    }

    this->UpdateOccupancyFlags(0);

    struct AlmBlockHeader {
        uint32_t block_ver;
        uint32_t header_size;
        uint32_t data_size;
        uint32_t block_type;
        uint32_t extra;
    };
    AlmBlockHeader bh;
    bh.block_ver = static_cast<uint32_t>(this->version);
    bh.header_size = 0x14;
    bh.data_size = 0x284;
    bh.block_type = 0;
    bh.extra = 0;
    fwrite(&bh, sizeof(bh), 1, f);

    fwrite(&this->width, 4, 1, f);
    fwrite(&this->height, 4, 1, f);
    fwrite(&this->sun_angle, 4, 1, f);
    fwrite(&this->time_in_minutes, 4, 1, f);
    fwrite(&this->darkness, 4, 1, f);
    fwrite(&this->contrast, 4, 1, f);

    for (uint32_t i = 0; i < count; ++i) {
        this->tiles[i] &= 0x23FF;
        this->use_tiles |= (1u << ((this->tiles[i] & 0x3C0) >> 6));
    }
    if (this->use_tiles > 0xFF) {
        this->use_tiles |= 0xF00;
    }
    if (this->use_tiles > 0x1FFF) {
        AfxMessageBox("Incorrect UseTiles DETECTED, 0x1fff Writed.!", 0, 0);
        this->use_tiles = 0x1FFF;
    }
    fwrite(&this->use_tiles, 4, 1, f);

    uint32_t zeros[6] = { 0, 0, 0, 0, 0, 0 };
    fwrite(&zeros[0], 4, 1, f);
    fwrite(&zeros[1], 4, 1, f);
    fwrite(&zeros[2], 4, 1, f);
    fwrite(&zeros[3], 4, 1, f);
    fwrite(&zeros[4], 4, 1, f);
    fwrite(&zeros[5], 4, 1, f);
    fwrite(this->map_name, 1, 0x40, f);
    fwrite(&this->rec_players, 4, 1, f);
    fwrite(&this->level, 4, 1, f);
    fwrite(&this->map_flags, 4, 1, f);
    fwrite(&this->id0_unk2, 4, 1, f);
    fwrite(this->author, 1, 0x200, f);

    bh.data_size = count * 2;
    bh.block_type = 1;
    fwrite(&bh, bh.header_size, 1, f);
    fwrite(this->tiles, count, 2, f);

    bh.data_size = count;
    bh.block_type = 2;
    fwrite(&bh, bh.header_size, 1, f);
    fwrite(this->heights, count, 1, f);

    bh.data_size = count;
    bh.block_type = 3;
    fwrite(&bh, bh.header_size, 1, f);
    fwrite(this->objects, count, 1, f);

    fclose(f);
}

// editor: 4283c0
void MapDataBase::SaveMap(const char* filename) {
    FILE* f = fopen(filename, "wb");
    if (f == nullptr) {
        AfxMessageBox("Can't write file! (Sharing violation?)", MB_ICONSTOP, 0);
        return;
    }

    uint32_t count = static_cast<uint32_t>(this->width * this->height);
    struct AlmFileHeader {
        char magic[4];
        uint32_t header_size;
        uint32_t body_size;
        uint32_t block_count;
        uint32_t file_version;
    };
    AlmFileHeader hdr;
    strcpy(hdr.magic, "M7R");
    hdr.header_size = 0x14;
    hdr.body_size = count * 4 + 0x48;
    hdr.block_count = (this->objects_by_id.GetCount() != 0) ? 13 : 11;
    hdr.file_version = 0x640;
    fwrite(&hdr, sizeof(hdr), 1, f);

    uint32_t border_count = static_cast<uint32_t>(this->width * 8);
    for (uint32_t i = 0; i < border_count; ++i) {
        this->tiles[i] = this->tiles[count - 1];
    }

    this->UpdateOccupancyFlags(0);

    struct AlmBlockHeader {
        uint32_t block_ver;
        uint32_t header_size;
        uint32_t data_size;
        uint32_t block_type;
        uint32_t extra;
    };
    AlmBlockHeader bh;
    bh.block_ver = static_cast<uint32_t>(this->version);
    bh.header_size = 0x14;
    bh.data_size = 0x284;
    bh.block_type = 0;
    bh.extra = 0;
    fwrite(&bh, sizeof(bh), 1, f);

    fwrite(&this->width, 4, 1, f);
    fwrite(&this->height, 4, 1, f);
    fwrite(&this->sun_angle, 4, 1, f);
    fwrite(&this->time_in_minutes, 4, 1, f);
    fwrite(&this->darkness, 4, 1, f);
    fwrite(&this->contrast, 4, 1, f);

    for (uint32_t i = 0; i < count; ++i) {
        this->tiles[i] &= 0x23FF;
        this->use_tiles |= (1u << ((this->tiles[i] & 0x3C0) >> 6));
    }
    if (this->use_tiles > 0xFF) {
        this->use_tiles |= 0xF00;
    }
    if (this->use_tiles > 0x1FFF) {
        AfxMessageBox("Incorrect UseTiles DETECTED, 0x1fff Writed.!", 0, 0);
        this->use_tiles = 0x1FFF;
    }
    fwrite(&this->use_tiles, 4, 1, f);

    int32_t num_players = this->players.GetSize();
    fwrite(&num_players, 4, 1, f);

    int32_t num_structures = 0;
    int32_t num_units = 0;
    CDWordArray seen_groups;
    CArray<CPlayer*, CPlayer*> seen_group_players;
    this->level = 1;

    int32_t seen_objs = 0;
    uint16_t key = 1;
    int32_t unit_lvl = 1;
    while (seen_objs < this->objects_by_id.GetCount()) {
        CGameObject* obj = nullptr;
        if (this->objects_by_id.Lookup(key, obj) && obj != nullptr) {
            ++seen_objs;
            if (obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                ++num_structures;
            }
            if (obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                CUnit* u = static_cast<CUnit*>(obj);
                bool found_grp = false;
                for (int32_t g = 0; g < seen_groups.GetSize(); ++g) {
                    if (static_cast<int32_t>(seen_groups[g]) == u->group_id) {
                        if (seen_group_players[g] != u->player) {
                            char buf[512];
                            sprintf(buf,
                                    "WARNING!\nUnit ID=%d in group #%d have incorrect player\n(\"%s\" instead of \"%s\")",
                                    static_cast<int32_t>(u->id), u->group_id,
                                    u->player->name, seen_group_players[g]->name);
                            AfxMessageBox(buf, 0, 0);
                        }
                        found_grp = true;
                        break;
                    }
                }
                if (!found_grp) {
                    seen_groups.Add(static_cast<DWORD>(u->group_id));
                    seen_group_players.Add(u->player);
                }

                ++num_units;
                if (u->player->diplomacy[0] == 1) {
                    if ((u->unit_flags & 0x10) == 0) {
                        for (int32_t m = 0; m < g_MonsterTemplates.GetSize(); ++m) {
                            MonsterTemplate* mt = g_MonsterTemplates[m];
                            if (mt->server_id == u->server_id) {
                                CString last_ch = mt->name.Right(1);
                                char ch = last_ch.IsEmpty() ? '\0' : last_ch[0];
                                if (ch < '1' || ch > '5') {
                                    unit_lvl = 1;
                                } else {
                                    unit_lvl = ch - '0';
                                }
                            }
                        }
                    } else {
                        for (int32_t h = 0; h < g_HumanTemplates.GetSize(); ++h) {
                            HumanTemplate* ht = g_HumanTemplates[h];
                            if (ht->server_id == u->server_id) {
                                int32_t max_skill = ht->skills[0];
                                for (int32_t s = 1; s < 5; ++s) {
                                    if (ht->skills[s] > max_skill) {
                                        max_skill = ht->skills[s];
                                    }
                                }
                                unit_lvl = max_skill / 20;
                            }
                        }
                    }
                    if (unit_lvl > this->level) {
                        this->level = unit_lvl;
                    }
                }
            }
        }
        ++key;
    }

    fwrite(&num_structures, 4, 1, f);
    fwrite(&num_units, 4, 1, f);
    int32_t num_logic = this->triggers.GetSize() + this->checks.GetCount() + this->instances.GetCount();
    fwrite(&num_logic, 4, 1, f);
    int32_t num_sacks = this->sacks.GetSize();
    fwrite(&num_sacks, 4, 1, f);

    for (int32_t i = 0; i < this->groups.GetSize(); ++i) {
        bool in_use = false;
        for (int32_t g = 0; g < seen_groups.GetSize(); ++g) {
            if (static_cast<int32_t>(seen_groups[g]) == this->groups[i]->group_id) {
                in_use = true;
                break;
            }
        }
        if (!in_use) {
            this->groups.RemoveAt(i);
        }
    }
    int32_t num_groups = this->groups.GetSize();

    for (int32_t i = 0; i < this->inns.GetSize(); ++i) {
        CGameObject* obj = nullptr;
        this->objects_by_id.Lookup(static_cast<uint16_t>(this->inns[i]->struct_id), obj);
        if (obj == nullptr || !static_cast<CStructure*>(obj)->IsInn()) {
            this->inns.RemoveAt(i);
            --i;
        }
    }
    int32_t num_inns = this->inns.GetSize();

    for (int32_t i = 0; i < this->shops.GetSize(); ++i) {
        CGameObject* obj = nullptr;
        this->objects_by_id.Lookup(static_cast<uint16_t>(this->shops[i]->struct_id), obj);
        if (obj == nullptr || !static_cast<CStructure*>(obj)->IsShop()) {
            this->shops.RemoveAt(i);
            --i;
        }
    }
    int32_t num_shops = this->shops.GetSize();

    for (int32_t i = 0; i < this->pointers.GetSize(); ++i) {
        CGameObject* obj = nullptr;
        this->objects_by_id.Lookup(static_cast<uint16_t>(this->pointers[i]->struct_id), obj);
        if (obj == nullptr || !static_cast<CStructure*>(obj)->IsPointer()) {
            this->pointers.RemoveAt(i);
            --i;
        }
    }
    int32_t num_pointers = this->pointers.GetSize();

    seen_groups.RemoveAll();
    seen_group_players.RemoveAll();

    fwrite(&num_groups, 4, 1, f);
    fwrite(&num_inns, 4, 1, f);
    fwrite(&num_shops, 4, 1, f);
    fwrite(&num_pointers, 4, 1, f);
    int32_t num_music = this->music.GetSize();
    fwrite(&num_music, 4, 1, f);

    fwrite(this->map_name, 1, 0x40, f);
    fwrite(&this->rec_players, 4, 1, f);
    if (this->level > 1) {
        --this->level;
    }
    fwrite(&this->level, 4, 1, f);
    fwrite(&this->map_flags, 4, 1, f);
    fwrite(&this->id0_unk2, 4, 1, f);
    fwrite(this->author, 1, 0x200, f);

    // Block 1: Tiles
    bh.data_size = count * 2;
    bh.block_type = 1;
    fwrite(&bh, bh.header_size, 1, f);
    fwrite(this->tiles, count, 2, f);

    // Block 2: Heights
    bh.data_size = count;
    bh.block_type = 2;
    fwrite(&bh, bh.header_size, 1, f);
    fwrite(this->heights, count, 1, f);

    // Block 3: Objects
    bh.data_size = count;
    bh.block_type = 3;
    fwrite(&bh, bh.header_size, 1, f);
    fwrite(this->objects, count, 1, f);

    // Block 5: Players
    bh.block_type = 5;
    bh.data_size = static_cast<uint32_t>(num_players * 0x4C);
    fwrite(&bh, bh.header_size, 1, f);
    for (int32_t i = 0; i < num_players; ++i) {
        CPlayer* p = this->players[i];
        fwrite(&p->color_idx, 4, 1, f);
        fwrite(&p->flags, 4, 1, f);
        fwrite(&p->money, 4, 1, f);
        fwrite(p->name, 0x20, 1, f);
        for (int32_t j = 0; j < 16; ++j) {
            fwrite(&p->diplomacy[j], 2, 1, f);
        }
    }

    // Block 11: Inns, Shops, Pointers
    bh.block_type = 11;
    bh.data_size = static_cast<uint32_t>((num_shops * 7 + num_pointers + num_inns) * 0x0C);
    fwrite(&bh, bh.header_size, 1, f);
    for (int32_t i = 0; i < num_inns; ++i) {
        fwrite(this->inns[i], sizeof(InnData), 1, f);
    }
    for (int32_t i = 0; i < num_shops; ++i) {
        fwrite(this->shops[i], sizeof(ShopData), 1, f);
    }
    for (int32_t i = 0; i < num_pointers; ++i) {
        fwrite(this->pointers[i], sizeof(PointerData), 1, f);
    }

    // Block 4: Structures
    if (this->objects_by_id.GetCount() != 0) {
        bh.data_size = 0;
        int32_t st_seen = 0;
        uint16_t sk = 1;
        while (st_seen < num_structures) {
            CGameObject* obj = nullptr;
            if (this->objects_by_id.Lookup(sk, obj) && obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                ++st_seen;
                bh.data_size += obj->IsKindOf(RUNTIME_CLASS(CBridge)) ? 0x1C : 0x14;
            }
            ++sk;
        }
        bh.block_type = 4;
        fwrite(&bh, bh.header_size, 1, f);

        st_seen = 0;
        sk = 1;
        while (st_seen < num_structures) {
            CGameObject* obj = nullptr;
            if (this->objects_by_id.Lookup(sk, obj) && obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CStructure))) {
                ++st_seen;
                fwrite(&obj->x, 4, 1, f);
                fwrite(&obj->y, 4, 1, f);
                bool is_bridge = obj->IsKindOf(RUNTIME_CLASS(CBridge)) != 0;
                if (is_bridge) {
                    obj->type_id |= 0x1000000;
                }
                fwrite(&obj->type_id, 4, 1, f);
                fwrite(&obj->hp, 2, 1, f);
                fwrite(&obj->player->id, 4, 1, f);
                fwrite(&obj->id, 2, 1, f);
                if (is_bridge) {
                    obj->type_id &= 0xFFFFFF;
                    int32_t bsize[2];
                    bsize[0] = obj->GetTileWidth();
                    bsize[1] = obj->GetTileHeight();
                    fwrite(bsize, 4, 2, f);
                }
            }
            ++sk;
        }
    }

    // Block 9: Effects
    bh.block_type = 9;
    bh.data_size = 4;
    for (int32_t i = 0; i < this->effects.GetSize(); ++i) {
        EffectData* eff = this->effects[i];
        if (eff->x == 0 || eff->sack_ptr != nullptr || eff->spell_id != 0) {
            bh.data_size += 0x1A + static_cast<uint32_t>(eff->sub_items.GetSize()) * 6;
        } else {
            delete eff;
            this->effects.RemoveAt(i);
            for (int32_t j = i; j < this->effects.GetSize(); ++j) {
                EffectData* e2 = this->effects[j];
                if (e2->sack_ptr != nullptr) {
                    e2->sack_ptr->effect_indices[e2->item_idx] = static_cast<uint32_t>(j + 1);
                }
            }
        }
    }
    fwrite(&bh, bh.header_size, 1, f);
    int32_t num_effects = this->effects.GetSize();
    fwrite(&num_effects, 4, 1, f);
    for (int32_t i = 0; i < num_effects; ++i) {
        EffectData* eff = this->effects[i];
        fwrite(&eff->item_idx, 4, 1, f);
        fwrite(&eff->x, 4, 1, f);
        fwrite(&eff->y, 4, 1, f);
        fwrite(&eff->type, 2, 3, f);
        fwrite(&eff->spell_id, 2, 2, f);
        int32_t sub_cnt = eff->sub_items.GetSize();
        fwrite(&sub_cnt, 4, 1, f);
        for (int32_t j = 0; j < sub_cnt; ++j) {
            fwrite(&eff->sub_items[j], sizeof(EffectSubItem), 1, f);
        }
    }

    // Block 8: Sacks
    bh.block_type = 8;
    bh.data_size = 0;
    for (int32_t i = 0; i < this->sacks.GetSize(); ++i) {
        bh.data_size += static_cast<uint32_t>((this->sacks[i]->item_ids.GetSize() * 5 + 10) * 2);
    }
    fwrite(&bh, bh.header_size, 1, f);
    for (int32_t i = 0; i < this->sacks.GetSize(); ++i) {
        SackData* sack = this->sacks[i];
        CGameObject* owner = this->FindObjectById(sack->owner_id);
        if (owner == nullptr) {
            char buf[512];
            sprintf(buf, "Incorrect Item Owner #%d detected, use #1 instead.", sack->owner_id);
            AfxMessageBox(buf, 0, 0);
            owner = this->FindObjectById(1);
            if (owner != nullptr) {
                owner->sack_idx = i;
            }
            sack->owner_id = 1;
        }
        int32_t item_cnt = sack->item_ids.GetSize();
        fwrite(&item_cnt, 4, 1, f);
        uint32_t write_owner = (owner != nullptr && owner->IsKindOf(RUNTIME_CLASS(CBackPack))) ? 0 : sack->owner_id;
        fwrite(&write_owner, 4, 1, f);
        fwrite(&owner->x, 4, 1, f);
        fwrite(&owner->y, 4, 1, f);
        fwrite(&sack->money, 4, 1, f);
        for (int32_t j = 0; j < item_cnt; ++j) {
            uint32_t iid = sack->item_ids[j];
            uint16_t iflag = sack->item_flags[j];
            uint32_t eidx = sack->effect_indices[j];
            fwrite(&iid, 4, 1, f);
            fwrite(&iflag, 2, 1, f);
            fwrite(&eidx, 4, 1, f);
        }
    }

    // Block 6: Units
    if (this->objects_by_id.GetCount() != 0) {
        bh.data_size = static_cast<uint32_t>(num_units * 0x30);
        bh.block_type = 6;
        fwrite(&bh, bh.header_size, 1, f);

        int32_t u_seen = 0;
        uint16_t uk = 1;
        while (u_seen < num_units) {
            CGameObject* obj = nullptr;
            if (this->objects_by_id.Lookup(uk, obj) && obj != nullptr && obj->IsKindOf(RUNTIME_CLASS(CUnit))) {
                CUnit* u = static_cast<CUnit*>(obj);
                ++u_seen;
                fwrite(&u->x, 4, 1, f);
                fwrite(&u->y, 4, 1, f);
                uint16_t utype = static_cast<uint16_t>(u->type_id);
                uint16_t uface = static_cast<uint16_t>(u->face);
                fwrite(&utype, 2, 1, f);
                fwrite(&uface, 2, 1, f);
                fwrite(&u->unit_flags, 4, 1, f);
                fwrite(&u->quest_flags, 4, 1, f);
                fwrite(&u->server_id, 4, 1, f);
                fwrite(&u->player->id, 4, 1, f);
                ++u->sack_idx;
                fwrite(&u->sack_idx, 4, 1, f);
                --u->sack_idx;
                fwrite(&u->angle, 4, 1, f);
                fwrite(&u->hp, 2, 1, f);
                fwrite(&u->max_hp, 2, 1, f);
                // Matches binary: writes 4 bytes starting at +0x04 (id + low 2 bytes of x)
                fwrite(&u->id, 4, 1, f);
                fwrite(&u->group_id, 4, 1, f);
            }
            ++uk;
        }
    }

    // Block 7: Logic (Instances, Checks, Triggers)
    bh.block_type = 7;
    bh.data_size = static_cast<uint32_t>(
        this->triggers.GetSize() * sizeof(TriggerEntry) + 12 +
        (this->instances.GetCount() + this->checks.GetCount()) * sizeof(LogicItem));
    fwrite(&bh, bh.header_size, 1, f);

    int32_t cnt = this->instances.GetCount();
    fwrite(&cnt, 4, 1, f);
    POSITION lpos = this->instances.GetHeadPosition();
    while (lpos != nullptr) {
        LogicItem* item = this->instances.GetNext(lpos);
        fwrite(item->name, 1, 0x40, f);
        fwrite(&item->type_id, 4, 1, f);
        fwrite(&item->id, 4, 1, f);
        fwrite(&item->run_once, 4, 1, f);
        fwrite(item->values, 4, 10, f);
        fwrite(item->param_types, 4, 10, f);
        fwrite(item->param_names, 1, 0x280, f);
    }

    cnt = this->checks.GetCount();
    fwrite(&cnt, 4, 1, f);
    lpos = this->checks.GetHeadPosition();
    while (lpos != nullptr) {
        LogicItem* item = this->checks.GetNext(lpos);
        fwrite(item->name, 1, 0x40, f);
        fwrite(&item->type_id, 4, 1, f);
        fwrite(&item->id, 4, 1, f);
        fwrite(&item->run_once, 4, 1, f);
        fwrite(item->values, 4, 10, f);
        fwrite(item->param_types, 4, 10, f);
        fwrite(item->param_names, 1, 0x280, f);
    }

    cnt = this->triggers.GetSize();
    fwrite(&cnt, 4, 1, f);
    for (int32_t i = 0; i < cnt; ++i) {
        fwrite(&this->triggers[i], sizeof(TriggerEntry), 1, f);
    }

    // Block 10: Groups
    bh.data_size = static_cast<uint32_t>(num_groups) * sizeof(GroupData);
    bh.block_type = 10;
    fwrite(&bh, bh.header_size, 1, f);
    for (int32_t i = 0; i < num_groups; ++i) {
        fwrite(this->groups[i], sizeof(GroupData), 1, f);
    }

    // Block 12: Music
    bh.block_type = 12;
    bh.data_size = static_cast<uint32_t>(num_music + 1) * sizeof(MusicData);
    fwrite(&bh, bh.header_size, 1, f);
    fwrite(this->global_music, sizeof(this->global_music), 1, f);
    for (int32_t i = 0; i < num_music; ++i) {
        fwrite(this->music[i], sizeof(MusicData), 1, f);
    }

    fclose(f);
}

// editor: 429c10
MapDataBase::~MapDataBase() {
    if (this->heights != nullptr) {
        delete[] this->heights;
    }
    if (this->tiles != nullptr) {
        delete[] this->tiles;
    }
    if (this->objects != nullptr) {
        delete[] this->objects;
    }

    POSITION pos = this->objects_by_id.GetStartPosition();
    while (pos != nullptr) {
        uint16_t key = 0;
        CGameObject* obj = nullptr;
        this->objects_by_id.GetNextAssoc(pos, key, obj);
        delete obj;
    }
    this->objects_by_id.RemoveAll();

    for (int32_t i = 0; i < this->players.GetSize(); ++i) {
        delete this->players[i];
    }
    this->players.RemoveAll();

    while (!this->instances.IsEmpty()) {
        delete this->instances.RemoveHead();
    }
    while (!this->checks.IsEmpty()) {
        delete this->checks.RemoveHead();
    }
    this->triggers.RemoveAll();

    for (int32_t i = 0; i < this->sacks.GetSize(); ++i) {
        delete this->sacks[i];
    }
    this->sacks.RemoveAll();

    for (int32_t i = 0; i < this->effects.GetSize(); ++i) {
        delete this->effects[i];
    }
    this->effects.RemoveAll();

    for (int32_t i = 0; i < this->groups.GetSize(); ++i) {
        delete this->groups[i];
    }
    this->groups.RemoveAll();

    for (int32_t i = 0; i < this->pointers.GetSize(); ++i) {
        delete this->pointers[i];
    }
    this->pointers.RemoveAll();

    for (int32_t i = 0; i < this->inns.GetSize(); ++i) {
        delete this->inns[i];
    }
    this->inns.RemoveAll();

    for (int32_t i = 0; i < this->shops.GetSize(); ++i) {
        delete this->shops[i];
    }
    this->shops.RemoveAll();

    for (int32_t i = 0; i < this->music.GetSize(); ++i) {
        delete this->music[i];
    }
    this->music.RemoveAll();
}

// editor: 42a190
MapData::MapData(int32_t width, int32_t height, uint16_t default_tile, int8_t default_height)
    : MapDataBase(width, height, default_tile, default_height) {
    int32_t count = width * height;
    this->light_map = new uint8_t[count];
    this->dyn_light_map = new uint8_t[count];
    this->light_dirty = 1;
}

// editor: 42a210
MapData::MapData(const MapData& other)
    : MapDataBase(other) {
    int32_t count = other.width * other.height;
    this->light_map = new uint8_t[count];
    this->dyn_light_map = new uint8_t[count];
    memcpy(this->light_map, other.light_map, count);
    memcpy(this->dyn_light_map, other.dyn_light_map, count);
    this->light_dirty = other.light_dirty;
}

// editor: 42a2c0
MapData::MapData(const char* filename)
    : MapDataBase(filename) {
    int32_t count = this->width * this->height;
    this->light_map = new uint8_t[count];
    this->dyn_light_map = new uint8_t[count];
    this->light_dirty = 1;
}

// editor: 42a330
MapData::~MapData() {
    if (this->light_map != nullptr) {
        delete[] this->light_map;
    }
    if (this->dyn_light_map != nullptr) {
        delete[] this->dyn_light_map;
    }
}

// editor: 42a3a0
void MapData::RecalcLighting(int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    bool use_tod = (g_ShowTimeOfDay != 0);
    double sun_angle_d = use_tod ? g_SunAngle : static_cast<double>(this->sun_angle);
    double abs_angle = fabs(sun_angle_d);
    double tan_a = tan(abs_angle);
    double step = 32.0 / cos(abs_angle);

    if (x1 == 0 && x2 == 0 && y1 == 0 && y2 == 0) {
        x1 = 1;
        y1 = 1;
        x2 = this->width - 1;
        y2 = this->height - 1;
    }
    if (this->heights == nullptr || this->light_map == nullptr || this->width < 3 || this->height < 3) {
        return;
    }
    x1 = (std::max)(x1, 1);
    y1 = (std::max)(y1, 1);
    x2 = (std::min)(x2, this->width - 1);
    y2 = (std::min)(y2, this->height - 1);
    if (x1 >= x2 || y1 >= y2) {
        return;
    }

    double mid = use_tod
        ? static_cast<double>(g_AmbientLight + g_SunLight / 2 + 32)
        : static_cast<double>(this->darkness + this->contrast / 2);
    double contrast_d = use_tod ? static_cast<double>(g_SunLight) : static_cast<double>(this->contrast);
    double max_v1 = use_tod ? 94.0 : 62.0;
    double max_v2 = use_tod ? 94.0 : 63.0;

    for (int32_t x = x1; x < x2; ++x) {
        for (int32_t y = y1; y < y2; ++y) {
            int32_t idx = y * this->width + x;
            int8_t* p_cur = &this->heights[idx];
            int8_t* p_up = &this->heights[(y - 1) * this->width + x];
            int8_t* p_down = &this->heights[(y + 1) * this->width + x];

            double h_down;
            if (sun_angle_d >= 0.0) {
                h_down = static_cast<double>(*p_down) - static_cast<double>(*p_down - p_down[-1]) * tan_a;
            } else {
                h_down = static_cast<double>(*p_down) + static_cast<double>(p_down[1] - *p_down) * tan_a;
            }
            double v1 = mid - sin(0.5235987666666667 - atan2(h_down - static_cast<double>(*p_cur), step)) * contrast_d;
            if (v1 > max_v1) {
                v1 = max_v1;
            }
            if (v1 < 0.0) {
                v1 = 0.0;
            }

            double h_up;
            if (sun_angle_d >= 0.0) {
                h_up = static_cast<double>(*p_up) + static_cast<double>(p_up[1] - *p_up) * tan_a;
            } else {
                h_up = static_cast<double>(*p_up) - static_cast<double>(*p_up - p_up[-1]) * tan_a;
            }
            double v2 = mid - sin(0.5235987666666667 - atan2(static_cast<double>(*p_cur) - h_up, step)) * contrast_d;
            if (v2 > max_v2) {
                v2 = max_v2;
            }
            if (v2 < 0.0) {
                v2 = 0.0;
            }

            this->light_map[idx] = static_cast<uint8_t>(static_cast<int32_t>((v1 + v2) * 0.5));
        }
    }
}

// editor: 42a620
void MapData::CopyLightToDyn() {
    memcpy(this->dyn_light_map, this->light_map, this->width * this->height);
}
