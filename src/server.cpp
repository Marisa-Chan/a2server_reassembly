#include "server.h"

#include <cstring>
#include <cstdlib>  // atoi
#include <cmath>    // sqrt
#include <set>

#include "alm.h"
#include "buildings_list.h"
#include "building.h"
#include "constants.h"
#include "eye.h"
#include "game_app.h"
#include "world.h"
#include "player.h"
#include "unit.h"
#include "unit_list.h"
#include "packet.h"
#include "players_list.h"
#include "net.h"
#include "map_stuff.h"
#include "outpost.h"
#include "spell_effect.h"
#include "effect.h"
#include "quest_glue.h"
#include "quest_map.h"
#include "group.h"
#include "sack.h"
#include "item.h"
#include "inn.h"
#include "shop.h"
#include "shelf.h"
#include "inventory.h"
#include "spell.h"
#include "virtual_caster.h"
#include "player_file.h"
#include "file.h"

#include "patch/allowed_picture.h"
#include "patch/flags.h"
#include "patch/scanrange.h"

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
#include "patch/build_version.h"
#include "patch/kick_char.h"
#include "patch/netlog.h"
#include "patch/tangar_log.h"
#include "patch/config_new.h"
#include "patch/player_info.h"
#include "patch/tangar_utils.h"
#endif

#ifdef A2TANGAR_HAT
#include "patch/player_settings.h"
#include <map>
#include <vector>
#include "patch/reborn.h"
#include "patch/server_state.h"
#include "patch/gm_noclip.h"
#include "patch/multiplayer_shop.h"
#include "patch/antiinvis.h"
#include "patch/solo.h"
#include "patch/hat_net.h"
#include "patch/screenshots.h"
#include "patch/forbidden_items.h"
#include "patch/quest_filters.h"
#include "patch/pvm2.h"
#include "patch/gm_commands.h"
#include "patch/crash_filter.h"
#include "patch/ctl_handle.h"
#include "quest.h"
#include "quest_map.h"
#include "main_window.h"
#include "vis_core.h"
#endif

// Part of every patched build: these modules serve features that are no longer
// limited to the Tangar balance changes.
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
#include "patch/multiplayer_shop.h"
#include "patch/antiinvis.h"
#include "patch/forbidden_items.h"
#include "patch/player_settings.h"
#include "patch/crash_filter.h"
#include "patch/hat_net.h"
#include "patch/ctl_handle.h"
#include "main_window.h"
#endif

// ---- Global variables used by JoinPlayer ----
UnitList* g_ServerUnits;  // pending-unit list
Server* g_Server; // 642c2c
int32_t g_IsServer; // 665d00
int32_t g_ShutdownIn; // 63623c

UnitList* g_UnitPool; // 6b37c4

PasswordManager PasswordManager::manager; //6a8b98

CString SrvLogFile; // client 631330


// 4f6bf9 (client: 4f7d8c)
void PasswordManager::OpenFile(const char* name) {
    this->fname = name;
    CFileFind find;
    if (find.FindFile(name)) {
        find.FindNextFile();
        find.GetLastWriteTime(this->date);
        this->Load();
    } else {
        this->fname.Empty();
    }
}

// 4f6c92 (client: 4f7e25)
void PasswordManager::Load() {
    CStdioFile file;
    if (!file.Open(this->fname, CFile::modeRead)) {
        return;
    }
    CString login;
    CString password;
    CString skip;
    this->content.SetSize(0, -1);
    while (file.GetPosition() < file.GetLength()) {
        file.ReadString(login);
        file.ReadString(password);
        file.ReadString(skip);
        file.ReadString(skip);
        char buf[1024];
        strcpy(buf, login);
        buf[login.GetLength()] = '\x01';
        strcpy(buf + login.GetLength() + 1, password);
        this->content.SetAtGrow(this->content.GetSize(), buf);
    }
    file.Close();
}


// ---- Helpers used by CreatePlayerCharacter ----
// Stat point cost: (int)(pow(1.15, level - 1) * 0.349 + 0.5)
// 5008ca (client: 4fb228)
int32_t StatLevelPoints(int32_t level) {
    return (int32_t)(pow(1.15, (double)(level - 1)) * 0.349 + 0.5);
}
uint32_t BldIdSet_AllocBit(); // Allocate a token/building ID bit
void BldIdSet_Clear();         // Clear allocated token/building ID bits

// Strip an optional leading integer count from *str (modifies str in-place),
// returns the parsed count (or 1 if none present).
// 5049d1 (client: 4fddcb)
int32_t ParseCountPrefix(CString* str) {
    int32_t count = 1;
    int32_t pos = str->Find(' ');
    if (pos != 0) {
        count = atoi(str->Left(pos));
        if (count <= 0) {
            count = 1;
        } else {
            *str = str->Mid(pos + 1);
        }
    }
    return count;
}

// ---- Helpers used by LoadGame ----
// itoa -> CString
// 43a820 (client: 43cc10)
CString* IntToCString(CString* out, uint32_t value) {
    char buf[21];
    _itoa(value, buf, 10);
    *out = buf;
    return out;
}

int g_MapFileChecksum; // File checksum global

// ---- Helpers used by arena Server methods ----
// Send game-end broadcast to all clients
// 4fa768 (client: none)
static void SendFragLimit(Player* player) {
    g_NetStru1_main.SendInfoPacket(HAT_SCORE_LIST, g_ServerConfig.frag_limit, 0, player);
}

uint16_t Server::somewords[32][32];

// 59b6f0 (client: 56a5a0)
MapLoader::~MapLoader() = default;

ServerObjectLists ServerObjectLists::Instance; //6cf390

// 4f2c26 (client: 4f5180)
Server::~Server() {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // imp_ServerClosed callback (4F2FC3); the HAT NetCmd_Shutdown /
    // NetHat::Connected reset lands with the HAT net layer
    Config::ExitingCleanly = true;
    Config::MapLoaded = false;
    {
        CString title;
        title.Format("Server ID %u (map not loaded)", Config::ServerID);
        if (CWnd* main_wnd = AfxGetMainWnd()) {
            main_wnd->SetWindowTextA(title);
        }
    }
    Printf("Server closed.");
    log_format("\n");
    if (!tangar_hat::NetCmdShutdown()) {
        // stay marked disconnected; the pump will not reconnect after shutdown
    }
#endif
    g_NetStru1_main.SendBarePacket(SERVER_SHUTDOWN, nullptr);
    g_NetStru1_main.SendServerTickFlush(this->tick | 1, 0);
    g_NetStru1_main.SendAllData();

    if (this->thread_handle) {
        ResumeThread(this->thread_handle);
    }

    while (WaitForSingleObject(this->thread_handle, 50) == WAIT_TIMEOUT)
    {}

    if (g_World) {
        delete g_World;
        g_World = nullptr;
    }

    if (MapStuff_Instance) {
        delete MapStuff_Instance;
        MapStuff_Instance = nullptr;
    }

    this->object_lists->Deinit();

    if (g_PlayersList) {
        delete g_PlayersList; // destructor will delete objects
        g_PlayersList = nullptr;
    }

    if (g_ServerUnits) {
        delete g_ServerUnits; // WAT? do not delete objects??
        g_ServerUnits = nullptr;
    }

    if (g_UnitPool) {
        delete g_UnitPool; // WAT? do not delete objects??
        g_UnitPool = nullptr;
    }

    for (int i = 1; i < this->spells.size(); i++) {
        if (this->spells[i]) {
            delete this->spells[i];
            this->spells[i] = nullptr;
        }
    }

    if (this->script_settings) {
        delete this->script_settings;
        this->script_settings = nullptr;
    }

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // server_closed hook (4F2FD3): flag MainWindow::shutdown_pending when SVF_ONEMAP is set.
    if ((Config::ServerFlags & SVF_ONEMAP) != 0) {
        if (MainWindow* main_wnd = static_cast<MainWindow*>(AfxGetMainWnd())) {
            main_wnd->shutdown_pending = 1;
        }
    }
#endif

    LogMessage("Server closed\n");
}

// 4f465e (client: none)
void Server::AnnounceHatGameStart() {
    if (g_CLlDriver.provider != PROVIDER_HAT_TCP) {
        return;
    }
    if (g_HatLLDriver.IsListen()) {
        CHlDriver::HatConnector.SendHatLobbyInfo(-1, this->current_map_title, this->MapLevel, g_ServerConfig.gameType, 0);
    }
    if (g_ServerConfig.gameType == GAME_TYPE_DEATHMATCH || g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
        g_NetStru1_main.SendTeamState(0);
    }
}

// 4f1e2a (client: 4f4b1f)
void Server::ProcessPlayers() {
    this->AnnounceHatGameStart();
    this->gap_0x8c = 1;

    // First pass: handle each human player's main unit (shop/inn departure, decay respawn).
    {
        POSITION player_it = g_PlayersList->list.GetHeadPosition();
        while (player_it != nullptr) {
            Player* player = g_PlayersList->list.GetNext(player_it);
            if (!player->is_ai && player->main_unit != nullptr) {
                #ifdef A2SERVER_PATCH
                Shop* shop = this->FindShopFor(player->main_unit);
                #else
                Shop* shop = this->FindShopAt(player->main_unit->position);
                #endif
                if (shop != nullptr && shop->shop_template != nullptr) {
                    if (shop->shop_template->FindInstanceFor(player->main_unit) != nullptr) {
                        shop->shop_template->CloseInstance(player->main_unit);
                        if (this->multiplayer != 0) {
                            player->main_unit->ReturnToMap();
                        }
                    }
                }

                #ifdef A2SERVER_PATCH
                Inn* inn = this->FindInnFor(player->main_unit);
                #else
                Inn* inn = this->FindInnAt(player->main_unit->position);
                #endif
                if (inn != nullptr) {
                    inn->RemoveUnit(player->main_unit, Inn::EXIT_LEAVE_NONE);
                }

                if (player->main_unit->decay != Unit::DECAY_ALIVE && g_Server->multiplayer != 0) {
                    player->respawn_requested = 0;
                    Human* main_unit = player->main_unit;
                    if (main_unit->inventory == nullptr) {
                        main_unit->inventory = new Inventory();
                    }
                    CList<Unit*>& unit_list = this->object_lists->units_list->unit_list;
                    POSITION unit_it = unit_list.Find(main_unit);
                    if (unit_it != nullptr) {
                        unit_list.RemoveAt(unit_it);
                    }
                    main_unit->sent_to_mask = 0;
                    this->CreatePlayerCharacter(player, 0, 0, 0, 0, 0, 0);
                    this->EnsurePlayerGroup(player);
                    player->mission_result = mission_result::in_progress;

                    Player* self = g_PlayersList->FindByName("Self");
                    if (self != nullptr && (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE || g_ServerConfig.gameType == GAME_TYPE_ARENA)) {
                        for (int32_t i = 2; i < 16; i++) {
                            g_World->diplomacy.diplomacy[i][player->player_id] = g_World->diplomacy.diplomacy[i][self->player_id];
                            g_World->diplomacy.diplomacy[player->player_id][i] = g_World->diplomacy.diplomacy[self->player_id][i];
                        }
                        g_World->diplomacy.diplomacy[self->player_id][player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        g_World->diplomacy.diplomacy[player->player_id][self->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        g_NetStru1_main.SendVisibilityState(player);
                    }
                }
            }
        }
    }

    this->object_lists->FreeLists();

    if (g_World != nullptr) {
        delete g_World;
        g_World = nullptr;
    }

    if (MapStuff_Instance != nullptr) {
        delete MapStuff_Instance;
        MapStuff_Instance = nullptr;
    }

    g_ServerUnits->unit_list.RemoveAll();
    g_UnitPool->unit_list.RemoveAll();

    // Second pass: strip all effects from every human player's units.
    {
        POSITION player_it = g_PlayersList->list.GetHeadPosition();
        while (player_it != nullptr) {
            Player* player = g_PlayersList->list.GetNext(player_it);
            if (!player->is_ai) {
                CList<Unit*>& unit_list = player->unit_list->unit_list;
                POSITION unit_it = unit_list.GetHeadPosition();
                while (unit_it != nullptr) {
                    Unit* unit = unit_list.GetNext(unit_it);
                    POSITION effect_it = unit->_effects.GetHeadPosition();
                    while (effect_it != nullptr) {
                        auto current = effect_it;
                        Effect* effect = unit->_effects.GetNext(effect_it);

                        effect->spell_value = 1;
                        effect->caster = nullptr;
                        effect->TickOnUnit(unit);
                        unit->_effects.RemoveAt(current);
                        delete effect;
                    }
                }
            }
        }
    }

    // Third pass: reset surviving players' units, drop AI / "Self" players.
    {
        POSITION player_it = g_PlayersList->list.GetHeadPosition();
        while (player_it != nullptr) {
            auto current_it = player_it;
            Player* player = g_PlayersList->list.GetNext(player_it);

            if (!player->is_ai && player->name != "Self") {
                player->is_in_world = 0;
                CList<Unit*>& unit_list = player->unit_list->unit_list;
                POSITION unit_it = unit_list.GetHeadPosition();
                while (unit_it != nullptr) {
                    Unit* unit = unit_list.GetNext(unit_it);
                    if (unit->typeId < unit_type::hero_fighter_male || unit->typeId > unit_type::humanoid_last) {
                        player->RemoveUnit(unit);
                    } else {
                        unit->hp = unit->hp_max;
                        unit->mp = unit->mp_max;
                        unit->decay = Unit::DECAY_ALIVE;
                        unit->ResetActionState();
                        unit->cast_target = nullptr;
                        unit->casting_spell = nullptr;
                        unit->queued_spell = nullptr;
                        unit->casting_item = nullptr;
                        unit->last_hit_by = nullptr;
                    }
                }
            } else {
                g_PlayersList->list.RemoveAt(current_it);
                delete player;
            }
        }
    }

    if (this->multiplayer == 0) {
        g_PlayersList->next_player_id = 2;
    }

    this->map_loader.is_scenario = 0;
    this->map_loader.drop_locations.SetSize(0, -1);
    this->map_code = 0;
    this->has_world_state = 0;
    this->tick16 = 0;
    this->tick = 0;

    g_NetStru1_main.SendBarePacket(LEAVE_BUILDING, nullptr);
    g_NetStru1_main.SendServerTickFlush(this->tick | 1, 0);
    this->ScanSavedCharacters();
}

// 4f9e55 (client: none)
void Server::ScanSavedCharacters() {
    if (g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE) {
        return;
    }

    CFileFind finder;
    CStringArray files;

    CString pattern = g_ServerConfig.chr_base + "*.sck";
    BOOL found = finder.FindFile(pattern);

    while (found) {
        found = finder.FindNextFile();
        if (!finder.IsDirectory()) {
            files.SetAtGrow(files.GetSize(), finder.GetFilePath());
        }
    }

#ifdef A2SERVER_PATCH
    for (int32_t i = 0; i < files.GetSize(); i++) {
        DeleteFileA(files[i]);
    }

    DeleteFileA(g_ServerConfig.chr_base + "info.map");
#else
    for (int i = 0; i < files.GetSize(); i++) {
        try {
            CFile::Remove(files[i]);
        } catch (CFileException* e) {
            e->Delete();
        }
    }

    try {
        CFile::Remove(g_ServerConfig.chr_base + "info.map");
    } catch (CFileException* e) {
        e->Delete();
    }
#endif
}


// 59b7ea (client: 56a69a) - Load ALM map file
int MapLoader::LoadMap(CString map_name) {
    if (this->is_scenario != 0) {
        map_name = "Scenario\\" + map_name;
    }

    MapAlm* alm = new MapAlm(map_name);

    if (alm->map_heights == nullptr) {
        CString error;
        switch (alm->error_loading) {
        case 1:
            error = "File not found";
            break;
        case 2:
            error = "Not a map file";
            break;
        case 3:
            error = "Wrong block number";
            break;
        case 4:
            error = "Map version too new (update loader!)";
            break;
        case 5:
            error = "Tiles block not found";
            break;
        case 6:
            error = "Altitudes block not found";
            break;
        default:
            error = "Unknown error";
            break;
        }
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // imp_MapLoadError callback (59B969)
    {
        CString what;
        what.Format("Error: map \"%s\" not loaded (%s)", (const char*)map_name, (const char*)error);
            Printf("%s", (const char*)what);
            Config::MapLoaded = false;
            CString title;
            title.Format("Server ID %u (map not loaded)", Config::ServerID);
            if (CWnd* main_wnd = AfxGetMainWnd()) {
                main_wnd->SetWindowTextA(title);
            }
        }
#endif
        LogMessage("Map error :" + error + ", in " + map_name);

        if (alm != nullptr) {
            delete alm;
        }

        return 1;
    }

    g_Server->multiplayer = (alm->recommended_player_count > 1) ? 1 : 0;
    g_Server->is_singleplayer = (g_Server->multiplayer == 0) ? 1 : 0;
    g_Server->current_map_title = alm->map_name;
    g_Server->MapLevel = alm->map_level;

    this->CreatePlayers(alm);

    TerrainMap* map_stuff = new TerrainMap(alm, g_ServerUnits);
    MapStuff_Instance = map_stuff;

    World* world = new World(MapStuff_Instance, g_PlayersList);
    g_World = world;

    this->CreateBuildings(alm);

    POSITION pos = g_PlayersList->list.GetHeadPosition();
    while (pos) {
        Player* player = g_PlayersList->list.GetNext(pos);

        if (alm->map_players.GetSize() > player->player_id - 1) {
            for (int32_t i = 0; i < 16; i++) {
                MapPlayerData* mpd = alm->map_players[player->player_id - 1];
                g_World->diplomacy.diplomacy[player->player_id][i + 1] = mpd->diplomacy[i];
            }
        }

        g_World->diplomacy.diplomacy[player->player_id][player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
    }

    this->CreateUnits(alm);

    Player* self = g_PlayersList->FindByName("Self");
    if (self != nullptr && g_Server->multiplayer != 0) {
        POSITION pos2 = g_PlayersList->list.GetHeadPosition();
        while (pos2) {
            Player* player2 = g_PlayersList->list.GetNext(pos2);

            if ((g_World->diplomacy.diplomacy[player2->player_id][self->player_id] & (DIPLO_WAR | DIPLO_ALLIANCE | DIPLO_MUTE)) == 0 && player2->is_ai) {
                if (player2->unit_list != nullptr) {
                    POSITION upos = player2->unit_list->unit_list.GetHeadPosition();
                    while (upos) {
                        Unit* unit = player2->unit_list->unit_list.GetNext(upos);
                        unit->summoned = 1;
                    }
                }
            }
        }
    }

    this->LoadTriggers(alm, 1);
    this->LoadSacks(alm);

    if (g_Server->multiplayer != 0) {
        this->SpawnAiGroupOutposts(alm);
    }

    if (alm != nullptr) {
        delete alm;
    }

    g_Server->use_default_shop = (g_Server->multiplayer == 0) ? 1 : 0;

    return 0;
}

// 59c56e (client: 56b41e) - CreateBuildings
void MapLoader::CreateBuildings(MapAlm* alm) {
    static std::set<int16_t> shop_type_ids = {
        Building::TYPE_SHOP_PLAGAT_1, Building::TYPE_SHOP_PLAGAT_2,
        Building::TYPE_SHOP_KAARG_1, Building::TYPE_SHOP_KAARG_2, Building::TYPE_SHOP_KAARG_3,
        Building::TYPE_SHOP_DRUID_1, Building::TYPE_SHOP_DRUID_2, Building::TYPE_SHOP_DRUID_3,
    };
    static std::set<int16_t> inn_type_ids = {
        Building::TYPE_INN_PLAGAT_1, Building::TYPE_INN_PLAGAT_2, Building::TYPE_INN_PLAGAT_3,
        Building::TYPE_INN_KAARG_1, Building::TYPE_INN_KAARG_2, Building::TYPE_INN_KAARG_3,
        Building::TYPE_INN_DRUID_1, Building::TYPE_INN_DRUID_2, Building::TYPE_INN_DRUID_3,
    };

    if (MapStuff_Instance == nullptr) {
        return;
    }

    g_QuestMap.DeleteGlues();

    for (int32_t i = 0; i < alm->map_buildings.GetSize(); i++) {
        MapBuildingData* bd = alm->map_buildings[i];
        if (bd == nullptr) {
            continue;
        }

        Building* building = nullptr;
        int16_t type_id = bd->type_id;

        if (shop_type_ids.count(type_id) > 0) {
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            // imp_LoadShopData hook (59C66E): create main shop plus 16 per-player custom shop clones.
            building = CreateMultiShops(bd, alm);
#else
            TokenPos pos(bd->x, bd->y, MapStuff_Instance);
            Shop* shop = new Shop(bd->type_id, &pos);
            building = shop;

            for (int32_t j = 0; j < alm->shops.GetSize(); j++) {
                MapShopData* sd = alm->shops[j];
                if (sd->shop_id != bd->building_id) {
                    continue;
                }
                for (int32_t k = 0; k < 4; k++) {
                    shop->gen_params[k].min_cost = sd->min_price[k];
                    shop->gen_params[k].max_cost = sd->max_price[k];
                    shop->gen_params[k].max_same_count = sd->max_same_count[k];
                    shop->gen_params[k].max_count = sd->max_count[k];
                    shop->gen_params[k].flags = sd->flags[k];
                }
                break;
            }
#endif
        } else if (inn_type_ids.count(type_id) > 0) {
            TokenPos pos(bd->x, bd->y, MapStuff_Instance);
            Inn* inn = new Inn(bd->type_id, &pos);
            building = inn;

            for (int32_t j = 0; j < alm->taverns.GetSize(); j++) {
                MapInnData* td = alm->taverns[j];
                if (td->inn_id != bd->building_id) {
                    continue;
                }
                for (int32_t k = 0; k < 4; k++) {
                    inn->delivery_item_id = (td->flags & MapInnData::FLAG_DELIVERY_ITEM) ? td->delivery_item_id : 0;
                    inn->has_kill_all_humans = (td->flags & MapInnData::FLAG_KILL_HUMANS) != 0;
                    inn->has_kill_all_monsters = (td->flags & MapInnData::FLAG_KILL_MONSTERS) != 0;
                    inn->has_kill_all_undead = (td->flags & MapInnData::FLAG_KILL_UNDEAD) != 0;
                    inn->has_raise_dead = (td->flags & MapInnData::FLAG_RAISE_DEAD) != 0;
                }
            }
        } else if (Building::TYPE_SIGNPOST_FIRST <= type_id && type_id <= Building::TYPE_SIGNPOST_LAST) {
            // Pointer
            TokenPos pos(bd->x, bd->y, MapStuff_Instance);
            Pointer* pointer = new Pointer(bd->type_id, &pos, bd->bridge_width, bd->bridge_height);
            building = pointer;

            for (int32_t j = 0; j < alm->pointers.GetSize(); j++) {
                MapPointerData* pd = alm->pointers[j];
                if (pd->building_id != bd->building_id) {
                    continue;
                }
                if (pd->flags != 0) {
                    POSITION pos2 = alm->logic_instances.GetHeadPosition();
                    int32_t script_count = 0;
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                    for (uint32_t k = 0; k < pd->instance_id && pos2 != nullptr; k++) {
                        MapLogicData* logic_data = alm->logic_instances.GetNext(pos2);
                        if (logic_data->type_id < script_action_op::drop_location) {
                            script_count++;
                        }
                    }
                    if (pos2 != nullptr && alm->logic_instances.GetAt(pos2)->type_id < script_action_op::drop_location) {
                        pointer->script_instance_id = script_count;
                    } else {
                        pointer->script_instance_id = -1;
                    }
#else
                    for (int32_t k = 0; k < pd->instance_id; k++) {
                        MapLogicData* logic_data = alm->logic_instances.GetNext(pos2);
                        if (logic_data->type_id < script_action_op::drop_location) {
                            script_count++;
                        }
                    }
                    pointer->script_instance_id = script_count;
#endif
                }
            }
        } else {
            // Default Building
            TokenPos pos(bd->x, bd->y, MapStuff_Instance);
            building = new Building(bd->type_id, &pos, bd->bridge_width, bd->bridge_height);
            if (bd->health == 0) {
                building->hp = bd->health;
            }
        }

        // Common: set owner
        building->pOwner = g_PlayersList->FindByTokenId(bd->player_id);
        if (building->pOwner == nullptr) {
            LogMessage("Warning - Building without owner have been loaded");
        }

        // Set building ID and add to list
        building->TokenID = bd->building_id;
        this->srv_stru->building_list->AddBuilding(building);

        // For Inns, create QuestInnGlue
        if (building->IsKindOf(RUNTIME_CLASS(Inn))) {
            QuestInnGlue* glue = new QuestInnGlue(building->building_id, building->position, g_World, 4);
            g_QuestMap.AddInnGlue(glue);
        }

        // Delete building data and null the array entry
        delete bd;
        alm->map_buildings[i] = nullptr;
    }
}

// 59fc97 (client: 56eb47) - Spawn 'count' random sacks on the map; count=0 defaults to max(10, map_width/4).
void MapLoader::SpawnRandomSacks(int count) {
#ifdef A2TANGAR_HAT
    (void)count;
    return;
#else
    uint8_t x_range = (uint8_t)(MapStuff_Instance->map_width - 20);
    uint8_t y_range = (uint8_t)(MapStuff_Instance->map_height - 20);
    if (count == 0) {
        count = (std::max)(10, MapStuff_Instance->map_width / 4);
    }
    for (int i = 0; i < count; i++) {
        Inventory* inventory = new Inventory();
        for (int n = Random0N(3); n > 0; n--) {
            Item* item = RollRandomItem(10, 500);
            inventory->PutItemIntoBagAtDefault(item);
        }
        uint8_t x = (uint8_t)(Random0N(x_range) + 10);
        uint8_t y = (uint8_t)(Random0N(y_range) + 10);
        int gold = 0;
        if (inventory->items.GetSize() == 0) {
            gold = Random0N(400) + 100;
        }
        TokenPos pos(x, y, MapStuff_Instance);
        g_Server->object_lists->sack_list->DumpInventoryAt(&pos, inventory, gold, 0);
    }
#endif
}

// 59bedb (client: 56ad8b)
void MapLoader::SpawnGroupOutpost(Group* group, MapAlm* alm) {
    if (group->unit_list.GetCount() == 0) {
        return;
    }

    int32_t min_x = 1000;
    int32_t max_x = 0;
    int32_t min_y = 1000;
    int32_t max_y = 0;
    int32_t sum_x = 0;
    int32_t sum_y = 0;
    int32_t count = 0;

    POSITION pos = group->unit_list.GetHeadPosition();
    while (pos != nullptr) {
        Unit* unit = group->unit_list.GetNext(pos);
        uint8_t x = unit->position->GetX();
        uint8_t y = unit->position->GetY();
        min_x = (std::min)(min_x, (int32_t)x);
        max_x = (std::max)(max_x, (int32_t)x);
        min_y = (std::min)(min_y, (int32_t)y);
        max_y = (std::max)(max_y, (int32_t)y);
        sum_x += x;
        sum_y += y;
        count++;
    }

    uint8_t avg_x = (uint8_t)(sum_x / count);
    uint8_t avg_y = (uint8_t)(sum_y / count);
    int32_t spread = (std::max)(max_x - min_x, max_y - min_y);

    TokenPos token_pos(avg_x, avg_y, MapStuff_Instance);
    token_pos.ClampToMap(avg_x, avg_y);

    Outpost* outpost = new Outpost(&token_pos);
    outpost->pOwner = group->owner;
    outpost->group_id = group->group_id;
    outpost->repop_delay = (120 * g_ServerConfig.repop_delay) / 100;
    outpost->repop_countdown = outpost->repop_delay;
    outpost->spread = spread;
    outpost->FillUnits(group);

    for (int32_t i = 0; i < alm->groups.GetSize(); i++) {
        MapGroupData* group_data = alm->groups[i];
        if (group_data->group_id != group->group_id) {
            continue;
        }

        outpost->repop_delay = (group_data->repop_time * g_ServerConfig.repop_delay) / 100;
        outpost->repop_countdown = outpost->repop_delay;

        if ((group_data->flags & MapGroupData::HAS_SCRIPT_INSTANCE) != 0) {
            int32_t script_count = 0;
            POSITION logic_pos = alm->logic_instances.GetHeadPosition();
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            for (uint32_t j = 0; j < group_data->instance_id && logic_pos != nullptr; j++) {
                MapLogicData* logic_data = alm->logic_instances.GetNext(logic_pos);
                if (logic_data->type_id < 0x10002) {
                    script_count++;
                }
            }
            if (logic_pos != nullptr && alm->logic_instances.GetAt(logic_pos)->type_id < 0x10002) {
                outpost->script_id = script_count;
            } else {
                outpost->script_id = -1;
            }
#else
            for (uint32_t j = 0; j < group_data->instance_id; j++) {
                MapLogicData* logic_data = alm->logic_instances.GetNext(logic_pos);
                if (logic_data->type_id < 0x10002) {
                    script_count++;
                }
            }
            outpost->script_id = script_count;
#endif
        } else {
            outpost->script_id = -1;
        }

        outpost->has_quest_kill = (group_data->flags & MapGroupData::HAS_GROUP_KILL) != 0;
        group->has_quest_kill = outpost->has_quest_kill;
        outpost->has_quest_intercept = (group_data->flags & MapGroupData::HAS_GROUP_INTERCEPT) != 0;
        group->has_quest_intercept = outpost->has_quest_intercept;

        if ((group_data->flags & MapGroupData::RANDOM_POSITIONS) == 0) {
            outpost->spread = 0;
        }
    }

    this->srv_stru->building_list->AddBuilding(outpost);
    g_World->PlaceRespawnedGroup(group, 0);

    if (outpost->script_id >= 0) {
        g_World->DoScriptInstID(outpost->script_id);
    }
}

// 59c37a (client: 56b22a)
void MapLoader::SpawnAiGroupOutposts(MapAlm* alm) {
    POSITION player_iter = g_PlayersList->list.GetHeadPosition();
    while (player_iter) {
        Player* player = g_PlayersList->list.GetNext(player_iter);
        if (player->is_ai != 0) {
            POSITION group_iter = player->group_list->groups.GetHeadPosition();
            while (group_iter) {
                Group* group = player->group_list->groups.GetNext(group_iter);
                this->SpawnGroupOutpost(group, alm);
            }
        }
    }
}

// 59c3fb (client: 56b2ab)
void MapLoader::CreatePlayers(MapAlm* alm) {
    for (int32_t i = 1; i <= alm->map_players.GetSize(); i++) {
        MapPlayerData* player_data = alm->map_players[i - 1];
        if (player_data == nullptr) {
            continue;
        }

        Player* player;
        if (g_Server->multiplayer == 0 && i == 1 && g_PlayersList->list.GetCount() == 1) {
            player = g_PlayersList->list.GetHead();
        } else {
            player = new Player();
            player->name = player_data->name;
            player->is_ai = 1;
            player->token_id = player_data->index;
            g_PlayersList->AddPlayer(player);
        }

        player->color_slot = player_data->color + 1;
        player->is_ai = 1;
        if (g_Server->multiplayer == 0 && i == 1) {
            player->is_ai = 0;
        }
        player->quest_ai = (player_data->flags & MapPlayerData::FLAG_QUEST_AI) ? 1 : 0;
    }
}

// 59cd45 (client: 56bbf5)
void MapLoader::CreateUnits(MapAlm* alm) {
    if (MapStuff_Instance == nullptr) {
        return;
    }

    for (int32_t i = 1; i <= alm->units_datas.GetSize(); i++) {
        MapUnitData* unit_data = alm->units_datas[i - 1];
        if (unit_data == nullptr) {
            continue;
        }

        Player* player = g_PlayersList->FindByTokenId(unit_data->player_id);
        if (player == nullptr) {
            CString msg;
            msg.Format("Can't resolve player %d for unit %d.", (int)unit_data->player_id, (int)unit_data->unit_id);
            LogWarning(msg);
            continue;
        }

        if (g_Server->skip_ai_units != 0 && player->is_ai != 0) {
            continue;
        }

        bool is_human = (unit_data->flags1 & MapUnitData::FLAG_IS_HUMAN) != 0;
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
        int32_t monster_idx = g_GameDataRes.FindMonsterByServerId(unit_data->server_id);
        int32_t human_idx = g_GameDataRes.FindHumanByServerId(unit_data->server_id);
        if (is_human && human_idx == 0 && monster_idx != 0) {
            is_human = false;
            CString msg;
            msg.Format("WARNING! Unit %d (server_id=%d) is reset to a monster.", unit_data->unit_id, unit_data->server_id);
            LogMessage(msg);
        } else if (!is_human && monster_idx == 0 && human_idx != 0) {
            is_human = true;
            CString msg;
            msg.Format("WARNING! Unit %d (server_id=%d) is reset to a human.", unit_data->unit_id, unit_data->server_id);
            LogMessage(msg);
        } else if (monster_idx == 0 && human_idx == 0) {
            CString msg;
            msg.Format("Invalid unit %d (server_id=%d) during loading.", unit_data->unit_id, unit_data->server_id);
            LogWarning(msg);
            continue;
        }
#endif

        Unit* unit;
        if (!is_human) {
            int32_t idx = g_GameDataRes.FindMonsterByServerId(unit_data->server_id);
            unit = new Unit(g_GameDataRes.monsters[idx].name);

            if (g_Server->difficulty != DIFFICULTY_NORMAL && g_Server->multiplayer == 0) {
                if (g_Server->difficulty == DIFFICULTY_EASY) { // Easy
                    unit->hp_max *= 0.5;
                    unit->hp = unit->hp_max;
                    unit->ai_state->wimpy >>= 1;
                } else { // Hard
                    unit->hit_values.attack += 50;
                    unit->protections.defense += 50;
                    unit->hp_max *= 1.5;
                    unit->hp = unit->hp_max;
                }
            }
        } else {
            int32_t idx = g_GameDataRes.FindHumanByServerId(unit_data->server_id);
            int32_t is_hero = g_GameDataRes.humans[idx].name.Find("_Hero") > 0 ? 1 : 0;
            unit = new Human(g_GameDataRes.humans[idx].name, is_hero, nullptr);
        }

        unit->quest_kill_mark = (unit_data->flags2 & MapUnitData::FLAG_QUEST_KILL) ? 1 : 0;
        unit->quest_intercept_mark = (unit_data->flags2 & MapUnitData::FLAG_QUEST_INTERCEPT) ? 1 : 0;
        unit->quest_escort_mark = (unit_data->flags2 & MapUnitData::FLAG_QUEST_ESCORT) ? 1 : 0;
        unit->summoned   = (unit_data->flags2 & MapUnitData::FLAG_SUMMONED) ? 1 : 0;

        if (unit->typeId == 0) {
            CString msg;
            msg.Format("Invalid unit %d during loading.", unit_data->unit_id);
            LogWarning(msg);
            delete unit;
            continue;
        }

        unit->RecalcStats();

        if (is_human && (int16_t)unit_data->max_hp != -1 && unit_data->max_hp == unit_data->hp) {
            unit_data->hp = -1;
            unit_data->max_hp = -1;
        }
        if (unit_data->max_hp != -1) {
            unit->hp_max = unit_data->max_hp;
        }
        if (unit_data->hp == -1) {
            unit->hp = unit->hp_max;
        } else {
            unit->hp = unit_data->hp;
        }

        int32_t placed = unit->PlaceOnMap(unit_data->x >> 8, unit_data->y >> 8, 0);
        if (!placed) {
            CString msg;
            msg.Format("Can't place unit %d during loading on the tile(%d, %d).", unit_data->unit_id, unit_data->x >> 8, unit_data->y >> 8);
            LogWarning(msg);
            delete unit;
            continue;
        }

        unit->TokenID = unit_data->unit_id;
        g_ServerUnits->AddTailTokenId(unit);
        unit->pOwner = player;
        player->unit_list->AddTail(unit);

        bool found_group = false;
        POSITION group_iter = player->group_list->groups.GetHeadPosition();
        while (group_iter) {
            Group* grp = player->group_list->groups.GetNext(group_iter);
            if (grp->group_id == unit_data->group_id) {
                grp->AddUnit(unit);
                found_group = true;
                break;
            }
        }
        if (!found_group) {
            Group* new_grp = new Group();
            player->group_list->groups.AddTail(new_grp);
            new_grp->AddUnit(unit);
            new_grp->group_id = unit_data->group_id;
        }
    }
}

// 59d4b8 (client: 56c368)
Unit* MapLoader::GetScenarioScriptPCUnit(CString name) {
    if (g_Server->multiplayer == 0) {
        name = "PC_" + name;

        Player* first_player = g_PlayersList->GetHead();
        for (POSITION pos = first_player->unit_list->unit_list.GetHeadPosition(); pos != nullptr;) {
            Unit* unit = first_player->unit_list->unit_list.GetNext(pos);
            if (unit->monster_info->name.Find(name) == 0) {
                return unit;
            }
        }

        for (POSITION pos = g_ServerUnits->unit_list.GetHeadPosition(); pos != nullptr;) {
            Unit* unit = g_ServerUnits->unit_list.GetNext(pos);
            if (unit->monster_info->name.Find(name) == 0) {
                return unit;
            }
        }
    }
    return nullptr;
}

// 59d664 (client: 56c514)
Unit* MapLoader::GetScenarioScriptHero(uint32_t idx) {
    if (g_Server->multiplayer == 0) {
        Player* first_player = g_PlayersList->GetHead();
        if (first_player->main_unit == nullptr) { // 59d69b: nothing is searched without a main unit
            return nullptr;
        }
        for (POSITION pos = first_player->unit_list->unit_list.GetHeadPosition(); pos != nullptr;) {
            Unit* unit = first_player->unit_list->unit_list.GetNext(pos);
            if (unit->server_id - 21 == idx) {
                return unit;
            }
        }

#ifdef A2SERVER_PATCH
        // A2SERVER_PATCH deviation: examine every unit.
        for (POSITION pos = g_ServerUnits->unit_list.GetHeadPosition(); pos != nullptr;) {
            Unit* unit = g_ServerUnits->unit_list.GetNext(pos);
            if (unit->server_id - 21 == idx) {
                return unit;
            }
        }
#else
        // Retail loop (59d730-59d777): units without a name are not compared, and a named unit
        // that does not match advances the cursor twice, so the unit after it is never examined.
        for (POSITION pos = g_ServerUnits->unit_list.GetHeadPosition(); pos != nullptr;) {
            Unit* unit = g_ServerUnits->unit_list.GetNext(pos);
            if (unit->name.GetLength() != 0) {
                if (unit->server_id - 21 == idx) {
                    return unit;
                }
                g_ServerUnits->unit_list.GetNext(pos);
            }
        }
#endif
    }
    return nullptr;
}

// 59d3c0 (client: 56c270)
Unit* MapLoader::GetScenarioScriptUnit(CMap<int32_t, int32_t, Unit*, Unit*>& umap, uint32_t idx) {
    Unit* result = nullptr;
    if (idx < 10001) {
        result = umap[idx];
    } else if (idx < 11001) {
        result = this->GetScenarioScriptHero(idx - 10001);
    } else {
        static const char* PCUnitNames[] = { "Danath", "Reniesta", "Fergard", "Naira", "Treyrak", "Brian", "Glaen", "Woman" }; //63d5d8
        result = MapLoader::GetScenarioScriptPCUnit(PCUnitNames[idx - 11001]);
    }
    if (!result) {
        CString msg;
        if (idx < 10001) {
            msg.Format("Can\'t resolve unit %d.", idx);
        } else {
            msg.Format("Can\'t resolve hero %d.", idx);
        }

        LogWarning(msg);
    }
    return result;
}

// 59d808 (client: 56c6b8)
Group* MapLoader::GetScenarioScriptGroup(CMap<int32_t, int32_t, Group*, Group*>& gmap, uint32_t idx) {
    Group* g = gmap[idx];
    if (!g) {
        CString msg;
        msg.Format("Can\'t resolve group %d.", idx);
        LogWarning(msg);
    }
    return g;
}

// 59d77f (client: 56c62f)
Player* MapLoader::GetScenarioScriptPlayer(CMap<int32_t, int32_t, Player*, Player*>& pmap, uint32_t idx) {
    Player* p = pmap[idx];
    if (!p) {
        CString msg;
        msg.Format("Can\'t resolve player %d.", idx);
        LogWarning(msg);
    }
    return p;
}

// 59d891 (client: 56c741)
void MapLoader::LoadTriggers(MapAlm* alm, int flag) {
    CMap<int32_t, int32_t, Unit*, Unit*> units_map;
    CMap<int32_t, int32_t, Group*, Group*> groups_map;
    CMap<int32_t, int32_t, Player*, Player*> players_map;
    CMap<int32_t, int32_t, Building*, Building*> buildings_map;

    // Build buildings map
    POSITION building_iter = this->srv_stru->building_list->GetHeadPosition();
    while (building_iter != nullptr) {
        Building* building = this->srv_stru->building_list->GetNext(building_iter);
        buildings_map[building->TokenID] = building;
    }
    
    // Build units maps from two lists
    if (g_ServerUnits) {
        const auto& unit_list = g_ServerUnits->unit_list;
        POSITION unit_iter = unit_list.GetHeadPosition();
        while (unit_iter != nullptr) {
            Unit* unit = unit_list.GetNext(unit_iter);
            units_map[unit->TokenID] = unit;
        }
    }
    if (this->srv_stru->units_list) {
        const auto& unit_list = this->srv_stru->units_list->unit_list;
        POSITION unit_iter = unit_list.GetHeadPosition();
        while (unit_iter != nullptr) {
            Unit* unit = unit_list.GetNext(unit_iter);
            units_map[unit->TokenID] = unit;
        }
    }

    // Build players and groups maps
    POSITION player_iter = g_PlayersList->list.GetHeadPosition();
    while (player_iter != nullptr) {
        Player* player = g_PlayersList->list.GetNext(player_iter);
        players_map[player->token_id] = player;
        
        // Iterate player's groups
        if (player->group_list != nullptr) {
            const auto& group_list = player->group_list->groups;
            POSITION group_iter = group_list.GetHeadPosition();
            while (group_iter != nullptr) {
                Group* group = group_list.GetNext(group_iter);
                groups_map[group->group_id] = group;
                
                if (flag != 0 && g_Server->multiplayer == 0) {
                    if (player->player_id == 1) {
                        g_World->ProcessAnimateDeadGroup(group);
                    } else {
                        g_World->PlaceRespawnedGroup(group, 0);
                    }
                }
            }
        }
        
        // Add player's units to units_map
        if (player->unit_list != nullptr) {
            const auto& unit_list = player->unit_list->unit_list;
            POSITION unit_iter = unit_list.GetHeadPosition();
            while (unit_iter != nullptr) {
                Unit* unit = unit_list.GetNext(unit_iter);
                units_map[unit->TokenID] = unit;
            }
        }
    }

    // Count actions with TypeID < 0x10002
    int32_t instance_count = 0;
    POSITION instance_iter = alm->logic_instances.GetHeadPosition();
    while (instance_iter != nullptr) {
        MapLogicData* inst = alm->logic_instances.GetNext(instance_iter);
        if (inst->type_id < 0x10002) {
            instance_count++;
        }
    }

    CMap<int32_t, int32_t, int32_t, int32_t> instance_idx_map;
    g_World->trigger_actions->SetSize(instance_count, -1);

    instance_iter = alm->logic_instances.GetHeadPosition();
    int action_idx = 0;
    while (instance_iter != nullptr) {
        MapLogicData* action_data = alm->logic_instances.GetNext(instance_iter);

        if (action_data->type_id < script_action_op::drop_location) {
            // The retail release build indexed the array for every instance
            // (including type_id >= 0x10002) and silently read out of bounds
            // once all slots were consumed; take the reference only for the
            // instances that actually use it.
            TriggerAction& action = g_World->trigger_actions->ElementAt(action_idx);
            int has_unit = 0;
            int has_group = 0;
            int has_player = 0;
            int valid = 1;
            int data_idx = 0;

            for (int arg_idx = 0; arg_idx < 10; arg_idx = arg_idx + 1) {
                const uint32_t arg_type = action_data->argument_types[arg_idx];
                uint32_t& arg_value = action_data->argument_values[arg_idx];

                action.ref_kind[arg_idx] = (byte)arg_type;
                if (
                    (arg_value < 8000 || 9999 < arg_value) ||
                    (arg_type != 2 && arg_type != 3 && arg_type != 4)
                ) {
                    switch(arg_type) {
                    case 2: // Group
                        if (!has_group) {
                            action.group = this->GetScenarioScriptGroup(groups_map, arg_value);
                            if (action.group == nullptr) {
                                valid = 0;
                            }
                        } else {
                            action.multi = this->GetScenarioScriptGroup(groups_map, arg_value);
                            if (action.multi == nullptr) {
                                valid = 0;
                            }
                        }

                        if (action.group != nullptr) {
                            action.group->order_state->active = 1;
                        } else if (action.multi != nullptr) {
                            static_cast<Group*>(action.multi)->order_state->active = 1;
                        }
                        has_group = 1;
                        break;

                    case 3: // Player
                        if (!has_player) {
                            action.player = this->GetScenarioScriptPlayer(players_map, arg_value);
                            if (action.player == nullptr) {
                                valid = 0;
                            }
                        } else {
                            action.multi = this->GetScenarioScriptPlayer(players_map, arg_value);
                            if (action.multi == nullptr) {
                                valid = 0;
                            }
                        }
                        has_player = 1;
                        break;
                        
                    case 4: // Unit
                        if (!has_unit) {
                            action.unit = this->GetScenarioScriptUnit(units_map, arg_value);
                            if (action.unit == nullptr) {
                                valid = 0;
                            }
                        } else {
                            action.multi = this->GetScenarioScriptUnit(units_map, arg_value);
                            if (action.multi == nullptr) {
                                valid = 0;
                            }
                        }

                        if (action.multi != nullptr && static_cast<Unit*>(action.multi)->group != nullptr) {
                            static_cast<Unit*>(action.multi)->group->order_state->active = 1;
                        } else if (action.unit != nullptr && action.unit->group != nullptr) {
                            action.unit->group->order_state->active = 1;
                        }

                        has_unit = 1;
                        break;
                        
                    case 8: // Item
                        action.item_id = static_cast<uint16_t>(arg_value + ItemId::SCRIPT_ITEM_OFFSET);
                        break;
                        
                    case 9: // Building
                        action.building = buildings_map[arg_value];
                        if (action.building == nullptr) {
                            CString msg;
                            msg.Format("Can't resolve building %d.", arg_value);
                            LogWarning(msg);
                            valid = 0;
                        }
                        break;
                        
                    default:
                        action.data[data_idx++] = arg_value;
                        break;
                    }
                } else {
                    action.data[arg_idx] = arg_value;
                    if (arg_value < 9000) {
                        action.ref_scope[arg_idx] = 1;
                        arg_value = arg_value - 8000;
                    } else {
                        action.ref_scope[arg_idx] = 2;
                        arg_value = arg_value - 9000;
                    }
                    action.ref_page[arg_idx] = (arg_value / 100);
                    action.ref_index[arg_idx] = (arg_value % 100);
                    action.ref_count++;
                }
            }
            if (valid == 1) {
                instance_idx_map[action_data->index] = action_idx;
                action.type = action_data->type_id;
                action.id = action_idx;
                action_idx++;
            } else {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                action = TriggerAction();
#endif
                CString message;
                message.Format("Failed to create instant %d %s",action_data->index, action_data->name);
                LogMessage(message);
            }
        } else if (action_data->type_id == script_action_op::drop_location) {
            const uint16_t val = (action_data->argument_values[0] & 0xFF) | ((action_data->argument_values[1] & 0xFF) << 8);
            this->drop_locations.Add(val);
        }
    }

    CMap<int32_t, int32_t, int32_t, int32_t> check_idx_map;
    POSITION check_iter = alm->logic_checks.GetHeadPosition();
    int32_t check_idx = 0;

    while (check_iter != nullptr) {
        auto* check_data = alm->logic_checks.GetNext(check_iter);

        check_idx_map[check_data->index] = check_idx;

        TriggerCheck check = TriggerCheck();
        check.type = check_data->type_id;
        check.id = check_idx;
        check.exec_once = check_data->exec_once_flag;
        check.counter = 0;

        if (check.type < trigger_check_op::constant_value) {
            int has_unit = 0;
            int has_group = 0;
            int has_player = 0;
            bool valid = true;
            int data_idx = 0;

            for (int arg_idx = 0; arg_idx < 10; arg_idx = arg_idx + 1) {
                const uint32_t arg_type = check_data->argument_types[arg_idx];
                uint32_t& arg_value = check_data->argument_values[arg_idx];

                check.ref_kind[arg_idx] = static_cast<uint8_t>(arg_type);

                if (
                    arg_value < 8000 || 9999 < arg_value ||
                    (arg_type != 2 && arg_type != 3 && arg_type != 4)
                ) {
                    switch (arg_type) {
                    case 2: // Group
                        if (!has_group) {
                            check.group = this->GetScenarioScriptGroup(groups_map, arg_value);
                            if (check.group == nullptr) {
                                valid = false;
                            }
                        } else {
                            check.multi = this->GetScenarioScriptGroup(groups_map, arg_value);
                            if (check.multi == nullptr) {
                                valid = false;
                            }
                        }

                        if (check.group != nullptr && check.type != trigger_check_op::group_unit_count) {
                            check.group->order_state->active = 1;
                        } else if (check.multi != nullptr && check.type != trigger_check_op::group_unit_count) {
                            static_cast<Group*>(check.multi)->order_state->active = 1;
                        }

                        has_group = 1;
                        break;
                        
                    case 3: // Player
                        if (!has_player) {
                            check.player = this->GetScenarioScriptPlayer(players_map, arg_value);
                            if (check.player == nullptr) {
                                valid = false;
                            }
                        } else {
                            check.multi = this->GetScenarioScriptPlayer(players_map, arg_value);
                            if (check.multi == nullptr) {
                                valid = false;
                            }
                        }
                        has_player = 1;
                        break;
                        
                    case 4: // Unit
                        if (!has_unit) {
                            check.unit = this->GetScenarioScriptUnit(units_map, arg_value);
                            if (check.unit == nullptr) {
                                valid = false;
                            }
                        } else {
                            check.multi = this->GetScenarioScriptUnit(units_map, arg_value);
                            if (check.multi == nullptr) {
                                valid = false;
                            }
                        }
                        
                        if (check.unit != nullptr && check.unit->group != nullptr && check.type != trigger_check_op::group_unit_count) {
                            check.unit->group->order_state->active = 1;
                        } else if (check.multi != nullptr && static_cast<Unit*>(check.multi)->group != nullptr && check.type != trigger_check_op::group_unit_count) {
                            static_cast<Unit*>(check.multi)->group->order_state->active = 1;
                        }

                        has_unit = 1;
                        break;

                    case 8: // Item
                        check.item_id = static_cast<uint16_t>(check_data->argument_values[arg_idx] + ItemId::SCRIPT_ITEM_OFFSET);
                        break;

                    case 9: // Building
                        check.building = buildings_map[arg_value];
                        if (check.building == nullptr) {
                            CString msg;
                            msg.Format("Can't resolve building %d.", arg_value);
                            LogWarning(msg);
                            valid = false;
                        }
                        break;
                        
                    default:
                        check.data[data_idx++] = arg_value;
                        break;
                    }
                } else {
                    check.data[arg_idx] = arg_value;
                    if (arg_value < 9000) {
                        check.ref_scope[arg_idx] = 1;
                        arg_value = arg_value + -8000;
                    } else {
                        check.ref_scope[arg_idx] = 2;
                        arg_value = arg_value + -9000;
                    }
                    check.ref_page[arg_idx] = (byte)(arg_value / 100);
                    check.ref_index[arg_idx] = (byte)(arg_value % 100);
                    check.ref_count++;
                }
            }

            if (valid) {
                g_World->trigger_checks->AddTail(check);
                check_idx++;
            } else {
                check_idx_map[check_data->index] = 0;
                CString msg;
                msg.Format("Failed to create check %d %s", check_data->index, check_data->name);
                LogMessage(msg);
            }
        } else {
            if (check.type == trigger_check_op::constant_value) {
                g_World->trigger_variables[check_idx] = check_data->argument_values[0];
                check_idx++;
            }
        }
    }

    for (int trig_idx = 0; trig_idx < alm->map_logic_triggers.GetSize(); ++trig_idx) {
        auto trigger_data = &alm->map_logic_triggers[trig_idx];
        if (trigger_data->check_ids[0] == 0) {
            continue;
        }

        Trigger trigger = Trigger();

        for (int check_idx = 0; check_idx < 3; check_idx = check_idx + 1) {
            if ((trigger_data->check_ids[check_idx * 2] != 0) && (trigger_data->check_ids[check_idx * 2 + 1] != 0)) {
                int32_t check1_id = check_idx_map[trigger_data->check_ids[check_idx * 2]];
                int32_t check2_id = check_idx_map[trigger_data->check_ids[check_idx * 2 + 1]];

                trigger.once = trigger_data->execute_once;

                Check check = Check();
                check.arg1 = check1_id;
                check.arg2 = check2_id;
                check.compare = trigger_data->check_operators[check_idx];

                POSITION check_iter = g_World->trigger_checks->GetHeadPosition();
                while (check_iter != nullptr) {
                    TriggerCheck& trigger_check = g_World->trigger_checks->GetNext(check_iter);
                    if (trigger_check.id == check1_id) {
                        trigger_check.counter++;
                    }
                    if (trigger_check.id == check2_id) {
                        trigger_check.counter++;
                    }
                }

                trigger.checks->AddTail(check);
            }
        }
        for (int action_idx = 0; action_idx < 4; action_idx = action_idx + 1) {
            if (trigger_data->instance_ids[action_idx] != 0) {
                if (5000 < trigger_data->instance_ids[action_idx]) {
                    CString msg;
                    msg.Format("Reference to suspicsious instant (%d) from pattern %d.", trigger_data->instance_ids[action_idx], trig_idx);
                    LogMessage(msg);
                }
                auto instance_id = instance_idx_map[trigger_data->instance_ids[action_idx]];
                trigger.actions->AddTail(instance_id);
            }
        }
        trigger.trigger_id = trig_idx;

        g_World->triggers->AddTail(trigger);
    }
}

// 59f1be (client: 56e06e)
void MapLoader::LoadSacks(MapAlm* alm) {
    // Build lookup maps
    CMap<int32_t, int32_t, Building*, Building*> buildings_map;
    CMap<int32_t, int32_t, Unit*, Unit*> units_map;
    
    // Build units map
    POSITION unit_iter = g_ServerUnits->unit_list.GetHeadPosition();
    while (unit_iter != nullptr) {
        Unit* unit = g_ServerUnits->unit_list.GetNext(unit_iter);
        units_map[unit->TokenID] = unit;
    }
    if (this->srv_stru->units_list) {
        const auto& unit_list = this->srv_stru->units_list->unit_list;
        POSITION unit_iter = unit_list.GetHeadPosition();
        while (unit_iter != nullptr) {
            Unit* unit = unit_list.GetNext(unit_iter);
            units_map[unit->TokenID] = unit;
        }
    }
    
    // Build buildings map
    POSITION building_iter = this->srv_stru->building_list->GetHeadPosition();
    while (building_iter != nullptr) {
        Building* building = this->srv_stru->building_list->GetNext(building_iter);
        buildings_map[building->TokenID] = building;
    }

    // Process effects (MapEffectData array)
    for (int32_t effect_idx = 0; effect_idx < alm->effects.GetSize(); effect_idx++) {
        MapEffectData* effect_data = alm->effects[effect_idx];

        // Trap.
        if ((effect_data->trap_x != 0 || effect_data->trap_y != 0) && effect_data->values[0] < MapEffectData::KIND_BUILDING_CASTER) {
            uint8_t data[6];
            data[0] = effect_data->type_id;
            data[1] = effect_data->spell_strength;
            data[2] = effect_data->modifiers_data[0].x;
            data[3] = effect_data->modifiers_data[0].y;
            data[4] = effect_data->modifiers_data[1].x;
            data[5] = effect_data->modifiers_data[1].y;

            uint16_t yx = (effect_data->trap_y << 8) | effect_data->trap_x;
            MapStuff_Instance->ApplyTerrainMod(yx, data);
        }

        // Process spellbook entries for units
        if (effect_data->sack == nullptr && (effect_data->values[0] & MapEffectData::KIND_UNIT_SPELLBOOK)) {
            Unit* unit = units_map[effect_data->values[1]];
            if (unit == nullptr) {
                CString msg;
                msg.Format("Can't resolve unit %d for spellbook.", effect_data->values[1]);
                LogMessage(msg);
                continue;
            }

            // Ensure unit has a spellbook
            if (unit->spell_book == nullptr) {
                unit->spell_book = new SpellBook();
                unit->unit_attrs |= Unit::ATTR_HAS_SPELLBOOK;
                if (unit->mp_max != 0) {
                    unit->unit_attrs |= Unit::ATTR_MAGE;
                }
            }

            // Add spell to spellbook
            Spell* spell = new Spell(effect_data->type_id);
            unit->spell_book->SetSpell(effect_data->type_id, spell);
        } else if ((effect_data->trap_x != 0 || effect_data->trap_y != 0) && effect_data->sack == nullptr && (effect_data->values[0] & MapEffectData::KIND_BUILDING_CASTER)) {
            Building* building = buildings_map[effect_data->values[1]];
            if (building == nullptr) {
                CString msg;
                msg.Format("Can't resolve building %d for building - caster", effect_data->values[1]);
                LogMessage(msg);
                continue;
            }

            VirtualCaster* vcaster = new VirtualCaster();
            *vcaster->position = *building->position;
            vcaster->byte_0x3c = static_cast<uint8_t>(effect_data->effect_id);
            vcaster->properties[0] = static_cast<uint8_t>(effect_data->type_id);
            vcaster->properties[1] = static_cast<uint8_t>(effect_data->spell_strength);
            vcaster->properties[2] = static_cast<uint8_t>(effect_data->trap_x);
            vcaster->properties[3] = static_cast<uint8_t>(effect_data->trap_y);
            vcaster->pOwner = building->pOwner;

            this->srv_stru->virtual_casters_list.AddTail(vcaster);
        }
    }
    
    // Process sacks
    for (int32_t sack_idx = 0; sack_idx < alm->sacks.GetSize(); sack_idx++) {
        MapSackData* sack_data = alm->sacks[sack_idx];
        
        Inventory* inventory = nullptr;
        Unit* unit = nullptr;
        
        // Create inventory or resolve unit
        if (sack_data->unit_id == 0) {
            inventory = new Inventory();
        } else {
            unit = units_map[sack_data->unit_id];
        }
        
        // Process items
        for (int32_t item_idx = 0; item_idx < sack_data->item_ids.GetSize(); item_idx++) {
            uint16_t item_id = static_cast<uint16_t>(sack_data->item_ids[item_idx]);
            Item* item = g_GameDataRes.CreateItemById(item_id);
            
            if (item != nullptr) {
                // Get effect data ID for this item
                int32_t effect_id = sack_data->item_effect_ids[item_idx];
                if (effect_id != 0) {
                    MapEffectData* effect_data = alm->effects[effect_id - 1];

                    if (effect_data->trap_x != 0 || effect_data->trap_y != 0 || effect_data->sack == nullptr) {
                        continue;
                    }
                    
                    // Add primary effect
                    if (effect_data->values[0] != 0) {
                        Effect* effect = new Effect();
                        effect->effect_id = effect_data->values[0] + (modifier::damagefire - 1);
                        effect->damage_min = effect_data->values[1];
                        effect->damage_spread = effect_data->values[2];
                        item->_effects.AddTail(effect);
                        item->CalcValue();
                    }
                    
                    // Add secondary effect (spell)
                    if (effect_data->type_id != 0) {
                        Effect* effect = new Effect();
                        if (item->item_type == Item::ItemType::BOOK) {
                            effect->effect_id = modifier::teachspell;
                        } else {
                            effect->effect_id = modifier::castspell;
                        }
                        effect->spell_or_damage = effect_data->type_id;
                        effect->spell_value = effect_data->spell_strength;
                        item->_effects.AddTail(effect);
                        item->CalcValue();
                    }
                    
                    // Add modifier effects
                    for (int32_t i = 0; i < effect_data->modifiers_data.GetSize(); i++) {
                        MapEffectModifier* mod = &effect_data->modifiers_data[i];
                        Effect* effect = new Effect();
                        
                        if (mod->x == modifier::castspell) {
                            effect->effect_id = modifier::damagebonus;
                        } else {
                            effect->effect_id = mod->x;
                        }
                        
                        effect->spell_or_damage = mod->y;
                        effect->spell_value = mod->flags;
                        item->_effects.AddTail(effect);
                        item->CalcValue();
                    }
                }
                
                // Add item to inventory or unit
                if (sack_data->unit_id == 0) {
                    inventory->PutItemIntoBagAtDefault(item);
                } else {
                    uint16_t wielded = sack_data->items_wielded[item_idx];
                    if (wielded == 0) {
                        unit->inventory->PutItemIntoBagAtDefault(item);
                    } else {
                        unit->UseItemOrStash(item);
                    }
                }
            }
        }
        
        // Create sack on map if this is a ground sack
        if (sack_data->unit_id == 0 && inventory != nullptr) {
            TokenPos pos(sack_data->x >> 8, sack_data->y >> 8, MapStuff_Instance);
            this->srv_stru->sack_list->DumpInventoryAt(&pos, inventory, sack_data->gold, 0);
        }
    }
}

// Called when a player enters a map; streams the current game state to them.
// 4ff937 (client: 4faab6) - Mission join: send full world state to connecting player
void Server::SendWorldState(Player* player, int32_t enter_world) {
    // Send existing players' PacketJoin data to the new player.
    g_NetStru1_main.SendExistingPlayers(player);

    // Reconnect check?
    #ifdef A2SERVER_PATCH
    const bool check = false; // WAT: Patch seems to try to check player flags against GMF_CMD_CHAT, but it uses `JMP` and skips the block unconditionally.
    #else
    const bool check = (player->hat_player_id == 0xF6D04773 && player->flags == 4);
    #endif
    if (check) {
        CString player_nick(player->name);

        int pipe_pos = player_nick.Find('|');
        if (pipe_pos != -1) {
            player_nick = player_nick.Mid(pipe_pos + 1);
        }

        Player* found_player = g_PlayersList->FindByName(player_nick);
        if (found_player != nullptr && g_ServerUnits != nullptr) {
            // Transfer any unit from the original player to the re-connecting player.
            POSITION node = g_ServerUnits->unit_list.GetHeadPosition();
            while (node != nullptr) {
                Unit* unit = g_ServerUnits->unit_list.GetNext(node);
                if (unit != nullptr && unit->pOwner == found_player) {
                    this->object_lists->TransferUnitOwnership(unit, player);
                }
            }
        }
    }

    // Arena mode: run the arena entry handler for this player.
    if (g_ServerConfig.gameType == GAME_TYPE_ARENA) {
        this->HandleArenaPlayer(player);
    }

    // Broadcast a PacketJoin for the new player to all existing players.
    {
        PacketJoin* pkt = new PacketJoin(this->current_map_name);
        pkt->id = START_GAME;
        // [pkt+0xA] = Server::map_code. Original stores it as a dword.
        pkt->__as_dword = this->map_code;
        pkt->to_player_id = player->player_id;
        g_NetStru1_main.QueuePacketSend(pkt);
        delete pkt;
    }

    // Require the player to have a main unit.
    if (player->main_unit == nullptr) {
        LogMessage("Client " + player->name + " tries to enter mission without Hero. Return");
        g_NetStru1_main.AnnouncePlayerName("You can't enter mission without Hero", player);
        return;
    }

    // Reset the rejoining flag.
    player->mission_result = mission_result::in_progress;

    // Early-out for some game types.
    if (this->multiplayer != 0 && enter_world != 0) {
        if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE || g_ServerConfig.gameType == GAME_TYPE_ARENA) {
            // Diplomacy and vision-mask setup with the "Self" map player.

            Player* self_player = g_PlayersList->FindByName("Self");
            if (self_player != nullptr) {
                uint16_t self_id = self_player->player_id;
                uint16_t player_id = player->player_id;

                // Copy Self's diplomacy row and column into the joining player's slot (slots 2..15).
                for (int32_t slot = 2; slot <= 15; ++slot) {
#ifdef A2SERVER_PATCH
                    // adm_dip hook (4FFD77): a GM with the AI-ally flag joins
                    // allied with every AI slot (retail copy skipped for it)
                    if ((player->flags & GMF_AI_ALLY) == GMF_AI_ALLY) {
                        g_World->diplomacy.diplomacy[player->player_id][slot] = 2;
                        g_World->diplomacy.diplomacy[slot][player->player_id] = 2;
                        continue;
                    }
#endif
                    g_World->diplomacy.diplomacy[slot][player_id] = g_World->diplomacy.diplomacy[slot][self_id];
                    g_World->diplomacy.diplomacy[player_id][slot] = g_World->diplomacy.diplomacy[self_id][slot];
                }
                // Mark Self as allied with the new player.
                g_World->diplomacy.diplomacy[self_id][player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);

                // Walk all non-AI players and update alliance / vision masks.
                for (POSITION node = g_PlayersList->list.GetHeadPosition(); node != nullptr;) {
                    Player* p = g_PlayersList->list.GetNext(node);
                    auto p_id = p->player_id;
                    if (p->is_ai != 0 || p_id == player_id) {
                        continue;
                    }

                    // Co-op: clear mutual alliance bytes before applying any defaults.
                    if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE) {
                        g_World->diplomacy.diplomacy[p_id][player_id] = 0;
                        g_World->diplomacy.diplomacy[player_id][p_id] = 0;
                    }

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                    // new_player_diplomacy hook (4FFEA6): apply the per-player
                    // default diplomacy (both directions) and the GM players-ally
                    // override, then sync vision_sharing_mask with DIPLO_VISION_SHARE.
                    {
                        settings::PlayerSettings* ps = settings::Find((const char*)player->name);
                        if (ps != nullptr && ps->default_diplomacy != 0) {
                            g_World->diplomacy.diplomacy[player->player_id][p_id] = ps->default_diplomacy;
                        }
                        settings::PlayerSettings* ps2 = settings::Find((const char*)p->name);
                        if (ps2 != nullptr && ps2->default_diplomacy != 0) {
                            g_World->diplomacy.diplomacy[p_id][player->player_id] = ps2->default_diplomacy;
                        }
                        auto gm_ally = [](Player* pl) { return (pl->flags & GMF_ANY) == GMF_ANY && (pl->flags & GMF_PLAYERS_ALLY) == GMF_PLAYERS_ALLY; };
                        if (gm_ally(player) || gm_ally(p)) {
                            g_World->diplomacy.diplomacy[player->player_id][p_id] = (g_World->diplomacy.diplomacy[player->player_id][p_id] & ~DIPLO_WAR) | DIPLO_ALLIANCE;
                            g_World->diplomacy.diplomacy[p_id][player->player_id] = (g_World->diplomacy.diplomacy[p_id][player->player_id] & ~DIPLO_WAR) | DIPLO_ALLIANCE;
                        }
                    }

                    if (g_World->diplomacy.diplomacy[player_id][p_id] & DIPLO_VISION_SHARE) {
                        player->vision_sharing_mask |= p->vision_sharing_id;
                    } else {
                        player->vision_sharing_mask &= ~p->vision_sharing_id;
                    }
                    if (g_World->diplomacy.diplomacy[p_id][player_id] & DIPLO_VISION_SHARE) {
                        p->vision_sharing_mask |= player->vision_sharing_id;
                    } else {
                        p->vision_sharing_mask &= ~player->vision_sharing_id;
                    }
#else
                    // Clear each player's vision bits for the other.
                    player->vision_sharing_mask &= ~p->vision_sharing_id;
                    p->vision_sharing_mask &= ~player->vision_sharing_id;
#endif
                }
            }
        }
    }

    // Softcore (GAME_TYPE_TEAMPLAY) team-alliance setup.
    if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
        Player* red  = g_PlayersList->FindByName("Red");
        Player* blue = g_PlayersList->FindByName("Blue");

        if (red != nullptr && blue != nullptr) {
            uint16_t red_id = red->player_id;
            uint16_t blue_id = blue->player_id;
            uint16_t my_id = player->player_id;

            if (player->team == 0) {
                // Allied with Red (0x12), hostile to Blue (1).
                g_World->diplomacy.diplomacy[red_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_World->diplomacy.diplomacy[my_id][red_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_World->diplomacy.diplomacy[blue_id][my_id] = DIPLO_WAR;
                g_World->diplomacy.diplomacy[my_id][blue_id] = DIPLO_WAR;

                // Share vision with Red, clear from Blue.
                player->vision_sharing_mask |= red->vision_sharing_id;
                red->vision_sharing_mask |= player->vision_sharing_id;
                player->vision_sharing_mask &= ~blue->vision_sharing_id;
                blue->vision_sharing_mask &= ~player->vision_sharing_id;
            } else {
                // Allied with Blue (0x12), hostile to Red (1).
                g_World->diplomacy.diplomacy[blue_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_World->diplomacy.diplomacy[my_id][blue_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_World->diplomacy.diplomacy[red_id][my_id] = DIPLO_WAR;
                g_World->diplomacy.diplomacy[my_id][red_id] = DIPLO_WAR;

                // Share vision with Blue, clear from Red.
                player->vision_sharing_mask |= blue->vision_sharing_id;
                blue->vision_sharing_mask |= player->vision_sharing_id;

                player->vision_sharing_mask &= ~red->vision_sharing_id;
                red->vision_sharing_mask &= ~player->vision_sharing_id;
            }
        }
    }

    // Send updated terrain/diplomacy state to every non-AI player.
    for (POSITION node = g_PlayersList->list.GetHeadPosition(); node != nullptr;) {
        Player* p = g_PlayersList->list.GetNext(node);
        if (p != nullptr && p->is_ai == 0) {
            g_NetStru1_main.SendVisibilityState(p);
        }
    }

    // If `enter_world` is set and field_0x41 is not yet set, put the unit on the map (EnsurePlayerGroup).
    if (enter_world != 0 && player->is_in_world == 0) {
        this->EnsurePlayerGroup(player);
    }

    // Mark the player as fully active and refresh world / map state.
    player->is_in_world = 1;
    player->is_active = 1;
    g_World->IncrementJoinedCount(); // increment some counter (number of joined players?).
    MapStuff_Instance->scan_presence_grid.RebuildPresenceGrid();  // refresh scan grid

    // Clear vision mask bits for this player across every unit list.
    // Three separate lists are processed:
    //   a) The global pending unit list (g_ServerUnits).
    //   b) srv_stru1->sack_list --- clears Token::field_x18 word bits (ClearSentToMask).
    //   c) srv_stru1->units_list.
    // Then for each player in g_PlayersList, also clear their per-player unit list.
    g_ServerUnits->ClearSentToMask(player);

    this->object_lists->sack_list->ClearSentToMask(player);
    this->object_lists->units_list->ClearSentToMask(player);

    // Per-player unit lists.
    for (POSITION node = g_PlayersList->list.GetHeadPosition(); node != nullptr;) {
        Player* p = g_PlayersList->list.GetNext(node);
        if (p != nullptr) {
            p->unit_list->ClearSentToMask(player);
        }
    }

    // Send player's main unit's position.
    if (player->main_unit) {
        Packet2Dwords& inf = Packet2Dwords::Inst;
        inf.id = VIEW_POSITION;
        inf.to_player_id = player->player_id;
        inf.param1 = player->main_unit->position->GetX() & 0xFF;
        inf.param2 = player->main_unit->position->GetY() & 0xFF;

        g_NetStru1_main.QueuePacketSend(&inf);

        // Send all data for the main unit.
        g_NetStru1_main.SendUnitUpdate(player->main_unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    }

    // Stream remaining server state to the joining player.
    g_NetStru1_main.SendPendingUnits(player);          // send units from g_ServerUnits
    g_NetStru1_main.SendServerState(player);          // send server state
    g_NetStru1_main.SendKillStats(0, player);       // send kill stats
    g_NetStru1_main.SendUnitVisibility(player->main_unit, 0, nullptr); // hero visibility packet

    // Send any active area effects to the player.
    if (this->object_lists->effects_list != nullptr) {
        CList<SpellEffect*>& effect_list = this->object_lists->effects_list->list;
        for (POSITION node = effect_list.GetHeadPosition(); node != nullptr; ) {
            SpellEffect* effect = effect_list.GetNext(node);
            if (effect == nullptr) {
                continue;
            }

            // Check runtime class: is this an AreaEffect?
            if (!effect->IsKindOf(RUNTIME_CLASS(AreaEffect))) {
                continue;
            }
            AreaEffect* ae = reinterpret_cast<AreaEffect*>(effect);
            if (ae->zone_active != 0) {
                g_NetStru1_main.SendAreaEffect(ae, 1);
            }
        }
    }

    if (g_Server->multiplayer != 0) {
        g_NetStru1_main.SendPlayerQuests(&g_QuestMap, player, 0);
    }

    // Encode and send the full map-terrain packet to the player.
    {
        // Set up terrain packet header.
        PacketTerrain& pkt = PacketTerrain::Inst;
        pkt.id = TERRAIN_DATA;
        pkt.to_player_id = player->player_id;

        CWordArray encode_list;
        MapStuff_Instance->EncodeTerrain(&encode_list);

        int32_t count = encode_list.GetSize();
        uint16_t* src_ptr = encode_list.GetData();
        std::memcpy(&pkt.buf, src_ptr, count * 2);
        pkt.count = count;

        g_NetStru1_main.QueuePacketSend(&pkt);
    }

    // Finalise the player's session state.
    player->AddMoney(0, 1);                // notify mission entry
    g_NetStru1_main.SendBarePacket(MISSION_ENTERED, player); // send "mission entered" event
    this->UpdateHatAnnounce();                      // server-state refresh
}


// 4ff439 (client: none)
void Server::AssignPlayerSlot(Player* player, int32_t slot_data) {
    if (player->main_unit == nullptr) {
        return;
    }

    int slot = EnterGameParams(static_cast<uint32_t>(slot_data)).color_slot;
    player->drop_deadline_tick16 = 0;
    player->is_logged_in = 1;

    auto main_unit = player->main_unit;
    int phased_in = ((main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) ? 1 : 0;
    if (slot == 0 && phased_in != 0) {
        // Vanilla only scans for a free slot when slot_data gave none and the unit is phased in.
        for (slot = 1; slot < 0x10; slot++) {
            bool found = false;
            POSITION node = g_PlayersList->list.GetHeadPosition();
            while (node != nullptr) {
                Player* candidate = g_PlayersList->list.GetNext(node);
                if (candidate != nullptr) {
                    if (candidate->color_slot == static_cast<uint8_t>(slot) && candidate->is_ai == 0) {
                        found = true;
                        break;
                    }
                }
            }

            if (!found) {
                break;
            }
        }
    }

    if (slot != 0) {
        player->color_slot = static_cast<uint8_t>(slot);
    }

    PacketJoin& packet = PacketJoin::Inst;
    POSITION node = g_PlayersList->list.GetHeadPosition();
    while (node != nullptr) {
        Player* target = g_PlayersList->list.GetNext(node);
        if (target != nullptr) {
            if (target->is_ai == 0 && target->is_logged_in != 0) {
                bool should_send = true;
                if (target != player) {
                    #ifdef A2SERVER_PATCH
                    const bool condition = (player->flags & GMF_INVISIBLE) == GMF_INVISIBLE;
                    #else
                    const bool condition = player->hat_player_id == 0xF6D04773 && player->flags == 4;
                    #endif

                    if (condition) {
                        should_send = false;
                    }
                }

                if (should_send) {
                    std::strcpy(packet.name, (LPCTSTR)player->name);
                    packet.id = PLAYER_INFO;
                    packet.player_id = player->player_id;
                    packet.token_id = player->token_id;
                    packet.color = player->color_slot - 1;
                    packet.flags = 0;

                    if (phased_in != 0) {
                        packet.flags |= 2;
                    }
                    
                    if (player->is_ai != 0) {
                        packet.flags |= 1;
                    }
                    
                    packet.to_player_id = target->player_id;

                    g_NetStru1_main.QueuePacketSend(&packet);

                    int msg_type = (phased_in != 0) ? 3 : 4;
                    g_NetStru1_main.SendTeamNotify(msg_type, player->player_id, target);
                }
            }
        }
    }

#ifdef A2SERVER_PATCH
    // imp_LogIP hook (4FF783): include the client address in the join log
    NetClientPeer* join_client = g_NetStru1_main.GetClientByPlayerID(player->player_id);
    LogMessage("Player " + player->name + " has joined the game (from: "
               + CString(join_client != nullptr ? (const char*)join_client->buf : "n/a") + ")");
#else
    LogMessage("Player " + player->name + " has joined the game");
#endif

    player->AddMoney(0, 1);

    if (this->has_world_state != 0) {
        g_NetStru1_main.SendBarePacket(ENTER_BUILDING, player);
    }

    g_NetStru1_main.SendTickPacket(nullptr);
    if (this->send_full_state != 0) {
        g_NetStru1_main.SendAllData();
    }
}

// JoinPlayer --- validate and process a player join request.
// Returns: 0=success, 1=server full, 2=duplicate name, 3=banned name,
//          4=name too short, 5=invalid char data, 6=too strong, 7=too weak,
//          8=team play started, 9=shutdown initiated.
// Calling convention: __thiscall (ecx=this=Server*), args are stdcall-pushed.
// `name` / `login` are CStrings passed by value (caller owns them; function may assign into them).
// 4fc644 (client: none)
int Server::JoinPlayer(uint32_t pkt_word0, uint32_t pkt_word1,
                       CString name,          // player display name (in/out)
                       CString login,         // player login credential
                       void* Block,           // raw network packet (heap-allocated, ownership transferred here)
                       int32_t block_size,
                       int32_t team_id) {
    Player* player = nullptr;

    #ifdef A2SERVER_PATCH
    const int max_players = g_ServerConfig.max_players;
    #else
    const int max_players = 16;
    #endif

    // 1. Server full?
    if (g_PlayersList->CountHumanPlayers() >= max_players) {
        LogMessage("Player " + name + " login " + login + " has been rejected (Server full)");

        // Original also checks `if (player != 0) {delete player}`, but player is always null at this point, so we skip that.

        if (Block != nullptr) {
            delete[] Block;
        }
        return 1;
    }

    // 2. Team play already started?
    if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY && g_PlayersList->AreTeamsStarted()) {
        LogMessage("Player " + name + " login " + login + " has been rejected (Team play already started)");
        if (Block != nullptr) {
            delete[] Block;
        }
        return 8;
    }

    // 3. Shutdown initiated?
    if (g_ShutdownIn < 0x7FFFFFFF || this->game_started != 0) {
        LogMessage("Player " + name + " login " + login + " has been rejected (Shutdown initiated)");
        if (Block != nullptr) {
            delete[] Block;
        }
        return 9;
    }

    // 4. Duplicate name check
    for (POSITION node = g_PlayersList->list.GetHeadPosition(); node != nullptr;) {
        Player* existing = g_PlayersList->list.GetNext(node);

        if (existing && std::strcmp(name, existing->name) == 0) {
            LogMessage("Player " + name + " login " + login + " has been rejected (Duplicated name)");
            if (Block != nullptr) {
                delete[] Block;
            }
            return 2;
        }
    }

    // 5. Split nickname and clan.
    CString nickname(name);
    CString clan;

    int pipe_pos = nickname.Find('|');
    if (pipe_pos != -1) {
        clan = nickname.Mid(pipe_pos + 1);
        nickname = nickname.Left(pipe_pos);
    }

    // 6. Banned name check
    for (int i = 0; i < g_ServerConfig.banned_names.GetSize(); ++i) {
        if (std::strcmp(nickname, g_ServerConfig.banned_names[i]) == 0) {
            LogMessage("Player " + name + " login " + login + " has been rejected (Banned name)");
            if (Block != nullptr) {
                delete[] Block;
            }
            return 3;
        }
    }

    // 7. Name starts with space -> banned
    if (nickname[0] == ' ') {
        LogMessage("Player " + name + " login " + login + " has been rejected (Banned name)");
        if (Block != nullptr) {
            delete[] Block;
        }
        return 3;
    }

    // --- 8. Name too short ---
    if (nickname.GetLength() <= 2) {
        LogMessage("Player " + name + " login " + login + " has been rejected (varName too short)");
        if (Block != nullptr) {
            delete[] Block;
        }
        return 4;
    }

    player = new Player();

    Human* unit = nullptr;

    // Process network packet.
    // TODO: create the Block struct as a real struct.
    if (*reinterpret_cast<uint32_t*>(Block) != 0xFFDDAA11u) {
        // Normal packet path
        unit = this->LoadCharacter(Block, block_size, player);
        Block = nullptr;
    } else {
        // Magic packet 0xFFDDAA11
        uint8_t* pkt = reinterpret_cast<uint8_t*>(Block);
        unit = this->CreatePlayerCharacter(player, pkt[5], pkt[6], pkt[7], pkt[8], pkt[9], pkt[10]);

        // Copy 8 bytes from Block+0xC into player+0x10 (token_id / hat_player_id area)
        std::memcpy(&player->hat_player_id, pkt + 0x0C, 8);

        player->name = name;

        #ifdef A2TANGAR_HAT
        player->money = 0;
        #else
        player->money = 1000;
        #endif

        delete[] Block;
        Block = nullptr;
    }

    // Invalid character data?
    if (unit == nullptr) {
        LogMessage("Player " + name + " login " + login + " has been rejected (Invalid character data)");
        if (player != nullptr) {
            delete player;
            player = nullptr;
        }
        if (Block != nullptr) {
            delete[] Block;
        }
        return 5;
    }

#ifdef A2SERVER_PATCH
    // imp_MapClosed (4FE2D0): full GMs bypass SVF_CLOSED and map-level range checks;
    // non-GMs are rejected when SVF_CLOSED is set.
    if ((player->flags & GMF_ANY) != GMF_ANY) {
        if ((Config::ServerFlags & SVF_CLOSED) != 0) {
            Printf("Player %s login %s has been rejected (Map closed)", (const char*)name, (const char*)login);
            if (player != nullptr) {
                delete player;
                player = nullptr;
            }
            if (Block != nullptr) {
                delete[] Block;
            }
            return 1;
        }

        // Map level range checks:
        // - test_if_valid_injection (4FE2ED): only enforces "Too strong for this map"
        //   when SVF_SOFTCORE is set (normal/hardcore allows entering lower-tier maps).
        // - allow_low_skill_enter_high_tier_maps (4FE632): skips "Too weak for this map".
        if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE && g_ServerConfig.map_range_check != 0) {
            if ((Config::ServerFlags & SVF_SOFTCORE) != 0 && this->MapLevel < player->min_server_level) {
                LogMessage("Player " + name + " login " + login + " has been rejected (Too strong for this map)");
                if (player != nullptr) {
                    delete player;
                    player = nullptr;
                }
                if (Block != nullptr) {
                    delete[] Block;
                }
                return 6;
            }
        }
    }
#else
    // Map level range checks.
    if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE && g_ServerConfig.map_range_check != 0) {
        if (this->MapLevel < player->min_server_level) {
            LogMessage("Player " + name + " login " + login + " has been rejected (Too strong for this map)");
            if (player != nullptr) {
                delete player;
                player = nullptr;
            }
            if (Block != nullptr) {
                delete[] Block;
            }
            return 6;
        }

        if (this->MapLevel > player->max_server_level) {
            LogMessage("Player " + name + " login " + login + " has been rejected (Too weak for this map)");
            if (player != nullptr) {
                delete player;
                player = nullptr;
            }
            if (Block != nullptr) {
                delete[] Block;
            }
            return 7;
        }
    }
#endif

    // Normalize the player's stored name (var_34 / var_14 split).
    // Re-read name from the character data (player->name at +0x18, which was set by packet processing)
    CString var_34(player->name);
    CString var_14;

    int pipe_pos2 = var_34.Find('|');
    if (pipe_pos2 != -1) {
        var_14 = var_34.Mid(pipe_pos2 + 1);
        var_34 = var_34.Left(pipe_pos2);
    }

    // Replace leading space with '-'.
    if (var_34[0] == ' ') {
        var_34.SetAt(0, '-');
    }

    // Pad to at least length 3 with '-'.
    while (var_34.GetLength() < 3) {
        var_34 += '-';
    }

    // Rebuild name: if var_38 is non-empty, include suffix; otherwise just var_34.
    if (clan.GetLength() != 0) {
        name = var_34 + '|' + clan;
    } else {
        name = var_34;
    }

    // Set player fields.
    player->main_unit = unit;
    player->login = login;
    player->hat_char_id1 = pkt_word0;
    player->hat_char_id2 = pkt_word1;
    player->name = name;
    unit->name = name;
    player->is_ai = 0;
    player->drop_deadline_tick16 = this->tick16 + 300;
    player->is_logged_in = 0;

    // Team game flags.
    if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
        player->team_ready = 0;
        player->team = (team_id == 1) ? 1 : 0;
    }

    // Add player to global list.
    g_PlayersList->AddPlayer(player);

    // Notify existing players (send join packets).
    this->SaveCharacter(unit);

    // Clear state fields.
    player->building_entered_from_yx = 0;
    player->mission_result = mission_result::in_progress;

    // Initialize diplomacy. Without a "Self" player the binary skips everything up to the
    // group setup (4fec02 JZ 4fefe8).
    Player* self = g_PlayersList->FindByName("Self");
    if (self != nullptr) {
        int16_t partner_id = (int16_t)self->player_id;
        int16_t my_id      = (int16_t)player->player_id;

        for (int i = 2; i <= 15; ++i) {
            uint8_t val1 = g_World->diplomacy.diplomacy[i][partner_id];
            g_World->diplomacy.diplomacy[i][my_id] = val1;

            uint8_t val2 = g_World->diplomacy.diplomacy[partner_id][i];
            g_World->diplomacy.diplomacy[my_id][i] = val2;
        }

        g_World->diplomacy.diplomacy[partner_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);

        // Set team pairing bytes and vision masks.
        for (POSITION node = g_PlayersList->list.GetHeadPosition(); node != nullptr;) {
            Player* other = g_PlayersList->list.GetNext(node);

            if (other != nullptr && other->is_ai == 0 && player->player_id != other->player_id) {
                int16_t other_id = other->player_id;
                int16_t my_id = player->player_id;

                switch (g_ServerConfig.gameType) {
                case GAME_TYPE_COOPERATIVE:
                    // Friendly: clear team slot bytes, remove from each other's vision mask
                    g_World->diplomacy.diplomacy[other_id][my_id] = 0;
                    g_World->diplomacy.diplomacy[my_id][other_id] = 0;
                    other->vision_sharing_mask &= (uint16_t)(~player->vision_sharing_id);
                    player->vision_sharing_mask &= (uint16_t)(~other->vision_sharing_id);
                    break;
                case GAME_TYPE_DEATHMATCH:
                case GAME_TYPE_ARENA:
                    // Deathmatch/arena: mark as enemy (1)
                    g_World->diplomacy.diplomacy[other_id][my_id] = DIPLO_WAR;
                    g_World->diplomacy.diplomacy[my_id][other_id] = DIPLO_WAR;
                    other->vision_sharing_mask &= (uint16_t)(~player->vision_sharing_id);
                    player->vision_sharing_mask &= (uint16_t)(~other->vision_sharing_id);
                    break;
                case GAME_TYPE_TEAMPLAY:
                    // Team play
                    if (player->team == other->team) {
                        // Same team: mark 0x12 (teammate), share vision
                        g_World->diplomacy.diplomacy[other_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        g_World->diplomacy.diplomacy[my_id][other_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        player->vision_sharing_mask |= other->vision_sharing_id;
                        other->vision_sharing_mask |= player->vision_sharing_id;
                    } else {
                        // Different team: mark 1 (enemy), clear vision
                        g_World->diplomacy.diplomacy[other_id][my_id] = DIPLO_WAR;
                        g_World->diplomacy.diplomacy[my_id][other_id] = DIPLO_WAR;
                        other->vision_sharing_mask &= (uint16_t)(~player->vision_sharing_id);
                        player->vision_sharing_mask &= (uint16_t)(~other->vision_sharing_id);
                    }
                    break;
                default:
                    break;
                }
            }
        }
    }

    // Player group setup.
    this->EnsurePlayerGroup(player);

    // Mark player as active.
    player->is_in_world = 1;
    player->is_active = 1;

    // Increment World::joined_count
    g_World->IncrementJoinedCount();

    // Notify TerrainMap section
    MapStuff_Instance->scan_presence_grid.RebuildPresenceGrid();

    // Add character unit to map.
    MapStuff_Instance->AddUnitToMap(player->main_unit);

    // Set unit_attrs |= ATTR_PHASED_OUT.
    player->main_unit->unit_attrs |= Unit::ATTR_PHASED_OUT;

    // Remove player->main_unit from g_ServerUnits->unit_list.
    {
        CList<Unit*>& lst = g_ServerUnits->unit_list;
        Unit* target = player->main_unit;

        // Find the node whose data == target
        POSITION pos = g_ServerUnits->unit_list.Find(target);
        if (pos != nullptr) {
            g_ServerUnits->unit_list.RemoveAt(pos);
        }
    }

    // Co-op mode: set starting enchantments.
    if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE) {
        uint32_t& enchantments = player->main_unit->enchantments;
        enchantments |= (1u << spell::shield);
        enchantments |= (1u << spell::invisibility);
        enchantments |= (1u << spell::protection_from_fire);
        enchantments |= (1u << spell::protection_from_water);
        enchantments |= (1u << spell::protection_from_air);
        enchantments |= (1u << spell::protection_from_earth);
    }

    // Arena mode: name/stat lookup.
    if (g_ServerConfig.gameType == GAME_TYPE_ARENA) {
        this->GetArenaFrags(&player->name, &player->frags);
        this->AddArenaFrags(&player->name, 0);
    }

    // Server state update.
    this->UpdateHatAnnounce();

#ifdef A2SERVER_PATCH
    // imp_PIadd hook (4FF418): track the joined player in the Tangar
    // per-player info (mute state etc.)
    PI_Create(player);
#endif

    return 0;
}

// 4f94c0 (client: none)
void Server::SignalGameStart(int32_t start_kind) {
#ifdef A2SERVER_PATCH
    // SRV_EX.xck (4F94E5): save and kick all connected human players instead of sending GAME_START.
    LogMessage("Server::SignalGameStart\n");
    if ((g_ServerConfig.gameType == GAME_TYPE_DEATHMATCH) || (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY)) {
        g_NetStru1_main.SendTeamState(0);
    }
    int32_t was_started = this->game_started;
    this->game_started = 1;
    if (was_started == 0) {
        TangarKickAll(nullptr, false);
    }
#else
    LogMessage("Server::SignalGameStart\n");
    if ((g_ServerConfig.gameType == GAME_TYPE_DEATHMATCH) || (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY)) {
        g_NetStru1_main.SendTeamState(0);
    }
    g_NetStru1_main.SendInfoPacket(GAME_START, start_kind, 0, nullptr);
    this->game_started = 1;
#endif
}


// 4f6fc9 (client: 4f8107)
ServerConfig::ServerConfig() {
    this->game_speed = 4;
    this->repop_delay = 100;
    this->protocol = 2;
    this->current_map_index = 0;
    this->chat_range = 0x100;
    this->shout_delay = 0x78;
    this->save_is_server = 1;
    this->max_players = 0x10;
    this->server_name = "unnamed server";
    this->login_timeout = 0x3c;
    this->reconnect_delay = 1;
    this->gameType = GAME_TYPE_COOPERATIVE;
    this->frag_limit = 0x7fffffff;
    this->map_range_check = 1;
    this->shutdown_delay = 5;
    this->always_load_sacks = 0;
    this->arena_time_limit = 0x7fffffff;
    this->treasure_probability = 100;
}

// Create (or revive) the hero for a player who is joining via the magic-packet path.
// 500907  client 4fb265
// 500907 (client: 4fb265)
Human* Server::CreatePlayerCharacter(Player* player, uint8_t body, uint8_t reaction, uint8_t mind, uint8_t spirit, uint8_t main_skill, uint8_t character_class) {
    // Does player already have the main unit (reconnect / rejoin)?
    if (player->main_unit != nullptr) {
        Human* unit = player->main_unit;
        if (unit->decay > Unit::DECAY_ALIVE) {
            unit->ReviveWithPenalty();           // reinitialize stats from class template
            unit->hp = unit->hp_max;
            unit->mp = unit->mp_max;
            player->unit_list->AddTail(unit);
            if (unit->group == nullptr) {
                Group* grp = new Group();
                player->group_list->groups.AddTail(grp);
                grp->AddUnit(unit);
            }
        }
        return player->main_unit;
    }

    // Create a new character.
    // Build file extension: ".f5" (default), or ".f"/".m" + (class & 0x3F)
    CharacterClassCode cls(character_class);
    CString filename;
    if (cls.raw == 0) {
        filename = ".f5";
    } else {
        #ifdef A2SERVER_PATCH
        cls = FilterAllowedCharacterPicture(cls.raw);
        #endif
        const char* ext = cls.is_female ? ".f" : ".m";
        filename.Format("%s%u", ext, static_cast<unsigned>(cls.portrait_index));
    }

    // Pick "Start_XX" prefix: bit6 = is_mage, bit7 = is_female
    bool is_mage   = cls.is_mage != 0;
    bool is_female = cls.is_female != 0;
    const char* prefix = (!is_mage && !is_female) ? "Start_MF"
                       : (!is_mage &&  is_female) ? "Start_FF"
                       : ( is_mage && !is_female) ? "Start_MM"
                       :                            "Start_FM";

    Human* unit = new Human(CString(prefix) + filename, 1, nullptr);

#ifdef A2TANGAR_HAT
    // skip_new_character_stats hook (501049 -> 50100B): accept stats from the hat.
    unit->body     = body;
    unit->reaction = reaction;
    unit->mind     = mind;
    unit->spirit   = spirit;
#else
    // Validate stat budget: sum of point costs must not exceed 140
    int32_t budget = 140 - StatLevelPoints(body) - StatLevelPoints(reaction) - StatLevelPoints(mind) - StatLevelPoints(spirit);
    bool stats_valid = (budget >= 0);

#ifdef A2SERVER_PATCH
    if (body < 15 || body > 43 || reaction < 15 || reaction > 43 || mind < 15 || mind > 43 || spirit < 15 || spirit > 43) {
        stats_valid = false;
    }
#endif

    if (stats_valid) {
        unit->body     = body;
        unit->reaction = reaction;
        unit->mind     = mind;
        unit->spirit   = spirit;
    } else {
        unit->body = unit->reaction = unit->mind = unit->spirit = 25;
    }
#endif

    // Configure skills, then trigger stat-recalc `RecalcStats()`.
    #ifdef A2SERVER_PATCH
    if (main_skill < 1 || main_skill > 4) {
        main_skill = 1;
    }
    #endif

    int32_t main_skill_level = 20;
    #ifdef A2TANGAR_HAT
    main_skill_level = 0;
    #endif
    unit->InitCreationSkills(main_skill, main_skill_level);
    unit->RecalcStats();

    unit->hp = unit->hp_max;
    unit->mp = unit->mp_max;
    unit->name = player->name;
    unit->building_id = BldIdSet_AllocBit() & 0xFFFF;
    unit->pOwner = player;
    player->unit_list->AddTail(unit);

    // Create a group and place the unit in it
    Group* grp = new Group();
    player->group_list->groups.AddTail(grp);
    grp->AddUnit(unit);

    // Place the unit on the map at tile (8, 12)
    if (MapStuff_Instance != nullptr) {
        new (unit->position) TokenPos(8, 12, MapStuff_Instance);
    }

    player->main_unit = unit;
    if (this->multiplayer == 0) {
        unit->server_id = 21;
    }

    // Copy the player's vision-sharing ID into unit.
    unit->seen_by_mask = player->vision_sharing_id;

#ifdef A2CLIENT
    g_NetStru1_main.SendUnitUpdate(unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
#else
    player->min_server_level = 1;
    player->max_server_level = 1;
#endif
    return unit;
}

// Loads a `Human` unit from a saved character packet.
// 4ef4e7 (client: 4f346b) - Load character from saved packet.
Human* Server::LoadCharacter(void* data, int32_t size, Player* player) {
    CMemFile file(static_cast<uint8_t*>(data), size, 0);

    FileSectionBasicInfo* basic_info = nullptr;
    FileSectionStats* stats = nullptr;
    uint8_t* kill_stats = nullptr;
    PacketUnitStateVec* equipment = nullptr;
    PacketUnitStateVec* inventory = nullptr;
    uint8_t* section_40a = nullptr;
    uint32_t size_40a = 0;

    int32_t parse_ok = ParsePlayerFile(&file, &basic_info, &stats, &kill_stats, &equipment, &inventory, &section_40a, &size_40a);
    free(file.Detach());

    if (!parse_ok || basic_info == nullptr || stats == nullptr || equipment == nullptr) {
        return nullptr;
    }

    Human* unit = nullptr;
    switch (basic_info->character_class.class_index) {
    case CharacterClassCode::CLASS_WARRIOR_MALE:
        unit = new Human("Start_MF", 1, nullptr);
        break;
    case CharacterClassCode::CLASS_MAGE_MALE:
        unit = new Human("Start_MM", 1, nullptr);
        break;
    case CharacterClassCode::CLASS_WARRIOR_FEMALE:
        unit = new Human("Start_FF", 1, nullptr);
        break;
    case CharacterClassCode::CLASS_MAGE_FEMALE:
        unit = new Human("Start_FM", 1, nullptr);
        break;
    }

    unit->body = stats->body;
    unit->reaction = stats->reaction;
    unit->mind = stats->mind;
    unit->spirit = stats->spirit;
    unit->face = basic_info->picture;
    for (int i = 0; i < 5; i++) {
        unit->experience_per_sphere[i] = stats->experience[i];
    }
    unit->main_sphere = basic_info->main_sphere;

    int32_t max_stat = 0;
    for (int32_t sphere = 1; sphere < 6; sphere++) {
        unit->hit_values.skill_levels[sphere] = ExperienceTable::GetLevel(unit->experience_per_sphere[sphere - 1]);
        max_stat = (std::max)(max_stat, (int32_t)unit->hit_values.skill_levels[sphere]);
    }

    for (int32_t sphere = 1; sphere < 6; sphere++) {
        unit->base_hit_values.skill_levels[sphere] = unit->hit_values.skill_levels[sphere];
    }

    if (max_stat > 95) {
        player->min_server_level = 4;
    } else if (max_stat > 75) {
        player->min_server_level = 3;
    } else if (max_stat > 50) {
        player->min_server_level = 2;
    } else {
        player->min_server_level = 1;
    }

    if (max_stat < 26) {
        player->max_server_level = 1;
    } else if (max_stat < 51) {
        player->max_server_level = 2;
    } else if (max_stat < 90) {
        player->max_server_level = 3;
    } else {
        player->max_server_level = 4;
    }

    unit->experience = 0;
    for (int32_t sphere = 1; sphere < 6; sphere++) {
        unit->experience += unit->experience_per_sphere[sphere - 1];
    }

    unit->RecalcStats();

    if (unit->mp_max > 0) {
        unit->unit_attrs |= Unit::ATTR_HAS_SPELLBOOK | Unit::ATTR_MAGE;
        if (unit->spell_book != nullptr) {
            delete unit->spell_book;
        }
        unit->spell_book = new SpellBook();
        stats->spells |= 0x1000000;
        for (int32_t spell_id = 1; spell_id <= spell::max_spell_id; spell_id++) {
            if ((stats->spells & (1 << spell_id)) != 0) {
                Spell* spell = new Spell(spell_id);
                unit->spell_book->SetSpell(spell_id, spell);
            }
        }
        if (unit->ai_state != nullptr) {
            unit->ai_state->spell_id = (uint8_t)stats->active_spell;
        }
    }

    unit->name = player->name = basic_info->nick;
    player->money = stats->money;
    player->monster_kills = stats->monster_kills;
    player->deaths = stats->deaths;
    player->player_kills = stats->player_kills;
    player->frags = stats->frags;

    // Looks like this does `player->hat_player_id = basic_info->id1; player->flags = basic_info->id2;`?
    std::memcpy(&player->hat_player_id, basic_info, 8);

    unit->building_id = BldIdSet_AllocBit() & 0xFFFF;
    unit->pOwner = player;
    player->unit_list->AddTail(unit);

    Group* group = new Group();
    player->group_list->groups.AddTail(group);
    group->AddUnit(unit);

    if (kill_stats != nullptr) {
        std::memcpy(player->kill_stats, kill_stats, sizeof(player->kill_stats));
    }

    // Equip the 12 fixed equipment slots.
    unit->UnequipAll();
    if (unit->weapon != nullptr) {
        unit->inventory->PutItemIntoBagAtDefault(unit->Unequip(unit->weapon));
    }
    if (unit->shield != nullptr) {
        unit->inventory->PutItemIntoBagAtDefault(unit->Unequip(unit->shield));
    }
    if (unit->inventory != nullptr) {
        delete unit->inventory;
    }
    unit->inventory = new Inventory();
    uint8_t* eq_data = equipment->data;
    for (int32_t i = 0; i < 12; i++) {
        Item* item = ReadItem(&eq_data);
        if (item->item_id != 0) {
            unit->UseItemOrStash(item);
        }
        if (item->special_flag != 0) {
            unit->has_flagged_item = 1;
        }
    }

    // Load the bag/inventory items.
    if (inventory != nullptr) {
        uint8_t* inv_data = inventory->data;
        while (inv_data < inventory->data + inventory->data_size) {
            Item* item = ReadItem(&inv_data);
            if (g_ServerConfig.gameType == GAME_TYPE_ARENA && item->item_id != 0 && item->world_equip != nullptr) {
                const auto& name = item->world_equip->name;
                if (name == "Potion Big Healing" || name == "Potion Medium Healing" || name == "Potion Health Regeneration") {
                    item->item_id = 0;
                }
            }
            if (item->item_id == 0) {
                delete item;
            } else {
                unit->inventory->PutItemIntoBagAtDefault(item);
                if (item->special_flag != 0) {
                    unit->has_flagged_item = 1;
                }
            }
        }
    }

    delete unit->eye;
    unit->eye = new UnitEye();
    if (unit->ai_state != nullptr) {
        delete unit->ai_state;
    }
    unit->ai_state = new UnitAiState();
    delete unit->position;
    unit->position = new TokenPos();
    unit->cast_target = nullptr;
    unit->casting_spell = nullptr;
    unit->queued_spell = nullptr;
    unit->casting_item = nullptr;
    unit->last_hit_by = nullptr;
    unit->ResetActionState();
    unit->hp = unit->hp_max;
    unit->mp = unit->mp_max;
    unit->decay = Unit::DECAY_ALIVE;
    unit->RecalcStats();
    unit->unit_attrs &= ~Unit::ATTR_PHASED_OUT;
    unit->sent_to_mask = 0;
    unit->seen_by_mask = player->vision_sharing_id;

    return unit;
}

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
static CString FormatObstacleBits(uint8_t bits) {
    if (bits == 0) {
        return "none";
    }
    CString out;
    auto add = [&](uint8_t mask, const char* name) {
        if ((bits & mask) != 0) {
            if (!out.IsEmpty()) {
                out += '|';
            }
            out += name;
        }
    };
    add(obstacle_flag::land, "land");
    add(obstacle_flag::air_border, "air_bdr");
    add(obstacle_flag::structure, "struct");
    add(obstacle_flag::map_border, "map_bdr");
    add(obstacle_flag::dynamic_block, "dyn_blk");
    add(obstacle_flag::cell_state, "cell_st");
    add(obstacle_flag::ground_unit, "gnd_unit");
    add(obstacle_flag::air_unit, "air_unit");
    return out;
}

static CString FormatCellUnit(Unit* u) {
    if (u == nullptr) {
        return "null";
    }
    const char* owner_name = (u->pOwner != nullptr) ? (const char*)u->pOwner->name : "<no-owner>";
    int ux = (u->position != nullptr) ? u->position->GetX() : -1;
    int uy = (u->position != nullptr) ? u->position->GetY() : -1;
    int gx = (u->eye != nullptr) ? u->eye->guard_cell.x : -1;
    int gy = (u->eye != nullptr) ? u->eye->guard_cell.y : -1;
    bool in_srv = (g_ServerUnits != nullptr && g_ServerUnits->unit_list.Find(u) != nullptr);
    CString s;
    s.Format("%p id=%u owner='%s' pos=(%d,%d) guard=(%d,%d) hp=%d attrs=0x%x active=%d",
             (void*)u, (unsigned)u->building_id, owner_name, ux, uy, gx, gy, (int)u->hp, (unsigned)u->unit_attrs, in_srv ? 1 : 0);
    return s;
}

static void ExecuteCheckCellCommand(Server* srv, Player* player, CString args) {
    auto emit = [player](const CString& line) {
        LogMessage(line);
        if (player) {
            g_NetStru1_main.AnnouncePlayerName(line, player);
        }
    };

    if (MapStuff_Instance == nullptr) {
        emit("check_cell: MapStuff_Instance is null.");
        return;
    }

    args.TrimLeft();
    args.TrimRight();
    args.Replace(',', ' ');
    args.Replace(':', ' ');

    int x = -1;
    int y = -1;

    if (sscanf((const char*)args, "%d %d", &x, &y) == 2 && x >= 0 && x <= 255 && y >= 0 && y <= 255) {
        // OK, valid direct coordinates.
    } else if (player != nullptr && player->main_unit != nullptr && player->main_unit->position != nullptr && !args.IsEmpty()) {
        x = player->main_unit->position->GetX();
        y = player->main_unit->position->GetY();

        for (int i = 0; i < args.GetLength(); ++i) {
            switch (args[i]) {
                case 'n': case 'N': case 'u': case 'U': y -= 1; break;
                case 's': case 'S': case 'd': case 'D': y += 1; break;
                case 'w': case 'W': case 'l': case 'L': x -= 1; break;
                case 'e': case 'E': case 'r': case 'R': x += 1; break;
                case ' ': break;
                default:
                    x = -1;
                    y = -1;
                    break;
            }
        }
    }

    if (x == -1 && y == -1) {
        emit("Usage: #check_cell <x> <y> or #check_cell <direction> ('#check_cell nw')");
        return;
    }

    if (player != nullptr && player->main_unit != nullptr && player->main_unit->position != nullptr) {
        // Allow admins to check any cell.
        if (!(player->flags & GMF_ANY)) {
            int my_x = player->main_unit->position->GetX();
            int my_y = player->main_unit->position->GetY();

            if (abs(my_x - x) > 2 || abs(my_y - y) > 2) {
                emit("Can't check cell far away from yourself.");
                return;
            }
        }
    }

    TerrainMap* map = MapStuff_Instance;
    PosYX yx((uint8_t)x, (uint8_t)y);
    uint8_t obs1 = map->ObstacleAt(yx).bits;
    uint8_t obs2 = map->DynamicObstacleAt(yx).bits;
    uint8_t wcost = map->WalkCostAt(yx);
    uint8_t hgt = map->height_map[yx.val];
    bool in_bounds = map->IsInMapBounds((uint8_t)x, (uint8_t)y);

    CellState cs;
    bool has_cs = map->cell_states.Lookup(yx.val, cs) != 0;

    int pass_land = ((obs1 & path_mask::land) == 0 && (obs2 & path_mask::land) == 0) ? 1 : 0;
    int pass_amph = ((obs1 & path_mask::amphibious) == 0 && (obs2 & path_mask::amphibious) == 0) ? 1 : 0;
    int pass_air  = ((obs1 & path_mask::flying) == 0 && (obs2 & path_mask::flying) == 0) ? 1 : 0;

    CString line;
    line.Format("[cell (%d,%d) yx=0x%04x] in_bounds=%d (min=%u,%u max=%u,%u) hgt=%u walk_cost=%u",
                x, y, (unsigned)yx.val, in_bounds ? 1 : 0,
                (unsigned)map->map_min_x, (unsigned)map->map_min_y,
                (unsigned)map->map_max_x, (unsigned)map->map_max_y,
                (unsigned)hgt, (unsigned)wcost);
    emit(line);

    line.Format("  obs_static=0x%02x (%s) | obs_dyn=0x%02x (%s) | pass(land/amph/air)=%d/%d/%d",
                (unsigned)obs1, (const char*)FormatObstacleBits(obs1),
                (unsigned)obs2, (const char*)FormatObstacleBits(obs2),
                pass_land, pass_amph, pass_air);
    emit(line);

    if (((obs1 & obstacle_flag::cell_state) != 0) != has_cs) {
        line.Format("  WARN: cell_state bit in obs_static (%d) != cell_states.Lookup (%d)!",
                    (obs1 & obstacle_flag::cell_state) ? 1 : 0, has_cs ? 1 : 0);
        emit(line);
    }
    if ((obs2 & obstacle_flag::ground_unit) != 0 && (!has_cs || cs.static_blocker == nullptr)) {
        emit("  WARN: STUCK gnd_unit (0x40) in obs_dyn with no static_blocker in cell_states!");
    }
    if ((obs2 & obstacle_flag::air_unit) != 0 && (!has_cs || cs.dynamic_blocker == nullptr)) {
        emit("  WARN: STUCK air_unit (0x80) in obs_dyn with no dynamic_blocker in cell_states!");
    }

    if (!has_cs) {
        emit("  cell_states: <no entry>");
    } else {
        line.Format("  cell_states: saved_obs=0x%02x (%s) saved_cost=%u is_empty=%d effect_cnt=%u",
                    (unsigned)cs.obstacle, (const char*)FormatObstacleBits(cs.obstacle),
                    (unsigned)cs.walk_cost, cs.IsEmpty(), (unsigned)cs.effect_count);
        emit(line);
        if (cs.small_unit != nullptr) {
            emit("    small_unit: " + FormatCellUnit(cs.small_unit));
        }
        if (cs.large_unit != nullptr) {
            emit("    large_unit: " + FormatCellUnit(cs.large_unit));
        }
        if (cs.static_blocker != nullptr) {
            emit("    static_blocker: " + FormatCellUnit(cs.static_blocker));
        }
        if (cs.dynamic_blocker != nullptr) {
            emit("    dynamic_blocker: " + FormatCellUnit(cs.dynamic_blocker));
        }
        if (cs.building != nullptr) {
            Building* b = cs.building;
            const char* bname = (b->building_info != nullptr) ? (const char*)b->building_info->name : "<unknown>";
            int bx = (b->position != nullptr) ? b->position->GetX() : 0;
            int by = (b->position != nullptr) ? b->position->GetY() : 0;
            int bit_idx = (y - by) * b->width + (x - bx);
            int unp_bit = (bit_idx >= 0 && bit_idx < 32) ? ((b->unpassable_mask >> bit_idx) & 1) : -1;
            line.Format("    building: id=%u type=0x%02x ('%s') pos=(%d,%d) %ux%u unpass=0x%x bit[%d]=%d",
                        (unsigned)b->building_id, (unsigned)b->typeId, bname, bx, by,
                        (unsigned)b->width, (unsigned)b->height, (unsigned)b->unpassable_mask, bit_idx, unp_bit);
            emit(line);
        }
        if (cs.sack != nullptr) {
            int item_cnt = (cs.sack->inventory != nullptr) ? (int)cs.sack->inventory->items.GetCount() : -1;
            line.Format("    sack: %p id=%u gold=%d items=%d",
                        (void*)cs.sack, (unsigned)cs.sack->building_id, (int)cs.sack->money, item_cnt);
            emit(line);
        }
        for (int i = 0; i < AreaEffect::LAYER_COUNT; i++) {
            if (cs.area_effects[i] != nullptr) {
                AreaEffect* ae = cs.area_effects[i];
                line.Format("    area_effect[%d]: %p type=%u dur=%u expired=%u",
                            i, (void*)ae, (unsigned)ae->typeId, (unsigned)ae->duration, (unsigned)ae->expired);
                emit(line);
            }
        }
        if (cs.spell_id != 0) {
            line.Format("    tile_spell: spell_id=%u dmg=%u src=(%u,%u) tp=(%u,%u)",
                        (unsigned)cs.spell_id, (unsigned)cs.spell_damage,
                        (unsigned)cs.spell_x, (unsigned)cs.spell_y,
                        (unsigned)cs.teleport_x, (unsigned)cs.teleport_y);
            emit(line);
        }
    }

    if (g_ServerUnits != nullptr) {
        for (POSITION it = g_ServerUnits->unit_list.GetHeadPosition(); it != nullptr;) {
            Unit* u = g_ServerUnits->unit_list.GetNext(it);
            if (u == nullptr || u->position == nullptr) {
                continue;
            }
            int sz = u->GetTokenSize();
            int ux = u->position->GetX();
            int uy = u->position->GetY();
            bool on_pos = (x >= ux && x < ux + sz && y >= uy && y < uy + sz);
            bool on_guard = (u->eye != nullptr && u->eye->guard_cell.val == yx.val);
            bool on_pos1 = (u->eye != nullptr && u->eye->next_cell == yx.val);
            if (on_pos || on_guard || on_pos1) {
                line.Format("  live_unit(pos=%d,guard=%d,next=%d): %s",
                            on_pos ? 1 : 0, on_guard ? 1 : 0, on_pos1 ? 1 : 0,
                            (const char*)FormatCellUnit(u));
                emit(line);
            }
        }
    }

    if (srv != nullptr && srv->object_lists != nullptr && srv->object_lists->building_list != nullptr) {
        for (POSITION it = srv->object_lists->building_list->GetHeadPosition(); it != nullptr;) {
            Building* b = srv->object_lists->building_list->GetNext(it);
            if (b == nullptr || b->position == nullptr) {
                continue;
            }
            int bx = b->position->GetX();
            int by = b->position->GetY();
            if (x >= bx && x < bx + b->width && y >= by && y < by + b->height) {
                if (!has_cs || cs.building != b) {
                    const char* bname = (b->building_info != nullptr) ? (const char*)b->building_info->name : "<unknown>";
                    line.Format("  live_bld(not in cs): id=%u type=0x%02x ('%s') pos=(%d,%d) %ux%u",
                                (unsigned)b->building_id, (unsigned)b->typeId, bname, bx, by,
                                (unsigned)b->width, (unsigned)b->height);
                    emit(line);
                }
            }
        }
    }
}
#endif

// Processes a cheat/admin command string sent by a player.
//
// Admin commands (require ns2->field_0x29c != 0):
//   #kick <name>:         disconnect a non-admin player
//   #locate <name>:       report a player's map position back to the caller
//
// Non-admin network commands (available to any connected player):
//   #set latency <ms>:    clamp the connection latency (50--10000 ms)
//   #show latency:        reply with current latency and packet-loss stats
//   #ready:               signal readiness for a team-game start (GAME_TYPE_TEAMPLAY)
//
// Cheat (elevated-privilege) commands --- require field_0xa98 > 50, or the player
// must first authenticate via the coward-activation code:
//   #create <item|Gold>:  spawn an item or gold in the player's inventory
//   #modify self|army +god|+spell <id>|+spells|+knowledge: adds stuff
//   #summon <name>:       summon a unit next to the player
//   #killall / #kill all: kill every visible enemy unit
//   #kill cheaters:       reset & kill all cheating players
//   #kill <name>:         kill a named player's units
//   #pickup all:          collect every sack on the current map
//   #show map / #hide map:  reveal or conceal the full map for the player
//   #victory:             trigger a victory event for the player's team
//   #event <id>:          fire an in-game script event
// 502d0b (client: 4fcab0)
void Server::CheatCommand(Player* player, CString cheat_string) {
#ifdef A2TANGAR_HAT
    if (player != nullptr) {
        LogMessage("Server::CheatCommand: player " + player->name + " sent cheat command: " + cheat_string);
    } else {
        LogMessage("Server::CheatCommand: <server> sent cheat command: " + cheat_string);
    }
#endif

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    {
        CString trimmed_ver(cheat_string);
        trimmed_ver.TrimLeft();
        trimmed_ver.TrimRight();
        if (trimmed_ver.CompareNoCase("#version") == 0) {
            CString msg;
            msg.Format("Server version: %s", (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown");
            LogMessage(msg);
            if (player != nullptr) {
                g_NetStru1_main.AnnouncePlayerName(msg, player);
            }
            return;
        }
    }
#endif

#ifdef A2TANGAR_HAT
    // Selectively reconciled commands from the manager's cheat engine.
    // Player-facing settings commands come first (available to everyone).
    {
        CString trimmed(cheat_string);
        trimmed.TrimLeft();
        if (trimmed.IsEmpty() || trimmed[0] != '#') {
            return;
        }

        CString lowered(trimmed);
        lowered.MakeLower();

        if (lowered.Find("#mapinfo") == 0) {
            // Tangar #mapinfo: current map, elapsed and total time (available to
            // everyone; the console path of the DLL falls back to Printf).
            uint32_t tme = (uint32_t)(g_Server->map_elapsed_time2 / 1000);
            uint32_t tm_h = tme / 3600;
            uint32_t tm_m = tme / 60 - tm_h * 60;
            uint32_t tm_s = tme - (tm_h * 3600 + tm_m * 60);
            uint32_t total_min = g_ServerConfig.map_durations[(int)g_ServerConfig.current_map_index];
            tme = total_min * 60;
            uint32_t tt_h = tme / 3600;
            uint32_t tt_m = tme / 60 - tt_h * 60;
            uint32_t tt_s = tme - (tt_h * 3600 + tt_m * 60);

            CString time_left = "infinite";
            if (!Config::Suspended && total_min != 0x7FFFFFFF) {
                time_left.Format("%u:%02u:%02u", tt_h, tt_m, tt_s);
            }

            if (player != nullptr) {
                CString msg;
                msg.Format("map: \"%s\" in \"%s\", time elapsed: %u:%02u:%02u, time total: %s",
                           Config::CurrentMapTitle.c_str(), Config::CurrentMapName.c_str(), tm_h, tm_m, tm_s, (const char*)time_left);
                g_NetStru1_main.AnnouncePlayerName(msg, player);
            } else {
                Printf("Map: \"%s\" in \"%s\", time elapsed: %u:%02u:%02u, time total: %s",
                       Config::CurrentMapTitle.c_str(), Config::CurrentMapName.c_str(), tm_h, tm_m, tm_s, (const char*)time_left);
            }
            return;
        }

        if (lowered == "#check_cell" || lowered.Find("#check_cell ") == 0) {
            ExecuteCheckCellCommand(this, player, cheat_string.Mid(11));
            return;
        }

        if (lowered == "#reborn") {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            // Tangar #reborn: reborn / reclass / ascend readiness report
            // (reborn_readiness.cpp).
            reborn::RebornReadinessInfo(Config::ServerID, player, false);
            return;
        }
        if (lowered == "#hell") {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            // Tangar #hell: force the hell-circle readiness report.
            reborn::RebornReadinessInfo(Config::ServerID, player, true);
            return;
        }
        if (lowered == "#vote_map" || lowered.Find("#vote_map ") == 0) {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            // Tangar #vote_map (ProcessCheat_VoteMap): players vote for the next
            // map; the leading map is rotated into the slot after the current one.
            // Only active on the QUEST_T1 server.
            bool vote_applied = false;
            if (Config::ServerID == QUEST_T1) {
                CStringArray& map_files = g_ServerConfig.map_names;
                CDWordArray& map_times = g_ServerConfig.map_durations;
                int32_t map_index = (int32_t)g_ServerConfig.current_map_index;

                if (map_index == map_files.GetSize() - 1) {
                    g_NetStru1_main.AnnouncePlayerName("This is the last map in the pool, voting is closed. The next map will be chosen randomly.", player);
                } else if (map_index == map_files.GetSize() - 2) {
                    g_NetStru1_main.AnnouncePlayerName("There is only one map left in the pool, voting is closed.", player);
                } else {
                    // Map basenames for easier matching.
                    std::vector<CString> all_map_names;
                    for (int32_t i = 0; i < map_files.GetSize(); i++) {
                        CString name = map_files[i];
                        int32_t slash = name.ReverseFind('\\');
                        int32_t slash2 = name.ReverseFind('/');
                        if (slash2 > slash) {
                            slash = slash2;
                        }
                        if (slash >= 0) {
                            name = name.Mid(slash + 1);
                        }
                        all_map_names.push_back(name);
                    }

                    CString args = cheat_string.Mid(9);
                    args.TrimLeft();
                    args.TrimRight();

                    settings::PlayerSettings* player_settings = settings::FindOrCreate((const char*)player->name);

                    if (args.GetLength() > 0) {
                        std::vector<CString> matching_maps;
                        for (int32_t i = map_index + 1; i < map_files.GetSize(); i++) {
                            if (all_map_names[i].Find((const char*)args) >= 0) {
                                matching_maps.push_back(all_map_names[i]);
                            }
                        }

                        if (matching_maps.size() == 0) {
                            CString m;
                            m.Format("Map '%s' is not available for selection", (const char*)args);
                            g_NetStru1_main.AnnouncePlayerName(m, player);
                        } else if (matching_maps.size() > 1) {
                            CString names;
                            for (size_t i = 0; i < matching_maps.size(); i++) {
                                if (names.GetLength() > 0) {
                                    names += ", ";
                                }
                                names += matching_maps[i];
                            }
                            CString m;
                            m.Format("Multiple maps match '%s': %s", (const char*)args, (const char*)names);
                            g_NetStru1_main.AnnouncePlayerName(m, player);
                        } else {
                            CString m;
                            m.Format("You voted for map '%s'", (const char*)matching_maps[0]);
                            g_NetStru1_main.AnnouncePlayerName(m, player);
                            player_settings->map_vote = (const char*)matching_maps[0];
                            player_settings->last_modified = time(nullptr);
                        }
                    }

                    // Current votes.
                    std::map<std::string, int32_t> current_votes;
                    settings::ForEachReadonly([&current_votes](const std::string& name, settings::PlayerSettings* ps) {
                        (void)name;
                        if (!ps->map_vote.empty()) {
                            current_votes[ps->map_vote]++;
                        }
                    });

                    if (args.GetLength() == 0) {
                        // No vote cast: show the current tally.
                        for (auto vote_it = current_votes.begin(); vote_it != current_votes.end(); ++vote_it) {
                            CString m;
                            m.Format("Map '%s' has %d votes", vote_it->first.c_str(), vote_it->second);
                            g_NetStru1_main.AnnouncePlayerName(m, player);
                        }
                    } else {
                        // Which map is the most voted now? Ties cancel out.
                        int32_t most_votes = -1;
                        std::string next_map;
                        for (auto vote_it = current_votes.begin(); vote_it != current_votes.end(); ++vote_it) {
                            if (vote_it->second == most_votes) {
                                next_map = "";
                            } else if (vote_it->second > most_votes) {
                                most_votes = vote_it->second;
                                next_map = vote_it->first;
                            }
                        }

                        int32_t next_map_index = -1;
                        if (!next_map.empty()) {
                            for (int32_t i = 0; i < map_files.GetSize(); i++) {
                                if (strcmp((const char*)all_map_names[i], next_map.c_str()) == 0) {
                                    next_map_index = i;
                                }
                            }

                            if (next_map_index != -1 && next_map_index > map_index + 1) {
                                // Rotate names and durations so the voted map follows
                                // the current one (std::rotate(begin, middle, end)).
                                CString chosen_name = map_files[next_map_index];
                                uint32_t chosen_duration = map_times[next_map_index];
                                for (int32_t i = next_map_index; i > map_index + 1; i--) {
                                    map_files[i] = map_files[i - 1];
                                    map_times[i] = map_times[i - 1];
                                }
                                map_files[map_index + 1] = chosen_name;
                                map_times[map_index + 1] = (int32_t)chosen_duration;
                                vote_applied = true;
                            } else if (next_map_index != -1) {
                                CString m;
                                m.Format("The next map will be '%s' with %d vote(s).", next_map.c_str(), most_votes);
                                g_NetStru1_main.AnnouncePlayerName(m, player);
                            }
                        }
                    }
                }
            }
            if (vote_applied) {
                server_state.ThrottledSave(); // Map order has changed, save it.
            }
            return;
        }

        if (lowered == "#autobuff" || lowered.Find("#autobuff ") == 0 || lowered == "#ab" || lowered.Find("#ab ") == 0) {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            CString args = trimmed.Mid(lowered.Find("#autobuff") == 0 ? 9 : 3);
            args.TrimLeft();
            args.MakeLower();
            // ProcessCheat_Autobuff from the manager: toggle one spell in the
            // player's persisted autobuff mask (prefix match on the name)
            settings::PlayerSettings* player_settings = settings::FindOrCreate((const char*)player->name);
            static const struct { const char* name; uint32_t spell_number; } autobuff_spells[] = {
                {"heal", 0x18},
                {"haste", 0x15},
                {"bless", 0x14},
                {"shield", 0x1B},
                {"invisibility", 0x0C},
                {"fire protection", 0x04},
                {"water protection", 0x08},
                {"air protection", 0x0D},
                {"earth protection", 0x13},
            };

            if (args.GetLength() == 0) {
                player_settings->autobuff_mask = 0;
                player_settings->last_modified = time(nullptr);
                g_NetStru1_main.AnnouncePlayerName("Autobuff mask reset, all spells are allowed", player);
            } else {
                const char* command = (const char*)args;
                if (strcmp(command, "h") == 0) {
                    command = "heal"; // the only disambiguation needed
                }
                bool matched = false;
                for (const auto& spell : autobuff_spells) {
                    if (strncmp(spell.name, command, strlen(command)) == 0) {
                        uint32_t mask = 1u << spell.spell_number;
                        player_settings->autobuff_mask ^= mask;
                        player_settings->last_modified = time(nullptr);
                        CString reply;
                        if ((player_settings->autobuff_mask & mask) != 0) {
                            reply.Format("Filtered out *%s*, you will not cast it during autobuff", spell.name);
                        } else {
                            reply.Format("You will cast *%s* during autobuff normally", spell.name);
                        }
                        g_NetStru1_main.AnnouncePlayerName(reply, player);
                        matched = true;
                        break;
                    }
                }
                if (!matched) {
                    CString reply;
                    reply.Format("'%s' does not match any spells. Autobuff mask left unchanged.", command);
                    g_NetStru1_main.AnnouncePlayerName(reply, player);
                }
            }
            server_state.ThrottledSave(); // Save autobuff settings.
            return;
        }

        // ProcessCheat_Diplomacy from the manager: the player's default
        // diplomacy toward newly met players (persisted).
        auto describe_diplomacy = [](int diplomacy) -> CString {
            CString description;
            if (diplomacy & 1) {
                description += "war";
            }
            if (diplomacy & 2) {
                description += description.IsEmpty() ? "" : "+";
                description += "ally";
            }
            if (diplomacy & 4) {
                description += description.IsEmpty() ? "" : "+";
                description += "silent";
            }
            if (diplomacy & 16) {
                description += description.IsEmpty() ? "" : "+";
                description += "vision";
            }
            if (description.IsEmpty()) {
                description = "nothing";
            }
            return description;
        };

        bool is_diplomacy = false;
        CString diplomacy_args;
        if (lowered == "#diplomacy" || lowered.Find("#diplomacy ") == 0) {
            is_diplomacy = true;
            diplomacy_args = trimmed.Mid(10);
        } else if (lowered == "#fren" || lowered.Find("#fren ") == 0) { // easter-egg alias
            is_diplomacy = true;
            diplomacy_args = "ally+vision";
        }
        if (is_diplomacy) {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            diplomacy_args.TrimLeft();
            diplomacy_args.TrimRight();
            diplomacy_args.MakeLower();
            settings::PlayerSettings* player_settings = settings::FindOrCreate((const char*)player->name);

            if (diplomacy_args.IsEmpty()) {
                CString reply;
                reply.Format("Your default diplomacy is: %s", (const char*)describe_diplomacy(player_settings->default_diplomacy));
                g_NetStru1_main.AnnouncePlayerName(reply, player);
                return;
            }

            int new_diplomacy = 0;
            if (CheckInt((const char*)diplomacy_args)) {
                new_diplomacy = StrToUInt((const char*)diplomacy_args) & 0x17;
            } else {
                for (const auto& part : Explode((const char*)diplomacy_args, "+")) {
                    std::string mode = Trim(part);
                    if (mode == "war") {
                        new_diplomacy |= 1;
                    } else if (mode == "ally") {
                        new_diplomacy |= 2;
                    } else if (mode == "silent") {
                        new_diplomacy |= 4;
                    } else if (mode == "vision") {
                        new_diplomacy |= 16;
                    } else if (mode == "nothing") {
                        // Pass.
                    } else {
                        CString reply;
                        reply.Format("Unknown diplomacy mode '%s'. Supported values: nothing, war, ally, silent, vision. Example: 'ally+vision'.", mode.c_str());
                        g_NetStru1_main.AnnouncePlayerName(reply, player);
                        return;
                    }
                }
            }

            if (new_diplomacy & 2) {
                new_diplomacy &= ~1; // Can't be ally and at war.
            }

            player_settings->default_diplomacy = new_diplomacy;
            player_settings->last_modified = time(nullptr);
            CString reply;
            reply.Format("Default diplomacy set to: %s", (const char*)describe_diplomacy(player_settings->default_diplomacy));
            g_NetStru1_main.AnnouncePlayerName(reply, player);
            server_state.ThrottledSave(); // Save diplomacy settings.
            return;
        }

        // #quest_state/#qs and #quest/#q (cheat_codes_new.cpp:178-241, quests.cpp:144-160).
        CString cmd_token = lowered;
        CString cmd_rest;
        int first_space = trimmed.Find(' ');
        if (first_space >= 0) {
            cmd_token = lowered.Left(first_space);
            cmd_rest = trimmed.Mid(first_space + 1);
        }

        if (cmd_token == "#quest_state" || cmd_token == "#qs") {
            if (player == nullptr) {
                return;
            }
            std::vector<std::string> messages = tangar_quests::QuestStateNMonsters(player);
            for (size_t i = 0; i < messages.size(); ++i) {
                g_NetStru1_main.AnnouncePlayerName(messages[i].c_str(), player);
            }
            return;
        }
        if (cmd_token == "#quest" || cmd_token == "#q") {
            if (player == nullptr) {
                return;
            }
            if (!Config::AllowQuestFilters) {
                g_NetStru1_main.AnnouncePlayerName("Quest filtering is disabled", player);
                return;
            }
            CString args_str = cmd_rest;
            args_str.TrimLeft();
            args_str.MakeLower(); // NormalizeMobName (lower + '-'->'_')
            args_str.Replace('-', '_');

            CString filter = args_str;
            int mob_count = 0;
            int spacepos = filter.Find(' ');
            if (spacepos >= 0) {
                CString raw_count = filter.Mid(spacepos + 1);
                raw_count.TrimLeft();
                filter = filter.Left(spacepos);
                if (CheckInt((const char*)raw_count)) {
                    mob_count = (int)StrToUInt((const char*)raw_count);
                } else {
                    CString warn;
                    warn.Format("'%s' is not an integer, ignored", (const char*)raw_count);
                    g_NetStru1_main.AnnouncePlayerName(warn, player);
                }
            }

            if (filter.GetLength() > 0) {
                if (tangar_quests::CountMatchingMobs((const char*)filter) == 0) {
                    CString nomatch;
                    nomatch.Format("'%s' does not match any mobs, quest filter unchanged", (const char*)filter);
                    g_NetStru1_main.AnnouncePlayerName(nomatch, player);
                    return;
                }
            }

            settings::PlayerSettings* player_settings = settings::FindOrCreate((const char*)player->name);
            player_settings->quest_filter = (const char*)filter;
            player_settings->quest_mob_count = mob_count;
            player_settings->last_modified = time(nullptr);

            CString reply2;
            if (filter.GetLength() > 0 && mob_count > 0) {
                reply2.Format("Quest filter set to '%s', mob count set to %d", (const char*)filter, mob_count);
            } else if (filter.GetLength() > 0) {
                reply2.Format("Quest filter set to '%s'", (const char*)filter);
            } else {
                reply2 = "Quest filter reset";
            }
            g_NetStru1_main.AnnouncePlayerName(reply2, player);
            return;
        }

        // Admin commands (GMF-gated), reconciled from the manager's cheat
        // engine. Every GMF_* constant in flags.h carries GMF_ANY (0x3F000000)
        // in its upper byte, so strip to the low 24 permission bits first.
        uint32_t tangar_rights = 0;
        if (player == nullptr || tangar_ctl::IsFullRightsOverride()) {
            tangar_rights = 0xFFFFFFFFu;
        } else if (player->is_ai == 0 && (player->flags & 0xFF000000u) == GMF_ANY) {
            tangar_rights = player->flags & 0x00FFFFFFu;
        }
        if ((Config::CheatsAdditionalRights & 0xFF000000u) == GMF_ANY ||
            (Config::CheatsAdditionalRights & 0xFF000000u) == 0) {
            tangar_rights |= (Config::CheatsAdditionalRights & 0x00FFFFFFu);
        }
        auto has_gm = [tangar_rights](uint32_t flag) -> bool {
            return (tangar_rights & (flag & 0x00FFFFFFu)) != 0;
        };

        if (has_gm(GMF_CMD_CHAT)) {
            if (trimmed.Find("#@") == 0) {
                CString body = trimmed.Mid(2);
                CString what;
                if (player == nullptr) {
                    what.Format("[broadcast] <server%u>: %s", Config::ServerID, (const char*)body);
                } else {
                    what.Format("[broadcast] %s: %s", (const char*)player->name, (const char*)body);
                }
                tangar_hat::NetCmdBroadcast((const char*)what);
                return;
            } else if (trimmed.Find("#!") == 0) {
                CString body = trimmed.Mid(2);
                CString msg;
                if (player == nullptr) {
                    msg.Format("<server>: %s", (const char*)body);
                } else {
                    msg.Format("%s: %s", (const char*)player->name, (const char*)body);
                }
                g_NetStru1_main.AnnouncePlayerName(msg, nullptr);
                return;
            }
        }

        if (has_gm(GMF_CMD_INFO)) {
            if (cmd_token == "#locate") {
                CString target_name = cmd_rest;
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target != nullptr && target->main_unit != nullptr && target->main_unit->position != nullptr) {
                    uint32_t p_x = target->main_unit->position->x;
                    uint32_t p_y = target->main_unit->position->y;
                    if (player == nullptr) {
                        Printf("%s (%u:%u)", (const char*)target->name, p_x, p_y);
                    } else {
                        CString msg;
                        msg.Format("%s (%u:%u)", (const char*)target->name, p_x, p_y);
                        g_NetStru1_main.AnnouncePlayerName(msg, player);
                    }
                }
                return;
            } else if (cmd_token == "#info") {
                CString target_name = cmd_rest;
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target == nullptr || target->main_unit == nullptr) {
                    return;
                }

                const char* p_charname = (const char*)target->name;
                const char* p_logname = (const char*)target->login;
                NetClientPeer* netinf = g_NetStru1_main.GetClientByPlayerID(target->player_id);
                CString p_state;
                if (netinf != nullptr) {
                    p_state.Format("connected (%s)", (const char*)netinf->buf);
                } else {
                    p_state = "disconnected";
                }

                Human* unit = target->main_unit;
                uint16_t p_body = unit->body;
                uint16_t p_reaction = unit->reaction;
                uint16_t p_mind = unit->mind;
                uint16_t p_spirit = unit->spirit;
                const char* p_strong = tangar_pvm2::CheckStrong(unit) ? "yes" : "no";

                if (player == nullptr) {
                    Printf("nickname: \"%s\", login: \"%s\", state: %s, stats: [%u,%u,%u,%u], strong: %s",
                           p_charname, p_logname, (const char*)p_state,
                           (unsigned)p_body, (unsigned)p_reaction, (unsigned)p_mind, (unsigned)p_spirit, p_strong);
                } else {
                    CString msg;
                    msg.Format("nickname: \"%s\", login: \"%s\", state: %s, stats: [%u,%u,%u,%u], strong: %s\n",
                               p_charname, p_logname, (const char*)p_state,
                               (unsigned)p_body, (unsigned)p_reaction, (unsigned)p_mind, (unsigned)p_spirit, p_strong);
                    g_NetStru1_main.AnnouncePlayerName(msg, player);
                }
                return;
            } else if (cmd_token == "#scan") {
                // Tangar #scan (GMF_CMD_INFO-gated in the manager): dump the
                // issuing player's scanrange vision grid into the log.
                if (player != nullptr && player->main_unit != nullptr) {
                    tangar_scanrange::SR_DumpToFile(player);
                }
                return;
            } else if (lowered.Find("#show map") == 0) {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                g_NetStru1_main.SendInfoPacket(MAP_REVEAL, 1, 0, player);
                return;
            } else if (lowered.Find("#hide map") == 0) {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                g_NetStru1_main.SendInfoPacket(MAP_REVEAL, 0, 0, player);
                return;
            }
        }
        if (has_gm(GMF_CMD_KILL)) {
            auto target_god_protected = [player, &has_gm](Player* target) -> bool {
                if (target == nullptr || target->is_ai != 0 || target == player) {
                    return false;
                }
                if ((target->flags & 0xFF000000u) != GMF_ANY) {
                    return false;
                }
                uint32_t tri = target->flags & 0x00FFFFFFu;
                bool target_god = (tri & (GMF_GODMODE & 0x00FFFFFFu)) != 0;
                bool target_god_admin = (tri & (GMF_GODMODE_ADMIN & 0x00FFFFFFu)) != 0;
                return (target_god && !has_gm(GMF_GODMODE_ADMIN)) || target_god_admin;
            };

            if (cmd_token == "#kill") {
                CString target_name = cmd_rest;
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target != nullptr && !target_god_protected(target)) {
                    tangar_gm::KillPlayerUnits(target, player);
                }
                return;
            } else if (cmd_token == "#murder") {
                CString target_name = cmd_rest;
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target != nullptr && !target_god_protected(target)) {
                    tangar_gm::KillPlayerUnits(target, player);
                    if (target->main_unit != nullptr && target != player) {
                        tangar_gm::DropEverything(target->main_unit, true);
                    }
                }
                return;
            } else if (cmd_token == "#killall") {
                tangar_gm::KillAllUnits(player, false);
                return;
            } else if (cmd_token == "#killai") {
                tangar_gm::KillAllUnits(player, true);
                return;
            }
        }
        if (has_gm(GMF_CMD_PICKUP)) {
            if (cmd_token == "#pickup") {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                CString pickup_arg = cmd_rest;
                pickup_arg.TrimLeft();
                pickup_arg.TrimRight();
                pickup_arg.MakeLower();
                if ((pickup_arg.IsEmpty() || pickup_arg.Find("all") == 0) && player->main_unit != nullptr &&
                    this->object_lists != nullptr && this->object_lists->sack_list != nullptr) {
                    SackList* sack_list = this->object_lists->sack_list;
                    POSITION pos = sack_list->list.GetHeadPosition();
                    while (pos != nullptr) {
                        POSITION cur_pos = pos;
                        Sack* sack = sack_list->list.GetNext(pos);
                        this->PrepareSackPickup(sack);
                        MapStuff_Instance->RemoveSack(sack);
                        g_Server->object_lists->sack_list->list.RemoveAt(cur_pos);
                        player->main_unit->PickUpSack(sack);
                    }
                    LogMessage("All sacks picked up");
                }
                return;
            }
        }
        if (has_gm(GMF_CMD_MODIFY) || has_gm(GMF_CMD_SUMMON)) {
            auto find_player_any = [](const char* nick) -> Player* {
                Player* p = FindPlayerByNickname(nick);
                if (p == nullptr && g_PlayersList != nullptr) {
                    p = g_PlayersList->FindByName(CString(nick));
                }
                return p;
            };

            if (cmd_token == "#own") {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                CString from_name = cmd_rest;
                from_name.TrimLeft();
                Player* from = find_player_any((const char*)from_name);
                if (from != nullptr) {
                    tangar_gm::OwnUnits(from, player);
                }
                return;
            } else if (cmd_token == "#own_for") {
                auto reply_own_err = [player](const std::string& err) {
                    const char* usage = "Usage: #own_for <player-from> <player-to>";
                    if (player != nullptr) {
                        g_NetStru1_main.AnnouncePlayerName(err.c_str(), player);
                        g_NetStru1_main.AnnouncePlayerName(usage, player);
                    } else {
                        Printf("%s", err.c_str());
                        Printf("%s", usage);
                    }
                };

                std::vector<std::string> args;
                if (!tangar_gm::ParseSpaceDelimited((const char*)cmd_rest, args) || args.size() != 2) {
                    reply_own_err("Invalid arguments");
                    return;
                }
                Player* from = find_player_any(args[0].c_str());
                if (from == nullptr) {
                    reply_own_err("Invalid arguments : no such player - " + args[0]);
                    return;
                }
                Player* to = find_player_any(args[1].c_str());
                if (to == nullptr) {
                    reply_own_err("Invalid arguments : no such player - " + args[1]);
                    return;
                }
                tangar_gm::OwnUnits(from, to);
                return;
            }
        }
        if (has_gm(GMF_CMD_SUMMON)) {
            if (cmd_token == "#summon") {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                if (player->main_unit != nullptr) {
                    std::string command = Trim((const char*)cmd_rest);
                    if (command.empty()) {
                        return;
                    }
                    uint32_t count = 1;
                    size_t fsp = command.find_first_of(' ');
                    if (fsp != std::string::npos) {
                        std::string intstr = command.substr(0, fsp);
                        if (CheckInt(intstr)) {
                            command = TrimLeft(command.substr(fsp + 1));
                            count = StrToUInt(intstr);
                            if (count == 0) {
                                count = 1;
                            }
                        }
                    }
                    if (command.empty()) {
                        return;
                    }
                    CString unit_name(command.c_str());
                    for (uint32_t i = 0; i < count; i++) {
                        Unit* unit = this->SummonUnit(&unit_name, player->main_unit, 0);
                        if (unit != nullptr) {
                            g_NetStru1_main.SendUnitUpdate(unit, nullptr, 0xFFFFFFFFu, 0xFFB, 0, 0);
                        }
                    }
                }
                return;
            }
        }
        if (has_gm(GMF_CMD_CREATE)) {
            if (cmd_token == "#create") {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                tangar_gm::ExecuteCreateCommand(player, (const char*)cmd_rest);
                return;
            }
        }
        if (has_gm(GMF_CMD_MODIFY)) {
            if (cmd_token == "#modify") {
                tangar_gm::ExecuteModifyCommand(player, (const char*)cmd_rest);
                return;
            }
        }
        if (has_gm(GMF_CMD_KICK)) {
            if (lowered == "#kickme") {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                } else {
                    KickPlayer(player, true);
                }
                return;
            } else if (lowered == "#kickall") {
                TangarKickAll(nullptr, false);
                return;
            } else if (lowered.Find("#kick_silent ") == 0) {
                CString target_name = trimmed.Mid(12);
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target != nullptr) {
                    KickPlayer(target, true);
                }
                return;
            } else if (lowered.Find("#disconnect ") == 0) {
                CString target_name = trimmed.Mid(11);
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target != nullptr) {
                    DisconnectPlayer(target);
                }
                return;
            } else if (lowered.Find("#kick ") == 0) {
                // The manager's #kick performs the real kick (the baseline
                // variant only announces).
                CString target_name = trimmed.Mid(6);
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target != nullptr) {
                    KickPlayer(target, false);
                }
                return;
            }
        }

        if (has_gm(GMF_CMD_SCREENSHOT)) {
            if (lowered == "#screenshot" || lowered.Find("#screenshot ") == 0) {
                auto reply_ss = [player](const CString& msg) {
                    if (player != nullptr) {
                        g_NetStru1_main.AnnouncePlayerName(msg, player);
                    } else {
                        Printf("%s", (const char*)msg);
                    }
                };
                CString target_name = trimmed.Mid(11);
                target_name.TrimLeft();
                Player* target = FindPlayerByNickname((const char*)target_name);
                if (target == nullptr) {
                    CString msg;
                    msg.Format("screenshot: Player %s not found", (const char*)target_name);
                    reply_ss(msg);
                    return;
                }

                PlayerInfo* target_pi = PI_Get(target);
                if (target_pi == nullptr) {
                    CString msg;
                    msg.Format("screenshot: Player %s has no playerinfo!", (const char*)target->name);
                    reply_ss(msg);
                    return;
                }

                SOCKET target_sock = INVALID_SOCKET;
                if (g_CLlDriver.connection_sockets != nullptr) {
                    for (uint32_t i = 0; i < g_CLlDriver.max_connections; i++) {
                        A2NetSock* conn = g_CLlDriver.connection_sockets + i;
                        if (conn->is_in_use != 0 && conn->manager != nullptr &&
                            conn->manager->player_id == target->player_id &&
                            conn->socket != INVALID_SOCKET && conn->socket != 0) {
                            target_sock = conn->socket;
                            break;
                        }
                    }
                }
                if (target_sock == INVALID_SOCKET) {
                    CString msg;
                    msg.Format("screenshot: Player %s has no socket (AI or disconnected?)", (const char*)target->name);
                    reply_ss(msg);
                    return;
                }

                uint32_t uid = ClientScreenshot_Enqueue(player, target);
                tangar_hat::Packet cmd;
                cmd.WriteUInt8(0x01);
                cmd.WriteString((const char*)target->login);
                cmd.WriteUInt32(uid);
                target_pi->EnqueuedPackets.push_back(cmd);

                CString msg;
                msg.Format("screenshot: Request sent to player %s", (const char*)target->name);
                reply_ss(msg);
                return;
            }
        }

        // Map / server admin commands (GMF_CMD_SET gated), from the
        // manager's cheat engine (zxmgr::NextMap/PrevMap + timer helpers).
        if (has_gm(GMF_CMD_SET)) {
            if (lowered == "#nextmap") {
                g_ServerConfig.current_map_index += 1;
                if (g_ServerConfig.current_map_index >= (uint32_t)g_ServerConfig.map_durations.GetSize()) {
                    g_ServerConfig.current_map_index = 0;
                }
                this->SignalGameStart(0);
                return;
            } else if (lowered == "#prevmap") {
                if (g_ServerConfig.current_map_index > 0) {
                    g_ServerConfig.current_map_index -= 1;
                } else {
                    int32_t count = (int32_t)g_ServerConfig.map_durations.GetSize();
                    if (count > 0) {
                        g_ServerConfig.current_map_index = (uint32_t)(count - 1);
                    } else {
                        g_ServerConfig.current_map_index -= 1; // matches the DLL fallthrough
                    }
                }
                this->SignalGameStart(0);
                return;
            } else if (lowered == "#resetmap") {
                if (Config::Suspended) {
                    g_ServerConfig.map_durations[g_ServerConfig.current_map_index] = Config::OriginalTime;
                    Config::Suspended = false;
                }
                // zxmgr::ResetMap: close the server screen (MainWindow+0x3D0),
                // which reloads the current map
                MainWindow* main_wnd = (MainWindow*)AfxGetMainWnd();
                if (main_wnd != nullptr && main_wnd->vis_serverscreen != nullptr) {
                    main_wnd->vis_serverscreen->MsgProc(VIS_MSG_HIDE_SCREEN, 0, 0);
                }
                return;
            } else if (lowered == "#shutdown") {
                TerminateProcess(GetCurrentProcess(), 100);
                return;
            } else if (lowered == "#suspend") {
                if (!Config::Suspended) {
                    Config::OriginalTime = g_ServerConfig.map_durations[g_ServerConfig.current_map_index];
                    g_ServerConfig.map_durations[g_ServerConfig.current_map_index] = 0x7FFFFFFF;
                    if (player == nullptr) {
                        Printf("Map timer suspended.");
                    } else {
                        g_NetStru1_main.AnnouncePlayerName("suspend: map timer suspended.", player);
                    }
                } else {
                    bool change_map = false;
                    uint32_t cur_time = this->map_elapsed_time2 / 60000;
                    if (cur_time >= Config::OriginalTime) {
                        change_map = true;
                    }

                    g_ServerConfig.map_durations[g_ServerConfig.current_map_index] = Config::OriginalTime;
                    Config::OriginalTime = 0;

                    if (player == nullptr) {
                        Printf("Map timer released.");
                    } else {
                        g_NetStru1_main.AnnouncePlayerName("suspend: map timer released.", player);
                    }

                    if (change_map) {
                        Printf("Note: map timer beyond total map time. Changing map...");
                        g_ServerConfig.current_map_index += 1;
                        if (g_ServerConfig.current_map_index >= (uint32_t)g_ServerConfig.map_durations.GetSize()) {
                            g_ServerConfig.current_map_index = 0;
                        }
                        this->SignalGameStart(0);
                    }
                }
                Config::Suspended = !Config::Suspended;
                return;
            } else if (lowered.Find("#speed") == 0) {
                CString speed_str = trimmed.Mid(6);
                speed_str.TrimLeft();
                speed_str.TrimRight();
                if (CheckInt((const char*)speed_str)) {
                    uint32_t speed = StrToUInt((const char*)speed_str);
                    if (speed == 0) {
                        speed = 1;
                    }
                    if (speed > 8) {
                        speed = 8;
                    }
                    g_ServerConfig.game_speed = speed;
                    g_NetStru1_main.SendGameInfo(speed, nullptr);
                }
                return;
            } else if (lowered.Find("#set mode") == 0) {
                CString mode_str = trimmed.Mid(9);
                mode_str.TrimLeft();
                if (mode_str.IsEmpty()) {
                    if (player == nullptr) {
                        Printf("Mode is set to %08X.", Config::ServerFlags);
                    } else {
                        CString reply;
                        reply.Format("mode is set to %08X", Config::ServerFlags);
                        g_NetStru1_main.AnnouncePlayerName(reply, player);
                    }
                } else {
                    int32_t add_flags = 0;
                    if (mode_str[0] == '+') {
                        add_flags = 1;
                        mode_str = mode_str.Mid(1);
                    } else if (mode_str[0] == '-') {
                        add_flags = -1;
                        mode_str = mode_str.Mid(1);
                    } else if (mode_str[0] != '=') {
                        return;
                    }
                    if (mode_str.IsEmpty() || mode_str[0] != '=') {
                        return;
                    }
                    mode_str = mode_str.Mid(1); // the '='
                    mode_str.TrimLeft();

                    uint32_t old_mode = Config::ServerFlags;
                    uint32_t flags = ParseFlags((const char*)mode_str);
                    if (add_flags == -1) {
                        Config::ServerFlags &= ~flags;
                    } else if (add_flags == 1) {
                        Config::ServerFlags |= flags;
                    } else {
                        Config::ServerFlags = flags;
                    }

                    if (old_mode != Config::ServerFlags) {
                        if (player == nullptr) {
                            Printf("Mode is set to %08X (was: %08X).", Config::ServerFlags, old_mode);
                        } else {
                            CString reply;
                            reply.Format("mode is set to %08X (was: %08X)", Config::ServerFlags, old_mode);
                            g_NetStru1_main.AnnouncePlayerName(reply, player);
                        }
                        if (Config::ServerFlags & SVF_SOFTCORE) {
                            MAX_SKILL = 110;
                            Config::ServerCaps |= SVC_SOFTCORE;
                        } else {
                            MAX_SKILL = 100;
                            Config::ServerCaps &= ~SVC_SOFTCORE;
                        }
                    } else {
                        if (player == nullptr) {
                            Printf("Mode is set to %08X.", Config::ServerFlags);
                        } else {
                            CString reply;
                            reply.Format("mode is set to %08X", Config::ServerFlags);
                            g_NetStru1_main.AnnouncePlayerName(reply, player);
                        }
                    }
                }
                return;
            } else if (lowered == "#mapwide" || lowered.Find("#mapwide ") == 0) {
                // Tangar #mapwide (GMF_CMD_SET-gated in the manager): rain an area
                // spell over a 51x51 cell grid centered on the caster. Only a few
                // effect ids are allowed; anything else is ignored.
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                uint32_t what = 7; // blizzard
                {
                    CString arg = trimmed.Mid(8);
                    arg.TrimLeft();
                    arg.TrimRight();
                    if (arg.GetLength() > 0 && CheckInt((const char*)arg)) {
                        what = StrToUInt((const char*)arg);
                    }
                }
                switch (what) {
                case 7:  // blizzard
                case 14: // darkness
                case 15: // light
                case 6:  // poison cloud
                case 9:  // acid steam
                case 2:  // fire ball
                case 3:  // fire wall
                    break;
                default: // any other spell is forbidden
                    return;
                }

                Human* unit = player->main_unit;
                if (unit == nullptr) {
                    return;
                }
                if (unit->position == nullptr) {
                    return;
                }
                uint32_t p_x = unit->position->x;
                uint32_t p_y = unit->position->y;
                int32_t p_mapwidth = MapStuff_Instance->map_width;
                int32_t p_mapheight = MapStuff_Instance->map_height;

                int32_t start_x = (int32_t)p_x - 25;
                int32_t start_y = (int32_t)p_y - 25;

                for (int32_t i = start_x; i <= start_x + 51; i++) {
                    for (int32_t j = start_y; j <= start_y + 51; j++) {
                        if (i < 8 || i > p_mapwidth - 8 || j < 8 || j > p_mapheight - 8) {
                            continue;
                        }
                        // zxmgr::CastPointEffect: fresh Spell with the effect id,
                        // executed at the point with no target.
                        Spell spell((uint8_t)what);
                        spell.ExecuteAtArea(unit, nullptr, (int8_t)i, (int8_t)j);
                    }
                }
                return;
            } else if (lowered == "#inn") {
                // Tangar #inn (GMF_CMD_SET-gated): debug dump of equipped weapon item id.
                if (player == nullptr) {
                    return;
                }
                Human* unit = player->main_unit;
                if (unit == nullptr || unit->weapon == nullptr) {
                    return;
                }
                CString msg;
                msg.Format("%04x", unit->weapon->item_id.raw);
                g_NetStru1_main.AnnouncePlayerName(msg, nullptr);
                return;
            }
        }
    }
#else
    if (this->multiplayer != 0) {
        // Non-admin commands.
        NetClientPeer* ns2 = g_NetStru1_main.GetClientByPlayerID(player->player_id);
        if (ns2 == nullptr || ns2->is_local_player == 0) {
            if (cheat_string.Find("#set latency ") == 0) {
                cheat_string = cheat_string.Mid(13);
                cheat_string.TrimLeft();
                int32_t lat = atoi(cheat_string);
                if (lat != 0) {
                    if (lat < 50 || lat > 10000) {
                        g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, player);
                        return;
                    }
                    NetClientPeer* ns2 = g_NetStru1_main.GetClientByPlayerID(player->player_id);
                    if (ns2 != nullptr) {
                        g_CLlDriver.SetLatency(ns2->uid, lat);
                        g_NetStru1_main.SendLatency(lat, player);
                    }
                }
            } else if (cheat_string.Find("#show latency") == 0) {
                NetClientPeer* ns2 = g_NetStru1_main.GetClientByPlayerID(player->player_id);
                if (ns2 != nullptr) {
                    int32_t lat  = g_CLlDriver.GetLatency(ns2->uid);
                    int32_t loss = g_CLlDriver.GetPacketLoss(ns2->uid);
                    cheat_string.Format("%s: latency %dms, packet loss %d.%03d%%",
                        (const char*)player->name, lat, loss / 1000, loss % 1000);
                    g_NetStru1_main.AnnouncePlayerName(cheat_string, player);
                }
            } else if (cheat_string.Find("#ready") == 0) {
                if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
                    if (g_PlayersList->AreTeamsStarted() == 0 && player->team_ready == 0) {
                        player->team_ready = 1;
                        g_NetStru1_main.SendTeamState(0);
                        if (g_PlayersList->AreTeamsStarted() != 0) {
                            // All players now ready --- start the match.
                            g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_TEAMS_READY, 0, nullptr);
                            this->OnTeamsReady();
                            this->UpdateQuestRune(0, 0);
                            this->UpdateQuestRune(1, 0);
                        }
                    }
                }
            }
        } else {
            // Admin commands.
            if (cheat_string.Find("#kick ") == 0) {
                cheat_string = cheat_string.Mid(6);
                cheat_string.TrimLeft();
                Player* target = g_PlayersList->FindByName(cheat_string);
                if (target != nullptr) {
                    NetClientPeer* tns2 = g_NetStru1_main.GetClientByPlayerID(target->player_id);
                    if (tns2 != nullptr && tns2->is_local_player == 0) {
                        g_NetStru1_main.AnnouncePlayer(target);
                    }
                }
            } else if (cheat_string.Find("#locate ") == 0) {
                cheat_string = cheat_string.Mid(8);
                cheat_string.TrimLeft();
                Player* target = g_PlayersList->FindByName(cheat_string);
                if (target != nullptr && target->is_ai == 0) {
                    NetClientPeer* tns2 = g_NetStru1_main.GetClientByPlayerID(target->player_id);
                    if (tns2 != nullptr) {
                        CString msg;
                        msg.Format("%s (%d,%d)",
                            (LPCTSTR)target->name,
                            target->main_unit->position->GetX(),
                            target->main_unit->position->GetY());
                        g_NetStru1_main.AnnouncePlayerName(msg, player);
                    }
                }
            }
        }
    }
    
    bool is_reconnect = player->hat_player_id == 0xF6D04773u && player->flags == 4;

    if (this->multiplayer != 0 && !is_reconnect) {
        return;
    }

    // Players whose cheat level is not yet elevated must supply the activation secret.
    if (player->gm_level <= 50) {
        if (this->coward_activation.CheckActivationKey(cheat_string) == 1) {
            CString msg = "Player " + player->name + " enable cheating.";
            LogMessage(msg);
            player->gm_level = 0xFF;
            if (!is_reconnect) {
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_FLAGGED, player->player_id, nullptr);
            }
        }
        return;
    }

    // player->field_0xa98 > 50: elevated cheat commands available.
    if (cheat_string.Find("#create ") == 0) {
        cheat_string = cheat_string.Mid(8);
        cheat_string.TrimLeft();

        if (player->main_unit->decay != Unit::DECAY_ALIVE) {
            // Unit is dead/decayed --- cannot receive items.
            if (!is_reconnect) {
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, nullptr);
            }
            return;
        }

        // ParseCountPrefix trims an optional leading integer from cheat_string and returns it.
        int32_t count = ParseCountPrefix(&cheat_string);

        if (_stricmp((const char*)cheat_string, "Gold") == 0) {
            player->AddMoney(count, 0);
            if (!is_reconnect) {
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
            }
            return;
        }

        Item* item = g_GameDataRes.FindItemTemplate(&cheat_string);
        if (item == nullptr) {
            if (!is_reconnect) {
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, nullptr);
            }
            return;
        }

        if (!item->IsCheatCreatable()) {
            // Item cannot be freely created; destroy the template copy we got.
            item->~Item(); // virtual dtor with delete-flag=1 equivalent
            if (!is_reconnect) {
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, nullptr);
            }
            return;
        }

        item->count = (uint16_t)count;
        player->main_unit->inventory->PutItemIntoBagAtDefault(item);
        player->main_unit->AddCarriedWeight(0);
        g_NetStru1_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
        if (!is_reconnect) {
            g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, 0);
        }
    } else if (cheat_string.Find("#modify ") == 0) {
        cheat_string = cheat_string.Mid(8);
        cheat_string.TrimLeft();

        int target_mode = 0; // 1 = self, 2 = army
        if (cheat_string.Find("self") == 0) {
            cheat_string = cheat_string.Mid(4);
            cheat_string.TrimLeft();
            target_mode = 1;
        } else if (cheat_string.Find("army") == 0) {
            cheat_string = cheat_string.Mid(4);
            cheat_string.TrimLeft();
            target_mode = 2;
        } else {
            return; // unknown target keyword
        }

        if (cheat_string.Find("+god") == 0) {
            if (target_mode == 1) {
                player->main_unit->ApplyInvincibility();
                g_NetStru1_main.SendUnitUpdate(player->main_unit, 0, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
            } else if (target_mode == 2) {
                for (POSITION node = player->unit_list->unit_list.GetHeadPosition(); node != nullptr;) {
                    Unit* unit = player->unit_list->unit_list.GetNext(node);
                    if (unit != nullptr) {
                        unit->ApplyInvincibility();
                        g_NetStru1_main.SendUnitUpdate(unit, 0, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
                    }
                }
            }
            g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        } else if (cheat_string.Find("+spell ") == 0) {
            cheat_string = cheat_string.Mid(7);
            cheat_string.TrimLeft();
            if (target_mode == 1) {
                SpellBook* spell_book = player->main_unit->spell_book;
                if (spell_book == nullptr) {
                    return;
                }
                int32_t spell_id = atoi(cheat_string);
                if (spell_id > 0 && spell_id <  g_GameDataRes.spells.GetSize()) {
                    Spell* sp = new Spell((uint8_t)spell_id);
                    spell_book->SetSpell(spell_id, sp);
                }
                g_NetStru1_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
            }
        } else if (cheat_string.Find("+spells") == 0) {
            if (target_mode == 1) {
                SpellBook* spell_book = player->main_unit->spell_book;
                if (spell_book == nullptr) {
                    return;
                }
                for (int i = 1; i <= 29; i++) {
                    Spell* sp = new Spell(i);
                    spell_book->SetSpell(i, sp);
                }
                g_NetStru1_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
                if (!is_reconnect) {
                    g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
                }
            }
        }

        // +knowledge --- all above paths fall through here
        if (cheat_string.Find("+knowledge") == 0) {
            g_NetStru1_main.SendKillStats(0, player);
        }
    } else if (cheat_string.Find("#summon ") == 0) {
        cheat_string = cheat_string.Mid(8);
        cheat_string.TrimLeft();

        if (player->main_unit == nullptr) {
            return;
        }

        int32_t count = ParseCountPrefix(&cheat_string);
        int32_t is_hero = 0;

        if (cheat_string.Find("hero") == 0) {
            is_hero = 1;
            count = 1;
            cheat_string = cheat_string.Mid(5);
            cheat_string.TrimLeft();
        }

        for (int i = 1; i <= count; i++) {
            this->SummonUnit(&cheat_string, player->main_unit, is_hero);
        }
    } else if (cheat_string.Find("#killall") == 0 || cheat_string.Find("#kill all") == 0) {
        // Kill every enemy player.
        for (POSITION node = g_PlayersList->list.GetHeadPosition(); node != nullptr;) {
            Player* p = g_PlayersList->list.GetNext(node);
            if (p == nullptr) {
                continue;
            }
            // The listed player's stance toward the cheater (503f69-503f83: row p, column player).
            int diplomacy = g_World->diplomacy.diplomacy[p->player_id][player->player_id];
            if (diplomacy & DIPLO_WAR) {
                p->KillAllUnits();
            }
        }
        if (!is_reconnect) {
            g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }
    } else if (cheat_string.Find("#kill cheaters") == 0) {
        for (POSITION node = g_PlayersList->list.GetHeadPosition(); node != nullptr;) {
            Player* p = g_PlayersList->list.GetNext(node);
            if (p != nullptr && p->gm_level > 50 && p != player) {
                p->gm_level = 0;
                p->KillAllUnits();
            }
        }
    } else if (cheat_string.Find("#kill ") == 0) {
        cheat_string = cheat_string.Mid(6);
        cheat_string.TrimLeft();
        Player* target = g_PlayersList->FindByName(cheat_string);
        if (target != nullptr) {
            target->KillAllUnits();
            if (target->hat_player_id != 0xF6D04773 || target->flags != 4) {
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, target->player_id, nullptr);
            }
        }
    } else if (cheat_string.Find("#pickup all") == 0) {
        if (player->main_unit == nullptr) {
            return;
        }

        SackList* sack_list = this->object_lists->sack_list;
        POSITION pos = sack_list->list.GetHeadPosition();
        while (pos != nullptr) {
            POSITION cur_pos = pos;
            Sack* sack = sack_list->list.GetNext(pos); // advances pos
            this->PrepareSackPickup(sack);
            MapStuff_Instance->RemoveSack(sack);
            g_Server->object_lists->sack_list->list.RemoveAt(cur_pos);
            player->main_unit->PickUpSack(sack);
        }

        if (!is_reconnect) {
            g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }

        LogMessage("All sacks picked up");
    } else if (cheat_string.Find("#show map") == 0) {
        g_NetStru1_main.SendInfoPacket(MAP_REVEAL, 1, 0, player);
        if (!is_reconnect) {
            g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }
    } else if (cheat_string.Find("#hide map") == 0) {
        g_NetStru1_main.SendInfoPacket(MAP_REVEAL, 0, 0, player);
        if (!is_reconnect) {
            g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }
    } else if (cheat_string.Find("#victory") == 0) {
        g_NetStru1_main.SendInfoPacket(MAP_REVEAL, 2, 0, player);
    } else if (cheat_string.Find("#event ") == 0) {
        cheat_string = cheat_string.Mid(7);
        cheat_string.TrimLeft();
        int32_t event_id = atoi(cheat_string);
        g_NetStru1_main.SendGameEvent(player, event_id, 0);
    }
#endif
}

Shop g_DefaultShop;     // 6D10B8

// 502c50 (client: 4fc9f5)
Shop* Server::FindShopAt(TokenPos* pos) {
    Shop* shop = nullptr;
    if (this->use_default_shop != 0) {
        shop = &g_DefaultShop;
    } else if (this->object_lists->building_list != nullptr) {
        Building* building = this->object_lists->building_list->FindNearby(pos);
        if (building != nullptr && building->IsKindOf(RUNTIME_CLASS(Shop))) {
            shop = static_cast<Shop*>(building);
        }
    }
    return shop;
}

#if defined(A2SERVER_PATCH)
Shop* Server::FindShopFor(Unit* unit) {
    Shop* shop = nullptr;
    if (this->use_default_shop != 0) {
        shop = &g_DefaultShop;
    } else if (this->object_lists->building_list != nullptr) {
        // Retail FindNearby is first-hit over ALL buildings; a non-shop building
        // earlier in the list (signpost near the approach path) makes the shop
        // lookup fail from certain tiles. Instead we find the nearest Shop.
        shop = this->object_lists->building_list->FindNearestShop(unit->position);
    }

    // A player who owns a custom shop clone (per-player shops) gets that one instead.
    if (this->use_default_shop == 0 && shop != nullptr) {
        Shop* replacement = CheckReplacementBuilding(shop, unit);
        if (replacement != nullptr) {
            return replacement;
        }
    }
    return shop;
}
#endif

const char* PacketType(Packet *pkt) {
    if (dynamic_cast<Packet2Dwords*>(pkt) != nullptr) { return "Packet2Dwords"; }
    else if (dynamic_cast<PacketJoin*>(pkt) != nullptr) { return "PacketJoin"; }
    else if (dynamic_cast<PacketTerrain*>(pkt) != nullptr) { return "PacketTerrain"; }
    else if (dynamic_cast<PacketUnitUpdate*>(pkt) != nullptr) { return "PacketUnitUpdate"; }
    else if (dynamic_cast<PacketWord*>(pkt) != nullptr) { return "PacketWord"; }
    else if (dynamic_cast<PacketGroupOrder*>(pkt) != nullptr) { return "PacketGroupOrder"; }
    else if (dynamic_cast<PacketItemTransfer*>(pkt) != nullptr) { return "PacketItemTransfer"; }
    else if (dynamic_cast<PacketEnterGame*>(pkt) != nullptr) { return "PacketEnterGame"; }
    else if (dynamic_cast<PacketDword*>(pkt) != nullptr) { return "PacketDword"; }
    else if (dynamic_cast<PacketUnitAction*>(pkt) != nullptr) { return "PacketUnitAction"; }
    else if (dynamic_cast<PacketSack*>(pkt) != nullptr) { return "PacketSack"; }
    else if (dynamic_cast<PacketMoveBroadcast*>(pkt) != nullptr) { return "PacketMoveBroadcast"; }
    else if (dynamic_cast<PacketEffect*>(pkt) != nullptr) { return "PacketEffect"; }
    else if (dynamic_cast<PacketAoeZone*>(pkt) != nullptr) { return "PacketAoeZone"; }
    else if (dynamic_cast<PacketRangedAttack*>(pkt) != nullptr) { return "PacketRangedAttack"; }
    else if (dynamic_cast<PacketFileChunk*>(pkt) != nullptr) { return "PacketFileChunk"; }
    else if (dynamic_cast<PacketData*>(pkt) != nullptr) { return "PacketData"; }
    else if (dynamic_cast<PacketUnitStateVec*>(pkt) != nullptr) { return "PacketUnitStateVec"; }
    else if (dynamic_cast<PacketBuildingHp*>(pkt) != nullptr) { return "PacketBuildingHp"; }
    else if (dynamic_cast<PacketUnitEquipment*>(pkt) != nullptr) { return "PacketUnitEquipment"; }
    else if (dynamic_cast<PacketUnitHp*>(pkt) != nullptr) { return "PacketUnitHp"; }
    else if (dynamic_cast<Packet*>(pkt) != nullptr) { return "Packet"; }

    return "unknown";
}

void CheckPacketType(Packet* pkt, const char* want_type) {
    const char* got_type = PacketType(pkt);
    if (strcmp(got_type, want_type) != 0) {
        CString msg;
        if (pkt->order_mode != 0) {
            msg.Format("ProcessClientPacket [group 0x%x]: Packet type mismatch: incoming packet is '%s', but handler is '%s'", pkt->id, got_type, want_type);
        } else {
            msg.Format("ProcessClientPacket [0x%x]: Packet type mismatch: incoming packet is '%s', but handler is '%s'", pkt->id, got_type, want_type);
        }
        LogMessage(msg);
    }
}

// 504a96 (client: 4fdea5)
void Server::ProcessClientPacket(Packet* pkt) {
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    // remember_a2server hook (504A99)
    RememberA2Server(this);
    if (pkt != nullptr) {
        netlog::logf("CLI-DISP", "player=%d id=0x%02X %s", pkt->from_player_id, pkt->id,
                     netlog::pkt_name(pkt->id));
    }
#endif
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
    // packet_recvd hook (504ABC): validate client->server opcode and ENTER_GAME color slot.
    if (pkt == nullptr) {
        return;
    }
    if (!IsAllowedClientPacketId(pkt->id)) {
        Player* bad_player = g_PlayersList ? g_PlayersList->FindById(pkt->from_player_id) : nullptr;
        if (bad_player != nullptr) {
#ifdef A2TANGAR_HAT
            Printf("Invalid packet '%.2X' from '%s'", static_cast<unsigned int>(pkt->id), (const char*)bad_player->login);
#else
            CString inv_msg;
            inv_msg.Format("Invalid packet '%.2X' from '%s'", static_cast<unsigned int>(pkt->id), (const char*)bad_player->login);
            LogMessage(inv_msg);
#endif
            NetClientPeer* ns2 = g_NetStru1_main.GetClientByPlayerID(bad_player->player_id);
            if (ns2 != nullptr && ns2->is_local_player == 0) {
                g_NetStru1_main.AnnouncePlayer(bad_player);
                ns2->ReturnBuffers();
                g_NetStru1_main.DisconnectClient(ns2);
            }
        }
        return;
    }
    if (pkt->id == ENTER_GAME) {
        PacketEnterGame* enter_pkt = reinterpret_cast<PacketEnterGame*>(pkt);
        uint8_t color_slot = enter_pkt->value3.color_slot;
        if (color_slot >= 0x11 && color_slot != 0xE1) {
            enter_pkt->value3.color_slot = 0;
            Player* crasher = g_PlayersList ? g_PlayersList->FindById(pkt->from_player_id) : nullptr;
            if (crasher != nullptr) {
#ifdef A2TANGAR_HAT
                Printf("Player %s tried to use color crash bug", (const char*)crasher->name);
#else
                CString crash_msg;
                crash_msg.Format("Player %s tried to use color crash bug", (const char*)crasher->name);
                LogMessage(crash_msg);
#endif
            }
        }
    }
#endif

    PacketGroupOrder* packet_order = reinterpret_cast<PacketGroupOrder*>(pkt);

    // PATH 1: Group order (pkt->order_mode >= 1 means multiple units)
    if (pkt->order_mode != 0) {
#ifdef A2SERVER_PATCH
        if (!g_World || !g_PlayersList || !g_ServerUnits || !this->object_lists || !this->object_lists->building_list || !MapStuff_Instance) {
            return;
        }
#else
        if (!g_World) {
            return;
        }
#endif
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
        if (packet_order->count == 0 || packet_order->count > 0xFD) {
            return;
        }
#else
        if (packet_order->count == 0) {
            return;
        }
#endif

        Unit* unit = this->FindPlayerUnit(packet_order->from_player_id, packet_order->entries[0]);
        if (!unit) {
            return;
        }

        Player* player = unit->pOwner;
        GroupList* group_list = player->group_list;
        Group* group = group_list->AllocGroup();
        group->AddUnit(unit);
        unit->CancelQueuedSpell();

        for (int i = 1; i < packet_order->count; ++i) {
            Unit* u = this->FindPlayerUnit(packet_order->from_player_id, packet_order->entries[i]);
            if (u) {
                group->AddUnit(u);
                u->CancelQueuedSpell();
            }
        }
        group_list->groups.AddTail(group);

        Token* target = nullptr; // Unit or building.
        if (pkt->order_mode == 3) {
            // Unit target.
            target = g_ServerUnits->FindById(packet_order->param);
            if (!target) {
                // Building target.
                target = this->object_lists->building_list->FindById(packet_order->param);
            }
            if (!target) {
                return;
            }
        }

        Spell* cast_spell = nullptr;
        if (pkt->id == GROUP_CAST_UNIT || pkt->id == GROUP_CAST_POS) {
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            if (packet_order->slot >= BOOK_POS_TO_SPELL_ID.size()) {
                return;
            }
#endif
            uint8_t spell_id = BOOK_POS_TO_SPELL_ID[packet_order->slot];
            packet_order->slot = spell_id;
            // Find hero unit in group that matches the spell type
            for (POSITION node = group->unit_list.GetHeadPosition(); node; ) {
                Unit* u = group->unit_list.GetNext(node);
                // An empty book position (spell id 0) is skipped, and cast_spell keeps the last
                // non-null spell when a later member lacks this spell (504ec1-504ef4).
                if (u && u->spell_book && spell_id != 0) {
                    u->queued_spell = u->spell_book->GetSpell(spell_id);
                    if (u->queued_spell != nullptr) {
                        cast_spell = u->queued_spell;
                    }
                }
            }
        }

        // Group order dispatch
        uint8_t x = packet_order->x;
        uint8_t y = packet_order->y;

#ifdef A2CLIENT
        auto is_teamplay_ready = []() { return true; };
#else
        auto is_teamplay_ready = []() {
            return g_ServerConfig.gameType != GAME_TYPE_TEAMPLAY || g_PlayersList->AreTeamsStarted() != 0;
        };
#endif
        switch (pkt->id) {
        case GROUP_STOP: // move to position?
            g_World->GroupStopCommand(group);
            player->ResetAfkTimer();
            break;
        case GROUP_GATHER:
            if (is_teamplay_ready()) {
                g_World->OrderGatherLoot(unit);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_GO_HOME:
            if (is_teamplay_ready()) {
                g_World->GroupGoHomeCommand(group);
                player->ResetAfkTimer();
            }
            break;                  
        case GROUP_MOVE:
            if (is_teamplay_ready()) {
                g_World->GroupMoveCommand(group, x, y);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_GUARD:
            g_World->GroupGuardCommand(group, 0);
            player->ResetAfkTimer();
            break;
        case GROUP_AGGRESSIVE:
            g_World->GroupAggressiveStance(group);
            player->ResetAfkTimer();
            break;
        case GROUP_ATTACK: // move to building?
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            // stop_unit_attack hook (505563): anti-invisibility target check
            if (StopUnitAttack(player, target)) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                g_World->GroupAttackCommand(group, static_cast<Unit*>(target));
                player->ResetAfkTimer();
            }
            break;
        case GROUP_ATTACK_MOVE: // attack-move to position?
            CheckPacketType(pkt, "PacketGroupOrder");
            if (is_teamplay_ready()) {
                g_World->GroupAttackMove(group, x, y);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_ATTACK_TARGET: // attack building?
            CheckPacketType(pkt, "PacketGroupOrder");
#ifdef A2SERVER_PATCH
            if (!target->IsUnit()) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                g_World->GroupAttackTargetCommand(group, static_cast<Unit*>(target), 0);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_DEFEND: // Defend location.
            CheckPacketType(pkt, "PacketGroupOrder");
            LogMessage("defend location comes");
            g_World->GroupMoveCommand(group, x, y);
            break;
        case GROUP_PATROL: // patrol?
            if (is_teamplay_ready()) {
                g_World->GroupPatrolCommand(group, x, y);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_CAST_UNIT: // cast at unit/building?
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            // stop_mage_cast hook (5055FD): anti-invisibility target check
            if (StopMageCast(player, target)) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                g_World->GroupCastAtUnitCommand(group, static_cast<Unit*>(target), cast_spell);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_CAST_POS: // cast at position?
            CheckPacketType(pkt, "PacketGroupOrder");
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
                if (cast_spell && cast_spell->IsAreaSpell(packet_order->x, packet_order->y)) {
                    g_World->GroupCastAtPositionCommand(group, x, y, cast_spell);
                }
            }
            break;
        case GROUP_PICKUP:
            CheckPacketType(pkt, "PacketGroupOrder");
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
                Sack* sack = MapStuff_Instance->GetSackAt(x, y);
                if (!sack) {
                    CString msg;
                    msg.Format("Sack not found at %d,%d", x, y);
                    LogMessage(msg);
                    break;
                }
#ifdef A2SERVER_PATCH
                if (unit->inventory == nullptr) {
                    break;
                }
#endif
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                if (!CanUnitPickUpSack(unit, sack)) {
                    break;
                }
#endif
                unit->inventory->default_position = packet_order->param;
                g_World->OrderSwarmTo(unit, x, y);
            }
            break;
        case GROUP_ENTER_BUILDING:
            CheckPacketType(pkt, "PacketGroupOrder");
            // enter_b hook (505353): no-op trampoline in srvmgr; ResetAfkTimer runs below.
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
                auto* building = this->object_lists->building_list->FindById(packet_order->param);
                if (!building) {
                    CString msg;
                    msg.Format("No building #%d", packet_order->param);
                    LogMessage(msg);
                    break;
                }
                g_World->OrderEnterBuilding(unit, building);
            }
            break;
        case SCROLL_CAST_UNIT: // Cast point spell with a scroll.
        case SCROLL_CAST_POS: // Cast area spell with a scroll.
            CheckPacketType(pkt, "PacketGroupOrder");
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            // stop_unit_cast hook (50564D): anti-invisibility target check; runs
            // before TakeItemAt so a blocked scroll cast never consumes the scroll.
            if (StopUnitCast(player, target)) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                if (unit == nullptr || unit->inventory == nullptr) {
                    break;
                }
#endif
                uint16_t bag_slot = static_cast<uint16_t>(packet_order->slot) | (static_cast<uint16_t>(packet_order->slot_high) << 8);
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                // fix_scroll_burn hook (5056E1): peek the scroll first; an invalid
                // or blocked cast discards the request without removing the item
                // from the bag.
                POSITION item_it = nullptr;
                Item* peeked = unit->inventory->PeekItemAt(bag_slot, &item_it);
                if (peeked == nullptr) {
                    break;
                }
                Effect* eff = peeked->_effects.IsEmpty() ? nullptr : peeked->_effects.GetHead();
                if (!tangar_items::IsScroll(peeked) || eff == nullptr || eff->effect_id != 0x29
#ifdef A2TANGAR_HAT
                    // Tangar balance: only warriors cast from scrolls.
                    || (unit->unit_attrs & Unit::ATTR_MAGE) != 0
#endif
                ) {
                    g_NetStru1_main.SendUnitUpdate(unit, player, 0xFFFFFFFF, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }

                Spell* spell = new Spell(eff->spell_or_damage);
                spell->SetPower(eff->spell_value);
                if (packet_order->id != SCROLL_CAST_UNIT && !spell->IsAreaSpell(packet_order->x, packet_order->y)) {
                    delete spell;
                    g_NetStru1_main.SendUnitUpdate(unit, player, 0xFFFFFFFF, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }

                Item* item = unit->inventory->TakeItemAtPos(item_it, 1);
                unit->casting_item = item;
                unit->queued_spell = spell;
                if (packet_order->id == SCROLL_CAST_UNIT) {
                    g_World->GroupCastAtUnitCommand(group, static_cast<Unit*>(target), spell);
                } else {
                    g_World->GroupCastAtPositionCommand(group, x, y, spell);
                }
#else
                auto* item = unit->inventory->TakeItemAt(bag_slot, 1);
                if (!item || item->_effects.IsEmpty()) {
                    break;
                }

                Effect* eff = item->_effects.GetHead();
                if (eff && eff->effect_id == 0x29) {
                    unit->casting_item = item;

                    Spell* spell = new Spell(eff->spell_or_damage);
                    unit->queued_spell = spell;

                    spell->SetPower(eff->spell_value);
                    if (packet_order->id == SCROLL_CAST_UNIT) {
                        g_World->GroupCastAtUnitCommand(group, static_cast<Unit*>(target), spell);
                    } else {
                        if (!spell->IsAreaSpell(packet_order->x, packet_order->y)) {
                            unit->inventory->PutItemIntoBag(bag_slot, item);
                            unit->casting_item = nullptr;
                            delete spell;
                            unit->queued_spell = nullptr;
                        } else {
                            g_World->GroupCastAtPositionCommand(group, x, y, spell);
                        }
                    }
                }
#endif
            }
            break;
        case GROUP_STOP_AFK:
            g_World->GroupStopCommand(group);
            if (player && g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE) {
#ifdef A2TANGAR_HAT
                // camp hook (50512E, superseding SRV_CMP.xck): forbid camping from inside buildings.
                if ((unit->unit_attrs & Unit::ATTR_PHASED_OUT) == 0) {
                    player->StartAfkTimer();
                    if (Config::LogMode & SVL_CAMPING) {
                        if (Player* p = g_PlayersList->FindById(packet_order->from_player_id)) {
                            Printf("Player %s initiated camping.", (const char*)p->name);
                        }
                    }
                } else {
                    if (Config::LogMode & SVL_CAMPING) {
                        if (Player* p = g_PlayersList->FindById(packet_order->from_player_id)) {
                            Printf("Player %s tried to camp from building.", (const char*)p->name);
                        }
                    }
                }
#elif defined(A2SERVER_PATCH)
                // SRV_CMP.xck (505158 -> 50411E): forbid camping while phased out in a building.
                if ((unit->unit_attrs & Unit::ATTR_PHASED_OUT) == 0) {
                    player->StartAfkTimer();
                }
#else
                player->StartAfkTimer();
#endif
            }
            break;
        default:
            break;
        }
        return;
    }

    // PATH 2: Single command dispatch
    Player* player = nullptr;
    PacketEnterGame* packet_enter_game = reinterpret_cast<PacketEnterGame*>(pkt);
    PacketJoin* packet_join = reinterpret_cast<PacketJoin*>(pkt);
    PacketItemTransfer* packet_transfer = reinterpret_cast<PacketItemTransfer*>(pkt);
    Packet2Dwords* packet_2dwords = reinterpret_cast<Packet2Dwords*>(pkt);
    PacketDword* packet_dword = reinterpret_cast<PacketDword*>(pkt);
    PacketData* packet_data = reinterpret_cast<PacketData*>(pkt);
    PacketWord* packet_word = reinterpret_cast<PacketWord*>(pkt);
    PacketTerrain* packet_terrain = reinterpret_cast<PacketTerrain*>(pkt);

    // TODO: re-check 0x39, 0x48

    switch (pkt->id) {
    case ENTER_GAME: // Send player stat update?
#ifdef A2CLIENT
        //allods2 50001c
    {
        NetClientPeer* cli = g_NetStru1_main.GetClientByLowUid(packet_enter_game->from_player_id);
        this->Allods2_JoinPlayer(packet_enter_game->value1, packet_enter_game->value2, packet_enter_game->text, cli, packet_enter_game->value3);
    }
#else
        CheckPacketType(pkt, "PacketEnterGame");

        player = this->FindPlayerById(packet_enter_game->from_player_id);
        if (player) {
            NetClientPeer* ns2 = g_NetStru1_main.GetClientByPlayerID(packet_enter_game->from_player_id);
            if (ns2 && ns2->is_claimed != 0) {
                this->AssignPlayerSlot(player, packet_enter_game->value3);
            }
        }
#endif
        break;

    case JOIN_MISSION: // Join mission.
        CheckPacketType(pkt, "Packet2Dwords");
#ifdef A2SERVER_PATCH
        if (!g_PlayersList) {
            break;
        }
#endif
        player = g_PlayersList->FindById(packet_2dwords->from_player_id);
        if (player) {
            this->SendWorldState(player, (packet_2dwords->param1 == 0) ? 1 : 0);
        }
        break;

    case PLAYER_LEAVE:
        CheckPacketType(pkt, "Packet");
        player = this->FindPlayerById(pkt->from_player_id);
        if (player) {
            player->is_active = 0;
        }
        break;

    case REQUEST_SAVE_GAME: // Execute string command
        CheckPacketType(pkt, "PacketJoin");
        {
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            if (this->multiplayer != 0 || !g_PlayersList || !g_World) {
                break;
            }
#endif
            CString cmd(packet_join->name);
            this->SaveGame(&cmd);
            break;
        }

    case REQUEST_LOAD_GAME:
        CheckPacketType(pkt, "PacketJoin");
        LogMessage("Loading not suppported now.");
        break;

    case CLIENT_SHUTDOWN:
        CheckPacketType(pkt, "Packet");
        LogMessage("Client request shutdown.");
        break;

    case ITEM_OPERATION: // Item operation.
        CheckPacketType(pkt, "PacketItemTransfer");
        {
            Unit* target_unit = this->FindPlayerUnit(packet_transfer->from_player_id, packet_transfer->unit_id);
#ifdef A2SERVER_PATCH
            if (!target_unit || !target_unit->IsHumanoid() || !target_unit->inventory || !target_unit->position) {
                break;
            }
#else
            if (!target_unit) {
                break;
            }
#endif

            Humanoid* human = static_cast<Humanoid*>(target_unit);

            uint8_t from_type = packet_transfer->type;  // 1=unequip, 2=from_bag, 3=pickup_ground, 4=from_shop
            uint8_t to_type = packet_transfer->subtype; // 1=equip,   2=to_bag,   3=drop_ground,   4=sell_shop

            // Both types in [4..8]: shop-slot interaction --- delegate entirely.
            if (from_type >= TRANSFER_SRC_SHOP && from_type <= TRANSFER_SRC_SHELF_4 && to_type >= TRANSFER_DST_SHOP && to_type <= TRANSFER_DST_SHELF_4) {
                #ifdef A2SERVER_PATCH
                Shop* shop = this->FindShopFor(human);
                #else
                Shop* shop = this->FindShopAt(human->position);
                #endif
                if (shop) {
                    shop->HandleItemOperation(
                        human,
                        from_type, packet_transfer->param1,
                        to_type, packet_transfer->param2,
                        packet_transfer->param3
                    );
                }
                break;
            }

#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
            // choose_drop_item hook (50597C): prevent giga/pure players from dropping items onto the ground.
            if (ChooseDropItem(from_type, to_type, human)) {
                break;
            }
#endif

            // TRANSFER_SRC_SACK: pickup sack from ground.
            if (from_type == TRANSFER_SRC_SACK) {
#ifdef A2SERVER_PATCH
                if (!MapStuff_Instance) {
                    break;
                }
#endif
                Sack* sack = MapStuff_Instance->GetSackAtPos(human->position);
                if (!sack) {
                    LogMessage("Invalid pickup order - no sack there.");
                } else {
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                    if (!CanUnitPickUpSack(human, sack)) {
                        break;
                    }
#endif
                    human->inventory->default_position = static_cast<int16_t>(packet_transfer->param2);
                    human->order_state = Unit::ORDER_PICKUP;
                }
                break;
            }

            uint32_t update_mask = 0;
            int32_t equip_mask = 0;
            int32_t bag_pos = 0;
            int32_t bag_pos_delta = 0;
            int32_t count_before = 0;
            human->item_op_dirty_flags = 0;

            Item* item = nullptr;
            if (from_type == TRANSFER_SRC_BAG) {
                // Pick item from bag.
                count_before = human->inventory->items.GetSize();
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                // dont_eat_bad_food hook (505BDF): peek first when equipping from
                // the bag so forbidden items are never removed from the inventory.
                POSITION item_it = nullptr;
                Item* peeked = human->inventory->PeekItemAt(packet_transfer->param1, &item_it);
                if (peeked == nullptr) {
                    break;
                }
                if (to_type == TRANSFER_DST_EQUIP && !tangar_items::CanEat(human, peeked)) {
                    g_NetStru1_main.SendUnitUpdate(human, human->pOwner, 0xFFFFFFFF, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }
                item = human->inventory->TakeItemAtPos(item_it, packet_transfer->param3);
#else
                item = human->inventory->TakeItemAt(packet_transfer->param1, packet_transfer->param3);
#endif
                if (item) {
                    update_mask |= UNIT_UPD_INVENTORY_WEIGHT_SPEED;
                    item->upgraded_at_inn = 0;
                }
            } else if (from_type == TRANSFER_SRC_SHOP) {
                // Buy item from shop.
                #ifdef A2SERVER_PATCH
                Shop* shop = this->FindShopFor(human);
                #else
                Shop* shop = this->FindShopAt(human->position);
                #endif
                if (!shop) {
                    break;
                }
                item = shop->BuyItem(human, packet_transfer->param1, packet_transfer->param3);
            } else if (from_type == TRANSFER_SRC_UNEQUIP) {
                // Unequip item from body slot.
#ifndef A2CLIENT
                if (g_ServerConfig.gameType == GAME_TYPE_DEATHMATCH || g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
                    break;
                }
#endif
                int32_t slot = (int16_t)packet_transfer->param1 + 1;
                if (slot == item_slot::weapon) {
                    item = human->Unequip(human->weapon);
                } else if (slot == item_slot::shield) {
                    item = human->Unequip(human->shield);
                } else if (slot >= item_slot::unused_3 && slot <= item_slot::max_armor) {
                    if (human->IsHumanoid() == 0) {
                        LogMessage("Error - Trying to takeoff armor from non humanoid ");
                    } else {
                        item = human->Unequip(human->equipment[slot]);
                    }
                }
                if (item) {
                    item->upgraded_at_inn = 0;
                    update_mask |= UNIT_UPD_EQUIP_WEIGHT_SPEED;
                    equip_mask  |= (slot < 3) ? (EQUIP_SLOT_WEAPON | EQUIP_SLOT_SHIELD) : (1 << (slot - 1));
                }
            }

            if (!item) {
                break;
            }

            if (to_type == TRANSFER_DST_EQUIP) {
                // Equip item.
                human->inventory->default_position = packet_transfer->param1;
                uint16_t item_slot_type = item->item_id.slot;
                equip_mask |= (item_slot_type < 3) ? (EQUIP_SLOT_WEAPON | EQUIP_SLOT_SHIELD) : (1 << (item_slot_type - 1));
                Item* prev = item;
                item = human->UseItem(item); // equip; returns displaced item if any
                if (item) {
                    human->inventory->PutItemIntoBag(packet_transfer->param1, item);
                }
                if (from_type == TRANSFER_SRC_BAG && human->inventory->items.GetSize() == count_before && item != prev) {
                    bag_pos = packet_transfer->param1;
                    bag_pos_delta = 1;
                }
                human->AddCarriedWeight(0);
                update_mask |= UNIT_UPD_EQUIP_WEIGHT_SPEED;
            } else if (to_type == TRANSFER_DST_BAG) {
                // Put item into bag slot.
                human->inventory->PutItemIntoBag(packet_transfer->param2, item);
                human->AddCarriedWeight(0);
                update_mask |= UNIT_UPD_INVENTORY_WEIGHT_SPEED;
            } else if (to_type == TRANSFER_DST_SHOP) {
                // Sell item to shop.
                item->pOwner = human->pOwner;
                #ifdef A2SERVER_PATCH
                Shop* shop = this->FindShopFor(human);
                #else
                Shop* shop = this->FindShopAt(human->position);
                #endif
                if (!shop) {
                    break;
                }
                shop->SellItemFor(human, packet_transfer->param2, item);
                update_mask |= UNIT_UPD_WEIGHT_SPEED;
            } else if (to_type == TRANSFER_DST_GROUND) {
                // Drop item on ground (create sack).
#ifdef A2SERVER_PATCH
                if (!MapStuff_Instance || !this->object_lists || !this->object_lists->sack_list) {
                    human->inventory->PutItemIntoBagAtDefault(item);
                    break;
                }
#endif
                Inventory* sack_inv = new Inventory();
                sack_inv->PutItemIntoBagAtDefault(item);
                uint8_t drop_x = (uint8_t)(packet_transfer->param2 & 0xFF);
                uint8_t drop_y = (uint8_t)(packet_transfer->param2 >> 8);
                int dx = std::abs((int)human->position->GetX() - (int)drop_x);
                int dy = std::abs((int)human->position->GetY() - (int)drop_y);
                if (dx <= 2 && dy <= 2) {
                    TokenPos new_pos(drop_x, drop_y, MapStuff_Instance);
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                    // drop_item_under hook (505E9C)
                    PoisonStapleCell(&new_pos);
#endif
                    this->object_lists->sack_list->DropInventoryAt(&new_pos, sack_inv, 0, 1);
                } else {
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                    // drop_item_to_another hook (505EBE)
                    PoisonStapleCell(human->position);
#endif
                    this->object_lists->sack_list->DropInventoryAt(human->position, sack_inv, 0, 1);
                }
                human->AddCarriedWeight(0);
                update_mask |= UNIT_UPD_WEIGHT_SPEED;
            }

            g_NetStru1_main.SendUnitUpdate(human, nullptr,
                                    update_mask | human->item_op_dirty_flags,
                                    equip_mask, bag_pos, bag_pos + bag_pos_delta);
            DWORD tick = GetTickCount();
            if (tick - human->pOwner->last_save_tick > 15000 || to_type == TRANSFER_DST_GROUND) {
                this->SaveCharacter(human);
            }
            break;
        }

    case DROP_GOLD: // Gold drop - create money sack on the ground
        CheckPacketType(pkt, "Packet2Dwords");
        {
#ifdef A2SERVER_PATCH
            if (!g_PlayersList || !MapStuff_Instance || !this->object_lists || !this->object_lists->sack_list) {
                break;
            }
#endif
            player = g_PlayersList->FindById(packet_2dwords->from_player_id);
            if (!player) {
                CString msg;
                msg.Format("Order error: no such Player %d", packet_2dwords->from_player_id);
                LogMessage(msg);
                break;
            }

            UnitList* unit_list = player->unit_list;
            Unit* unit = (unit_list && unit_list->unit_list.GetSize() > 0)
                        ? unit_list->unit_list.GetHead()
                        : nullptr;

            int32_t amount = packet_2dwords->param1;
#ifdef A2SERVER_PATCH
            if (!unit || !unit->position || amount < 1 || player->money < amount) {
                break;
            }
#else
            if (!unit || amount < 1 || player->money < amount) {
                break;
            }
#endif

#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
            // drop_gold hook (5060A4): prevent giga/pure players from dropping gold.
            if (HandleDropGoldSolo(player)) {
                break;
            }
#endif

            player->money -= amount;

            uint8_t drop_x = static_cast<uint8_t>(packet_2dwords->param2 & 0xFF);
            uint8_t drop_y = static_cast<uint8_t>((packet_2dwords->param2 >> 8) & 0xFF);

            int dx = std::abs(static_cast<int>(unit->position->GetX()) - static_cast<int>(drop_x));
            int dy = std::abs(static_cast<int>(unit->position->GetY()) - static_cast<int>(drop_y));

            if (dx <= 2 && dy <= 2) {
                TokenPos drop_pos(drop_x, drop_y, MapStuff_Instance);
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                PoisonStapleCell(&drop_pos);
#endif
                this->object_lists->sack_list->DumpInventoryAt(&drop_pos, nullptr, amount, 1);
            } else {
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
                PoisonStapleCell(unit->position);
#endif
                this->object_lists->sack_list->DumpInventoryAt(unit->position, nullptr, amount, 1);
            }

            if (GetTickCount() - unit->pOwner->last_save_tick > 15000) {
                this->SaveCharacter((Humanoid*)unit);
            }
            break;
        }

    case ENTER_SHOP: // Enter shop.
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifdef A2SERVER_PATCH
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
                #ifdef A2SERVER_PATCH
                Shop* shop = this->FindShopFor(unit);
                #else
                Shop* shop = this->FindShopAt(unit->position);
                #endif
            if (!shop) {
                break;
            }
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            // enter_shop hook (50623D): require alive unit, log entry under SVL_BUILDINGS, and cancel camp.
            if (unit->hp <= 0) {
                break;
            }
#endif
            unit->CancelQueuedSpell();
            unit->pOwner->building_entered_from_yx = unit->position->GetY() * 0x100 + unit->position->GetX();
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (Config::LogMode & SVL_BUILDINGS) {
                Printf("Player %s entered shop ID=%u from (%u, %u).",
                       (const char*)unit->pOwner->name,
                       static_cast<uint32_t>(shop->TokenID & 0xFFFF),
                       static_cast<uint32_t>(unit->position->GetX()),
                       static_cast<uint32_t>(unit->position->GetY()));
            }
#endif
            shop->AttachUnit(unit);
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (unit->pOwner != nullptr) {
                unit->pOwner->ResetAfkTimer();
            }
#endif
            break;
        }

    case SHOP_BUY:
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifdef A2SERVER_PATCH
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifdef A2SERVER_PATCH
            Shop* shop = this->FindShopFor(unit);
            #else
            Shop* shop = this->FindShopAt(unit->position);
            #endif
            if (!shop) {
                break;
            }
            shop->ConfirmBuy(unit);
            if (GetTickCount() - unit->pOwner->last_save_tick > 15000) {
                this->SaveCharacter((Humanoid*)unit);
            }
            break;
        }

    case SHOP_SELL:
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifdef A2SERVER_PATCH
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit || !unit->position) {
                break;
            }
#endif
            #ifdef A2SERVER_PATCH
            Shop* shop = this->FindShopFor(unit);
            #else
            Shop* shop = this->FindShopAt(unit->position);
            #endif
            if (!shop) {
                break;
            }
            shop->ConfirmSell(unit);
            if (GetTickCount() - unit->pOwner->last_save_tick > 15000) {
                this->SaveCharacter((Humanoid*)unit);
            }
            break;
        }

    case SHOP_TAKE_BACK:
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifdef A2SERVER_PATCH
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifdef A2SERVER_PATCH
            Shop* shop = this->FindShopFor(unit);
            #else
            Shop* shop = this->FindShopAt(unit->position);
            #endif
            if (!shop) {
                break;
            }
            shop->ReturnItems(unit);
            break;
        }

    case SHOP_CLOSE:
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifdef A2SERVER_PATCH
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifdef A2SERVER_PATCH
            Shop* shop = this->FindShopFor(unit);
            #else
            Shop* shop = this->FindShopAt(unit->position);
            #endif
            if (!shop) {
                break;
            }
#ifdef A2SERVER_PATCH
            // left_shop hook (5065E5)
            if (Config::LogMode & SVL_BUILDINGS) {
                Printf("Player %s left shop.", (const char*)unit->pOwner->name);
            }
#endif
            shop->ReturnItems(unit);
            shop->CloseShop(unit);
            break;
        }

    case ENTER_INN: // Enter inn.
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifdef A2SERVER_PATCH
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifdef A2SERVER_PATCH
            Inn* inn = this->FindInnFor(unit);
            #else
            Inn* inn = this->FindInnAt(unit->position);
            #endif
            if (!inn) {
                break;
            }
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            // enter_inn hook (5062FB): require alive unit, log entry under SVL_BUILDINGS, and cancel camp.
            if (unit->hp <= 0) {
                break;
            }
#endif
            unit->CancelQueuedSpell();
            unit->pOwner->building_entered_from_yx = unit->position->GetY() * 0x100 + unit->position->GetX();
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (Config::LogMode & SVL_BUILDINGS) {
                Printf("Player %s entered inn! ID=%u from (%u, %u).",
                       (const char*)unit->pOwner->name,
                       static_cast<uint32_t>(inn->TokenID & 0xFFFF),
                       static_cast<uint32_t>(unit->position->GetX()),
                       static_cast<uint32_t>(unit->position->GetY()));
            }
#endif
            inn->UpdateQuests(unit);
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (unit->pOwner != nullptr) {
                unit->pOwner->ResetAfkTimer();
            }
#else
            CString m;
            m.Format("Enter inn: player %d, unit %d, inn %d at (%d, %d)", packet_word->from_player_id, packet_word->value, inn->building_id, unit->position->GetX(), unit->position->GetY());
            LogMessage(m);
#endif
            break;
        }

    case REQUEST_MAP_INFO:
        CheckPacketType(pkt, "Packet2Dwords");
        {
#ifdef A2SERVER_PATCH
            if (!g_PlayersList) {
                break;
            }
#endif
            player = g_PlayersList->FindById(packet_2dwords->from_player_id);
            if (player) {
                this->SendMapInfo(player);
            }
            break;
        }

    case EXIT_INN:
        CheckPacketType(pkt, "Packet2Dwords");
        {
            Unit* unit = this->FindPlayerUnit(packet_2dwords->from_player_id, packet_2dwords->param1);
#ifdef A2SERVER_PATCH
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifdef A2SERVER_PATCH
            Inn* inn = this->FindInnFor(unit);
            #else
            Inn* inn = this->FindInnAt(unit->position);
            #endif
            if (!inn) {
                break;
            }
#ifdef A2SERVER_PATCH
            // left_inn hook (5063B6)
            if (Config::LogMode & SVL_BUILDINGS) {
                Printf("Player %s left inn.", (const char*)unit->pOwner->name);
            }
#endif
            inn->RemoveUnit(static_cast<Humanoid*>(unit), packet_2dwords->param2);
            CString m;
            m.Format("Exit inn: player %d, unit %d, field: %x", packet_2dwords->from_player_id, packet_2dwords->param1, packet_2dwords->param2);
            LogMessage(m);
            break;
        }

    case REQUEST_FILE_CHUNK: // Map file chunk download --- send a chunk of current_map_name to the client
        CheckPacketType(pkt, "Packet2Dwords");
        {
            player = this->FindPlayerById(packet_2dwords->from_player_id);
            if (!player) {
                break;
            }

            PacketFileChunk& resp = PacketFileChunk::Inst;
            resp.to_player_id = player->player_id;
            resp.id = FILE_CHUNK;

            // Copy the map file name into preamble.
            int backslash_pos = this->current_map_name.ReverseFind('\\');
            CString tail;
            const char* name_src;
            if (backslash_pos == -1) {
                name_src = this->current_map_name;
            } else {
                tail = this->current_map_name.Mid(backslash_pos + 1);
                name_src = tail;
            }
            std::strcpy(reinterpret_cast<char*>(resp.preamble), name_src);

            int32_t file_start = packet_2dwords->param1;

            CFile f;
            if (f.Open(this->current_map_name, CFile::modeRead | CFile::shareDenyNone, nullptr)) {
                int32_t file_length = f.GetLength();
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
                if (file_start < 0 || file_start > file_length) {
                    f.Close();
                    break;
                }
#endif

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                constexpr int32_t kMaxChunkSize = static_cast<int32_t>(sizeof(resp.var_data)); // 64 KiB
#else
                constexpr int32_t kMaxChunkSize = 0x1000;
#endif
                int32_t chunk_size = kMaxChunkSize;
                if (file_length - file_start < kMaxChunkSize) {
                    chunk_size = file_length - file_start;
                }

                resp.offset = file_start;
                resp.total_length = file_length;

                resp.count = chunk_size;
                f.Seek(static_cast<LONG>(file_start), CFile::begin);
                if (chunk_size > 0) {
                    f.Read(resp.var_data, static_cast<UINT>(chunk_size));
                }
                f.Close();
            }
            g_NetStru1_main.QueuePacketSend(&resp);
            g_NetStru1_main.SendTickPacket(player);
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (NetClientPeer* cli = g_NetStru1_main.GetClientByPlayerID(player->player_id)) {
                cli->SendData();
            }
#endif
            break;
        }

    case CHEAT_MONEY:
        CheckPacketType(pkt, "Packet2Dwords");
        {
            if (this->multiplayer != 0) {
                break;
            }
            player = this->FindPlayerById(packet_2dwords->from_player_id);
            if (player) {
                player->AddMoney(packet_2dwords->param1, 1);
            }
            break;
        }

    case CHEAT_SHOP:
        CheckPacketType(pkt, "Packet2Dwords");
        if (this->multiplayer == 0) {
            g_DefaultShop.GenerateAssortment();
        }
        break;

    case SET_DIPLOMACY: // Diplomacy bulk update
        CheckPacketType(pkt, "PacketTerrain");
        {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (!g_World || !g_PlayersList || (g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE && g_ServerConfig.gameType != GAME_TYPE_ARENA)) {
                break;
            }
#elif defined(A2CLIENT)
            if (!g_World) {
                break;
            }
#else
            if (!g_World || (g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE && g_ServerConfig.gameType != GAME_TYPE_ARENA)) {
                break;
            }
#endif

            player = g_PlayersList->FindById(packet_terrain->from_player_id);
            if (!player) {
                break;
            }

            int32_t count = packet_terrain->count;
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
            if (count < 0 || count > 0x10000 || player->player_id >= 70) {
                break;
            }
#endif

            // Copy packet_terrain->buf before iterating: SendVisibilityState()
            // below reuses the PacketTerrain::Inst singleton and overwrites buf.
            CWordArray modification_copy;
            modification_copy.SetSize(count, -1);
            if (count > 0) {
                memcpy(modification_copy.GetData(), packet_terrain->buf, static_cast<size_t>(count) * 2);
            }
            const uint16_t* modification = modification_copy.GetData();

            for (POSITION node = g_PlayersList->list.GetHeadPosition(); node;) {
                Player* other = g_PlayersList->list.GetNext(node);
                if (!other) {
                    break;
                }

                int other_id = other->player_id;
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
                if (other == player || other_id < 0 || other_id >= count || other_id >= 70) {
                    continue;
                }
#endif

                uint8_t* diplo_slot = &g_World->diplomacy.diplomacy[player->player_id][other_id];
                uint8_t old_val = *diplo_slot;
                uint8_t new_val = static_cast<uint8_t>(modification[other_id] & 0x17);

                if (old_val == new_val) {
                    continue;
                }

#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
                // log_dip_change hook (5081DC): enforce GMF_PLAYERS_VISION / GMF_PLAYERS_ALLY
                // toward target GMs and log individual diplomacy bit transitions.
                uint8_t requested_val = new_val;
                if ((other->flags & GMF_PLAYERS_VISION) == GMF_PLAYERS_VISION) {
                    new_val |= 0x10;
                }
                if ((other->flags & GMF_PLAYERS_ALLY) == GMF_PLAYERS_ALLY) {
                    new_val |= 0x02;
                }
                if (Config::LogMode & SVL_DIPLOMACY) {
                    static const char* const diplo_names[4] = {"war", "ally", "ignore", "vision"};
                    static const uint8_t diplo_flags[4] = {1, 2, 4, 0x10};
                    for (int i = 0; i < 4; ++i) {
                        if ((old_val & diplo_flags[i]) != 0 && (requested_val & diplo_flags[i]) == 0) {
                            Printf("Player %s unset %s to player %s", (const char*)player->name, diplo_names[i], (const char*)other->name);
                        }
                        if ((old_val & diplo_flags[i]) == 0 && (requested_val & diplo_flags[i]) != 0) {
                            Printf("Player %s set %s to player %s", (const char*)player->name, diplo_names[i], (const char*)other->name);
                        }
                    }
                }
#endif

                *diplo_slot = new_val;

                if ((new_val & 0x10) == 0) {
                    // Vision sharing disabled with `other`
                    player->vision_sharing_mask &= ~other->vision_sharing_id;
                    if (old_val & 0x10) {
                        // Was sharing before --- revoke visibility
#ifdef A2SERVER_PATCH
                        if (player->main_unit != nullptr) {
                            g_NetStru1_main.SendUnitUpdate(player->main_unit, other, UNIT_UPD_SEND_EQUIPMENT, EQUIP_SLOTS_ALL, 0, 0);
                        }
#else
                        g_NetStru1_main.SendUnitUpdate(player->main_unit, other, UNIT_UPD_SEND_EQUIPMENT, EQUIP_SLOTS_ALL, 0, 0);
#endif
                    }
                } else {
                    // Vision sharing enabled with `other`
                    player->vision_sharing_mask |= other->vision_sharing_id;
                    if (!(old_val & 0x10)) {
                        // Wasn't sharing before --- send full unit state for each of player's units
                        if (player->unit_list) {
                            for (POSITION unode = player->unit_list->unit_list.GetHeadPosition(); unode;) {
                                g_NetStru1_main.SendUnitUpdate(player->unit_list->unit_list.GetNext(unode), other, UNIT_UPD_ALL_STATS_EQUIPMENT, EQUIP_SLOTS_ALL, 0, 0);
                            }
                        }
                    }
                }
                g_NetStru1_main.SendVisibilityState(other);
            }
            break;
        }

    case SET_PARAMETER: // Player parameter change
        CheckPacketType(pkt, "Packet2Dwords");
        {
            if (!g_World) {
                break;
            }
            player = this->FindPlayerById(packet_2dwords->from_player_id);
            if (!player) {
                break;
            }

            int32_t param_type  = packet_2dwords->param1;
            int32_t param_value = packet_2dwords->param2;

            if (param_type >= set_param_op::hotkey_broadcast) {
                CString msg;
                msg.Format("Request to set unknown parameter %d unprocessed", param_type);
                LogMessage(msg);
                break;
            }

            int32_t val;

            switch (param_type) {
            case set_param_op::wimpy_mode:
                val = (param_value == 1) ? 10 : (param_value == 2) ? 30 : 0;
                g_World->SetWithdrawThresholds(0, val * 2, val * 3, player);
                g_World->SetWimpyThresholds(val, val, val, player);
                break;
            case set_param_op::formation:
                val = (param_value == 0) ? 0 : (param_value == 1) ? 2 : 1;
                g_World->SetFormation(player, val);
                break;
            case set_param_op::autobuff: // Autobuff mask
                if (player->settings) {
                    player->settings->autobuff_mask = static_cast<uint8_t>(param_value);
                }
                break;
            case set_param_op::active_spell: {
                    Unit* unit = this->FindPlayerUnit(packet_2dwords->from_player_id, static_cast<uint16_t>(param_value));
#ifdef A2SERVER_PATCH
                    if (unit && unit->ai_state && unit->spell_book) {
                        uint8_t new_spell_id = static_cast<uint8_t>(param_value >> 16);
                        if (new_spell_id != 0 && unit->spell_book->GetSpell(new_spell_id) == nullptr) {
                            break;
                        }
                        if (unit->ai_state->spell_id == new_spell_id) {
                            unit->ai_state->spell_id = 0;
                        } else {
                            unit->ai_state->spell_id = new_spell_id;
                        }

                        Humanoid* human = static_cast<Humanoid*>(unit);
                        g_NetStru1_main.SendUnitUpdate(human, human->pOwner, UNIT_UPD_SPELLS, EQUIP_SLOTS_ALL, 0, 0);
                    }
#else
                    if (unit && unit->ai_state) {
                        uint8_t new_spell_id = static_cast<uint8_t>(param_value >> 16);
                        if (unit->ai_state->spell_id == new_spell_id) {
                            unit->ai_state->spell_id = 0;
                        } else {
                            unit->ai_state->spell_id = new_spell_id;
                        }
                        
                        Humanoid* human = static_cast<Humanoid*>(unit);
                        g_NetStru1_main.SendUnitUpdate(human, human->pOwner, UNIT_UPD_SPELLS, EQUIP_SLOTS_ALL, 0, 0);
                    }
#endif
                    break;
                }
            default: {
                CString msg;
                msg.Format("Request to set unknown parameter %d unprocessed", param_type);
                LogMessage(msg);
                break;
            }
            }
            break;
        }

    case JOIN_MAP: { // Join map.
#ifdef A2CLIENT
        Player* player = this->FindPlayerById(packet_2dwords->from_player_id);
        if (player) {
            Human* human = this->CreatePlayerCharacter(player, packet_2dwords->param1 & 0xff,
                                            (packet_2dwords->param1 >> 8) & 0xff,
                                            (packet_2dwords->param1 >> 16) & 0xff,
                                            (packet_2dwords->param1 >> 24) & 0xff,
                                            (packet_2dwords->param2) & 0xff,
                                            (packet_2dwords->param2 >> 8) & 0xff );
            g_NetStru1_main.SendTickPacket(human->pOwner);

            if (GetTickCount() - human->pOwner->last_save_tick > 15000) {
                this->SaveCharacter(human);
            }
        }
        break;
#else
            CheckPacketType(pkt, "Packet2Dwords");
            player = this->FindPlayerById(packet_2dwords->from_player_id);
#ifdef A2SERVER_PATCH
            if (!player || !player->main_unit) {
                break;
            }
#else
            if (!player) {
                break;
            }
#endif

            if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE && (player->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
#ifdef A2TANGAR_HAT
                // imp_CheckShield hook (506A53): only grant JOIN_MAP spawn buffs once per map session.
                bool allow_join_buffs = false;
                PlayerInfo* pi = PI_Get(player);
                if (pi != nullptr && !pi->Casted) {
                    pi->Casted = true;
                    allow_join_buffs = true;
                } else {
                    Printf("Warning: player %s tried to use shield bug!", (const char*)player->name);
                }
                if (allow_join_buffs)
#endif
                {
                {
                    Effect* eff = new Effect("castSpell=Invisibility:20");
                    eff->itemDataID  = 0xC;
                    eff->typeId      = 0x20;
                    eff->usage_type |= Effect::USAGE_DURATION;
                    eff->spell_value = 0x140;
                    eff->RemoveFromUnit(player->main_unit);
                }
                {
                    Effect* eff = new Effect("castSpell=Protection_from_Fire:200");
                    eff->itemDataID     = 4;
                    eff->typeId         = 0x10;
                    eff->usage_type    |= Effect::USAGE_DURATION;
                    eff->effect_id      = 0x15;
                    eff->spell_or_damage = 0x96;
                    eff->spell_value    = 0x140;
                    eff->RemoveFromUnit(player->main_unit);
                }
                {
                    Effect* eff = new Effect("castSpell=Protection_from_Water:200");
                    eff->itemDataID     = 8;
                    eff->typeId         = 0x18;
                    eff->usage_type    |= Effect::USAGE_DURATION;
                    eff->effect_id      = 0x16;
                    eff->spell_or_damage = 0x96;
                    eff->spell_value    = 0x140;
                    eff->RemoveFromUnit(player->main_unit);
                }
                {
                    Effect* eff = new Effect("castSpell=Protection_from_Earth:200");
                    eff->itemDataID     = 0x13;
                    eff->typeId         = 0x2E;
                    eff->usage_type    |= Effect::USAGE_DURATION;
                    eff->effect_id      = 0x18;
                    eff->spell_or_damage = 0x96;
                    eff->spell_value    = 0x140;
                    eff->RemoveFromUnit(player->main_unit);
                }
                {
                    Effect* eff = new Effect("castSpell=Protection_from_Air:200");
                    eff->itemDataID     = 0xD;
                    eff->typeId         = 0x22;
                    eff->usage_type    |= Effect::USAGE_DURATION;
                    eff->effect_id      = 0x17;
                    eff->spell_or_damage = 0x96;
                    eff->spell_value    = 0x140;
                    eff->RemoveFromUnit(player->main_unit);
                }
                {
                    Effect* eff = new Effect("castSpell=Shield:200");
                    eff->itemDataID     = 0x1B;
                    eff->typeId         = 0x3E;
                    eff->usage_type    |= Effect::USAGE_DURATION;
                    eff->effect_id      = 0x10;
                    eff->spell_or_damage = 0x96;
                    eff->spell_value    = 0x140;
                    eff->RemoveFromUnit(player->main_unit);
                }
                }
            }

#ifdef A2TANGAR_HAT
            // imp_GMNoClip hook (5070EC): re-apply the noclip footprint clear
            // on return-to-map, then the full unit update
            TangarCheckPlayerNoClip(player);
#else
            g_NetStru1_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
#endif
            if ((player->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                player->main_unit->ReturnToMap();
            }
            g_NetStru1_main.SendGameInfo(g_ServerConfig.game_speed, player);
            break;
#endif
        }

    case CHEAT_SUMMON:
        CheckPacketType(pkt, "PacketJoin");
        {
            if (this->multiplayer != 0) {
                break;
            }
#ifdef A2SERVER_PATCH
            if (!g_PlayersList) {
                break;
            }
#endif
            player = g_PlayersList->FindById(packet_join->from_player_id);
            if (!player || !player->main_unit) {
                break;
            }

            int32_t idx = packet_join->__as_dword;
            if (idx <= 0 || idx >= g_GameDataRes.humans.GetSize()) {
                break;
            }

            Human* new_unit = this->SummonUnit(&g_GameDataRes.humans[idx].name, player->main_unit, 1);
            if (new_unit) {
                new_unit->name = CString(packet_join->name);
                g_NetStru1_main.SendUnitUpdate(new_unit, new_unit->pOwner, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
            }
            break;
        }

    case REQUEST_UNITS_RESEND:
        CheckPacketType(pkt, "Packet");
        {
#ifdef A2SERVER_PATCH
            if (!g_PlayersList) {
                break;
            }
#endif
            player = g_PlayersList->FindById(pkt->from_player_id);
            if (player) {
                g_NetStru1_main.ResendPlayerUnits(player);
            }
            break;
        }

    case REQUEST_RESPAWN: // Set respawn flag when unit is deeply dead (hp < -39)
        CheckPacketType(pkt, "Packet");
        {
            player = this->FindPlayerById(pkt->from_player_id);
            if (player && player->main_unit && player->main_unit->hp < -39) {
                player->respawn_requested = 1;
            }
            break;
        }

    case HURT_SELF: // "Hurt myself" command.
        CheckPacketType(pkt, "Packet");
        {
            if (!g_World) {
                break;
            }
            player = this->FindPlayerById(pkt->from_player_id);
            if (player) {
                player->ResetAfkTimer();

                if (player->main_unit && player->main_unit->hp > -1) {
#if defined(A2SERVER_PATCH) && defined(A2TANGAR_HAT)
                    // self_damage hook (5084F5): don't attribute self-damage
                    // (zero damage_by / last_hit_by before the hit processes)
                    player->main_unit->last_hit_by = nullptr;
#endif
                    player->main_unit->hp -= 1;
                    g_NetStru1_main.SendLevelUp(player->main_unit, 1);
                }
            }
            break;
        }

    case CHAT: // Chat message.
        CheckPacketType(pkt, "PacketJoin");
        {
#ifdef A2SERVER_PATCH
            // chat_crash_fix hook (50716D): control characters in the chat
            // text are replaced with spaces before further processing
            for (char* p = packet_join->name; *p != '\0'; p++) {
                if ((uint8_t)*p < 0x20) {
                    *p = ' ';
                }
            }
#endif
            CString msg(packet_join->name);
            if (msg.IsEmpty()) {
                break;
            }

#ifdef A2SERVER_PATCH
            if (!g_PlayersList) {
                break;
            }
#endif
            player = g_PlayersList->FindById(packet_join->from_player_id);
            if (!player) {
                break;
            }

            uint8_t chat_type = packet_join->token_id;   // chat type (byte 0xb)
            uint8_t recipient_id = packet_join->player_id;  // private message target (byte 0xa)

#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            // chat_log hook (50721C): format ally ("--> ") and private (">>>") chat lines.
            {
                char chat_line[5000];
                if (chat_type == CHAT_TYPE_ALLIES) {
                    _snprintf(chat_line, sizeof(chat_line) - 1, "--> %s: %s", (const char*)player->name, (const char*)msg);
                } else if (chat_type == CHAT_TYPE_PRIVATE) {
                    Player* to_player = g_PlayersList->FindById(recipient_id);
                    const char* to_name = (to_player != nullptr) ? (const char*)to_player->name : "(null)";
                    _snprintf(chat_line, sizeof(chat_line) - 1, "%s >>> %s: %s", (const char*)player->name, to_name, (const char*)msg);
                } else {
                    _snprintf(chat_line, sizeof(chat_line) - 1, "%s: %s", (const char*)player->name, (const char*)msg);
                }
                chat_line[sizeof(chat_line) - 1] = '\0';
                PostConsoleLine(chat_line);
            }
#else
            LogMessage(player->name + ": " + msg);
#endif

            if (msg[0] == '#') {
                this->CheatCommand(player, msg);
                break;
            }

#ifdef A2SERVER_PATCH
            // public_chat/private_chat/shout_chat hooks: mute system - a
            // per-player timed mute (PI UnmuteDate) or the global SVF_MUTED
            // server flag suppress the message; GMs (GMF_ANY) bypass the
            // global flag only
            PlayerInfo* pi = PI_Get(player);
            if ((pi != nullptr && pi->UnmuteDate != 0 && time(nullptr) < (time_t)pi->UnmuteDate) ||
                ((Config::ServerFlags & SVF_MUTED) != 0 && (player->flags & GMF_ANY) != GMF_ANY)) {
                break;
            }
#endif

            PacketJoin out;
            out.id = packet_join->id;
            out.__as_dword = (uint32_t)(packet_join->from_player_id & 0xFF) | ((uint32_t)chat_type << 8);

            switch (chat_type) {
            case CHAT_TYPE_REGULAR: // Regular message: send to all non-AI players within range.
#ifdef A2SERVER_PATCH
                if (player->main_unit == nullptr || player->main_unit->position == nullptr) {
                    break;
                }
#endif
                for (POSITION node = g_PlayersList->list.GetHeadPosition(); node;) {
                    Player* other = g_PlayersList->list.GetNext(node);
                    if (other->is_ai) { // the binary skips AI players here (50764a)
                        continue;
                    }
#ifdef A2SERVER_PATCH
                    // public_chat_2 hook: don't deliver to players without a
                    // main unit, or phased-out units (attrs bit 8)
                    if (other->main_unit == nullptr || other->main_unit->position == nullptr || (other->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                        continue;
                    }
#endif
                    if (player->main_unit->position->Distance(other->main_unit->position) <= g_ServerConfig.chat_range) {
                        out.to_player_id = other->player_id;
                        strcpy(out.name, packet_join->name);
                        g_NetStru1_main.QueuePacketSend(&out);
                    }
                }
                break;
            case CHAT_TYPE_ALLIES: // Allies: send to players with diplomacy bit 2 set toward sender.
#ifdef A2SERVER_PATCH
                if (g_World == nullptr || player->player_id >= 32) {
                    break;
                }
#endif
                for (POSITION node = g_PlayersList->list.GetHeadPosition(); node;) {
                    Player* other = g_PlayersList->list.GetNext(node);
                    if (other->is_ai) { // the binary skips AI players here (507489)
                        continue;
                    }
#ifdef A2SERVER_PATCH
                    // private_chat_2 hook: don't deliver to players without a
                    // main unit, or phased-out units (attrs bit 8)
                    if (other->main_unit == nullptr || (other->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                        continue;
                    }
#endif
                    if ((g_World->diplomacy.diplomacy[player->player_id][other->player_id] & DIPLO_ALLIANCE) != 0) {
                        out.to_player_id = other->player_id;
                        strcpy(out.name, packet_join->name);
                        g_NetStru1_main.QueuePacketSend(&out);
                    }
                }
                break;
            case CHAT_TYPE_PRIVATE: // Private message.
            {
                out.from_player_id = player->player_id;
                out.player_id = player->player_id;
                out.token_id = chat_type;
                // CC self: addressed to the sender (507381 loads player->player_id), not to the
                // raw packet field, which is 0 for client chat and would broadcast the message.
                out.to_player_id = player->player_id;
                strcpy(out.name, packet_join->name);
                g_NetStru1_main.QueuePacketSend(&out);
#ifdef A2SERVER_PATCH
                // private_chat_3 hook: don't deliver to a recipient whose
                // unit is missing or phased out (the sender CC stands)
                Player* recipient = g_PlayersList->FindById(recipient_id);
                if (recipient == nullptr || recipient->main_unit == nullptr || (recipient->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                    break;
                }
#endif
                // Deliver to target.
                out.to_player_id = (uint16_t)recipient_id;
                g_NetStru1_main.QueuePacketSend(&out);
                break;
            }
            case CHAT_TYPE_YELL: // Yell: global with cooldown.
                if (player->shout_cooldown == 0) {
                    out.from_player_id = player->player_id;
                    out.player_id = player->player_id;
                    out.token_id = chat_type;
                    out.to_player_id = 0;
                    strcpy(out.name, packet_join->name);
                    g_NetStru1_main.QueuePacketSend(&out);
                    player->shout_cooldown = g_ServerConfig.shout_delay;
                } else {
                    g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_SHOUT_COOLDOWN, player->shout_cooldown, player);
                }
                break;
            case CHAT_TYPE_GLOBAL: // Global broadcast (no cooldown)
                out.from_player_id = player->player_id;
                out.player_id = player->player_id;
                out.token_id = chat_type;
                out.to_player_id = 0;
                strcpy(out.name, packet_join->name);
                g_NetStru1_main.QueuePacketSend(&out);
                break;
            default:
                break;
            }
            break;
        }

    case ANNOUNCEMENT: // Server-wide announcement
        CheckPacketType(pkt, "PacketJoin");
        {
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            if (this->multiplayer != 0) {
                break;
            }
#endif
            // WAT: Vanilla builds a local announcement packet but then sends the ORIGINAL packet. We send the constructed announcement instead.
            PacketJoin announcement;
            announcement.id = ANNOUNCEMENT;
            std::strncpy(announcement.name, packet_join->name, 1023);
#if defined(A2SERVER_PATCH) && !defined(A2CLIENT)
            announcement.name[1023] = '\0';
#endif
            g_NetStru1_main.QueuePacketSend(&announcement);
            break;
        }

    case REQUEST_UNIT_UPDATE:
        CheckPacketType(pkt, "PacketData");
#ifdef A2CLIENT
        {
            // client: 50037c
            player = this->FindPlayerById(packet_data->from_player_id);
            if (player == nullptr) {
                break;
            }
            Human* unit = nullptr;
            if (player->main_unit != nullptr) {
                g_NetStru1_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
                g_NetStru1_main.SendTickPacket(player);
                break;
            }

            if (this->save_on_server == 0) {
                if (this->multiplayer != 0) {
                    char chr_path[256];
                    char lock_path[256];
                    lock_path[0] = '\0';
                    if (!player->login.IsEmpty()) {
                        sprintf(chr_path, "%schr\\%s\\%u%u.a2c", (const char*)g_ServerConfig.chr_base, (const char*)player->login, player->hat_player_id, player->flags);
                        sprintf(lock_path, "%schr\\%s\\lockflag", (const char*)g_ServerConfig.chr_base, (const char*)player->login);
                    } else {
                        sprintf(chr_path, "%u%u.a2c", player->hat_player_id, player->flags);
                    }

                    CFile file;
                    CStdioFile lock_file;
                    if (lock_path[0] == '\0' || !file.Open(lock_path, CFile::modeRead)) {
                        if (file.Open(chr_path, CFile::modeRead)) {
                            packet_data->count = file.GetLength();
                            file.Read(packet_data->data, file.GetLength());
                            file.Close();
                            void* buf = malloc(packet_data->count);
                            memcpy(buf, packet_data->data, packet_data->count);
                            unit = this->LoadCharacter(buf, packet_data->count, player);
                        }
                        if (lock_path[0] != '\0' && lock_file.Open(lock_path, CFile::modeCreate | CFile::modeWrite)) {
                            lock_file.WriteString("");
                            lock_file.Close();
                        }
                    }
                }
            } else {
                void* buf = malloc(packet_data->count);
                memcpy(buf, packet_data->data, packet_data->count);
                unit = this->LoadCharacter(buf, packet_data->count, player);
            }

            if (unit == nullptr) {
                if (this->save_on_server == 0 && this->multiplayer != 0) {
                    LogMessage("Characters created outside this server are not accepted");
                    g_NetStru1_main.SendInfoPacket(JOIN_ERROR, 0xB, 0, player);
                    g_NetStru1_main.SendTickPacket(player);
                    player->Deactivate();
                    break;
                } else {
                    LogMessage("Invalid character joined the game.");
                    unit = this->CreatePlayerCharacter(player, 25, 25, 25, 25, 1, 1);
                    g_NetStru1_main.SendTickPacket(player);
                    break;
                }
            }

            unit->building_id = BldIdSet_AllocBit() & 0xFFFF;
            unit->pOwner = player;
            player->main_unit = unit;
            player->unit_list->AddTail(unit);

            Group* grp = new Group();
            player->group_list->groups.AddTail(grp);
            grp->AddUnit(unit);

            g_NetStru1_main.SendUnitUpdate(unit, unit->pOwner, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
            g_NetStru1_main.SendTickPacket(unit->pOwner);
            g_NetStru1_main.SendKillStats(0, unit->pOwner);

            if (unit->has_flagged_item != 0) {
                g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_FLAGGED, player->player_id, nullptr);
                CString msg;
                msg.Format("Cheating detected! Player: %s file: %u%u.a2c", (const char*)player->name, player->hat_player_id, player->flags);
                LogMessage(msg);
            }
            break;
        }
#else
        player = this->FindPlayerById(packet_data->from_player_id);
#ifdef A2SERVER_PATCH
        if (player != nullptr && player->main_unit != nullptr) {
#else
        if (player->main_unit != nullptr) {
#endif
            g_NetStru1_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
        }
        break;
#endif

    case LATENCY: // Set network latency for this connection?
        CheckPacketType(pkt, "PacketDword");
        {
            int32_t latency = packet_dword->value;
            if (latency == 0 || (50 <= latency && latency <= 10000)) {
                NetClientPeer* ns2 = g_NetStru1_main.GetClientByLowUid(packet_dword->from_player_id);
                if (ns2) {
                    g_CLlDriver.SetLatency(ns2->uid, latency);
                }
            }
            break;
        }

    case HAT_TICKET: // Reconnect?
        CheckPacketType(pkt, "Packet2Dwords");
        {
            // Only handle if this connection has not yet claimed a player (field_0x2a8 == 0)
            NetClientPeer* ns2 = g_NetStru1_main.GetClientByLowUid(packet_2dwords->from_player_id);
            if (!ns2 || ns2->is_claimed != 0) {
                break;
            }

            // Find the target player by two identity fields carried in the packet
#ifdef A2SERVER_PATCH
            if (!g_PlayersList) {
                break;
            }
#endif
            Player* target = g_PlayersList->FindByHatCharId(packet_2dwords->param1, packet_2dwords->param2);
            // Only proceed if the target player has no active NetClientPeer yet
            if (target && g_NetStru1_main.GetClientByPlayerID(target->player_id) == nullptr) {
                ns2->player_id = target->player_id;
                ns2->is_claimed = 1;
                ns2->str = target->login;
                g_NetStru1_main.SendSpectatorState(ns2);
            }
                break;
        }
    }
}





// server: none (client: 4f9a78) - Allods2.exe Join Player
void Server::Allods2_JoinPlayer(int32_t id, int32_t arg, CString name, NetClientPeer* client, uint32_t params) {
    //Allods2.exe 4f9a78    Join Player
    if (name.GetLength() < 1) {
        CString str;
        str.Format("Illegal player %s ID: %d", (const char*)name, id);
        LogMessage(str);

        this->JoinErrorSend(client, 1, "Your name too short. At least 1 letter required.");
        return;
    }

    if (name == "Self" && this->multiplayer == 0) {
        name = g_PlayersList->list.GetHead()->name;
    }

    CString nickname = name;

    int pipe_pos = nickname.Find('|');

    if (pipe_pos != -1) {
        nickname = nickname.Left(pipe_pos);
    }

    if (this->multiplayer) {
        for (int i = 0; i < g_ServerConfig.banned_names.GetSize(); i++) {
            if (nickname == g_ServerConfig.banned_names[i]) {
                CString str;
                str.Format("Player %s rejected (banned name)", (const char*)name);
                LogMessage(str);

                this->JoinErrorSend(client, 2, "Restricted name. Try different.");
                return;
            }
        }

        if (g_CLlDriver.provider == PROVIDER_HAT_TCP) {
            for (int i = 0; i < g_ServerConfig.banned_ips.GetSize(); i++) {
                CString banIP = g_ServerConfig.banned_ips[i];
                if (false) { //banIP == )
                    CString str;
                    str.Format("Player %s rejected (banned ip)", (const char*)name);
                    LogMessage(str);

                    this->JoinErrorSend(client, 2, "Restricted ip.");
                    return;
                }
            }
        }
    }

    EnterGameParams enter_params(params);
    uint8_t cd_flag = enter_params.cd_flag;
    uint8_t some_id = enter_params.color_slot;
    uint8_t strong = enter_params.min_level;
    uint8_t weak = enter_params.max_level;

    bool player_not_exist = false;

    if (cd_flag != 0 && cd_flag != g_IsCdPresent) {
        this->JoinErrorSend(client, 8, "Demo & Release are incompatible");
        return;
    }

    Player* player = nullptr;

    for (POSITION pos = g_PlayersList->list.GetHeadPosition(); pos != nullptr;) {
        Player* pl = g_PlayersList->list.GetNext(pos);
        if (pl->name == name) {
            if ((pl->hat_player_id != id || pl->flags != arg || g_NetStru1_main.GetClientByPlayerID(pl->player_id) != nullptr) 
                && this->multiplayer != 0) {
                LogMessage("Warning - other player with same name joined");

                this->JoinErrorSend(client, 3, "This name already used. Try different.");
                return;
            }
            
            player = pl;
            break;
        }
    }

    if (player) {
        player_not_exist = false;

        if (this->MapLevel != -1 && g_CLlDriver.provider != PROVIDER_HAT_TCP) {
            if (strong > this->MapLevel) {
                this->JoinErrorSend(client, 14, "Character is too strong for this map.");

                CString str;
                str.Format("Player %s rejected(too strong for this map)", (const char*)name);
                LogMessage(str);                
                return;
            }
            if (weak < this->MapLevel) {
                this->JoinErrorSend(client, 15, "Character is too weak for this map.");

                CString str;
                str.Format("Player %s rejected (too weak for this map)", (const char*)name);
                LogMessage(str);
                return;
            }
        }

        CString str;
        str.Format("Player %s returns to game.", (const char*)player->name);
        LogMessage(str);

        player->drop_deadline_tick16 = 0;
    } else {
        player_not_exist = true;

        if (this->MapLevel != -1) {
            if (strong > this->MapLevel) {
                this->JoinErrorSend(client, 14, "Character is too strong for this map.");

                CString str;
                str.Format("Player %s rejected(too strong for this map)", (const char*)name);
                LogMessage(str);
                return;
            }
            if (weak < this->MapLevel) {
                this->JoinErrorSend(client, 15, "Character is too weak for this map.");

                CString str;
                str.Format("Player %s rejected (too weak for this map)", (const char*)name);
                LogMessage(str);
                return;
            }
        }

        if (cd_flag == 0) {
            int cds = g_PlayersList->CountCD();
            if (this->send_full_state == 0) {
                cds++;
            }

            int humans = g_PlayersList->CountHumanPlayers();
            if (humans > 15) {
                humans = 15;
            }

            static const int neededCD[16] = 
            {1, 1, 1, 2,
             2, 2, 3, 3,
             3, 3, 4, 4,
             4, 4, 4, 4};

            if (cds < neededCD[humans]) {
                this->JoinErrorSend(client, 6, "too few CDs");
                return;
            }
        }

        player = this->Allods2_CreatePlayer(name);
        player->hat_player_id = id;
        player->flags = arg;
        player->has_cd = cd_flag;
    }

    client->player_id = player->player_id;

    player->is_logged_in = 1;

    if (some_id == 0 && player_not_exist) {
        for (int i = 0; i < 16; i++) {
            bool used = false;

            for (POSITION pos = g_PlayersList->list.GetHeadPosition(); pos != nullptr;) {
                Player* pl = g_PlayersList->list.GetNext(pos);
                if (pl->color_slot == i && pl->is_ai == 0) {
                    used = true;
                    break;
                }
            }

            if (!used) {
                some_id = i;
                break;
            }
        }
    }

    if (some_id != 0) {
        player->color_slot = some_id;
    }

    PacketJoin& pkt = PacketJoin::Inst;
    strcpy(pkt.name, player->name);
    pkt.id = PLAYER_INFO;
    pkt.to_player_id = 0;
    pkt.player_id = player->player_id;
    pkt.token_id = player->token_id;
    pkt.color = player->color_slot - 1;
    pkt.flags = (player_not_exist ? 2 : 0) | (player->is_ai != 0 ? 1 : 0);

    g_NetStru1_main.QueuePacketSend(&pkt);

    LogMessage("Player " + name + " joined.");

    if (player_not_exist) {
        g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_JOINED_NEW, player->player_id, nullptr);
    } else {
        g_NetStru1_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_JOINED, player->player_id, nullptr);
    }

    player->AddMoney(0, 1);

    g_NetStru1_main.SendExistingPlayers(player);

    if (this->has_world_state != 0) {
        g_NetStru1_main.SendBarePacket(ENTER_BUILDING, player);
    }
    
    g_NetStru1_main.SendTickPacket(nullptr);

    if (this->send_full_state != 0) {
        g_NetStru1_main.SendAllData();
    }
}

// 4fc4f3 (client: 4f992b)
void Server::JoinErrorSend(NetClientPeer* client, int32_t error_code, const CString& str) {
    g_NetStru1_main.SendAllData();
    Player pl;
    pl.player_id = 9999;
    client->player_id = 9999;
    if (!str.IsEmpty()) {
        g_NetStru1_main.AnnouncePlayerName(str, &pl);
    }
    g_NetStru1_main.SendInfoPacket(JOIN_ERROR, error_code, 0, &pl);
    g_NetStru1_main.SendTickPacket(&pl);
    g_NetStru1_main.SendAllData();
    pl.player_id = 0;
}


// 500792 (client: 4fb0f3) - not used in server, but used in Allods2
Player* Server::Allods2_CreatePlayer(CString name) {
    Player* player = nullptr;
    if (this->multiplayer == 0) {
        player = g_PlayersList->FindByName("Self");
    }

    bool created = false;
    if (!player) {
        player = new Player();
        created = true;
    }

    player->name = name;
    player->is_ai = 0;
    if (player->money == 0) {
        player->money = 1000;
    }

    if (created) {
        g_PlayersList->AddPlayer(player);
    }

    return player;
}

// 4f0bef (client: none) - Connect to hat server
int32_t Server::ConnectToHat() {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // imp_NetLayer_FirstConnect (4F0BEF): prepare the HAT control connection
    // endpoints whenever the server prepares its HAT connection.
    tangar_hat::NetHatPrepare();
#endif
    if (g_CLlDriver.provider != PROVIDER_HAT_TCP) {
        return 0;
    }

    if (g_HatLLDriver.listen_socket.is_in_use == 1) {
        return 1;
    }

    CLlAddress addr;
    if (g_ServerConfig.ip_address2.IsEmpty()) {
        strcpy(addr.address, g_ServerConfig.ip_address);
    } else {
        strcpy(addr.address, g_ServerConfig.ip_address2);
    }

    LogMessage("Connecting to hat...");

    int result = g_HatLLDriver.PrepareForConnect(g_ServerConfig.hat_address, &addr);
    if (result != 0) {
        result = g_HatLLDriver.Connect(g_ServerConfig.server_name, nullptr);
    }

    if (result == 0) {
        LogMessage("Connection to hat failed.");
        return 0;
    }

    LogMessage("Connected. Logging in...");
    CHlDriver::HatConnector.ProcessConnections();
    CHlDriver::HatConnector.SendHatLogin(g_ServerConfig.ip_address);
    return 1;
}

// 4f0ecf (client: none)
void Server::HatKeepaliveTick() {
    if (this->hat_disconnect_tick != 0 || this->hat_logged_in != 0) {
        return;
    }

    DWORD tick_count = GetTickCount();

    if (tick_count - this->hat_announce_tick > 60000) {
        this->hat_announce_tick = tick_count;

        if (g_PlayersList->CountHumanPlayers() == 0 || g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE) {
            CHlDriver::HatConnector.SendHatKeepalive(0);
        } else {
            Player* player = nullptr;
            do {
                this->hat_announce_player_index += 1;
                if (this->hat_announce_player_index > 31) {
                    this->hat_announce_player_index = 16;
                }
                player = g_PlayersList->FindById(this->hat_announce_player_index);
            } while (player == nullptr);

            CString login(player->login);
            CFile file;
            CString filename = g_ServerConfig.chr_base + login;

            if (file.Open(filename, CFile::modeRead, nullptr)) {
                FileSectionBasicInfo* basic_info = nullptr;
                FileSectionStats* stats = nullptr;
                uint8_t* kill_stats = nullptr;
                PacketUnitStateVec* equip_pkt = nullptr;
                PacketUnitStateVec* inv_pkt = nullptr;
                uint8_t* param7 = nullptr;
                uint32_t param8 = 0;

                ParsePlayerFile(&file, &basic_info, &stats, &kill_stats, &equip_pkt, &inv_pkt, &param7, &param8);
                if (basic_info == nullptr) {
                    LogMessage("Error in character data file. Login: " + login);
                    this->FileList.RemoveAt(0, 1);
                    return;
                }

                file.Seek(0, CFile::begin);

                size_t file_size = file.GetLength();
                void* file_data = malloc(file_size);
                file.Read(file_data, file_size);

                CHlDriver::HatConnector.SendHatMessage(basic_info->id1, basic_info->id2, login, file_data, file_size, 0);
#ifndef A2TANGAR_HAT
                // skip_updating_character_log hook (4F117E): dropped from the
                // production log
                LogMessage("Updating character data file for " + login);
#endif
                file.Close();
            }
        }
    }

    if (this->FileList.GetSize() == 0) {
        return;
    }

    if (this->hat_upload_tick != 0 && tick_count - this->hat_upload_tick <= 15000) {
        return;
    }

    CString login(this->FileList.GetAt(0));
    CFile file;
    CString filename = g_ServerConfig.chr_base + login;

    if (file.Open(filename, CFile::modeRead, nullptr)) {
        FileSectionBasicInfo* basic_info = nullptr;
        FileSectionStats* stats = nullptr;
        uint8_t* kill_stats = nullptr;
        PacketUnitStateVec* equip_pkt = nullptr;
        PacketUnitStateVec* inv_pkt = nullptr;
        uint8_t* param7 = nullptr;
        uint32_t param8 = 0;

        ParsePlayerFile(&file, &basic_info, &stats, &kill_stats, &equip_pkt, &inv_pkt, &param7, &param8);
        if (basic_info == nullptr) {
            LogMessage("Error in character data file. Login: " + login);
            this->FileList.RemoveAt(0, 1);
            return;
        }

        file.Seek(0, CFile::begin);

        size_t file_size = file.GetLength();
        void* file_data = malloc(file_size);
        file.Read(file_data, file_size);

        CHlDriver::HatConnector.SendHatCharData(basic_info->id1, basic_info->id2, login, file_data, file_size, 0);
#ifndef A2TANGAR_HAT
        // skip_returning_character_log hook (4F13F4): dropped from the
        // production log
        LogMessage("Returning character data file for " + login);
#endif
        this->hat_upload_tick = tick_count;
        file.Close();
    }
}

// 4f06f5 (client: 4f4116)
int Server::Start(int mode) {
    g_buildingIdSet.Clear();

#ifdef A2CLIENT
    char tmpbuf[256];
    GetProfileStringA("Allods Server", "BaseDir", "", tmpbuf, 255);
    this->base_dir = tmpbuf;
#endif

    this->multiplayer = mode < 2;
    this->send_full_state = mode > 0;

    if (this->multiplayer == 0) {
        this->save_on_server = 0;
    } else {
        this->save_on_server = 1;
    }

    this->gap_0x8c = 0;

    g_Server = this;

    g_NetStru1_main.SetLLDriver(&g_CLlDriver);

#ifndef A2CLIENT
    if (mode == 0) {
        CHlDriver::HatConnector.SetLLDriver(&g_HatLLDriver);
        g_HatLLDriver.hl_driver = &CHlDriver::HatConnector;
        g_HatLLDriver.ResetProvider(PROVIDER_HAT_TCP);
    }
#endif

    if (g_GameDataRes.ParseWorldIn("World\\Data\\") != 0) {
        return 2;
    }

#ifndef A2CLIENT
    if (g_GameDataRes.magics[3].Values()[0].mana_cost < 200) {
        return 2;
    }
#endif

    this->spells[0] = nullptr;

    for (int i = 1; i < 30; i++) {
        this->spells[i] = new Spell(i);
    }

    g_ServerUnits = new UnitList();
    g_UnitPool = new UnitList();

    this->object_lists->units_list = new UnitList();

    g_PlayersList = new PlayersList();

    for (int j = 0; j < 32; j++) {
        for (int i = 0; i < 32; i++) {
            somewords[j][i] = 0;
        }
    }

#ifndef A2CLIENT
    this->FileList.RemoveAll();

    CFileFind fnd;
    bool res = fnd.FindFile(g_ServerConfig.chr_base + "*.");
    while (res) {
        res = fnd.FindNextFileA();
        if (!fnd.IsDirectory()) {
            this->FileList.Add(fnd.GetFileName());
        }
    }

    if (this->FileList.GetSize()) {
        CString str;
        str.Format("%d unsent characters found. Ordered to return to hat.", this->FileList.GetSize());
        LogMessage(str);
    }
#endif

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // imp_ServerStarted callback (4F09DB, srvmgr_new.cpp OnInitializeServer)
    tangar_crash::SetExceptionFilter();
    Config::ExitingCleanly = false;
    Config::MapLoaded = false;
    Config::ServerStarted = true;
    {
        CString title;
        title.Format("Server ID %u (map not loaded)", Config::ServerID);
        if (CWnd* main_wnd = AfxGetMainWnd()) {
            main_wnd->SetWindowTextA(title);
        }
    }
    Printf("Server started (version: %s).", (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown");
#endif

    return 0;
}

// Save a player's character data to file.
// 4EE028 client 4f2c57
// 4ee028 (client: 4f2c57)
void Server::SaveCharacter(Humanoid* humanoid) {
#ifdef A2CLIENT
    if (g_Server->save_on_server || g_Server->multiplayer == 0)
        return;
#endif
#ifdef A2SERVER_PATCH
    if (humanoid == nullptr || humanoid->pOwner == nullptr || !humanoid->IsHumanoid() || humanoid->inventory == nullptr) {
        return;
    }
#endif

    Player* player = humanoid->pOwner;
    player->last_save_tick = GetTickCount();

    PacketUnitStateVec equip_pkt;
    PacketUnitStateVec inv_pkt;

    // Gather type/attr flags
    CharacterClassCode cls;
    if (humanoid->typeId == unit_type::hero_fighter_female || humanoid->typeId == unit_type::hero_mage_female) {
        cls.is_female = 1;
    }
    if (humanoid->unit_attrs & Unit::ATTR_MAGE) {
        cls.is_mage = 1;
    }

    // Build basic info block
    FileSectionBasicInfo basic_info = {};
    basic_info.id1 = player->hat_player_id;
    basic_info.id2 = player->flags;
    basic_info.hat_id = this->hat_id;
    strcpy(basic_info.nick, (const char*)player->name);
    basic_info.character_class = cls;
    basic_info.picture = humanoid->face;
    basic_info.main_sphere = humanoid->main_sphere;
    basic_info.flags = 4;
    basic_info.color = player->color_slot;

    // Build stats block
    FileSectionStats stats = {};
    stats.monster_kills = player->monster_kills;
    stats.player_kills = player->player_kills;
    stats.frags = player->frags;
    stats.deaths = player->deaths;
    stats.money = player->money;
    stats.body = humanoid->body - humanoid->equipment_extra.body;
    stats.reaction = humanoid->reaction - humanoid->equipment_extra.reaction;
    stats.mind = humanoid->mind - humanoid->equipment_extra.mind;
    stats.spirit = humanoid->spirit - humanoid->equipment_extra.spirit;

#ifdef A2TANGAR_HAT
    // Never persist temporary #modify +/-spells changes into the character file.
    PlayerInfo* save_pi = PI_Get(player);
    if (save_pi != nullptr && save_pi->SetSpells != 0) {
        stats.spells = save_pi->LastSpells;
    } else
#endif
    if (humanoid->spell_book) {
        stats.spells = humanoid->spell_book->CalcSpellMask();
    } else {
        stats.spells = 0;
    }

    if (humanoid->ai_state) {
        stats.active_spell = humanoid->ai_state->spell_id;
    } else {
        stats.active_spell = 0;
    }

    for (int i = 0; i < 5; i++) {
        stats.experience[i] = humanoid->experience_per_sphere[i];
    }

    // Serialize weapon
    if (humanoid->weapon) {
        humanoid->weapon->StoreToPacket(&equip_pkt, 0);
    } else {
        Item blank;
        blank.StoreToPacket(&equip_pkt, 0);
    }

    // Serialize shield
    if (humanoid->shield) {
        humanoid->shield->StoreToPacket(&equip_pkt, 0);
    } else {
        Item blank;
        blank.StoreToPacket(&equip_pkt, 0);
    }

    // Serialize equipment slots 3..12
    for (int i = 3; i <= 12; i++) {
        if (humanoid->equipment[i]) {
            humanoid->equipment[i]->StoreToPacket(&equip_pkt, 0);
        } else {
            Item blank;
            blank.StoreToPacket(&equip_pkt, 0);
        }
    }

    // Serialize inventory items
    POSITION pos = humanoid->inventory->items.GetHeadPosition();
    while (pos) {
        Item* item = humanoid->inventory->items.GetNext(pos);
        item->StoreToPacket(&inv_pkt, 0);
        inv_pkt.entry_count++;
    }

    // Format filename and save
    CString filename;
#ifndef A2CLIENT
    filename.Format("%s%s", (const char*)g_ServerConfig.chr_base, (const char*)player->login);
#else
    if (player->login.IsEmpty()) {
        filename.Format("%u%u.a2c", player->hat_player_id, player->flags);
    }
    else {
        filename.Format("%schr\\%s\\%u%u.a2c", (const char*)g_ServerConfig.chr_base, (const char*)player->login, player->hat_player_id, player->flags);
        CFileFind fnd;
        if (fnd.FindFile(filename) == 0) {
            CString dir = g_ServerConfig.chr_base + "chr\\" + player->login;
            CreateDirectory(dir, nullptr);
        }
        fnd.Close();
    }
#endif

#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // part_of_save_char hook (4EE563): log character save start under SVL_SAVES.
    if (Config::LogMode & SVL_SAVES) {
        Printf("Saving character to file \"%s\"...", (const char*)filename);
    }
#endif
    WritePlayerFile((const char*)filename, &basic_info, &stats, player->kill_stats, &equip_pkt, &inv_pkt, nullptr, 0);
}


// Load map (or a saved game?)
// 4f1471 (client: 4f44d5) - Load map / saved game
int Server::LoadGame(CString map_name) {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // Forget the per-player shop clones before the building list is reloaded.
    ClearShops();
#endif
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // imp_LoadingMap callback (4F1471): track the map being loaded.
    Config::MapLoaded = false;
    {
        CString title;
        title.Format("Server ID %u (loading map...)", Config::ServerID);
        if (CWnd* main_wnd = AfxGetMainWnd()) {
            main_wnd->SetWindowTextA(title);
        }
    }
#endif
    this->gap_0x8c = 0;
    this->game_started = 0;
    this->current_map_name = map_name;

    SrandInit();

    CString map_code;

    if (this->map_code == 0) {
        CString lower = this->current_map_name;
        lower.MakeLower();
        int ext = lower.Find(".alm");
        if (ext == -1) {
            return 3;
        }
        map_code = lower.Left(ext);
        int code = atoi(map_code);
        if (code > 0) {
            this->map_code = code;
        }
    } else {
        // I don't get this branch. Looks useless?
        CString tmp;
        IntToCString(&tmp, this->map_code);
        map_code = tmp;
    }

    this->map_loader.is_scenario = this->map_code;

    this->object_lists->building_list = new BuildingsList();
    this->object_lists->effects_list = new SpellEffectList();
    this->object_lists->sack_list = new SackList();

    if (this->map_loaded == 0) {
        if (this->map_loader.LoadMap(this->current_map_name) != 0) {
            return 5;
        }
        this->tick16 = 0;
        this->tick = 0;
    } else {
        if (this->LoadSavedGame("game0000.sav") != 0) {
            return 4;
        }
    }

    if (this->multiplayer != 0) {
        g_MapFileChecksum = CalcFileChecksum(this->current_map_name);
    }

    this->has_world_state = 1;
    g_NetStru1_main.SendBarePacket(ENTER_BUILDING, nullptr);

    this->last_window_ms = 0;
    this->window_ms = 0;
    this->total_ms = 0;
    this->tic16 = 0;
    this->max_window_ms = 0;
    this->map_elapsed_time = 0;
    this->map_elapsed_time2 = 0;

    this->UpdateHatAnnounce();

#ifndef A2SERVER_PATCH
    LogMessage("Loaded map \"" + map_name + "\"");
#endif

    CStdioFile file;
    CString info_map = g_ServerConfig.chr_base + "info.map";
    if (file.Open(info_map, CFile::modeCreate | CFile::modeWrite)) {
        CString content;
        content.Format("%s\n%d\n", (LPCTSTR)map_name, g_MapFileChecksum);
        file.WriteString(content);
        file.Close();
    }

    for (int j = 0; j < 32; j++) {
        for (int i = 0; i < 32; i++) {
            Server::somewords[j][i] = 0;
        }
    }

    g_QuestMap.RemovePlayerQuests(0);

    if (this->map_loader.drop_locations.GetSize() < 3 && g_ServerConfig.gameType == GAME_TYPE_ARENA) {
        BuildingsList* building_list = this->object_lists->building_list;
        POSITION pos = building_list->GetHeadPosition();
        while (pos != nullptr) {
            Building* building = building_list->GetNext(pos);
            if (building->IsKindOf(RUNTIME_CLASS(Inn)) || building->IsKindOf(RUNTIME_CLASS(Shop))) {
                uint8_t x = building->position->GetX();
                uint8_t y = building->position->GetY();
                uint16_t cell = (x - 1) | ((y - 1) << 8);
                this->map_loader.drop_locations.SetAtGrow(this->map_loader.drop_locations.GetSize(), cell);
            }
        }
    }

    if (g_ServerConfig.gameType == GAME_TYPE_ARENA) {
        this->SetupArenaFileList();
    }

#ifdef A2SERVER_PATCH
    {
        // imp_LoadedMap callback (4F191D): track the loaded map & title, update
        // the window title, rebuild PlayerInfo, and clear per-player map votes.
        Config::CurrentMapName = static_cast<const char*>(this->current_map_name);
        Config::CurrentMapTitle = static_cast<const char*>(this->current_map_title);
        Config::MapLoaded = true;

        std::string map_title;
        if (Config::CurrentMapTitle.empty()) {
            Config::CurrentMapTitle = Basename(Config::CurrentMapName);
        } else if (Config::ServerFlags & SVF_PVM) {
            map_title = "PvM: ";
        }
        map_title += Config::CurrentMapTitle;

        CString title;
        title.Format("Server ID %u (%s)", Config::ServerID, map_title.c_str());
        if (CWnd* main_wnd = AfxGetMainWnd()) {
            main_wnd->SetWindowTextA(title);
        }
        Printf("Loaded map \"%s\".", Config::CurrentMapName.c_str());
        PI_Reset();

#ifdef A2TANGAR_HAT
        ClearStapleCells();
        settings::ForEachMutable([](const std::string&, settings::PlayerSettings* player_settings) {
            player_settings->map_vote.clear();
        });
#endif
    }
#endif

    return 0;
}

// 4fbb79 (client: 4f967a)
void Server::ServerTic() {
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // imp_ServerTic callback (4FBB79): pump the HAT control connection.
    tangar_hat::NetRegularProc();
#endif
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // imp_ServerTic callback, part shared with the patched server: drain the
    // control-directory commands and retry failed main-unit map returns every 5s.
    tangar_ctl::PollControlActions();
    for (int i = 0; i < 32; i++) {
        if (!g_PlayerInfo[i].Exists || g_PlayerInfo[i].Class == nullptr) {
            continue;
        }
        if (g_PlayerInfo[i].Class->is_ai || g_PlayerInfo[i].Class->main_unit == nullptr) {
            continue;
        }
        if (g_PlayerInfo[i].ShouldReturn && GetTickCount() - g_PlayerInfo[i].LastReturn > 5000) {
            if ((g_PlayerInfo[i].Class->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) == 0 ||
                g_PlayerInfo[i].Class->main_unit->ReturnToMap() != 0) {
                g_PlayerInfo[i].ShouldReturn = false;
            }
        }
    }
#endif
#ifdef A2TANGAR_HAT
    // imp_ServerTic callback (4FBB79), Tangar only: step scanrange and yield.
    tangar_scanrange::SR_Step();
    Sleep(1);
#endif
    if (this->has_world_state == 0) {
        return;
    }

    uint32_t tick_count = GetTickCount();
    static uint32_t tick_after_5min = 0;

    if (tick_count - tick_after_5min > 300000) {
        tick_after_5min = tick_count;
        this->UpdateHatAnnounce();
    }

    if ((this->tick & 0xf) == 6) {
        g_World->ProcessTick(g_PlayersList);
    }

    if ((this->tick & 0xf) == 10) {
        this->ProcessHatConnections();
        this->HatKeepaliveTick();
    }

#ifndef A2CLIENT
    if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
        int teams_ready = g_PlayersList->AreTeamsStarted();
        if ((this->tick & 0xff) == 0 && teams_ready == 0) {
            POSITION ppos = g_PlayersList->list.GetHeadPosition();
            while (ppos != nullptr) {
                Player* player = g_PlayersList->list.GetNext(ppos);
                if (player->is_ai == 0 && player->is_in_world != 0 && player->team_ready == 0) {
                    g_NetStru1_main.SendTeamNotify(0xb, 0, player);
                }
            }
        }

        if (teams_ready != 0) {
            for (int i = 0; i < 2; i++) {
                if (this->ctf_dropped[i] > 0) {
                    this->ctf_dropped[i]++;
                }
                if (this->ctf_dropped[i] > 320) {
                    this->UpdateQuestRune(i, 1);
                    g_NetStru1_main.SendTeamNotify(i + 0x100, 0, nullptr);
                }
            }

            for (int i = 0; i < 2; i++) {
                if (this->ctf_carrying[i] != 0) {
                    Player* player = g_PlayersList->FindById(this->ctf_carrying[i]);
                    if (player == nullptr || player->main_unit == nullptr) {
                        continue;
                    }

                    uint16_t yx = this->map_loader.drop_locations.GetAt(1 - i);
                    uint8_t unit_x = player->main_unit->position->GetX();
                    if (abs((yx & 0xff) - unit_x) < 3) {
                        uint8_t unit_y = player->main_unit->position->GetY();
                        if (abs((yx >> 8) - unit_y) < 3) {
                            g_NetStru1_main.SendTeamNotify(i + 0x106, this->ctf_carrying[i], nullptr);
                            this->UpdateQuestRune(i, 0);

                            POSITION ppos = g_PlayersList->list.GetHeadPosition();
                            while (ppos != nullptr) {
                                Player* p = g_PlayersList->list.GetNext(ppos);
                                if (p->is_ai == 0 && p->team == 1 - i) {
                                    p->frags += g_ServerConfig.flag_score;
                                    this->ctf_score[1-i] += g_ServerConfig.flag_score;
                                }
                            }
                            g_NetStru1_main.SendTeamState(0);
                        }
                    }
                }
            }
        }
    }
#endif

    if ((this->tick & 0xf) == 12) {
        g_ServerUnits->RegenTick();
        this->object_lists->UpdateMapObjects();
        g_PlayersList->ProcessPlayerTimeouts();
        g_NetStru1_main.UpdateConnStats();
        g_QuestMap.ProcessDeferredEvents();

        POSITION pos = g_QuestMap.flags.GetStartPosition();
        while (pos != nullptr) {
            uint32_t k, v;
            g_QuestMap.flags.GetNextAssoc(pos, k, v);
            Player* p = g_PlayersList->FindById(k);
            if (v != 0 && p != nullptr) {
                g_NetStru1_main.SendPlayerQuests(&g_QuestMap, p, 0);
                if ((v & QuestMap::FLAG_ACCEPTED) != 0) {
                    g_NetStru1_main.SendTeamNotify(QuestMap::FLAG_ACCEPTED, 0, p);
                }
                if ((v & QuestMap::FLAG_COMPLETED) != 0) {
                    g_NetStru1_main.SendTeamNotify(QuestMap::FLAG_COMPLETED, 0, p);
                }
                if ((v & QuestMap::FLAG_FAILED) != 0) {
                    g_NetStru1_main.SendTeamNotify(QuestMap::FLAG_FAILED, 0, p);
                }
                if ((v & QuestMap::FLAG_KILLED_BY_OTHER) != 0) {
                    g_NetStru1_main.SendTeamNotify(QuestMap::FLAG_KILLED_BY_OTHER, 0, p);
                }
            }
        }
        g_QuestMap.flags.RemoveAll();
    }

    this->Tick();
    if ((this->tick & 0xf) == 15) {
        this->MissionResultsTick();
        this->tick16++;
    }

    uint32_t dt = GetTickCount();
    this->window_ms += (dt - tick_count);
    if ((this->tick & 0xf) == 15) {
        this->last_window_ms = this->window_ms;
        this->total_ms += this->window_ms;
        this->tic16++;
        if (this->max_window_ms < this->window_ms) {
            this->max_window_ms = this->window_ms;
        }
        this->window_ms = 0;
    }
}



// 509010 (client: 50106e)
void Server::ProcessAvailPackets() {
    while (true) {
        Packet* pkt = g_NetStru1_main.ReceiveAnyPacket();
        if (!pkt) {
            break;
        }

        this->ProcessClientPacket(pkt);
    }
}

// 50907e (client: 5010a0)
void Server::PumpNetwork() {
    this->ProcessAvailPackets();
    g_NetStru1_main.SendTickPacket(nullptr);
    g_NetStru1_main.SendAllData();
}

// 4ece8b (client: 4f233b)
Server::Server()
: base_dir(""), object_lists(&ServerObjectLists::Instance) {
    g_World = nullptr;
    g_ServerUnits = nullptr;
    g_UnitPool = nullptr;
    g_PlayersList = nullptr;
    MapStuff_Instance = nullptr;

    this->map_loader.srv_stru = this->object_lists;

    this->has_world_state = 0;
    this->send_full_state = 0;
    this->multiplayer = 0;
    this->thread_handle = nullptr;

    this->current_map_name = "1.alm";

    this->tick = 0;
    this->tick16 = 0;

    this->script_settings = new ScriptSettings();
    this->skip_ai_units = 0;
    this->is_singleplayer = 0;
    this->saved_0x17c = 0;
    this->saved_0x180 = 0;
    this->saved_0x184 = 0;
    this->saved_0x188 = 0;
    this->saved_0x18c = 0;
    this->saved_0x190 = 0;
    this->saved_0x194 = 0;
    this->saved_0x1a0 = 0;
    this->saved_0x19c = 0;
    this->use_default_shop = 1;
    this->save_on_server = 1;
    this->map_loaded = 0;
    this->saved_0x198 = 0;
    this->map_code = 0;
    this->difficulty = DIFFICULTY_NORMAL;
    this->server_screen_shown = 0;

    SrandInit();

    this->spells.fill(nullptr);

    this->MapLevel = -1;
    this->gap_0x1d0 = 0;
    this->hat_logged_in = 0;
    this->hat_disconnect_tick = 1;
    this->hat_upload_tick = 0;
    this->hat_announce_tick = 0;
    this->hat_announce_player_index = 15;
    this->hat_id = 0;
    this->hat_ping_tick = 0;
    this->hat_uploads_pending = 0;
    this->game_started = 0;
    this->ctf_score[0] = 0;
    this->ctf_score[1] = 0;
    this->ctf_carrying[0] = 0;
    this->ctf_carrying[1] = 0;
    this->ctf_dropped[0] = 0;
    this->ctf_dropped[1] = 0;
    this->sacks_loaded = 0;
    g_ShutdownIn = 0x7fffffff;
    this->map_elapsed_time = 0;
    this->map_elapsed_time2 = 0;
}

// 501b9e (client: 4fbe72)
void Server::DespawnScenarioUnits(int32_t var300, CDWordArray& arr) {
    UnitList ulst;
    for (int i = 0; i < arr.GetSize(); i++) {
        uint32_t serverID = arr[i] & 0xffff;
        bool bVar7 = true;

        if (serverID < 21 || serverID > 30) {
            bVar7 = false;
        }

        bool bVar2 = false;
        int32_t idx = g_GameDataRes.FindHumanByServerId(serverID * 10 + 10000);
        if (idx == 0) {
            idx = g_GameDataRes.FindMonsterByServerId(serverID * 10 + 10000);
            if (idx) {
                bVar2 = true;
            }
        }

        if (idx == 0) {
            idx = g_GameDataRes.FindHumanByServerId(serverID);
            if (idx == 0) {
                idx = g_GameDataRes.FindMonsterByServerId(serverID);
                bVar2 = true;
            }
        } else {
            for (int i = 1; i < 10; i++) {
                int32_t idd = 0;
                if (bVar2) {
                    idd = g_GameDataRes.FindMonsterByServerId(serverID * 10 + 10000 + i);
                } else {
                    idd = g_GameDataRes.FindHumanByServerId(serverID * 10 + 10000 + i);
                }

                if (idd != 0) {
                    if (bVar2) {
                        idd = g_GameDataRes.FindMonsterByServerId(serverID * 10 + 9998 + var300 / 10);
                    } else {
                        idd = g_GameDataRes.FindHumanByServerId(serverID * 10 + 9998 + var300 / 10);
                    }

                    if (idd != 0) {
                        idx = idd;
                    }
                    break;
                }
            }
        }

        if (bVar7) {
            bool has = false;
            Player* pl = g_PlayersList->list.GetHead();
            for (POSITION it = pl->unit_list->unit_list.GetHeadPosition(); it != nullptr;) {
                Unit* u = pl->unit_list->unit_list.GetNext(it);
                if (u->server_id == serverID) {
                    has = true;
                    break;
                }
            }

            if (!has) {
                Human* hm = new Human(g_GameDataRes.humans[idx].name, 1, nullptr);
                hm->server_id = serverID;
                hm->building_id = g_buildingIdSet.AllocBit();
                hm->pOwner = pl;
                pl->unit_list->AddTail(hm);

                Group* grp = new Group();
                pl->group_list->groups.AddTail(grp);
                grp->AddUnit(hm);

                g_World->ResetUnitToHold(hm);
                g_World->ProcessAnimateDeadGroup(grp);
                g_NetStru1_main.SendUnitUpdate(hm, pl, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
            }
        } else {
            Player* pl = g_PlayersList->list.GetHead();
            Unit* u;
            if (bVar2) {
                u = new Unit(g_GameDataRes.monsters[idx].name);
            } else {
                u = new Human(g_GameDataRes.humans[idx].name, 0, nullptr);
            }
            u->server_id = serverID;
            u->pOwner = pl;
            ulst.AddTailAllocId(u);
            g_NetStru1_main.SendUnitUpdate(u, pl, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
        }
    }

    for (POSITION it = ulst.unit_list.GetHeadPosition(); it != nullptr;) {
        Unit* u = ulst.unit_list.GetNext(it);
        g_buildingIdSet.Unset(u->building_id);
    }
    for (POSITION it = ulst.unit_list.GetHeadPosition(); it != nullptr;) {
        Unit* u = ulst.unit_list.GetNext(it);
        delete u;
    }
    ulst.unit_list.RemoveAll();

    g_NetStru1_main.SendTickPacket(nullptr);
    g_NetStru1_main.SendAllData();
}

// 4f0d58 (client: none)
void Server::ProcessHatConnections() {
    CHlDriver::HatConnector.ProcessConnections();
    if (g_HatLLDriver.IsListen()) {
        if (this->hat_logged_in != 0) {
            NetClientPeer* first_client;
            if (CHlDriver::HatConnector.active_connects.IsEmpty()) {
                first_client = nullptr;
            } else {
                first_client = CHlDriver::HatConnector.active_connects.GetHead();
            }
            if ((first_client == nullptr || first_client->is_claimed == 0) && GetTickCount() - this->hat_logged_in > 30000) {
                g_HatLLDriver.Close();
                CHlDriver::HatConnector.ProcessConnections();
                this->hat_disconnect_tick = GetTickCount();
                this->hat_logged_in = 0;
                LogMessage(CString("Login to hat failed. Hat does not respond."));
            }
        }
        if (GetTickCount() - this->hat_ping_tick > 15000) {
            CHlDriver::HatConnector.SendServerTickFlush(1, 0);
            this->hat_ping_tick = GetTickCount();
        }
    } else {
        if (this->hat_disconnect_tick != 0 && GetTickCount() - this->hat_disconnect_tick > g_ServerConfig.reconnect_delay * 60000) {
            if (!this->ConnectToHat()) {
                this->hat_disconnect_tick = GetTickCount();
            } else {
                this->hat_disconnect_tick = 0;
                this->hat_logged_in = GetTickCount();
            }
        }
    }
}

// 5013d4 (client: 4fb99d)
void Server::EnsurePlayerGroup(Player* player) {
    Group* group;
    if (player->group_list->groups.GetCount() == 0) {
        group = nullptr;
    } else {
        group = player->group_list->groups.GetHead();
    }
    if (group == nullptr) {
        // Original builds a discarded "Oops - player has no groups" CString (no logging).
        group = new Group();
        player->group_list->groups.AddTail(group);
    }

    while (group->unit_list.GetCount() == 0 && player->group_list->groups.GetCount() > 1) {
        POSITION node = player->group_list->groups.Find(group);
        if (node != nullptr) {
            player->group_list->groups.RemoveAt(node);
        }
        delete group;
        if (player->group_list->groups.GetCount() == 0) {
            group = nullptr;
        } else {
            group = player->group_list->groups.GetHead();
        }
    }

    uint8_t x = 0;
    uint8_t y = 0;
    if (this->multiplayer != 0 && player->building_entered_from_yx != 0 && g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE) {
        x = player->building_entered_from_yx;
        y = player->building_entered_from_yx >> 8;
    } else {
        CArray<uint16_t>& drop_locations = this->map_loader.drop_locations;
        if (drop_locations.GetSize() > 0) {
            int32_t index = Random0N(drop_locations.GetSize() - 1);
            if (g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
                index = player->team;
            }
            x = drop_locations[index];
            y = drop_locations[index] >> 8;
        }
    }

    if (x * y == 0) {
        x = Random0N(70) + 30;
        y = Random0N(70) + 30;
        LogMessage(CString("Warning - no drop location in .alm - random used"));
    }

    double sqrt_count = std::sqrt((double)player->unit_list->unit_list.GetCount());
    double radius_f;
    if (sqrt_count + 4.0 < 5.0) {
        radius_f = 5.0;
    } else {
        radius_f = sqrt_count + 4.0;
    }
    int32_t radius = (int32_t)radius_f;

    POSITION unit_it = player->unit_list->unit_list.GetHeadPosition();
    if (unit_it == nullptr) {
        return;
    }

    Unit* unit = player->unit_list->unit_list.GetNext(unit_it);
    while (unit != nullptr) {
        uint16_t yx = unit->position->CompatGetYX();
        if (MapStuff_Instance->GetSmallUnitAt(yx) != unit && MapStuff_Instance->GetLargeUnitAt(yx) != unit) {
            *unit->position = TokenPos(x, y, MapStuff_Instance);

            int32_t placed = 0;
            if (unit == player->main_unit) {
                placed = unit->PlaceOnMap(x, y, 0);
            }
            if (placed == 0) {
                placed = unit->PlaceOnMap(x, y, radius);
            }
            if (placed == 0) {
                LogMessage(CString("Error - can't place hero from previous mission on map."));
            }

            g_ServerUnits->AddTail(unit);

            delete unit->eye;
            unit->eye = new UnitEye();

            uint8_t spell_id = unit->ai_state->spell_id;
            delete unit->ai_state;
            unit->ai_state = new UnitAiState();
            unit->ai_state->spell_id = spell_id;

            g_World->ProcessAnimateDeadGroup(unit->group);
        }
        unit = unit_it ? player->unit_list->unit_list.GetNext(unit_it) : nullptr;
    }
}

// 4F4570
#ifndef A2CLIENT
// 4f4570 (client: 4f5e75)
void Server::UpdateHatAnnounce() {
    if (g_CLlDriver.provider != PROVIDER_HAT_TCP) {
        return;
    }
    int32_t map_range = 0;
    if (MapStuff_Instance != nullptr) {
        map_range = MapStuff_Instance->GetWidth() - 16;
    }
    if (g_HatLLDriver.IsListen()) {
        CHlDriver::HatConnector.SendHatLobbyInfo(g_PlayersList->CountHumanPlayers(), this->current_map_title, this->MapLevel, g_ServerConfig.gameType, map_range);
    }
    if (g_ServerConfig.gameType == GAME_TYPE_DEATHMATCH || g_ServerConfig.gameType == GAME_TYPE_TEAMPLAY) {
        g_NetStru1_main.SendTeamState(0);
    }
}
#else
// 4f4570 (client: 4f5e75)
void Server::UpdateHatAnnounce() {
    if (g_CLlDriver.provider == PROVIDER_DP_TCPIP) {
        CString str;
        if (!current_map_name.IsEmpty()) {
            str.Format("servername=%s&version=1.01&mapname=%s&mapsize=%dx%d&difficultyleve l=%d&players=%d&ip=%s",
                (const char*)g_ServerConfig.server_name, (const char*)current_map_title, MapStuff_Instance->GetWidth() - 16, MapStuff_Instance->GetHeight() - 16,
                MapLevel, g_PlayersList->CountHumanPlayers(), (const char*)g_ServerConfig.ip_address);
        }
        else {
            str.Format("servername=%s&version=1.01&mapname=no map&mapsize=0x0&difficultylevel=9&players=-1&ip=%s",
                (const char*)g_ServerConfig.server_name, (const char*)g_ServerConfig.ip_address);
        }

        for (int i = 0; i < g_ServerConfig.report_to_www.GetSize(); i++) {
            SendWWWReport(g_ServerConfig.report_to_www[i], str, 1);
        }
    }

    if (!SrvLogFile.IsEmpty()) {
        CStdioFile fl;
        fl.Open(SrvLogFile, CFile::modeCreate | CFile::modeWrite);
        fl.WriteString(current_map_title);
        CString str;
        str.Format("\n%d\n", g_PlayersList->CountHumanPlayers());
        fl.WriteString(str);
        fl.Close();
    }
}
#endif

// 4f8831 (client: none)
void Server::KickAllPlayers() {
    for (POSITION it = g_PlayersList->list.GetHeadPosition(); it != nullptr;) {
        Player* player = g_PlayersList->list.GetNext(it);
        if (!player->is_ai) {
            NetClientPeer* client = g_NetStru1_main.GetClientByPlayerID(player->player_id);
            if (client != nullptr) {
                g_NetStru1_main.DisconnectClient(client);
            }
            player->drop_deadline_tick16 = this->tick16 - 1;
        }
    }
    g_NetStru1_main.ProcessConnections();
    g_PlayersList->ProcessPlayerTimeouts();
}

// 4f8f86 (client: none) - Called when all team-game players are ready
void Server::OnTeamsReady() {
    this->ctf_score[0] = 0;
    this->ctf_score[1] = 0;
    if (g_PlayersList != nullptr) {
        g_PlayersList->ResetFrags();
    }
}

// 4f9ad3 (client: none) - Pre-process a sack before pickup
void Server::PrepareSackPickup(Sack* sack) {
    if (g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE) {
        return;
    }
    if (sack == nullptr || sack->position == nullptr) {
        return;
    }
    CString filename;
    filename.Format("%s%03d %03d .sck", (LPCTSTR)g_ServerConfig.chr_base, sack->position->GetX(), sack->position->GetY());

#ifdef A2SERVER_PATCH
    // A2SERVER_PATCH deviation: skip the call when the file does not exist.
    CFileStatus status;
    if (CFile::GetStatus(filename, status)) {
        try {
            CFile::Remove(filename);
        } catch (CFileException* e) {
            e->Delete();
        }
    }
#else
    try {
        CFile::Remove(filename);
    } catch (CFileException* e) {
        e->Delete();
    }
#endif
}

// 4f9b9e (client: none) - Save sack to file
void Server::SaveSack(Sack* sack) {
    if (g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE) {
        return;
    }
    if (sack == nullptr || sack->position == nullptr) {
        return;
    }

    CFile file;
    PacketUnitStateVec packet;
    for (POSITION pos = sack->inventory->items.GetHeadPosition(); pos != nullptr;) {
        Item* item = sack->inventory->items.GetNext(pos);
        item->StoreToPacket(&packet, 0);
        packet.entry_count++;
    }
    CString filename;
    filename.Format("%s%03d %03d .sck", (LPCTSTR)g_ServerConfig.chr_base, sack->position->GetX(), sack->position->GetY());

    if (!file.Open(filename, CFile::modeWrite | CFile::modeCreate)) {
        LogMessage("Error saving sack file " + filename);
    } else {
        file.Write(&sack->money, 4);
        file.Write(&packet.building_id, packet.data_size + 9);
        file.Close();
    }
}

// 4f950f (client: none)
void Server::LoadSavedSacks() {
    if (g_ServerConfig.gameType != GAME_TYPE_COOPERATIVE || this->sacks_loaded != 0) {
        return;
    }

    CStdioFile info_file;
    CString info_map_path = g_ServerConfig.chr_base + "info.map";
    if (!info_file.Open(info_map_path, CFile::modeRead)) {
        LogMessage("Map info file not found, sacks ignored");
        return;
    }

    CString saved_map_name;
    CString saved_checksum_str;
    info_file.ReadString(saved_map_name);
    info_file.ReadString(saved_checksum_str);
    info_file.Close();

    int32_t saved_checksum = atoi(saved_checksum_str);
    if (saved_checksum != g_MapFileChecksum || saved_map_name != this->current_map_name) {
        LogMessage("Server restarted with new map, sacks ignored");
        return;
    }

    CFileFind fnd;
    BOOL found = fnd.FindFile(g_ServerConfig.chr_base + "*.sck");
    while (found) {
        found = fnd.FindNextFileA();
        if (fnd.IsDirectory()) {
            continue;
        }

        CString file_path = fnd.GetFilePath();
        CFile file;
        if (!file.Open(file_path, CFile::modeRead)) {
            LogMessage("Error opening sack file " + file_path);
            continue;
        }

        int32_t money = 0;
        file.Read(&money, 4);

        PacketUnitStateVec packet;
        file.Read(&packet.building_id, file.GetLength() - 4);
        file.Close();

        Inventory* inventory = new Inventory();

        uint8_t* p = packet.data;
        while (p < packet.data + packet.data_size) {
            Item* item = ReadItem(&p);
            if (item->item_id == 0) {
                delete item;
            } else {
                inventory->PutItemIntoBagAtDefault(item);
            }
        }

        CString file_name = fnd.GetFileName();
        int32_t x = atoi(file_name);
        int32_t y = atoi(file_name.Mid(4));

        TokenPos pos(x, y, MapStuff_Instance);
        this->object_lists->sack_list->DumpInventoryAt(&pos, inventory, money, 1);
    }

    this->sacks_loaded = 1;
}

// 4fa348 (client: none)
void Server::AddArenaFrags(CString* name, int32_t flag) {
    for (int32_t i = 0; i < this->arena_names.GetSize(); i++) {
        if (this->arena_names[i] == *name) {
            this->arena_scores[i] += flag;
            g_NetStru1_main.SendArenaScore(this->arena_names[i], this->arena_scores[i], HAT_SCORE_UPDATE, nullptr);
            return;
        }
    }

    int32_t idx = this->arena_names.GetSize();
    this->arena_names.SetAtGrow(idx, *name);

    int32_t idx_23c = this->arena_scores.GetSize();
    this->arena_scores.SetSize(idx_23c + 1, -1);
    this->arena_scores[idx_23c] = flag;

    g_NetStru1_main.SendArenaScore(this->arena_names[idx], this->arena_scores[idx_23c], HAT_SCORE_UPDATE, nullptr);
    SendFragLimit(nullptr);
}

// 4fa4bb (client: none)
void Server::GetArenaFrags(CString* name, int32_t* frags) {
    *frags = 0;
    for (int32_t i = 0; i < this->arena_names.GetSize(); i++) {
        if (this->arena_names[i] == *name) {
            *frags = this->arena_scores[i];
            return;
        }
    }
}

// 5088df (client: none)
void Server::ProcessHatPacket(Packet* pkt) {
    if (CHlDriver::HatConnector.active_connects.IsEmpty()) {
        return;
    }

    NetClientPeer* hat_connection = CHlDriver::HatConnector.active_connects.GetHead();
    if (hat_connection == nullptr) {
        return;
    }
    
    Packet2Dwords* packet_2dwords = reinterpret_cast<Packet2Dwords*>(pkt);
    PacketJoin* pkt_join = reinterpret_cast<PacketJoin*>(pkt);

    switch (pkt->id) {
    case SERVER_TICK: // no-op
        break;

    case HAT_CHAR_RETURN: { // 0xd3 - Character return confirmation from hat
            CString login(pkt_join->name);
            if (this->FileList.GetSize() == 0) {
                LogMessage("Confirmation from hat for non-sended character. Login: " + login);
                return;
            }

            if (this->FileList[0] != login) {
                LogMessage("Confirmation from hat for non-sended character. Login: " + login);
                return;
            }
        
            this->FileList.RemoveAt(0, 1);
            this->hat_upload_tick = 0;
#ifdef A2SERVER_PATCH
            try {
#endif
                CFile::Remove(g_ServerConfig.chr_base + login);
#ifdef A2SERVER_PATCH
            } catch (CFileException* e) {
                e->Delete();
            }
#endif
            LogMessage(login + "'s character returned to hat");
            if (this->FileList.GetSize() == 0 && this->hat_uploads_pending != 0) {
                CHlDriver::HatConnector.SendBarePacket(MISSION_ENTERED, nullptr);
                this->hat_uploads_pending = 0;
            }
            break;
        }
        
    case HAT_LOGIN_OK: // Login to hat successful
        hat_connection->is_claimed = 1;
        LogMessage("Login to hat successful.");
        this->hat_logged_in = 0;
        this->UpdateHatAnnounce();
        if (packet_2dwords->param2 == 0 || g_ServerConfig.always_load_sacks != 0) {
            this->LoadSavedSacks();
        }
        this->hat_id = packet_2dwords->param1;
        if (this->FileList.GetSize() == 0) {
            this->hat_uploads_pending = 0;
            CHlDriver::HatConnector.SendBarePacket(MISSION_ENTERED, nullptr);
        } else {
            this->hat_uploads_pending = 1;
        }
        break;

    case HAT_PLAYER_JOIN: { // New player join request from hat
            // The packet is likely `PacketData`, but it still uses raw indices in data offsets, so whatever.
            uint8_t* p = reinterpret_cast<uint8_t*>(pkt);

            uint32_t id1        = *reinterpret_cast<uint32_t*>(p + 0x0E);
            uint32_t id2        = *reinterpret_cast<uint32_t*>(p + 0x12);
            uint32_t login_len  = *reinterpret_cast<uint32_t*>(p + 0x16);
            uint32_t name_len   = *reinterpret_cast<uint32_t*>(p + 0x1A);
            uint32_t block_size = *reinterpret_cast<uint32_t*>(p + 0x1E);
            int32_t  team_id    = *reinterpret_cast<int32_t*>(p + 0x22);
            const char* data    = reinterpret_cast<const char*>(p + 0x26);

            void*    block      = malloc(block_size);
            memcpy(block, data, block_size);

            CString login(data + block_size, login_len);
            CString name(data + block_size + login_len, name_len);

            int32_t result = this->JoinPlayer(id1, id2, name, login, block, block_size, team_id);
            if (result == 0) {
                LogMessage("New player " + name + " has logged in as " + login);
                CHlDriver::HatConnector.SendHatJoinOk(id1, id2);
            } else {
                CHlDriver::HatConnector.SendHatJoinFail(id1, id2, result);
            }
            break;
        }

    case HAT_PLAYER_CHECK: { // 0xe1 - Player existence check from hat
            int32_t id1 = packet_2dwords->param1;
            int32_t id2 = packet_2dwords->param2;
            Player* player = g_PlayersList->FindByHatCharId(id1, id2);
            if (player == nullptr) {
                CHlDriver::HatConnector.SendHatPlayerCheck(id1, id2, 1, 0);
                return;
            }

            NetClientPeer* client = g_NetStru1_main.GetClientByPlayerID(player->player_id);
            if (client != nullptr) {
                CHlDriver::HatConnector.SendHatPlayerCheck(id1, id2, 2, 0);
            } else {
                CHlDriver::HatConnector.SendHatPlayerCheck(id1, id2, 0, 0);
                player->drop_deadline_tick16 = this->tick16 + 300;
            }
            break;
        }

    default: {
            CString msg;
            msg.Format("Invalid command <%d> from hat", pkt->id);
            LogMessage(msg);
            break;
        }
    }
}

// 4fa551 (client: none) - Arena mode player entry handler
void Server::HandleArenaPlayer(Player* player) {
    for (int32_t i = 0; i < this->arena_names.GetSize(); i++) {
        g_NetStru1_main.SendArenaScore(this->arena_names[i], this->arena_scores[i], HAT_SCORE_UPDATE, player);
    }
    SendFragLimit(player);
}

// 4fa78e (client: none)
void Server::ResetArenaRound(int32_t end_reason) {
    g_NetStru1_main.SendInfoPacket(HAT_SCORE_LIST, g_ServerConfig.frag_limit, end_reason, nullptr);
    this->SendArenaResults();
    this->tick = 0;
    this->SetupArenaFileList();
    for (POSITION pos = g_PlayersList->list.GetHeadPosition(); pos != nullptr;) {
        Player* player = g_PlayersList->list.GetNext(pos);
        if (!player->is_ai) {
            player->KillAllUnits();
            player->frags = 0;
            this->AddArenaFrags(&player->name, 0);
        }
    }
}

// 5a335c (client: 5714cc)
CowardActivation::CowardActivation() {
    memset(this->key, 0, sizeof(this->key));
    this->enabled = 0;

    this->key[0] = 0x39;
    this->key[1] = 0x20;
    this->key[2] = 0x59;
    this->key[3] = 0x7c;
    this->key[4] = 0x2;
    this->key[5] = 0x11;
    this->key[6] = 0x5d;
    this->key[7] = 0x40;
    this->key[8] = 0x46;
    this->key[9] = 0x0;
    this->key[10] = 0x23 - this->key[0];
    this->key[0xb] = 0x23 - this->key[1];
    this->key[0xc] = 0x43 - this->key[2];
    this->key[0xd] = 0x6f - this->key[3];
    this->key[0xe] = 0x77 - this->key[4];
    this->key[0xf] = 0x61 - this->key[5];
    this->key[0x10] = 0x72 - this->key[6];
    this->key[0x11] = 0x64 - this->key[7];
    this->key[0x12] = 0x20 - this->key[8];
    this->key[0x13] = 0x20 - this->key[9];
    this->key[0x11] = 0;
}

// 5a3498 (client: 571608) - CheckActivationKey
int32_t CowardActivation::CheckActivationKey(const char* str) {
    // WAT: 100 is excessive here, should be at most 10, because `key` is 100 bytes.
    for (int32_t i = 1; i < 100; i++) {
        this->enabled = 1;

        int32_t j = 0;
        while (this->key[i * 10 + j] != '\0') {
            // Decode by adding the cipher key (first 10 bytes) to the encrypted row
            if (this->key[i * 10 + j] + this->key[j] != str[j]) {
                this->enabled = 0;
            }
            j++;
        }

        if (this->enabled && j > 2) {
            return i;
        }
    }
    
    return 0;
}

// 4faeb4 (client: 4f905a)
void ServerObjectLists::FreeLists() {
    if (this->sack_list) {
        delete this->sack_list;
        this->sack_list = nullptr;
    }

    if (this->building_list) {
        while (!this->building_list->IsEmpty()) {
            Building* building = this->building_list->RemoveTail();
            delete building;
        }
        delete this->building_list;
        this->building_list = nullptr;
    }

    if (this->effects_list) {
        while (!this->effects_list->list.IsEmpty()) {
            SpellEffect* effect = this->effects_list->list.RemoveTail();
            delete effect;
        }
        delete this->effects_list;
        this->effects_list = nullptr;
    }

    if (this->units_list) {
        for (POSITION it = this->units_list->unit_list.GetHeadPosition(); it != nullptr;) {
            Unit* unit = this->units_list->unit_list.GetNext(it);
            delete unit;
        }
        this->units_list->unit_list.RemoveAll();
    }

    while (!this->virtual_casters_list.IsEmpty()) {
        VirtualCaster* caster = this->virtual_casters_list.RemoveTail();
        delete caster;
    }

    // The original calls UnitList::Remove here, which removes the unit from
    // the list AND deletes it.
    while (!this->dummy_casters_list.IsEmpty()) {
        Unit* unit = this->dummy_casters_list.GetHead();
        delete unit;

        this->dummy_casters_list.RemoveHead();
    }
}

// 4fab1d (client: none)
void ServerObjectLists::Deinit() {
    if (this->sack_list) {
        delete this->sack_list;
        this->sack_list = nullptr;
    }

    if (this->units_list) {
        for (POSITION pos = this->units_list->unit_list.GetHeadPosition(); pos != nullptr;) {
            Unit* unit = this->units_list->unit_list.GetNext(pos);
            if (unit) {
                delete unit;
            }
        }
        this->units_list->unit_list.RemoveAll();

        delete this->units_list;
        this->units_list = nullptr;
    }

    if (this->effects_list) {
        delete this->effects_list;
        this->effects_list = nullptr;
    }

    if (this->building_list) {
        for (POSITION pos = this->building_list->GetHeadPosition(); pos != nullptr;) {
            Building* bld = this->building_list->GetNext(pos);
            if (bld) {
                delete bld;
            }
        }
        this->building_list->RemoveAll();

        delete this->building_list;
        this->building_list = nullptr;
    }

    if (!this->virtual_casters_list.IsEmpty()) {
        for (POSITION pos = this->virtual_casters_list.GetHeadPosition(); pos != nullptr;) {
            VirtualCaster* caster = this->virtual_casters_list.GetNext(pos);
            if (caster) {
                delete caster;
            }
        }
        this->virtual_casters_list.RemoveAll();
    }

    if (!this->dummy_casters_list.IsEmpty()) {
        for (POSITION pos = this->dummy_casters_list.GetHeadPosition(); pos != nullptr;) {
            Unit* unit = this->dummy_casters_list.GetNext(pos);
            if (unit) {
                delete unit;
            }
        }
        this->dummy_casters_list.RemoveAll();
    }
}

// 4fb8cd (client: 4f9466)
Unit* ServerObjectLists::AddDummyUnitWithSpell(int32_t xpos, int32_t ypos, int32_t spellID, int16_t SpellDmg) {
    Unit* unit = new Unit();
    unit->building_id = 0;

    this->dummy_casters_list.AddTail(unit);

    unit->position->Set(xpos, ypos, MapStuff_Instance);

    unit->spell_book = new SpellBook();

    Spell* spl = new Spell(spellID);

    unit->mind = 30;

    unit->hit_values.skill_levels[ spl->GetSphere() ] = SpellDmg;

    unit->spell_book->spells.SetAtGrow(spellID, spl);
    unit->casting_spell = spl;
    unit->charge = 1;
    unit->relax = 1;
    return unit;
}

// 4fbb24 (client: 4f9629)
void ServerObjectLists::MakeAreaSpellEffect(uint8_t from_x, uint8_t from_y, uint8_t to_x, uint8_t to_y, uint32_t spell_id, uint32_t power) {
    Unit* unit = this->AddDummyUnitWithSpell(from_x, from_y, spell_id, power);
    unit->exec_state = Unit::EXEC_CAST_POS;
    unit->area_cast_x = to_x;
    unit->area_cast_y = to_y;
}

// 4fbae3 (client: 4f95ec)
void ServerObjectLists::MakeTargetSpellEffect(uint8_t a0, uint8_t a1, Unit* unit, uint32_t a3, uint32_t a4) {
    Unit* u = this->AddDummyUnitWithSpell(a0, a1, a3, a4);
    u->exec_state = Unit::EXEC_CAST_UNIT;
    u->cast_target = unit;
}

// 4fb4aa (client: 4f9302)
void ServerObjectLists::UpdateMapObjects() {
    this->building_list->RegenTick();
    this->sack_list->UpdateSackVisibility();
}

// 4fb4ca (client: 4f9322)
void ServerObjectLists::TransferUnitOwnership(Unit* unit, Player* new_owner) {
#ifdef A2SERVER_PATCH
    if (unit == nullptr) {
        LogMessage("TransferUnitOwnership: unit is nullptr.");
        return;
    }
#endif

    Player* old_owner = unit->pOwner;

    if (unit->group != nullptr) {
        unit->group->RemoveUnit(unit);
    }

    UnitList* old_unit_list = old_owner->unit_list;
    POSITION it = old_unit_list->unit_list.Find(unit);
    if (it != nullptr) {
        old_unit_list->unit_list.RemoveAt(it);
    }

    unit->pOwner = new_owner;
    new_owner->unit_list->AddTail(unit);

    Group* new_group = new Group();
    new_owner->group_list->groups.AddTail(new_group);
    new_group->AddUnit(unit);

    g_World->ProcessAnimateDeadGroup(new_group);

    uint16_t old_vision_mask = ~old_owner->vision_sharing_id;
    unit->sent_to_mask = unit->sent_to_mask & old_vision_mask;

    uint16_t new_vision_mask = ~new_owner->vision_sharing_id;
    unit->sent_to_mask = unit->sent_to_mask & new_vision_mask;

    g_NetStru1_main.SendUnitUpdate(unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);

    unit->ownership_changed = 1;
}

// 4fb273 (client: 4f9289)
void ServerObjectLists::ProcessTick() {
    POSITION unit_it = this->dummy_casters_list.GetHeadPosition();
    while (unit_it != nullptr) {
        POSITION cur = unit_it;
        Unit* unit = this->dummy_casters_list.GetNext(unit_it);
        unit->ProcessEffects();
        if (unit->attack_ready != 0) {
            this->dummy_casters_list.RemoveAt(cur);
            delete unit;
        }
    }
    this->effects_list->ProcessTick();
    this->units_list->SendVisibilityUpdates();
}

// 4fa89c (client: 4f91a3)
ServerObjectLists::ServerObjectLists() {
    this->sack_list = nullptr;
    this->units_list = nullptr;
    this->effects_list = nullptr;
    this->building_list = nullptr;
}

// 4fa981 (client: 4f9000)
ServerObjectLists::~ServerObjectLists() {
    this->Deinit();
}

// 554b03 (client: 534ac8) - Clear unit vision mask bits for player across this sack list
void SackList::ClearSentToMask(Player* player) {
    for (POSITION pos = this->list.GetHeadPosition(); pos != nullptr;) {
        Sack* sack = this->list.GetNext(pos);
        
        if (sack) {
            sack->sent_to_mask = sack->sent_to_mask & ~player->vision_sharing_id;
        }
    }
}

// 554927 (client: 534a18)
void SackList::DropInventoryAt(TokenPos* pos, Inventory* inventory, int money, int is_main_player_unit) {
    if (this->DumpInventoryAt(pos, inventory, money, is_main_player_unit)) {
        Sack* sack = MapStuff_Instance->GetSackAtPos(pos);
        g_NetStru1_main.BroadcastTokenState(sack, nullptr, 0);
    }
}

// 55496e (client: 534a5f) - Add sack to list and map
int32_t SackList::AddSack(Sack* sack) {
    // Validate sack can be placed on map
    if (!MapStuff_Instance->CanPlaceSack(sack)) {
        delete sack;
        return 0;
    }
    
    this->list.AddTail(sack);
    return 1;
}

// 554460 (client: 534829)
int32_t SackList::DumpInventoryAt(TokenPos* pos, Inventory* inventory, int money, int force_save) {
    Sack* sack = MapStuff_Instance->GetSackAtPos(pos);
    
    if (!sack) {
        // No sack exists at this position - create a new one
        if (!inventory) {
            sack = new Sack(pos);
        } else {
            sack = new Sack(pos, inventory);
        }
        
        // Add to list; returns 0 on failure (e.g., can't place on map)
        if (!this->AddSack(sack)) {
            return 0;
        }
    } else if (inventory) {
        // Sack exists and we have inventory to merge - move sack to end of list
        POSITION found_pos = this->list.Find(sack);
        if (found_pos) {
            this->list.RemoveAt(found_pos);
            this->list.AddTail(sack);
            sack->inventory->TransferFrom(inventory);
        }
    }
    
    // Update money
    sack->money += money;
    
    if (sack->needs_save == 0 && force_save == 0) {
        sack->needs_save = 0;
    } else {
        sack->needs_save = 1;
    }
    
    // Calculate experience level for sack icon/name update
    double old_level;
    if (sack->worth <= 0) {
        old_level = -1.0;
    } else {
        old_level = log10((double)sack->worth);
    }
    int32_t old_level_trunc = (int32_t)old_level;

    // Update sack name/icon based on contents
    sack->CalcContentsValue();

    // Check if level changed; the original compares the truncated old value
    // against the full-precision new value, so this broadcasts more often
    // than an int-to-int comparison would.
    double new_level = log10((double)sack->worth);
    if ((double)old_level_trunc != new_level) {
        // Broadcast sack update
        if (g_Server->multiplayer == 0) {
            g_NetStru1_main.BroadcastTokenState(sack, nullptr, 0);
        } else {
            sack->resend_mask = 0xFFFF;
        }
    }

    if (sack->needs_save) {
        g_Server->SaveSack(sack);
    }
    
    return 1;
}

// 55bc58 (client: 5372d4) - Serialize
void SackList::Serialize(CArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->list.GetCount();
        for (POSITION pos = this->list.GetHeadPosition(); pos != nullptr;) {
            Sack* sack = this->list.GetNext(pos);
            ar.WriteObject(sack);
        }
    } else {
        this->list.RemoveAll();
        int32_t count;
        ar >> count;
        for (int32_t i = 0; i < count; i++) {
            Sack* sack = (Sack*)ar.ReadObject(RUNTIME_CLASS(Sack));
            this->list.AddTail(sack);
        }
    }
}

// 554bc3 (client: 534b1d)
SackList::~SackList() {
    for (POSITION pos = this->list.GetHeadPosition(); pos != nullptr;) {
        Sack* sac = this->list.GetNext(pos);
        
        if (sac) {
            delete sac;
        }
    }

    this->list.RemoveAll();
}

// 5540ed (client: 534615)
void SackList::UpdateSackVisibility() {
#ifndef A2CLIENT
    const int32_t max_sacks = g_Server->map_loader.GetMapCenterX() / (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE ? 1 : 8);
#else
    const int32_t max_sacks = g_Server->map_loader.GetMapCenterX();
#endif

    for (POSITION it = this->list.GetHeadPosition(); it != nullptr;) {
        POSITION it_before = it;
        Sack* sack = this->list.GetNext(it);
        
        if (!sack) {
            break;
        }
        
        // Update sack's field_0x48 based on map region
        uint8_t x = sack->position->GetX();
        uint8_t y = sack->position->GetY();
        sack->seen_by_mask = MapStuff_Instance->scan_presence_grid.sector_grid[1 + (x >> 3)][1 + (y >> 3)];
        
        // If field_0x48 changed and fog of war is enabled, broadcast to newly visible players
        if (sack->seen_by_mask != sack->seen_by_mask_prev && g_Server->multiplayer != 0) {
            for (int32_t i = 0; i < 16; i++) {
                // Check if bit i is set in new mask but not in old mask
                if ((sack->seen_by_mask & (1 << i)) && !(sack->seen_by_mask_prev & (1 << i))) {
                    Player* player = g_PlayersList->FindById(i + 0x10);
                    if (player) {
                        // Check if player can see this sack (not masked) or it's marked for visibility
                        bool player_cannot_see = !(sack->sent_to_mask & player->vision_sharing_id);
                        bool marked_visible = (sack->resend_mask & player->vision_sharing_id) != 0;
                        if (player_cannot_see || marked_visible) {
                            g_NetStru1_main.BroadcastTokenState(sack, player, 0);
                        }
                    }
                }
            }
            sack->seen_by_mask_prev = sack->seen_by_mask;
        }
        
        // Check if sack count exceeds limit and remove sacks with `field_0x44 == 0`.
        if (g_Server->multiplayer != 0) {
            if (this->list.GetCount() > max_sacks && sack->needs_save == 0) {
                MapStuff_Instance->RemoveSack(sack);
                g_NetStru1_main.UntrackToken(sack);
                this->list.RemoveAt(it_before);
                
                delete sack;
            }
        }
    }
    
    // Random chance to spawn new sacks if count is too low
    if (g_Server->multiplayer != 0 && Random0N(20) == 0) {
        if (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE) {
            if (this->list.GetCount() < max_sacks) {
                g_Server->map_loader.SpawnRandomSacks(1);
            }
        } else {
            if (this->list.GetCount() < max_sacks) {
                g_Server->SpawnRandomSack();
            }
        }
    }
}

// 55837d (client: 535f0b)
SpellEffectList::SpellEffectList() {}

// 55c213 (client: 537309)
void SpellEffectList::FixupPointers() {
    for (POSITION pos = this->list.GetHeadPosition(); pos != nullptr;) {
        SpellEffect* eff = this->list.GetNext(pos);
        if (eff != nullptr) {
            eff->FixupPointers();
        }
    }
}

// 5583ed (client: 535f2d)
SpellEffectList::~SpellEffectList() {
    for (POSITION pos = this->list.GetHeadPosition(); pos != nullptr;) {
        SpellEffect* eff = this->list.GetNext(pos);

        if (eff) {
            delete eff;
        }
    }

    this->list.RemoveAll();
}

// 55bf31 (client: 5372ed) - Serialize
void SpellEffectList::Serialize(CArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->list.GetCount();
        for (POSITION it = this->list.GetHeadPosition(); it != nullptr;) {
            SpellEffect* effect = this->list.GetNext(it);
            ar.WriteObject(effect);
        }
    } else {
        this->list.RemoveAll();
        int32_t count;
        ar >> count;
        for (int32_t i = 0; i < count; i++) {
            SpellEffect* effect = (SpellEffect*)ar.ReadObject(RUNTIME_CLASS(SpellEffect));
            this->list.AddTail(effect);
        }
    }
}

// 5585f2 (client: 535f9b)
void SpellEffectList::ProcessTick() {
    for (POSITION it = this->list.GetHeadPosition(); it != nullptr;) {
        POSITION current_it = it;
        SpellEffect* effect = this->list.GetNext(it);

        if (effect->caster != nullptr && effect->caster->pOwner == nullptr) {
            effect->caster = nullptr;
        }

        if (effect->seen_by_mask != effect->seen_by_mask_prev && effect->IsKindOf(RUNTIME_CLASS(AreaEffect)) && g_Server->multiplayer != 0) {
            for (int32_t i = 0; i < 16; i++) {
                if ((effect->seen_by_mask & (1 << i)) != 0 && (effect->seen_by_mask_prev & (1 << i)) == 0) {
                    Player* player = g_PlayersList->FindById(i + 16);
                    if (player != nullptr) {
                        g_NetStru1_main.SendAreaEffect((AreaEffect*)effect, 1);
                    }
                }
            }
            effect->seen_by_mask_prev = effect->seen_by_mask;
        }

        effect->ProcessEffects();

        if (effect->expired != 0) {
            this->list.RemoveAt(current_it);
            delete effect;
        }
    }
}

// 502b4a (client: 4fc8f1)
Player* Server::FindPlayerById(uint16_t player_id) {
#ifdef A2SERVER_PATCH
    if (!g_PlayersList) {
        return nullptr;
    }
#endif
    Player* player = g_PlayersList->FindById(player_id);
    if (!player) {
        CString id_str;
        IntToCString(&id_str, (int16_t)player_id);
        LogMessage("Order error: no such Player " + id_str);
        return nullptr;
    }
    return player;
}

// 502ad1 (client: 4fc761)
Unit* Server::FindPlayerUnit(uint16_t player_ref, uint16_t unit_id) {
    Player* player = this->FindPlayerById(player_ref);
#ifdef A2SERVER_PATCH
    if (!player || !player->unit_list) {
        return nullptr;
    }
#else
    if (!player) {
        return nullptr;
    }
#endif
    Unit* unit = player->unit_list->FindById(unit_id);
    if (!unit) {
        return nullptr;
    }
    if (unit->exec_state == Unit::EXEC_DEAD) {
        return nullptr;
    }
    return unit;
}

// 502cb7 (client: 4fca5c) - Inn lookup by TokenPos
Inn* Server::FindInnAt(TokenPos* pos) {
    if (!this->object_lists->building_list) {
        return nullptr;
    }
    Building* building = this->object_lists->building_list->FindNearby(pos);
    if (!building) {
        return nullptr;
    }
    if (!building->IsKindOf(RUNTIME_CLASS(Inn))) {
        return nullptr;
    }
    return static_cast<Inn*>(building);
}

#if defined(A2SERVER_PATCH)
Inn* Server::FindInnFor(Unit* unit) {
    if (!this->object_lists->building_list) {
        return nullptr;
    }
    // Retail FindNearby is first-hit over ALL buildings; a non-inn building
    // earlier in the list (signpost near the approach path) makes the inn
    // lookup fail from certain tiles. Instead we find the nearest Inn.
    return this->object_lists->building_list->FindNearestInn(unit->position);
}
#endif

// 4ff878 (client: 4fa9f7)
void Server::SendMapInfo(Player* player) {
    PacketJoin* pkt = new PacketJoin(this->current_map_name);
    pkt->id = MAP_INFO;
    pkt->__as_dword = (uint32_t)g_MapFileChecksum;
    pkt->to_player_id = player->player_id;
    g_NetStru1_main.QueuePacketSend(pkt);
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    delete pkt;
    g_NetStru1_main.SendTickPacket(player);
    if (NetClientPeer* cli = g_NetStru1_main.GetClientByPlayerID(player->player_id)) {
        cli->SendData();
    }
#endif
}

// 5090a7 (client: 5010c9)
void Server::Tick() {
    this->tick++;
    this->ProcessAvailPackets();
    this->ProcessHatPackets();
    this->object_lists->ProcessTick();
    g_ServerUnits->ProcessTick();
    g_NetStru1_main.SendServerTickFlush(this->tick, 0);
}

// 50979a (client: 501511)
void Server::MissionResultsTick() {
    this->UpdateMissionResults();
}

// 509042 (client: none)
void Server::ProcessHatPackets() {
    CHlDriver::HatConnector.ProcessConnections();
    Packet* pkt;
    while ((pkt = CHlDriver::HatConnector.ReceiveAnyPacket()) != nullptr) {
        this->ProcessHatPacket(pkt);
    }
}

// 5090fa (client: 501114)
void Server::UpdateMissionResult(Player* player) {
    if (player->is_in_world == 0 || player->is_ai) {
        return;
    }

    if (player->mission_result < mission_result::hero_died) {
        if (player->main_unit == nullptr || player->main_unit->decay != Unit::DECAY_ALIVE) {
            player->mission_result = mission_result::hero_died;
            g_NetStru1_main.SendInfoPacket(MISSION_RESULT, player->mission_result, 0, player);
            if (player->is_logged_in != 0 && this->multiplayer == 0) {
                g_NetStru1_main.SendInfoPacket(MISSION_RESULT, mission_result::in_progress, 0, player);
            }
        } else if (g_World->mission_fail > 0) {
            if (player->mission_result < mission_result::hero_died) {
                LogMessage("Logic - Mission Failed");
                g_NetStru1_main.SendInfoPacket(MISSION_RESULT, g_World->mission_fail, 0, player);
                player->mission_result = (uint8_t)g_World->mission_fail;
            }
        } else if (g_World->mission_complete != 0 && player->mission_result != mission_result::victory) {
            LogMessage("Logic - Mission Complete");
            g_NetStru1_main.SendInfoPacket(MISSION_COMPLETE, 0, 0, player);
            player->mission_result = mission_result::victory;
        }
    } else {
        if (this->multiplayer != 0 && player->is_active != 0 && player->main_unit->hp <= -40 && player->respawn_requested != 0) {
            player->respawn_requested = 0;
            Humanoid* unit = player->main_unit;
            if (unit->inventory == nullptr) {
                unit->inventory = new Inventory();
            }
            POSITION pos = this->object_lists->units_list->unit_list.Find(unit);
            if (pos != nullptr) {
                this->object_lists->units_list->unit_list.RemoveAt(pos);
            }
            unit->sent_to_mask = 0;
            uint8_t saved_spell_id = unit->ai_state->spell_id;
            this->CreatePlayerCharacter(player, 0, 0, 0, 0, 0, 0);
            this->EnsurePlayerGroup(player);
            player->mission_result = mission_result::in_progress;
#ifndef A2CLIENT
            unit->ai_state->spell_id = saved_spell_id;
            if (g_Server->multiplayer != 0 && (g_ServerConfig.gameType == GAME_TYPE_COOPERATIVE || g_ServerConfig.gameType == GAME_TYPE_ARENA)) {
#else
            if (g_Server->multiplayer != 0) {
#endif
                Player* self_player = g_PlayersList->FindByName("Self");
                if (self_player != nullptr) {
                    for (int32_t i = 2; i < 16; i++) {
                        g_World->diplomacy.diplomacy[i][player->player_id] = g_World->diplomacy.diplomacy[i][self_player->player_id];
                        g_World->diplomacy.diplomacy[player->player_id][i] = g_World->diplomacy.diplomacy[self_player->player_id][i];
                    }
                    g_World->diplomacy.diplomacy[self_player->player_id][player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                    g_World->diplomacy.diplomacy[player->player_id][self_player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                    g_NetStru1_main.SendVisibilityState(player);
                }
            }
            g_NetStru1_main.SendUnitUpdate(unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);

#ifndef A2CLIENT
            Packet2Dwords& packet_2dwords = Packet2Dwords::Inst;
            packet_2dwords.id = VIEW_POSITION;
            packet_2dwords.to_player_id = player->player_id;
            packet_2dwords.param1 = player->main_unit->position->GetX() & 0xFF;
            packet_2dwords.param2 = player->main_unit->position->GetY() & 0xFF;
            g_NetStru1_main.QueuePacketSend(&packet_2dwords);
#endif
        }
    }
}

// 5096e4 (client: 5014cc)
void Server::UpdateMissionResults() {
    POSITION pos = g_PlayersList->list.GetHeadPosition();
    while (pos != nullptr) {
        Player* player = g_PlayersList->list.GetNext(pos);
        this->UpdateMissionResult(player);
    }
}

// 4fa5c4 (client: none)
void Server::SendArenaResults() {
    LogMessage("Sending arena results to hat");
    CTime now = CTime::GetTickCount();
    struct tm tm_buf;
    struct tm* t = now.GetLocalTm(&tm_buf);
    int32_t sec = t->tm_sec;
    int32_t min = t->tm_min;
    int32_t hour = t->tm_hour;
    int32_t year = t->tm_year + 1900;
    int32_t month = t->tm_mon + 1;
    int32_t day = t->tm_mday;
    CString line;
    CString result;
    result.Format("Arena scores %02d.%02d.%02d %02d:%02d:%02d\n", day, month, year, hour, min, sec);
    int32_t count = this->arena_names.GetSize();
    for (int32_t i = 0; i < count; i++) {
        line.Format("\"%s\" %d\n", (const char*)this->arena_names[i], this->arena_scores[i]);
        result += line;
    }
    result += "\n";
    CHlDriver::HatConnector.SendHatRawString(result, result.GetLength());
}

// 4fa01f (client: none) - Arena mode file list setup
void Server::SetupArenaFileList() {
    this->arena_names.SetSize(0, -1);
    this->arena_scores.SetSize(0, -1);
    g_NetStru1_main.SendBarePacket(HAT_SCORE_CLEAR, nullptr);
    this->map_elapsed_time2 = 0;
}

// 4ed2dc (client: 4f25d6)
void Server::SaveGame(CString* filename) {
    LogMessage("Saving to:" + *filename);

    // Drop empty groups from every human player's group_list before saving.
    POSITION player_it = g_PlayersList->list.GetHeadPosition();
    while (player_it != nullptr) {
        Player* player = g_PlayersList->list.GetNext(player_it);
        if (player->is_ai) {
            continue;
        }
        CList<Group*>& groups = player->group_list->groups;
        POSITION group_it = groups.GetHeadPosition();
        while (group_it != nullptr) {
            POSITION cur = group_it;
            Group* g = groups.GetNext(group_it);
            if (g->unit_list.GetCount() == 0) {
                groups.RemoveAt(cur);
                delete g;
            }
        }
    }

    CFile file;
    if (!file.Open(*filename, CFile::modeCreate | CFile::modeWrite | CFile::shareExclusive, nullptr)) {
        return;
    }

    CMemFile mem_file;
    CArchive ar(&mem_file, CArchive::store);
    this->SerializeGame(ar);
    ar.Close();

    uint32_t mem_size = mem_file.GetLength();
    if (mem_size & 1) {
        ++mem_size;
        uint8_t pad = 0;
        mem_file.Write(&pad, 1);
    }

    uint16_t* detached = (uint16_t*)mem_file.Detach();
    int32_t num_words = mem_size / 2;

    uint8_t* out_buf = new uint8_t[num_words * 2];
    *(uint32_t*)out_buf = num_words;
    uint8_t* out_ptr = out_buf + 4;

    uint16_t* src = detached;
    int32_t i = 0;
    while (i < num_words) {
        if (src[0] == src[1]) {
            uint16_t* p = src;
            uint8_t count = 1;
            while (*p == *(p + 1) && count < 0x7F && (i + count) < num_words) {
                ++p;
                ++count;
            }
            *out_ptr++ = count | 0x80;
            *(uint16_t*)out_ptr = *p;
            out_ptr += 2;
            src += count;
            i += count;
        } else {
            uint16_t* p = src;
            uint8_t count = 1;
            while (*p != *(p + 1) && count < 0x7F && (i + count) < num_words) {
                ++p;
                ++count;
            }
            if (i + count == num_words) {
                ++count;
            }
            *out_ptr++ = count - 1;
            memcpy(out_ptr, src, (count - 1) * 2);
            out_ptr += (count - 1) * 2;
            src += count - 1;
            i += count - 1;
        }
    }

    uint32_t compressed_size = out_ptr - out_buf;
    delete[] (uint8_t*)detached;

    uint32_t magic = save_file::SAV_MAGIC;
    file.Write(&magic, 4);
    uint32_t end_pos_placeholder = 0;
    file.Write(&end_pos_placeholder, 4);
    uint32_t version = save_file::SAV_VERSION;
    file.Write(&version, 4);
    file.Write(&compressed_size, 4);
    file.Write(out_buf, compressed_size);
    delete[] out_buf;

    uint32_t end_pos = file.GetPosition();
    if (this->multiplayer != 0) {
        char footer[0x100];
        memset(footer, 0, sizeof(footer));
        memcpy(footer, "Server Multiplayer save file.", 30);
        file.Write(footer, 0x100);
    }
    file.Seek(4, CFile::begin);
    file.Write(&end_pos, 4);
    file.Close();
}

// 4f3188 (client: 4f54f6) - deserialise saved game state from archive
void Server::SerializeGame(CArchive& ar) {
    if (ar.IsStoring()) {
        ar << this->tick;
        ar << this->tick16;
        ar << this->current_map_name;

        ar << this->skip_ai_units;
        ar << this->saved_0x17c;
        ar << this->saved_0x180;
        ar << this->saved_0x184;
        ar << this->saved_0x188;
        ar << this->saved_0x18c;
        ar << this->saved_0x190;
        ar << this->saved_0x194;
        ar << this->saved_0x1a0;
        ar << this->saved_0x19c;
        ar << this->saved_0x198;
        ar << this->map_code;
        ar << this->difficulty;

        g_PlayersList->Serialize(ar);
        this->object_lists->units_list->Serialize(ar);

        uint8_t has_world_state = (this->has_world_state != 0) ? 1 : 0;
        ar.Write(&has_world_state, 1);

        if (this->has_world_state != 0) {
            this->object_lists->building_list->Serialize(ar);
            this->object_lists->effects_list->Serialize(ar);
            MapStuff_Instance->Serialize(ar);
            g_World->Serialize(ar);
            this->object_lists->sack_list->Serialize(ar);

            int32_t caster_count = this->object_lists->virtual_casters_list.GetCount();
            ar << caster_count;
            POSITION pos = this->object_lists->virtual_casters_list.GetHeadPosition();
            while (pos != nullptr) {
                VirtualCaster* caster = this->object_lists->virtual_casters_list.GetNext(pos);
                ar.WriteObject(caster);
            }
        }

        const uint32_t sentinel = save_file::SAV_TRAILER;
        ar << sentinel;
        ar << sentinel;
    } else {
        BldIdSet_Clear();

        ar >> this->tick;
        ar >> this->tick16;
        ar >> this->current_map_name;

        ar >> this->skip_ai_units;
        ar >> this->saved_0x17c;
        ar >> this->saved_0x180;
        ar >> this->saved_0x184;
        ar >> this->saved_0x188;
        ar >> this->saved_0x18c;
        ar >> this->saved_0x190;
        ar >> this->saved_0x194;
        ar >> this->saved_0x1a0;
        ar >> this->saved_0x19c;
        ar >> this->saved_0x198;
        ar >> this->map_code;

        int32_t loaded_mode = 0;
        ar >> loaded_mode;
        if (loaded_mode > 0 && loaded_mode < 4) {
            this->difficulty = (Difficulty)loaded_mode;
        }

        g_PlayersList->Serialize(ar);
        this->object_lists->units_list->Serialize(ar);

        uint8_t has_world_state = 0;
        ar.Read(&has_world_state, 1);
        if (has_world_state == 0) {
            this->has_world_state = 0;
        } else {
            POSITION player_it = g_PlayersList->list.GetHeadPosition();
            while (player_it != nullptr) {
                Player* player = g_PlayersList->list.GetNext(player_it);
                if (player->unit_list == nullptr) {
                    continue;
                }

                POSITION unit_it = player->unit_list->unit_list.GetHeadPosition();
                while (unit_it != nullptr) {
                    Unit* unit = player->unit_list->unit_list.GetNext(unit_it);
                    if ((unit->unit_attrs & Unit::ATTR_PHASED_OUT) == 0) {
                        g_ServerUnits->AddTail(unit);
                    }
                }
            }

            if (this->object_lists->building_list == nullptr) {
                this->object_lists->building_list = new BuildingsList();
            }
            this->object_lists->building_list->Serialize(ar);

            if (this->object_lists->effects_list == nullptr) {
                this->object_lists->effects_list = new SpellEffectList();
            }
            this->object_lists->effects_list->Serialize(ar);

            CString map_name = this->current_map_name;
            if (this->map_code != 0) {
                map_name = "Scenario\\" + map_name;
            }

            MapAlm* alm = new MapAlm((const char*)map_name);
            MapStuff_Instance = new TerrainMap(alm, g_ServerUnits);
            MapStuff_Instance->Serialize(ar);

            if (g_World == nullptr) {
                g_World = new World(MapStuff_Instance, g_PlayersList);
                g_World->Serialize(ar);
            }

            if (this->object_lists->sack_list == nullptr) {
                this->object_lists->sack_list = new SackList();
            }
            this->object_lists->sack_list->Serialize(ar);

            this->object_lists->virtual_casters_list.RemoveAll();
            int32_t caster_count = 0;
            ar >> caster_count;
            for (int32_t i = 0; i < caster_count; i++) {
                CObject* obj = ar.ReadObject(RUNTIME_CLASS(VirtualCaster));
                this->object_lists->virtual_casters_list.AddTail(static_cast<VirtualCaster*>(obj));
            }

            this->map_loader.LoadTriggers(alm, 0);
            delete alm;

            this->has_world_state = 1;
        }

        if (has_world_state != 0) {
            g_ServerUnits->FixupPointers();
            this->object_lists->units_list->FixupPointers();
            MapStuff_Instance->RelinkAfterLoad();
            g_World->RelinkPointers();
            this->object_lists->effects_list->FixupPointers();
        } else {
            POSITION player_it = g_PlayersList->list.GetHeadPosition();
            while (player_it != nullptr) {
                Player* player = g_PlayersList->list.GetNext(player_it);
                if (player->unit_list == nullptr) {
                    continue;
                }

                POSITION unit_it = player->unit_list->unit_list.GetHeadPosition();
                while (unit_it != nullptr) {
                    Unit* unit = player->unit_list->unit_list.GetNext(unit_it);
                    unit->last_hit_by = nullptr;
                    unit->queued_spell = nullptr;
                    unit->cast_target = nullptr;
                }
            }
        }

        uint32_t ignored = 0;
        ar >> ignored;
        ar >> ignored;
    }

    this->script_settings->Serialize(ar);
}

// 4edb83 (client: 4f2955) - Load saved game file
int32_t Server::LoadSavedGame(const CString& filename) {
    LogMessage("Loading from:" + filename);
    CFile file;
    if (!file.Open(filename, CFile::modeRead | CFile::shareDenyWrite, nullptr)) {
        return 1;
    }
    uint32_t val;
    file.Read(&val, 4);
    if (val != save_file::SAV_MAGIC) {
        LogMessage("Invalid save file.");
        return 1;
    }
    file.Read(&val, 4); // skip
    file.Read(&val, 4); // version
    if ((int32_t)val < (int32_t)save_file::SAV_VERSION) {
        LogMessage("Outdated save file.");
        return 1;
    }
    uint32_t compressed_size;
    file.Read(&compressed_size, 4);
    uint8_t* buffer = new uint8_t[compressed_size];
    file.Read(buffer, compressed_size);
    file.Close();

    // Decompress: RLE over uint16_t words.
    // First 4 bytes of buffer = number of output uint16_t words.
    uint32_t num_words = *(uint32_t*)buffer;
    uint8_t* out_base = new uint8_t[num_words * 2];
    uint8_t* out_ptr = out_base;
    const uint8_t* in_ptr = buffer + 4;
    uint32_t in_offset = 4;
    while (in_offset < compressed_size) {
        uint8_t ctrl = *in_ptr;
        if (ctrl & 0x80) {
            // RLE: repeat next uint16_t (ctrl & 0x7F) times
            int32_t count = ctrl & 0x7F;
            uint16_t val16 = *(uint16_t*)(in_ptr + 1);
            for (int32_t i = 0; i < count; i++) {
                *(uint16_t*)out_ptr = val16;
                out_ptr += 2;
            }
            in_ptr += 3;
            in_offset += 3;
        } else {
            // Literal: copy next (ctrl) uint16_t words verbatim
            int32_t count = ctrl;
            memcpy(out_ptr, in_ptr + 1, count * 2);
            out_ptr += count * 2;
            in_ptr += count * 2 + 1;
            in_offset += count * 2 + 1;
        }
    }
    delete[] buffer;

    CMemFile mem_file(out_base, num_words * 2, 0);
    CArchive ar(&mem_file, CArchive::load);
#ifdef A2SERVER_PATCH
    try {
#endif
        this->SerializeGame(ar);
        ar.Close();
        mem_file.Close();
#ifdef A2SERVER_PATCH
    } catch (CArchiveException* e) {
        e->Delete();
        delete[] out_base;
        return 1;
    }
#endif

    delete[] out_base;
    return 0;
}

// 509879 (client: 50157b) - Summon a unit; returns the new unit (or nullptr on failure)
Human* Server::SummonUnit(CString* unit_name, Unit* origin, int32_t is_hero) {
    Unit* unit = new Unit(*unit_name);

    if (unit->typeId == 0) {
        delete unit;
        unit = new Human(*unit_name, is_hero, nullptr);
    }

    if (unit->typeId == 0) {
        delete unit;
        return nullptr;
    }

    if (this->has_world_state != 0) {
        uint8_t x = origin->position->GetX();
        uint8_t y = origin->position->GetY();
        if (unit->PlaceOnMap(x, y, 3) == 0) {
            delete unit;
            return nullptr;
        }
        g_ServerUnits->AddTailAllocId(unit);
    } else {
        unit->building_id = BldIdSet_AllocBit() & 0xffff;
    }

    Player* player = origin->pOwner;
    unit->pOwner = player;
    player->unit_list->AddTail(unit);

    Group* group = new Group();
    player->group_list->groups.AddTail(group);

    group->AddUnit(unit);
    g_World->ResetUnitToHold(unit);
    g_World->ProcessAnimateDeadGroup(group);

    if (this->has_world_state == 0) {
        g_NetStru1_main.SendUnitUpdate(unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    } else {
        g_NetStru1_main.SendUnitUpdate(unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    }

    return static_cast<Human*>(unit);
}

// 4f8b74 (client: none) - Spawn random sack on map
void Server::SpawnRandomSack() {
    uint8_t x = (uint8_t)(Random0N(MapStuff_Instance->GetWidth() - 20) + 10);
    uint8_t y = (uint8_t)(Random0N(MapStuff_Instance->GetHeight() - 20) + 10);
    int32_t scroll_type = Random0N(4);
    static const char* scroll_names[] = {
        "SuperScroll Teleport",
        "SuperScroll Fire Wall",
        "SuperScroll Poison Cloud",
        "SuperScroll Stone Curse",
        "SuperScroll Prismatic Spray",
    };
    Item* item = new Item(CString(scroll_names[scroll_type]));
    if (!item) {
        return;
    }
    Inventory* inv = new Inventory();
    inv->PutItemIntoBagAtDefault(item);
    TokenPos pos(x, y, MapStuff_Instance);
    this->object_lists->sack_list->DumpInventoryAt(&pos, inv, 0, 0);
}

// 4f8fbf (client: none) - Called when all team-game players are ready (sub-step)
void Server::UpdateQuestRune(int32_t team, int32_t picked_up) {
    const char* rune_name = team ? "Quest RuneA" : "Quest RuneF";

    if (picked_up) {
        // Rune was picked up: find it in a ground sack and remove it.
        SackList* sack_list = this->object_lists->sack_list;
        for (POSITION sack_it = sack_list->list.GetHeadPosition(); sack_it != nullptr;) {
            Sack* sack = sack_list->list.GetNext(sack_it);
            Item* rune_item = sack->inventory->FindItemByName(rune_name);
            if (!rune_item) {
                continue;
            }
            // Find and remove the inventory node that holds the rune.
            POSITION item_node = nullptr;
            for (POSITION item_it = sack->inventory->items.GetHeadPosition(); item_it != nullptr;) {
                POSITION cur = item_it;
                Item* item = sack->inventory->items.GetNext(item_it);
                if (item == rune_item) {
                    item_node = cur;
                    break;
                }
            }
            if (item_node != nullptr) {
                sack->inventory->items.RemoveAt(item_node);
            }
            delete rune_item;
            if (sack->inventory->items.GetCount() == 0) {
                // Sack is now empty: remove it from the map and the list.
                MapStuff_Instance->RemoveSack(sack);
                g_NetStru1_main.UntrackToken(sack);
                POSITION sack_pos = sack_list->list.Find(sack);
                if (sack_pos) {
                    sack_list->list.RemoveAt(sack_pos);
                }
                delete sack;
            } else {
                g_NetStru1_main.BroadcastTokenState(sack, nullptr, 0);
            }
        }
    }

    // Rune was put back: reset flags and place it on the map at its spawn point.
    this->ctf_dropped[team] = 0;
    this->ctf_carrying[team] = 0;
    Item* item = new Item(rune_name);
    Inventory* inv = new Inventory();
    inv->PutItemIntoBagAtDefault(item);
    uint16_t yx = this->map_loader.drop_locations.GetAt(team);
    uint8_t x = yx & 0xFF;
    uint8_t y = (yx >> 8) & 0xFF;
    TokenPos pos(x, y, MapStuff_Instance);
    this->object_lists->sack_list->DropInventoryAt(&pos, inv, 0, 1);
}
