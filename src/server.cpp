#include "server.h"

#include <cstring>
#include <cstdlib>  // atoi
#include <cstdio>   // snprintf
#include <cmath>    // sqrt
#include <set>
#include <unordered_set>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "core/dir_finder.h"
#include "core/text_file.h"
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

#include "patch/build_version.h"
#include "patch/kick_char.h"
#include "patch/netlog.h"
#include "patch/tangar_log.h"
#include "patch/config_new.h"
#include "patch/player_info.h"
#include "core/parse_util.h"

#ifdef A2TANGAR_HAT
void GiveStarterWeapon(Humanoid* hero); // unit.cpp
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
#endif

// Part of every patched build: these modules serve features that are no longer
// limited to the Tangar balance changes.
#include "patch/multiplayer_shop.h"
#include "patch/antiinvis.h"
#include "patch/forbidden_items.h"
#include "patch/player_settings.h"
#include "patch/crash_filter.h"
#include "patch/hat_net.h"
#include "patch/ctl_handle.h"
#include "director.h"
#include "server_ui.h"
#include "core/time_util.h"

int32_t g_IsServer; // 665d00


// 4f6bf9 (client: 4f7d8c)
void PasswordManager::OpenFile(const char* name) {
    this->fname = name;
    auto entries = FindMatchingFiles(name);
    if (!entries.empty()) {
        this->date = FileTimeToDateTime(entries[0].last_write_time);
        this->Load();
    } else {
        this->fname.clear();
    }
}

// 4f6c92 (client: 4f7e25)
void PasswordManager::Load() {
    TextFile file;
    if (!file.Open(this->fname.c_str(), TextFile::kRead)) {
        return;
    }
    std::string login;
    std::string password;
    std::string skip;
    this->content.clear();
    while (file.GetPosition() < file.GetLength()) {
        file.ReadString(login);
        file.ReadString(password);
        file.ReadString(skip);
        file.ReadString(skip);
        char buf[1024];
        strcpy(buf, login.c_str());
        buf[IntSize(login)] = '\x01';
        strcpy(buf + IntSize(login) + 1, password.c_str());
        this->content.push_back(buf);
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
int32_t ParseCountPrefix(std::string* str) {
    int32_t count = 1;
    int32_t pos = StrFind(*str, ' ');
    if (pos != 0) {
        count = atoi(StrLeft(*str, pos).c_str());
        if (count <= 0) {
            count = 1;
        } else {
            *str = StrMid(*str, pos + 1);
        }
    }
    return count;
}

// ---- Helpers used by LoadGame ----
// itoa -> std::string
// 43a820 (client: 43cc10)
std::string* IntToCString(std::string* out, uint32_t value) {
    char buf[21];
    std::snprintf(buf, sizeof(buf), "%d", static_cast<int32_t>(value));
    *out = buf;
    return out;
}

// ---- Helpers used by arena Server methods ----
// Send game-end broadcast to all clients
// 4fa768 (client: none)
static void SendFragLimit(Player* player) {
    g_Director->net_main.SendInfoPacket(HAT_SCORE_LIST, g_Director->server_config.frag_limit, 0, player);
}

// 59b6f0 (client: 56a5a0)
MapLoader::~MapLoader() = default;

// 59fc7c (client: 56eb2c)
int32_t MapLoader::GetMapCenterX() {
    return g_Director->map->GetWidth() / 2;
}

// 4f2c26 (client: 4f5180)
Server::~Server() {
    g_Director->config.MapLoaded = false;
    {
        std::string title;
        title = StrFormat("Server ID %u (map not loaded)", g_Director->config.ServerID);
        if (g_Director->ui != nullptr) {
            g_Director->ui->SetTitle(title.c_str());
        }
    }
    Printf("Server closed.");
    log_format("\n");
    {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::net_shutdown");
        if (!tangar_hat::NetCmdShutdown()) {
            // stay marked disconnected; the pump will not reconnect after shutdown
        }
        g_Director->net_main.SendBarePacket(SERVER_SHUTDOWN, nullptr);
        g_Director->net_main.SendServerTickFlush(this->tick | 1, 0);
        g_Director->net_main.SendAllData();
    }

    if (g_Director->world) {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::world");
        delete g_Director->world;
        g_Director->world = nullptr;
    }

    if (g_Director->map) {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::map");
        delete g_Director->map;
        g_Director->map = nullptr;
    }

    {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::object_lists");
        this->object_lists->Deinit();
    }

    if (g_Director->players) {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::players");
        delete g_Director->players; // destructor will delete objects
        g_Director->players = nullptr;
    }

    if (g_Director->server_units) {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::server_units");
        delete g_Director->server_units; // WAT? do not delete objects??
        g_Director->server_units = nullptr;
    }

    if (g_Director->unit_pool) {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::unit_pool");
        delete g_Director->unit_pool; // WAT? do not delete objects??
        g_Director->unit_pool = nullptr;
    }

    {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::spells");
        for (int i = 1; i < this->spells.size(); i++) {
            if (this->spells[i]) {
                delete this->spells[i];
                this->spells[i] = nullptr;
            }
        }
    }

    if (this->script_settings) {
        tangar_crash::ScopedCrashPhase phase("Server::~Server::script_settings");
        delete this->script_settings;
        this->script_settings = nullptr;
    }

    // server_closed hook (4F2FD3): notify UI to close when SVF_ONEMAP is set.
    if ((g_Director->config.ServerFlags & SVF_ONEMAP) != 0) {
        if (g_Director->ui != nullptr) {
            g_Director->ui->OnShutdownComplete();
        }
    }

    LogMessage("Server closed\n");
    if (!g_Director->multi_tenant) {
        g_Director->config.ExitingCleanly = true;
    }
}

// 4f465e (client: none)
void Server::AnnounceHatGameStart() {
    if (g_Director->ll_driver.provider != PROVIDER_HAT_TCP) {
        return;
    }
    if (g_Director->hat_ll_driver.IsListen()) {
        g_Director->hat_connector.SendHatLobbyInfo(-1, this->current_map_title, this->MapLevel, g_Director->server_config.gameType, 0);
    }
    if (g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH || g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
        g_Director->net_main.SendTeamState(0);
    }
}

// 4f1e2a (client: 4f4b1f)
void Server::ProcessPlayers() {
    ScopedPerfSample perf_players(PerfBucket::kPlayers);
    this->AnnounceHatGameStart();
    this->gap_0x8c = 1;

    // First pass: handle each human player's main unit (shop/inn departure, decay respawn).
    {
        auto player_it = g_Director->players->list.begin();
        while (player_it != g_Director->players->list.end()) {
            Player* player = *player_it++;
            if (!player->is_ai && player->main_unit != nullptr) {
                #ifndef A2CLIENT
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

                #ifndef A2CLIENT
                Inn* inn = this->FindInnFor(player->main_unit);
                #else
                Inn* inn = this->FindInnAt(player->main_unit->position);
                #endif
                if (inn != nullptr) {
                    inn->RemoveUnit(player->main_unit, Inn::EXIT_LEAVE_NONE);
                }

                if (player->main_unit->decay != Unit::DECAY_ALIVE && g_Director->server->multiplayer != 0) {
                    player->respawn_requested = 0;
                    Human* main_unit = player->main_unit;
                    if (main_unit->inventory == nullptr) {
                        main_unit->inventory = new Inventory();
                    }
                    std::list<Unit*>& unit_list = this->object_lists->units_list->unit_list;
                    auto unit_it = ListFind(unit_list, main_unit);
                    if (unit_it != unit_list.end()) {
                        unit_list.erase(unit_it);
                    }
                    main_unit->sent_to_mask = 0;
                    this->CreatePlayerCharacter(player, 0, 0, 0, 0, 0, 0);
                    this->EnsurePlayerGroup(player);
                    player->mission_result = mission_result::in_progress;

                    Player* self = g_Director->players->FindByName("Self");
                    if (self != nullptr && (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE ||
                                            g_Director->server_config.gameType == GAME_TYPE_ARENA ||
                                            g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN)) {
                        for (int32_t i = 2; i < 16; i++) {
                            g_Director->world->diplomacy.diplomacy[i][player->player_id] = g_Director->world->diplomacy.diplomacy[i][self->player_id];
                            g_Director->world->diplomacy.diplomacy[player->player_id][i] = g_Director->world->diplomacy.diplomacy[self->player_id][i];
                        }
                        g_Director->world->diplomacy.diplomacy[self->player_id][player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        g_Director->world->diplomacy.diplomacy[player->player_id][self->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        g_Director->net_main.SendVisibilityState(player);
                    }
                }
            }
        }
    }

    this->object_lists->FreeLists();

    if (g_Director->world != nullptr) {
        delete g_Director->world;
        g_Director->world = nullptr;
    }

    if (g_Director->map != nullptr) {
        delete g_Director->map;
        g_Director->map = nullptr;
    }

    g_Director->server_units->unit_list.clear();
    g_Director->unit_pool->unit_list.clear();

    // Second pass: strip all effects from every human player's units.
    {
        auto player_it = g_Director->players->list.begin();
        while (player_it != g_Director->players->list.end()) {
            Player* player = *player_it++;
            if (!player->is_ai) {
                std::list<Unit*>& unit_list = player->unit_list->unit_list;
                auto unit_it = unit_list.begin();
                while (unit_it != unit_list.end()) {
                    Unit* unit = *unit_it++;
                    auto effect_it = unit->_effects.begin();
                    while (effect_it != unit->_effects.end()) {
                        auto current = effect_it;
                        Effect* effect = *effect_it++;

                        effect->spell_value = 1;
                        effect->caster = nullptr;
                        effect->TickOnUnit(unit);
                        unit->_effects.erase(current);
                        delete effect;
                    }
                }
            }
        }
    }

    // Third pass: reset surviving players' units, drop AI / "Self" players.
    {
        auto player_it = g_Director->players->list.begin();
        while (player_it != g_Director->players->list.end()) {
            auto current_it = player_it;
            Player* player = *player_it++;

            if (!player->is_ai && player->name != "Self") {
                player->is_in_world = 0;
                std::list<Unit*>& unit_list = player->unit_list->unit_list;
                auto unit_it = unit_list.begin();
                while (unit_it != unit_list.end()) {
                    Unit* unit = *unit_it++;
                    if (unit->typeId < unit_type::hero_fighter_male || unit->typeId > unit_type::humanoid_last) {
                        player->RemoveUnit(unit);
                    } else {
                        unit->hp = unit->hp_max;
                        unit->mp = unit->mp_max;
                        unit->decay = Unit::DECAY_ALIVE;
                        unit->ResetActionState();
                        unit->cast_target = nullptr;
                        unit->CancelPendingScrollCast(false);
                        unit->casting_spell = nullptr;
                        unit->queued_spell = nullptr;
                        unit->casting_item = nullptr;
                        unit->last_hit_by = nullptr;
                    }
                }
            } else {
                g_Director->players->list.erase(current_it);
                delete player;
            }
        }
    }

    if (this->multiplayer == 0) {
        g_Director->players->next_player_id = 2;
    }

    this->map_loader.is_scenario = 0;
    this->map_loader.drop_locations.clear();
    this->map_code = 0;
    this->has_world_state = 0;
    this->tick16 = 0;
    this->tick = 0;

    g_Director->net_main.SendBarePacket(LEAVE_BUILDING, nullptr);
    g_Director->net_main.SendServerTickFlush(this->tick | 1, 0);
    this->ScanSavedCharacters();
}

// 4f9e55 (client: none)
void Server::ScanSavedCharacters() {
    if (g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE) {
        return;
    }

    std::vector<std::string> files;

    std::string pattern = g_Director->server_config.chr_base + "*.sck";
    for (const DirEntry& entry : FindMatchingFiles(pattern)) {
        if (!entry.is_directory) {
            files.push_back(entry.path);
        }
    }

    std::error_code ec;
    for (int32_t i = 0; i < IntSize(files); i++) {
        std::filesystem::remove(files[i].c_str(), ec);
    }

    std::filesystem::remove((g_Director->server_config.chr_base + "info.map").c_str(), ec);
}


// 59b7ea (client: 56a69a) - Load ALM map file
int MapLoader::LoadMap(std::string map_name) {
    if (this->is_scenario != 0) {
        map_name = "Scenario\\" + map_name;
    }

    MapAlm* alm = nullptr;
    if (g_Director->server->LoadMapFileData(map_name)) {
        static const uint8_t kEmpty = 0;
        const uint8_t* map_bytes = g_Director->server->loaded_map_data.empty()
            ? &kEmpty
            : g_Director->server->loaded_map_data.data();
        alm = new MapAlm(map_bytes, g_Director->server->loaded_map_data.size());
    } else {
        alm = new MapAlm(nullptr, 0);
    }

    if (alm->map_heights == nullptr) {
        std::string error;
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
    // imp_MapLoadError callback (59B969)
        {
            std::string what;
            what = StrFormat("Error: map \"%s\" not loaded (%s)", map_name.c_str(), error.c_str());
            Printf("%s", what.c_str());

            g_Director->config.MapLoaded = false;
            std::string title;
            title = StrFormat("Server ID %u (map not loaded)", g_Director->config.ServerID);
            if (g_Director->ui != nullptr) {
                g_Director->ui->SetTitle(title.c_str());
            }
        }
        LogMessage("Map error :" + error + ", in " + map_name);

        if (alm != nullptr) {
            delete alm;
        }
        g_Director->server->loaded_map_data.clear();

        return 1;
    }

    const bool is_campaign = (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN);
    g_Director->server->multiplayer = (is_campaign || alm->recommended_player_count > 1) ? 1 : 0;
    g_Director->server->is_singleplayer = (g_Director->server->multiplayer == 0) ? 1 : 0;
    g_Director->server->current_map_title = alm->map_name;
    g_Director->server->MapLevel = alm->map_level;

    this->CreatePlayers(alm);

    TerrainMap* map_stuff = new TerrainMap(alm, g_Director->server_units);
    g_Director->map = map_stuff;

    World* world = new World(g_Director->map, g_Director->players);
    g_Director->world = world;

    this->CreateBuildings(alm);

    auto pos = g_Director->players->list.begin();
    while (pos != g_Director->players->list.end()) {
        Player* player = *pos++;

        if (IntSize(alm->map_players) > player->player_id - 1) {
            for (int32_t i = 0; i < 16; i++) {
                MapPlayerData* mpd = alm->map_players[player->player_id - 1];
                g_Director->world->diplomacy.diplomacy[player->player_id][i + 1] = mpd->diplomacy[i];
            }
        }

        g_Director->world->diplomacy.diplomacy[player->player_id][player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
    }

    this->CreateUnits(alm);

    Player* self = g_Director->players->FindByName("Self");
    if (self != nullptr && g_Director->server->multiplayer != 0 && !is_campaign) {
        auto pos2 = g_Director->players->list.begin();
        while (pos2 != g_Director->players->list.end()) {
            Player* player2 = *pos2++;

            if ((g_Director->world->diplomacy.diplomacy[player2->player_id][self->player_id] & (DIPLO_WAR | DIPLO_ALLIANCE | DIPLO_MUTE)) == 0 && player2->is_ai) {
                if (player2->unit_list != nullptr) {
                    auto upos = player2->unit_list->unit_list.begin();
                    while (upos != player2->unit_list->unit_list.end()) {
                        Unit* unit = *upos++;
                        unit->summoned = 1;
                    }
                }
            }
        }
    }

    this->LoadTriggers(alm, 1);
    this->LoadSacks(alm);

    if (g_Director->server->multiplayer != 0 && !is_campaign) {
        this->SpawnAiGroupOutposts(alm);
    }

    if (alm != nullptr) {
        delete alm;
    }

    g_Director->server->use_default_shop = (g_Director->server->multiplayer == 0) ? 1 : 0;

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

    if (g_Director->map == nullptr) {
        return;
    }

    g_Director->quest_map.DeleteGlues();

    for (int32_t i = 0; i < IntSize(alm->map_buildings); i++) {
        MapBuildingData* bd = alm->map_buildings[i];
        if (bd == nullptr) {
            continue;
        }

        Building* building = nullptr;
        int16_t type_id = bd->type_id;

        if (shop_type_ids.count(type_id) > 0) {
#ifndef A2CLIENT
            // imp_LoadShopData hook (59C66E): create main shop plus 16 per-player custom shop clones.
            building = CreateMultiShops(bd, alm);
#else
            TokenPos pos(bd->x, bd->y, g_Director->map);
            Shop* shop = new Shop(bd->type_id, &pos);
            building = shop;

            for (MapShopData* sd : alm->shops) {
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
            TokenPos pos(bd->x, bd->y, g_Director->map);
            Inn* inn = new Inn(bd->type_id, &pos);
            building = inn;

            for (MapInnData* td : alm->taverns) {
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
            TokenPos pos(bd->x, bd->y, g_Director->map);
            Pointer* pointer = new Pointer(bd->type_id, &pos, bd->bridge_width, bd->bridge_height);
            building = pointer;

            for (MapPointerData* pd : alm->pointers) {
                if (pd->building_id != bd->building_id) {
                    continue;
                }
                if (pd->flags != 0) {
                    auto pos2 = alm->logic_instances.begin();
                    int32_t script_count = 0;
                    for (uint32_t k = 0; k < pd->instance_id && pos2 != alm->logic_instances.end(); k++) {
                        MapLogicData* logic_data = *pos2++;
                        if (logic_data->type_id < script_action_op::drop_location) {
                            script_count++;
                        }
                    }
                    if (pos2 != alm->logic_instances.end() && (*pos2)->type_id < script_action_op::drop_location) {
                        pointer->script_instance_id = script_count;
                    } else {
                        pointer->script_instance_id = -1;
                    }
                }
            }
        } else {
            // Default Building
            TokenPos pos(bd->x, bd->y, g_Director->map);
            building = new Building(bd->type_id, &pos, bd->bridge_width, bd->bridge_height);
            if (bd->health == 0) {
                building->hp = bd->health;
            }
        }

        // Common: set owner
        building->pOwner = g_Director->players->FindByTokenId(bd->player_id);
        if (building->pOwner == nullptr) {
            LogMessage("Warning - Building without owner have been loaded");
        }

        // Set building ID and add to list
        building->TokenID = bd->building_id;
        this->srv_stru->building_list->AddBuilding(building);

        // For Inns, create QuestInnGlue
        if (dynamic_cast<const Inn*>(building) != nullptr) {
            QuestInnGlue* glue = new QuestInnGlue(building->building_id, building->position, g_Director->world, 4);
            g_Director->quest_map.AddInnGlue(glue);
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
    uint8_t x_range = (uint8_t)(g_Director->map->map_width - 20);
    uint8_t y_range = (uint8_t)(g_Director->map->map_height - 20);
    if (count == 0) {
        count = (std::max)(10, g_Director->map->map_width / 4);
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
        if (inventory->items.empty()) {
            gold = Random0N(400) + 100;
        }
        TokenPos pos(x, y, g_Director->map);
        g_Director->server->object_lists->sack_list->DumpInventoryAt(&pos, inventory, gold, 0);
    }
#endif
}

// 59bedb (client: 56ad8b)
void MapLoader::SpawnGroupOutpost(Group* group, MapAlm* alm) {
    if (group->unit_list.empty()) {
        return;
    }

    int32_t min_x = 1000;
    int32_t max_x = 0;
    int32_t min_y = 1000;
    int32_t max_y = 0;
    int32_t sum_x = 0;
    int32_t sum_y = 0;
    int32_t count = 0;

    auto pos = group->unit_list.begin();
    while (pos != group->unit_list.end()) {
        Unit* unit = *pos++;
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

    TokenPos token_pos(avg_x, avg_y, g_Director->map);
    token_pos.ClampToMap(avg_x, avg_y);

    Outpost* outpost = new Outpost(&token_pos);
    outpost->pOwner = group->owner;
    outpost->group_id = group->group_id;
    outpost->repop_delay = (120 * g_Director->server_config.repop_delay) / 100;
    outpost->repop_countdown = outpost->repop_delay;
    outpost->spread = spread;
    outpost->FillUnits(group);

    for (MapGroupData* group_data : alm->groups) {
        if (group_data->group_id != group->group_id) {
            continue;
        }

        outpost->repop_delay = (group_data->repop_time * g_Director->server_config.repop_delay) / 100;
        outpost->repop_countdown = outpost->repop_delay;

        if ((group_data->flags & MapGroupData::HAS_SCRIPT_INSTANCE) != 0) {
            int32_t script_count = 0;
            auto logic_pos = alm->logic_instances.begin();
            for (uint32_t j = 0; j < group_data->instance_id && logic_pos != alm->logic_instances.end(); j++) {
                MapLogicData* logic_data = *logic_pos++;
                if (logic_data->type_id < 0x10002) {
                    script_count++;
                }
            }
            if (logic_pos != alm->logic_instances.end() && (*logic_pos)->type_id < 0x10002) {
                outpost->script_id = script_count;
            } else {
                outpost->script_id = -1;
            }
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
    g_Director->world->PlaceRespawnedGroup(group, 0);

    if (outpost->script_id >= 0) {
        g_Director->world->DoScriptInstID(outpost->script_id);
    }
}

// 59c37a (client: 56b22a)
void MapLoader::SpawnAiGroupOutposts(MapAlm* alm) {
    auto player_iter = g_Director->players->list.begin();
    while (player_iter != g_Director->players->list.end()) {
        Player* player = *player_iter++;
        if (player->is_ai != 0) {
            auto group_iter = player->group_list->groups.begin();
            while (group_iter != player->group_list->groups.end()) {
                Group* group = *group_iter++;
                this->SpawnGroupOutpost(group, alm);
            }
        }
    }
}

// 59c3fb (client: 56b2ab)
void MapLoader::CreatePlayers(MapAlm* alm) {
    for (int32_t i = 1; i <= IntSize(alm->map_players); i++) {
        MapPlayerData* player_data = alm->map_players[i - 1];
        if (player_data == nullptr) {
            continue;
        }

        Player* player;
        if (g_Director->server->multiplayer == 0 && i == 1 && IntSize(g_Director->players->list) == 1) {
            player = g_Director->players->list.front();
        } else {
            player = new Player();
            player->name = player_data->name;
            player->is_ai = 1;
            player->token_id = player_data->index;
            g_Director->players->AddPlayer(player);
        }

        player->color_slot = player_data->color + 1;
        player->is_ai = 1;
        if (g_Director->server->multiplayer == 0 && i == 1) {
            player->is_ai = 0;
        }
        player->quest_ai = (player_data->flags & MapPlayerData::FLAG_QUEST_AI) ? 1 : 0;
    }
}

// 59cd45 (client: 56bbf5)
void MapLoader::CreateUnits(MapAlm* alm) {
    if (g_Director->map == nullptr) {
        return;
    }

    for (int32_t i = 1; i <= IntSize(alm->units_datas); i++) {
        MapUnitData* unit_data = alm->units_datas[i - 1];
        if (unit_data == nullptr) {
            continue;
        }

        Player* player = g_Director->players->FindByTokenId(unit_data->player_id);
        if (player == nullptr) {
            std::string msg;
            msg = StrFormat("Can't resolve player %d for unit %d.", (int)unit_data->player_id, (int)unit_data->unit_id);
            LogWarning(msg);
            continue;
        }

        if (g_Director->server->skip_ai_units != 0 && player->is_ai != 0) {
            continue;
        }

        bool is_human = (unit_data->flags1 & MapUnitData::FLAG_IS_HUMAN) != 0;
        int32_t monster_idx = GetGameDataRes().FindMonsterByServerId(unit_data->server_id);
        int32_t human_idx = GetGameDataRes().FindHumanByServerId(unit_data->server_id);
        if (is_human && human_idx == 0 && monster_idx != 0) {
            is_human = false;
            std::string msg;
            msg = StrFormat("WARNING! Unit %d (server_id=%d) is reset to a monster.", unit_data->unit_id, unit_data->server_id);
            LogMessage(msg);
        } else if (!is_human && monster_idx == 0 && human_idx != 0) {
            is_human = true;
            std::string msg;
            msg = StrFormat("WARNING! Unit %d (server_id=%d) is reset to a human.", unit_data->unit_id, unit_data->server_id);
            LogMessage(msg);
        } else if (monster_idx == 0 && human_idx == 0) {
            std::string msg;
            msg = StrFormat("Invalid unit %d (server_id=%d) during loading.", unit_data->unit_id, unit_data->server_id);
            LogWarning(msg);
            continue;
        }

        Unit* unit;
        if (!is_human) {
            int32_t idx = GetGameDataRes().FindMonsterByServerId(unit_data->server_id);
            unit = new Unit(GetGameDataRes().monsters[idx].name);

            if (g_Director->server->difficulty != DIFFICULTY_NORMAL && g_Director->server->multiplayer == 0) {
                if (g_Director->server->difficulty == DIFFICULTY_EASY) { // Easy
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
            int32_t idx = GetGameDataRes().FindHumanByServerId(unit_data->server_id);
            int32_t is_hero = StrFind(GetGameDataRes().humans[idx].name, "_Hero") > 0 ? 1 : 0;
            unit = new Human(GetGameDataRes().humans[idx].name, is_hero, nullptr);
        }

        unit->quest_kill_mark = (unit_data->flags2 & MapUnitData::FLAG_QUEST_KILL) ? 1 : 0;
        unit->quest_intercept_mark = (unit_data->flags2 & MapUnitData::FLAG_QUEST_INTERCEPT) ? 1 : 0;
        unit->quest_escort_mark = (unit_data->flags2 & MapUnitData::FLAG_QUEST_ESCORT) ? 1 : 0;
        unit->summoned   = (unit_data->flags2 & MapUnitData::FLAG_SUMMONED) ? 1 : 0;

        if (unit->typeId == 0) {
            std::string msg;
            msg = StrFormat("Invalid unit %d during loading.", unit_data->unit_id);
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
#ifdef A2TANGAR_HAT
            // Scale monster XP/worth proportionally when an ALM overrides max_hp so custom-HP map variants keep the same XP-per-HP ratio.
            if (!is_human && unit->hp_max > 0 && unit_data->max_hp > 0 && unit->worth > 0 && unit_data->max_hp != unit->hp_max) {
                unit->worth = static_cast<int32_t>((static_cast<int64_t>(unit->worth) * unit_data->max_hp + unit->hp_max / 2) / unit->hp_max);
            }
#endif
            unit->hp_max = unit_data->max_hp;
        }
        if (unit_data->hp == -1) {
            unit->hp = unit->hp_max;
        } else {
            unit->hp = unit_data->hp;
        }

        int32_t placed = unit->PlaceOnMap(unit_data->x >> 8, unit_data->y >> 8, 0);
        if (!placed) {
            std::string msg;
            msg = StrFormat("Can't place unit %d during loading on the tile(%d, %d).", unit_data->unit_id, unit_data->x >> 8, unit_data->y >> 8);
            LogWarning(msg);
            delete unit;
            continue;
        }

        unit->TokenID = unit_data->unit_id;
        g_Director->server_units->AddTailTokenId(unit);
        unit->pOwner = player;
        player->unit_list->AddTail(unit);

        bool found_group = false;
        auto group_iter = player->group_list->groups.begin();
        while (group_iter != player->group_list->groups.end()) {
            Group* grp = *group_iter++;
            if (grp->group_id == unit_data->group_id) {
                grp->AddUnit(unit);
                found_group = true;
                break;
            }
        }
        if (!found_group) {
            Group* new_grp = new Group();
            player->group_list->groups.push_back(new_grp);
            new_grp->AddUnit(unit);
            new_grp->group_id = unit_data->group_id;
        }
    }
}

// 59d4b8 (client: 56c368)
Unit* MapLoader::GetScenarioScriptPCUnit(std::string name) {
    if (g_Director->server->multiplayer == 0) {
        name = "PC_" + name;

        Player* first_player = g_Director->players->GetHead();
        for (Unit* unit : first_player->unit_list->unit_list) {
            if (StrFind(unit->monster_info->name, name) == 0) {
                return unit;
            }
        }

        for (Unit* unit : g_Director->server_units->unit_list) {
            if (StrFind(unit->monster_info->name, name) == 0) {
                return unit;
            }
        }
    }
    return nullptr;
}

// 59d664 (client: 56c514)
Unit* MapLoader::GetScenarioScriptHero(uint32_t idx) {
    if (g_Director->server->multiplayer == 0) {
        Player* first_player = g_Director->players->GetHead();
        if (first_player->main_unit == nullptr) { // 59d69b: nothing is searched without a main unit
            return nullptr;
        }
        for (Unit* unit : first_player->unit_list->unit_list) {
            if (unit->server_id - 21 == idx) {
                return unit;
            }
        }

#ifndef A2CLIENT
        // A2SERVER_PATCH deviation: examine every unit.
        for (Unit* unit : g_Director->server_units->unit_list) {
            if (unit->server_id - 21 == idx) {
                return unit;
            }
        }
#else
        // Retail loop (59d730-59d777): units without a name are not compared, and a named unit
        // that does not match advances the cursor twice, so the unit after it is never examined.
        for (auto pos = g_Director->server_units->unit_list.begin(); pos != g_Director->server_units->unit_list.end();) {
            Unit* unit = *pos++;
            if (!unit->name.empty()) {
                if (unit->server_id - 21 == idx) {
                    return unit;
                }
                ++pos;
            }
        }
#endif
    }
    return nullptr;
}

// 59d3c0 (client: 56c270)
Unit* MapLoader::GetScenarioScriptUnit(std::unordered_map<int32_t, Unit*>& umap, uint32_t idx) {
    Unit* result = nullptr;
    if (idx < 10001) {
        result = umap[idx];
    } else if (idx < 11001) {
        result = this->GetScenarioScriptHero(idx - 10001);
    } else {
        static const char* PCUnitNames[] = { "Danath", "Reniesta", "Fergard", "Naira", "Treyrak", "Brian", "Glaen", "Woman" }; //63d5d8
        uint32_t pc_idx = idx - 11001;
        if (pc_idx < 8) {
            result = MapLoader::GetScenarioScriptPCUnit(PCUnitNames[pc_idx]);
        }
    }
    if (!result) {
        std::string msg;
        if (idx < 10001) {
            msg = StrFormat("Can\'t resolve unit %d.", idx);
        } else {
            msg = StrFormat("Can\'t resolve hero %d.", idx);
        }

        LogWarning(msg);
    }
    return result;
}

// 59d808 (client: 56c6b8)
Group* MapLoader::GetScenarioScriptGroup(std::unordered_map<int32_t, Group*>& gmap, uint32_t idx) {
    Group* g = gmap[idx];
    if (!g) {
        std::string msg;
        msg = StrFormat("Can\'t resolve group %d.", idx);
        LogWarning(msg);
    }
    return g;
}

// 59d77f (client: 56c62f)
Player* MapLoader::GetScenarioScriptPlayer(std::unordered_map<int32_t, Player*>& pmap, uint32_t idx) {
    Player* p = pmap[idx];
    if (!p) {
        std::string msg;
        msg = StrFormat("Can\'t resolve player %d.", idx);
        LogWarning(msg);
    }
    return p;
}

// 59d891 (client: 56c741)
void MapLoader::LoadTriggers(MapAlm* alm, int flag) {
    std::unordered_map<int32_t, Unit*> units_map;
    std::unordered_map<int32_t, Group*> groups_map;
    std::unordered_map<int32_t, Player*> players_map;
    std::unordered_map<int32_t, Building*> buildings_map;

    // Build buildings map
    auto building_iter = this->srv_stru->building_list->begin();
    while (building_iter != this->srv_stru->building_list->end()) {
        Building* building = *building_iter++;
        buildings_map[building->TokenID] = building;
    }
    
    // Build units maps from two lists
    if (g_Director->server_units) {
        const auto& unit_list = g_Director->server_units->unit_list;
        auto unit_iter = unit_list.begin();
        while (unit_iter != unit_list.end()) {
            Unit* unit = *unit_iter++;
            units_map[unit->TokenID] = unit;
        }
    }
    if (this->srv_stru->units_list) {
        const auto& unit_list = this->srv_stru->units_list->unit_list;
        auto unit_iter = unit_list.begin();
        while (unit_iter != unit_list.end()) {
            Unit* unit = *unit_iter++;
            units_map[unit->TokenID] = unit;
        }
    }

    // Build players and groups maps
    auto player_iter = g_Director->players->list.begin();
    while (player_iter != g_Director->players->list.end()) {
        Player* player = *player_iter++;
        players_map[player->token_id] = player;
        
        // Iterate player's groups
        if (player->group_list != nullptr) {
            const auto& group_list = player->group_list->groups;
            auto group_iter = group_list.begin();
            while (group_iter != group_list.end()) {
                Group* group = *group_iter++;
                groups_map[group->group_id] = group;
                
                if (flag != 0 && (g_Director->server->multiplayer == 0 || g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN)) {
                    if (player->player_id == 1) {
                        if (g_Director->server->multiplayer == 0) {
                            g_Director->world->ProcessAnimateDeadGroup(group);
                        }
                    } else {
                        g_Director->world->PlaceRespawnedGroup(group, 0);
                    }
                }
            }
        }
        
        // Add player's units to units_map
        if (player->unit_list != nullptr) {
            const auto& unit_list = player->unit_list->unit_list;
            auto unit_iter = unit_list.begin();
            while (unit_iter != unit_list.end()) {
                Unit* unit = *unit_iter++;
                units_map[unit->TokenID] = unit;
            }
        }
    }

    // Count actions with TypeID < 0x10002
    int32_t instance_count = 0;
    auto instance_iter = alm->logic_instances.begin();
    while (instance_iter != alm->logic_instances.end()) {
        MapLogicData* inst = *instance_iter++;
        if (inst->type_id < 0x10002) {
            instance_count++;
        }
    }

    std::unordered_map<int32_t, int32_t> instance_idx_map;
    g_Director->world->trigger_actions->resize(instance_count);

    instance_iter = alm->logic_instances.begin();
    int action_idx = 0;
    while (instance_iter != alm->logic_instances.end()) {
        MapLogicData* action_data = *instance_iter++;

        if (action_data->type_id < script_action_op::drop_location) {
            // The retail release build indexed the array for every instance
            // (including type_id >= 0x10002) and silently read out of bounds
            // once all slots were consumed; take the reference only for the
            // instances that actually use it.
            TriggerAction& action = (*g_Director->world->trigger_actions)[action_idx];
            int has_unit = 0;
            int has_group = 0;
            int has_player = 0;
            int valid = 1;
            int data_idx = 0;

            for (int arg_idx = 0; arg_idx < 10; arg_idx = arg_idx + 1) {
                const uint32_t arg_type = action_data->argument_types[arg_idx];
                uint32_t& arg_value = action_data->argument_values[arg_idx];

                action.ref_kind[arg_idx] = static_cast<uint8_t>(arg_type);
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
                            } else if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && action.player->player_id == 1) {
                                action.dynamic_player_self = 1;
                            }
                        } else {
                            action.multi = this->GetScenarioScriptPlayer(players_map, arg_value);
                            if (action.multi == nullptr) {
                                valid = 0;
                            } else if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && static_cast<Player*>(action.multi)->player_id == 1) {
                                action.dynamic_multi_player_self = 1;
                            }
                        }
                        has_player = 1;
                        break;
                        
                    case 4: // Unit
                        if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && ScenarioIsCampaignHeroUnitId(arg_value)) {
                            if (!has_unit) {
                                action.dynamic_unit_slot = static_cast<uint8_t>(arg_value - 10000);
                            } else {
                                action.dynamic_multi_unit_slot = static_cast<uint8_t>(arg_value - 10000);
                            }
                        } else if (!has_unit) {
                            action.unit = this->GetScenarioScriptUnit(units_map, arg_value);
                            if (action.unit == nullptr) {
                                valid = 0;
                            } else if (action.unit->group != nullptr) {
                                action.unit->group->order_state->active = 1;
                            }
                        } else {
                            action.multi = this->GetScenarioScriptUnit(units_map, arg_value);
                            if (action.multi == nullptr) {
                                valid = 0;
                            } else if (static_cast<Unit*>(action.multi)->group != nullptr) {
                                static_cast<Unit*>(action.multi)->group->order_state->active = 1;
                            }
                        }

                        has_unit = 1;
                        break;
                        
                    case 8: // Item
                        action.item_id = static_cast<uint16_t>(arg_value + ItemId::SCRIPT_ITEM_OFFSET);
                        if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
                            g_Director->campaign.mission_quest_item_ids.insert(action.item_id);
                        }
                        break;
                        
                    case 9: // Building
                        action.building = buildings_map[arg_value];
                        if (action.building == nullptr) {
                            std::string msg;
                            msg = StrFormat("Can't resolve building %d.", arg_value);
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
                action = TriggerAction();
                std::string message;
                message = StrFormat("Failed to create instant %d %s",action_data->index, action_data->name);
                LogMessage(message);
            }
        } else if (action_data->type_id == script_action_op::drop_location) {
            const uint16_t val = (action_data->argument_values[0] & 0xFF) | ((action_data->argument_values[1] & 0xFF) << 8);
            this->drop_locations.push_back(val);
        }
    }

    std::unordered_map<int32_t, int32_t> check_idx_map;
    auto check_iter = alm->logic_checks.begin();
    int32_t check_idx = 0;

    while (check_iter != alm->logic_checks.end()) {
        auto* check_data = *check_iter++;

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
                            } else if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && check.player->player_id == 1) {
                                check.dynamic_player_self = 1;
                            }
                        } else {
                            check.multi = this->GetScenarioScriptPlayer(players_map, arg_value);
                            if (check.multi == nullptr) {
                                valid = false;
                            } else if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && static_cast<Player*>(check.multi)->player_id == 1) {
                                check.dynamic_multi_player_self = 1;
                            }
                        }
                        has_player = 1;
                        break;
                        
                    case 4: // Unit
                        if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN && ScenarioIsCampaignHeroUnitId(arg_value)) {
                            if (!has_unit) {
                                check.dynamic_unit_slot = static_cast<uint8_t>(arg_value - 10000);
                            } else {
                                check.dynamic_multi_unit_slot = static_cast<uint8_t>(arg_value - 10000);
                            }
                        } else if (!has_unit) {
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
                        if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
                            g_Director->campaign.mission_quest_item_ids.insert(check.item_id);
                        }
                        break;

                    case 9: // Building
                        check.building = buildings_map[arg_value];
                        if (check.building == nullptr) {
                            std::string msg;
                            msg = StrFormat("Can't resolve building %d.", arg_value);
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
                    check.ref_page[arg_idx] = static_cast<uint8_t>(arg_value / 100);
                    check.ref_index[arg_idx] = static_cast<uint8_t>(arg_value % 100);
                    check.ref_count++;
                }
            }

            if (valid) {
                g_Director->world->trigger_checks->push_back(check);
                check_idx++;
            } else {
                check_idx_map[check_data->index] = 0;
                std::string msg;
                msg = StrFormat("Failed to create check %d %s", check_data->index, check_data->name);
                LogMessage(msg);
            }
        } else {
            if (check.type == trigger_check_op::constant_value) {
                g_Director->world->trigger_variables[check_idx] = check_data->argument_values[0];
                check_idx++;
            }
        }
    }

    for (int trig_idx = 0; trig_idx < IntSize(alm->map_logic_triggers); ++trig_idx) {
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

                auto check_iter = g_Director->world->trigger_checks->begin();
                while (check_iter != g_Director->world->trigger_checks->end()) {
                    TriggerCheck& trigger_check = *check_iter++;
                    if (trigger_check.id == check1_id) {
                        trigger_check.counter++;
                    }
                    if (trigger_check.id == check2_id) {
                        trigger_check.counter++;
                    }
                }

                trigger.checks->push_back(check);
            }
        }
        for (int action_idx = 0; action_idx < 4; action_idx = action_idx + 1) {
            if (trigger_data->instance_ids[action_idx] != 0) {
                if (5000 < trigger_data->instance_ids[action_idx]) {
                    std::string msg;
                    msg = StrFormat("Reference to suspicsious instant (%d) from pattern %d.", trigger_data->instance_ids[action_idx], trig_idx);
                    LogMessage(msg);
                }
                auto instance_id = instance_idx_map[trigger_data->instance_ids[action_idx]];
                trigger.actions->push_back(instance_id);
            }
        }
        trigger.trigger_id = trig_idx;

        g_Director->world->triggers->push_back(trigger);
    }
}

// 59f1be (client: 56e06e)
void MapLoader::LoadSacks(MapAlm* alm) {
    // Build lookup maps
    std::unordered_map<int32_t, Building*> buildings_map;
    std::unordered_map<int32_t, Unit*> units_map;
    
    // Build units map
    auto unit_iter = g_Director->server_units->unit_list.begin();
    while (unit_iter != g_Director->server_units->unit_list.end()) {
        Unit* unit = *unit_iter++;
        units_map[unit->TokenID] = unit;
    }
    if (this->srv_stru->units_list) {
        const auto& unit_list = this->srv_stru->units_list->unit_list;
        auto unit_iter = unit_list.begin();
        while (unit_iter != unit_list.end()) {
            Unit* unit = *unit_iter++;
            units_map[unit->TokenID] = unit;
        }
    }
    
    // Build buildings map
    auto building_iter = this->srv_stru->building_list->begin();
    while (building_iter != this->srv_stru->building_list->end()) {
        Building* building = *building_iter++;
        buildings_map[building->TokenID] = building;
    }

    // Process effects (MapEffectData array)
    for (MapEffectData* effect_data : alm->effects) {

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
            g_Director->map->ApplyTerrainMod(yx, data);
        }

        // Process spellbook entries for units
        if (effect_data->sack == nullptr && (effect_data->values[0] & MapEffectData::KIND_UNIT_SPELLBOOK)) {
            Unit* unit = units_map[effect_data->values[1]];
            if (unit == nullptr) {
                std::string msg;
                msg = StrFormat("Can't resolve unit %d for spellbook.", effect_data->values[1]);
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
                std::string msg;
                msg = StrFormat("Can't resolve building %d for building - caster", effect_data->values[1]);
                LogMessage(msg);
                continue;
            }

            VirtualCaster* vcaster = new VirtualCaster();
            *vcaster->position = *building->position;
            vcaster->range = static_cast<uint8_t>(effect_data->effect_id);
            vcaster->properties[0] = static_cast<uint8_t>(effect_data->type_id);
            vcaster->properties[1] = static_cast<uint8_t>(effect_data->spell_strength);
            vcaster->properties[2] = static_cast<uint8_t>(effect_data->trap_x);
            vcaster->properties[3] = static_cast<uint8_t>(effect_data->trap_y);
            vcaster->pOwner = building->pOwner;

            this->srv_stru->virtual_casters_list.push_back(vcaster);
        }
    }
    
    // Process sacks
    for (MapSackData* sack_data : alm->sacks) {
        
        Inventory* inventory = nullptr;
        Unit* unit = nullptr;
        
        // Create inventory or resolve unit
        if (sack_data->unit_id == 0) {
            inventory = new Inventory();
        } else {
            unit = units_map[sack_data->unit_id];
            if (unit == nullptr) {
                LogWarning(StrFormat("Can't resolve unit %u for sack.", sack_data->unit_id));
                continue;
            }
        }
        
        // Process items
        for (int32_t item_idx = 0; item_idx < IntSize(sack_data->item_ids); item_idx++) {
            uint16_t item_id = static_cast<uint16_t>(sack_data->item_ids[item_idx]);
            Item* item = GetGameDataRes().CreateItemById(item_id);
            
            if (item != nullptr) {
                // Get effect data ID for this item
                int32_t effect_id = sack_data->item_effect_ids[item_idx];
                if (effect_id != 0) {
                    MapEffectData* effect_data = alm->effects[effect_id - 1];

                    if (effect_data->trap_x != 0 || effect_data->trap_y != 0 || effect_data->sack == nullptr) {
                        delete item;
                        continue;
                    }
                    
                    // Add primary effect
                    if (effect_data->values[0] != 0) {
                        Effect* effect = new Effect();
                        effect->effect_id = effect_data->values[0] + (modifier::damagefire - 1);
                        effect->damage_min = effect_data->values[1];
                        effect->damage_spread = effect_data->values[2];
                        item->_effects.push_back(effect);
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
                        item->_effects.push_back(effect);
                        item->CalcValue();
                    }
                    
                    // Add modifier effects
                    for (int32_t i = 0; i < IntSize(effect_data->modifiers_data); i++) {
                        MapEffectModifier* mod = &effect_data->modifiers_data[i];
                        Effect* effect = new Effect();
                        
                        if (mod->x == modifier::castspell) {
                            effect->effect_id = modifier::damagebonus;
                        } else {
                            effect->effect_id = mod->x;
                        }
                        
                        effect->spell_or_damage = mod->y;
                        effect->spell_value = mod->flags;
                        item->_effects.push_back(effect);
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
            TokenPos pos(sack_data->x >> 8, sack_data->y >> 8, g_Director->map);
            this->srv_stru->sack_list->DumpInventoryAt(&pos, inventory, sack_data->gold, 0);
        }
    }
}

#ifdef A2TANGAR_HAT
void Server::SendServerItemDefs(Player* player) {
    if (this->multiplayer == 0 || player == nullptr) {
        return;
    }

    constexpr uint32_t kHeaderSize = 7;
    static_assert(offsetof(ItemNamePktEntry, data) == kHeaderSize, "ItemNamePktEntry header size mismatch");

    PacketData& pkt = g_Director->packets.packet_data;
    pkt.id = SERVER_ITEM_DEFS;
    pkt.to_player_id = player->player_id;

    uint8_t* buf = pkt.data;
    uint32_t pos = sizeof(uint16_t);
    uint16_t entry_count = 0;

    int32_t count = IntSize(GetGameDataRes().magic_items);
    for (int32_t i = 1; i < count; i++) {
        MagicItem& magic_item = GetGameDataRes().magic_items[i];
        if (StrFind(magic_item.name, "Potion") != 0) {
            continue;
        }

        std::list<Effect*> effects;
        if (!magic_item.effect.empty()) {
            ParseEffectString(magic_item.effect, &effects);
        }

        int32_t worth = magic_item.Values().empty() ? 0 : magic_item.Values()[0].shape;
        uint16_t item_id = ItemId::MakeMagic(static_cast<uint8_t>(i), item_slot::magic_item, 0);

        // Worst-case size: 7B header + 5B price + 2B delimiter + 4B per effect.
        uint32_t max_entry_bytes = kHeaderSize + 5 + 2 + static_cast<uint32_t>(effects.size()) * 4;
        if (pos + max_entry_bytes > sizeof(pkt.data)) {
            for (Effect* e : effects) {
                delete e;
            }
            break;
        }

        ItemNamePktEntry* entry = reinterpret_cast<ItemNamePktEntry*>(buf + pos);
        entry->id = item_id;
        entry->gap_2[0] = 0;
        entry->gap_2[1] = 0;
        entry->flags = (worth == -1) ? ItemWireFlags::FLAG_USABLE : ItemWireFlags::FLAG_ALL_CLASSES;
        entry->mods_count = 0;
        entry->data_len = 0;

        uint8_t* dst = entry->data;
        auto append_u32 = [&](uint8_t attr_id, int32_t val) {
            *dst++ = attr_id;
            memcpy(dst, &val, sizeof(val));
            dst += sizeof(val);
            entry->mods_count += 1;
            entry->data_len += 5;
        };
        auto append_u8 = [&](uint8_t attr_id, uint8_t val) {
            *dst++ = attr_id;
            *dst++ = val;
            entry->mods_count += 1;
            entry->data_len += 2;
        };

        if (worth == -1) {
            append_u32(modifier::price, 0);
        } else {
            append_u32(modifier::price, worth);

            bool wrote_delim = false;
            for (Effect* e : effects) {
                if (e->effect_id == modifier::price) {
                    continue;
                }
                if (!wrote_delim) {
                    append_u8(modifier::wire_effects_delimiter, 0);
                    wrote_delim = true;
                }
                append_u8(e->effect_id, e->damage_min);
                if (e->effect_id == modifier::castspell) {
                    entry->flags |= ItemWireFlags::FLAG_CAST_SPELL;
                    append_u8(modifier::wire_castspell_power, static_cast<uint8_t>(e->spell_value));
                } else if (modifier::damagefire <= e->effect_id && e->effect_id <= modifier::damageastral) {
                    append_u8(e->effect_id, e->damage_spread);
                }
            }
        }

        for (Effect* e : effects) {
            delete e;
        }

        pos += kHeaderSize + entry->data_len;
        entry_count++;
    }

    memcpy(buf, &entry_count, sizeof(entry_count));
    pkt.count = pos;
    g_Director->net_main.QueuePacketSend(&pkt);
}

void Server::SendPlayerProgress(Player* player) {
    if (this->multiplayer == 0 || player == nullptr) {
        return;
    }

    uint8_t completed_circles = 0;
    uint8_t ascended = 0;
    uint64_t collected_treasures = 0;
    if (PlayerInfo* pi = PI_Get(player)) {
        completed_circles = pi->CompletedCircles;
        ascended = pi->Ascended;
        collected_treasures = pi->CollectedTreasures;
    }

    PacketData& pkt = g_Director->packets.packet_data;
    pkt.id = SERVER_PLAYER_PROGRESS;
    pkt.to_player_id = player->player_id;
    pkt.data[0] = completed_circles;
    pkt.data[1] = ascended;
    uint32_t lo = static_cast<uint32_t>(collected_treasures & 0xFFFFFFFFULL);
    uint32_t hi = static_cast<uint32_t>(collected_treasures >> 32);
    memcpy(pkt.data + 2, &lo, 4);
    memcpy(pkt.data + 6, &hi, 4);
    pkt.count = 10;
    g_Director->net_main.QueuePacketSend(&pkt);
}
#endif

// Called when a player enters a map; streams the current game state to them.
// 4ff937 (client: 4faab6) - Mission join: send full world state to connecting player
void Server::SendWorldState(Player* player, int32_t enter_world) {
    // Send existing players' PacketJoin data to the new player.
    g_Director->net_main.SendExistingPlayers(player);

    // Reconnect check?
    #ifndef A2CLIENT
    const bool check = false; // WAT: Patch seems to try to check player flags against GMF_CMD_CHAT, but it uses `JMP` and skips the block unconditionally.
    #else
    const bool check = (player->hat_player_id == 0xF6D04773 && player->flags == 4);
    #endif
    if (check) {
        std::string player_nick(player->name);

        int pipe_pos = StrFind(player_nick, '|');
        if (pipe_pos != -1) {
            player_nick = StrMid(player_nick, pipe_pos + 1);
        }

        Player* found_player = g_Director->players->FindByName(player_nick);
        if (found_player != nullptr && g_Director->server_units != nullptr) {
            // Transfer any unit from the original player to the re-connecting player.
            auto node = g_Director->server_units->unit_list.begin();
            while (node != g_Director->server_units->unit_list.end()) {
                Unit* unit = *node++;
                if (unit != nullptr && unit->pOwner == found_player) {
                    this->object_lists->TransferUnitOwnership(unit, player);
                }
            }
        }
    }

    // Arena mode: run the arena entry handler for this player.
    if (g_Director->server_config.gameType == GAME_TYPE_ARENA) {
        this->HandleArenaPlayer(player);
    }

    // Broadcast a PacketJoin for the new player to all existing players.
    {
        std::string join_map = (this->IsCampaignMode() && this->map_loader.is_scenario != 0)
            ? ("Scenario\\" + this->current_map_name)
            : this->current_map_name;
        PacketJoin* pkt = new PacketJoin(join_map);
        pkt->id = START_GAME;
        // Original sent Server::map_code (ignored by the client); pass server_id instead.
        pkt->__as_dword = (this->multiplayer != 0) ? g_Director->server_config.server_id : 0;
        pkt->to_player_id = player->player_id;
        g_Director->net_main.QueuePacketSend(pkt);
        delete pkt;
    }

#ifdef A2TANGAR_HAT
    this->SendServerItemDefs(player);
    this->SendPlayerProgress(player);
#endif
    if (this->IsCampaignMode()) {
        this->TouchCampaignPlayerActivity(player->player_id);
        Player* cur_main = this->GetCampaignMainPlayer();
        if (cur_main == nullptr || cur_main == player) {
            this->SetCampaignMainPlayer(player, nullptr);
        } else {
            g_Director->net_main.SendScenarioState(player);
        }
    }

    // Require the player to have a main unit.
    if (player->main_unit == nullptr) {
        LogMessage("Client " + player->name + " tries to enter mission without Hero. Return");
        g_Director->net_main.AnnouncePlayerName("You can't enter mission without Hero", player);
        return;
    }

    // Reset the rejoining flag.
    player->mission_result = mission_result::in_progress;

    // Early-out for some game types.
    if (this->multiplayer != 0 && enter_world != 0) {
        if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE ||
            g_Director->server_config.gameType == GAME_TYPE_ARENA ||
            g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
            // Diplomacy and vision-mask setup with the "Self" map player.

            Player* self_player = g_Director->players->FindByName("Self");
            if (self_player != nullptr) {
                uint16_t self_id = self_player->player_id;
                uint16_t player_id = player->player_id;

                // Copy Self's diplomacy row and column into the joining player's slot (slots 2..15).
                for (int32_t slot = 2; slot <= 15; ++slot) {
#ifndef A2CLIENT
                    // adm_dip hook (4FFD77): a GM with the AI-ally flag joins
                    // allied with every AI slot (retail copy skipped for it)
                    if ((player->flags & GMF_AI_ALLY) == GMF_AI_ALLY) {
                        g_Director->world->diplomacy.diplomacy[player->player_id][slot] = 2;
                        g_Director->world->diplomacy.diplomacy[slot][player->player_id] = 2;
                        continue;
                    }
#endif
                    g_Director->world->diplomacy.diplomacy[slot][player_id] = g_Director->world->diplomacy.diplomacy[slot][self_id];
                    g_Director->world->diplomacy.diplomacy[player_id][slot] = g_Director->world->diplomacy.diplomacy[self_id][slot];
                }
                // Mark Self as allied with the new player.
                g_Director->world->diplomacy.diplomacy[self_id][player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);

                // Walk all non-AI players and update alliance / vision masks.
                for (Player* p : g_Director->players->list) {
                    auto p_id = p->player_id;
                    if (p->is_ai != 0 || p_id == player_id) {
                        continue;
                    }

                    // Co-op: clear mutual alliance bytes before applying any defaults.
                    if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
                        g_Director->world->diplomacy.diplomacy[p_id][player_id] = 0;
                        g_Director->world->diplomacy.diplomacy[player_id][p_id] = 0;
                    } else if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
                        g_Director->world->diplomacy.diplomacy[p_id][player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        g_Director->world->diplomacy.diplomacy[player_id][p_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                    }

                    // new_player_diplomacy hook (4FFEA6): apply the per-player
                    // default diplomacy (both directions) and the GM players-ally
                    // override, then sync vision_sharing_mask with DIPLO_VISION_SHARE.
                    if (g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN) {
                        settings::PlayerSettings* ps = settings::Find(player->name.c_str());
                        if (ps != nullptr && ps->default_diplomacy != 0) {
                            g_Director->world->diplomacy.diplomacy[player->player_id][p_id] = ps->default_diplomacy;
                        }
                        settings::PlayerSettings* ps2 = settings::Find(p->name.c_str());
                        if (ps2 != nullptr && ps2->default_diplomacy != 0) {
                            g_Director->world->diplomacy.diplomacy[p_id][player->player_id] = ps2->default_diplomacy;
                        }
                        auto gm_ally = [](Player* pl) { return (pl->flags & GMF_ANY) == GMF_ANY && (pl->flags & GMF_PLAYERS_ALLY) == GMF_PLAYERS_ALLY; };
                        if (gm_ally(player) || gm_ally(p)) {
                            g_Director->world->diplomacy.diplomacy[player->player_id][p_id] = (g_Director->world->diplomacy.diplomacy[player->player_id][p_id] & ~DIPLO_WAR) | DIPLO_ALLIANCE;
                            g_Director->world->diplomacy.diplomacy[p_id][player->player_id] = (g_Director->world->diplomacy.diplomacy[p_id][player->player_id] & ~DIPLO_WAR) | DIPLO_ALLIANCE;
                        }
                    }

                    if (g_Director->world->diplomacy.diplomacy[player_id][p_id] & DIPLO_VISION_SHARE) {
                        player->vision_sharing_mask |= p->vision_sharing_id;
                    } else {
                        player->vision_sharing_mask &= ~p->vision_sharing_id;
                    }
                    if (g_Director->world->diplomacy.diplomacy[p_id][player_id] & DIPLO_VISION_SHARE) {
                        p->vision_sharing_mask |= player->vision_sharing_id;
                    } else {
                        p->vision_sharing_mask &= ~player->vision_sharing_id;
                    }
                }
            }
        }
    }

    // Softcore (GAME_TYPE_TEAMPLAY) team-alliance setup.
    if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
        Player* red  = g_Director->players->FindByName("Red");
        Player* blue = g_Director->players->FindByName("Blue");

        if (red != nullptr && blue != nullptr) {
            uint16_t red_id = red->player_id;
            uint16_t blue_id = blue->player_id;
            uint16_t my_id = player->player_id;

            if (player->team == 0) {
                // Allied with Red (0x12), hostile to Blue (1).
                g_Director->world->diplomacy.diplomacy[red_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_Director->world->diplomacy.diplomacy[my_id][red_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_Director->world->diplomacy.diplomacy[blue_id][my_id] = DIPLO_WAR;
                g_Director->world->diplomacy.diplomacy[my_id][blue_id] = DIPLO_WAR;

                // Share vision with Red, clear from Blue.
                player->vision_sharing_mask |= red->vision_sharing_id;
                red->vision_sharing_mask |= player->vision_sharing_id;
                player->vision_sharing_mask &= ~blue->vision_sharing_id;
                blue->vision_sharing_mask &= ~player->vision_sharing_id;
            } else {
                // Allied with Blue (0x12), hostile to Red (1).
                g_Director->world->diplomacy.diplomacy[blue_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_Director->world->diplomacy.diplomacy[my_id][blue_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                g_Director->world->diplomacy.diplomacy[red_id][my_id] = DIPLO_WAR;
                g_Director->world->diplomacy.diplomacy[my_id][red_id] = DIPLO_WAR;

                // Share vision with Blue, clear from Red.
                player->vision_sharing_mask |= blue->vision_sharing_id;
                blue->vision_sharing_mask |= player->vision_sharing_id;

                player->vision_sharing_mask &= ~red->vision_sharing_id;
                red->vision_sharing_mask &= ~player->vision_sharing_id;
            }
        }
    }

    // Send updated terrain/diplomacy state to every non-AI player.
    for (Player* p : g_Director->players->list) {
        if (p != nullptr && p->is_ai == 0) {
            g_Director->net_main.SendVisibilityState(p);
        }
    }

    // If `enter_world` is set and player->is_in_world is not yet set, put the unit on the map (EnsurePlayerGroup).
    if (enter_world != 0 && player->is_in_world == 0) {
        this->EnsurePlayerGroup(player);
    }

    // Mark the player as fully active and refresh world / map state.
    player->is_in_world = 1;
    player->is_active = 1;
    if (this->IsCampaignMode() && g_Director->campaign.in_mission && enter_world != 0) {
        this->SpawnCampaignMercenariesForPlayer(player, false);
    }
    g_Director->world->IncrementJoinedCount(); // increment some counter (number of joined players?).
    g_Director->map->scan_presence_grid.RebuildPresenceGrid();  // refresh scan grid

    // Clear vision mask bits for this player across every unit list.
    // Three separate lists are processed:
    //   a) The global pending unit list (g_ServerUnits).
    //   b) object_lists->sack_list --- clears Token::sent_to_mask word bits (ClearSentToMask).
    //   c) srv_stru1->units_list.
    // Then for each player in g_PlayersList, also clear their per-player unit list.
    g_Director->server_units->ClearSentToMask(player);

    this->object_lists->sack_list->ClearSentToMask(player);
    this->object_lists->units_list->ClearSentToMask(player);

    // Per-player unit lists.
    for (auto node = g_Director->players->list.begin(); node != g_Director->players->list.end();) {
        Player* p = *node++;
        if (p != nullptr) {
            p->unit_list->ClearSentToMask(player);
        }
    }

    // Send player's main unit's position.
    if (player->main_unit) {
        Packet2Dwords& inf = g_Director->packets.packet_2dwords;
        inf.id = VIEW_POSITION;
        inf.to_player_id = player->player_id;
        inf.param1 = player->main_unit->position->GetX() & 0xFF;
        inf.param2 = player->main_unit->position->GetY() & 0xFF;

        g_Director->net_main.QueuePacketSend(&inf);

        // Send all data for the main unit.
        g_Director->net_main.SendUnitUpdate(player->main_unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    }

    // Stream remaining server state to the joining player.
    g_Director->net_main.SendPendingUnits(player);          // send units from g_ServerUnits
    g_Director->net_main.SendServerState(player);          // send server state
    g_Director->net_main.SendKillStats(0, player);       // send kill stats
    g_Director->net_main.SendUnitVisibility(player->main_unit, 0, nullptr); // hero visibility packet

    // Send any active area effects to the player.
    if (this->object_lists->effects_list != nullptr) {
        std::list<SpellEffect*>& effect_list = this->object_lists->effects_list->list;
        for (SpellEffect* effect : effect_list) {
            if (effect == nullptr) {
                continue;
            }

            // Check runtime class: is this an AreaEffect?
            if (dynamic_cast<const AreaEffect*>(effect) == nullptr) {
                continue;
            }
            AreaEffect* ae = reinterpret_cast<AreaEffect*>(effect);
            if (ae->zone_active != 0) {
                g_Director->net_main.SendAreaEffect(ae, 1);
            }
        }
    }

    if (g_Director->server->multiplayer != 0) {
        g_Director->net_main.SendPlayerQuests(&g_Director->quest_map, player, 0);
    }

    // Encode and send the full map-terrain packet to the player.
    {
        // Set up terrain packet header.
        PacketTerrain& pkt = g_Director->packets.packet_terrain;
        pkt.id = TERRAIN_DATA;
        pkt.to_player_id = player->player_id;

        std::vector<uint16_t> encode_list;
        g_Director->map->EncodeTerrain(&encode_list);

        int32_t count = IntSize(encode_list);
        uint16_t* src_ptr = encode_list.data();
        std::memcpy(&pkt.buf, src_ptr, count * 2);
        pkt.count = count;

        g_Director->net_main.QueuePacketSend(&pkt);
    }

    // Finalise the player's session state.
    player->AddMoney(0, 1);                // notify mission entry
    g_Director->net_main.SendBarePacket(MISSION_ENTERED, player); // send "mission entered" event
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
            auto node = g_Director->players->list.begin();
            while (node != g_Director->players->list.end()) {
                Player* candidate = *node++;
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

    PacketJoin& packet = g_Director->packets.packet_join;
    auto node = g_Director->players->list.begin();
    while (node != g_Director->players->list.end()) {
        Player* target = *node++;
        if (target != nullptr) {
            if (target->is_ai == 0 && target->is_logged_in != 0) {
                bool should_send = true;
                if (target != player) {
                    #ifndef A2CLIENT
                    const bool condition = (player->flags & GMF_INVISIBLE) == GMF_INVISIBLE;
                    #else
                    const bool condition = player->hat_player_id == 0xF6D04773 && player->flags == 4;
                    #endif

                    if (condition) {
                        should_send = false;
                    }
                }

                if (should_send) {
                    std::strcpy(packet.name, player->name.c_str());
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

                    g_Director->net_main.QueuePacketSend(&packet);

                    int msg_type = (phased_in != 0) ? 3 : 4;
                    g_Director->net_main.SendTeamNotify(msg_type, player->player_id, target);
                }
            }
        }
    }

#ifndef A2CLIENT
    // imp_LogIP hook (4FF783): include the client address in the join log
    NetClientPeer* join_client = g_Director->net_main.GetClientByPlayerID(player->player_id);
    LogMessage("Player " + player->name + " has joined the game (from: "
               + std::string(join_client != nullptr ? (const char*)join_client->buf : "n/a") + ")");
#else
    LogMessage("Player " + player->name + " has joined the game");
#endif

    player->AddMoney(0, 1);

    if (this->has_world_state != 0) {
        g_Director->net_main.SendBarePacket(ENTER_BUILDING, player);
    }

    g_Director->net_main.SendTickPacket(nullptr);
    if (this->send_full_state != 0) {
        g_Director->net_main.SendAllData();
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
                       std::string name,          // player display name (in/out)
                       std::string login,         // player login credential
                       void* Block,           // raw network packet (heap-allocated, ownership transferred here)
                       int32_t block_size,
                       int32_t team_id) {
    Player* player = nullptr;

    #ifndef A2CLIENT
    const int max_players = g_Director->server_config.max_players;
    #else
    const int max_players = 16;
    #endif

    // 1. Server full?
    if (g_Director->players->CountHumanPlayers() >= max_players) {
        LogMessage("Player " + name + " login " + login + " has been rejected (Server full)");

        // Original also checks `if (player != 0) {delete player}`, but player is always null at this point, so we skip that.

        if (Block != nullptr) {
            free(Block);
        }
        return 1;
    }

    // 2. Team play already started?
    if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY && g_Director->players->AreTeamsStarted()) {
        LogMessage("Player " + name + " login " + login + " has been rejected (Team play already started)");
        if (Block != nullptr) {
            free(Block);
        }
        return 8;
    }

    // 3. Shutdown initiated?
    if (g_Director->shutdown_in < 0x7FFFFFFF || this->game_started != 0) {
        LogMessage("Player " + name + " login " + login + " has been rejected (Shutdown initiated)");
        if (Block != nullptr) {
            free(Block);
        }
        return 9;
    }

    // 4. Duplicate name check
    for (auto node = g_Director->players->list.begin(); node != g_Director->players->list.end();) {
        Player* existing = *node++;

        if (existing && std::strcmp(name.c_str(), existing->name.c_str()) == 0) {
            LogMessage("Player " + name + " login " + login + " has been rejected (Duplicated name)");
            if (Block != nullptr) {
                free(Block);
            }
            return 2;
        }
    }

    // 5. Split nickname and clan.
    std::string nickname(name);
    std::string clan;

    int pipe_pos = StrFind(nickname, '|');
    if (pipe_pos != -1) {
        clan = StrMid(nickname, pipe_pos + 1);
        nickname = StrLeft(nickname, pipe_pos);
    }

    // 6. Banned name check
    for (int i = 0; i < IntSize(g_Director->server_config.banned_names); ++i) {
        if (std::strcmp(nickname.c_str(), g_Director->server_config.banned_names[i].c_str()) == 0) {
            LogMessage("Player " + name + " login " + login + " has been rejected (Banned name)");
            if (Block != nullptr) {
                free(Block);
            }
            return 3;
        }
    }

    // 7. Name starts with space -> banned
    if (nickname[0] == ' ') {
        LogMessage("Player " + name + " login " + login + " has been rejected (Banned name)");
        if (Block != nullptr) {
            free(Block);
        }
        return 3;
    }

    // --- 8. Name too short ---
    if (IntSize(nickname) <= 2) {
        LogMessage("Player " + name + " login " + login + " has been rejected (varName too short)");
        if (Block != nullptr) {
            free(Block);
        }
        return 4;
    }

    player = new Player();

    Human* unit = nullptr;
    bool created_new_char = false;

    // Process network packet.
    // TODO: create the Block struct as a real struct.
    if (Block == nullptr || block_size < 4) {
        free(Block);
        Block = nullptr;
        unit = nullptr;
    } else if (*reinterpret_cast<uint32_t*>(Block) != 0xFFDDAA11u) {
        // Normal packet path
        unit = this->LoadCharacter(Block, block_size, player);
        Block = nullptr;
    } else if (block_size < 20) {
        free(Block);
        Block = nullptr;
        unit = nullptr;
    } else {
        // Magic packet 0xFFDDAA11
        uint8_t* pkt = reinterpret_cast<uint8_t*>(Block);
#ifdef A2TANGAR_HAT
        // name must be set before CreatePlayerCharacter()
        // to check ! _ @ modes (start weapon choice)
        player->name = name;
#endif
        unit = this->CreatePlayerCharacter(player, pkt[5], pkt[6], pkt[7], pkt[8], pkt[9], pkt[10]);
        created_new_char = (unit != nullptr);

        // Copy 8 bytes from Block+0xC into player+0x10 (token_id / hat_player_id area)
        std::memcpy(&player->hat_player_id, pkt + 0x0C, 8);

        player->name = name;

        #ifdef A2TANGAR_HAT
        player->money = this->IsCampaignMode() ? 1000 : 0;
        #else
        player->money = 1000;
        #endif

        free(Block);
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
            free(Block);
        }
        return 5;
    }

#ifndef A2CLIENT
    // imp_MapClosed (4FE2D0): full GMs bypass SVF_CLOSED and map-level range checks;
    // non-GMs are rejected when SVF_CLOSED is set.
    if ((player->flags & GMF_ANY) != GMF_ANY) {
        if ((g_Director->config.ServerFlags & SVF_CLOSED) != 0) {
            Printf("Player %s login %s has been rejected (Map closed)", name.c_str(), login.c_str());
            if (player != nullptr) {
                delete player;
                player = nullptr;
            }
            if (Block != nullptr) {
                free(Block);
            }
            return 1;
        }

        // Map level range checks:
        // - test_if_valid_injection (4FE2ED): only enforces "Too strong for this map"
        //   when SVF_SOFTCORE is set (normal/hardcore allows entering lower-tier maps).
        // - allow_low_skill_enter_high_tier_maps (4FE632): skips "Too weak for this map".
        if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE && g_Director->server_config.map_range_check != 0) {
            if ((g_Director->config.ServerFlags & SVF_SOFTCORE) != 0 && this->MapLevel < player->min_server_level) {
                LogMessage("Player " + name + " login " + login + " has been rejected (Too strong for this map)");
                if (player != nullptr) {
                    delete player;
                    player = nullptr;
                }
                if (Block != nullptr) {
                    free(Block);
                }
                return 6;
            }
        }
    }
#else
    // Map level range checks.
    if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE && g_Director->server_config.map_range_check != 0) {
        if (this->MapLevel < player->min_server_level) {
            LogMessage("Player " + name + " login " + login + " has been rejected (Too strong for this map)");
            if (player != nullptr) {
                delete player;
                player = nullptr;
            }
            if (Block != nullptr) {
                free(Block);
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
                free(Block);
            }
            return 7;
        }
    }
#endif

    // Normalize the player's stored name (var_34 / var_14 split).
    // Re-read name from the character data (player->name at +0x18, which was set by packet processing)
    std::string var_34(player->name);
    std::string var_14;

    int pipe_pos2 = StrFind(var_34, '|');
    if (pipe_pos2 != -1) {
        var_14 = StrMid(var_34, pipe_pos2 + 1);
        var_34 = StrLeft(var_34, pipe_pos2);
    }

    // Replace leading space with '-'.
    if (var_34[0] == ' ') {
        var_34[0] = '-';
    }

    // Pad to at least length 3 with '-'.
    while (IntSize(var_34) < 3) {
        var_34 += '-';
    }

    // Rebuild name: if var_38 is non-empty, include suffix; otherwise just var_34.
    if (!clan.empty()) {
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
    int32_t login_timeout = (g_Director->server_config.login_timeout > 0) ? static_cast<int32_t>(g_Director->server_config.login_timeout) : 60;
    player->drop_deadline_tick16 = this->tick16 + login_timeout;
    player->is_logged_in = 0;

    // Team game flags.
    if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
        player->team_ready = 0;
        player->team = (team_id == 1) ? 1 : 0;
    }

    // Add player to global list.
    g_Director->players->AddPlayer(player);

    // Notify existing players (send join packets).
    this->SaveCharacter(unit);

#ifndef A2CLIENT
    // If a brand-new character is created while a campaign mission is in progress,
    // snapshot its clean starter state so HAT can promote it from retarded=1 to retarded=0
    // on disconnect/fail without leaking mid-mission loot or XP into the DB.
    if (created_new_char && this->IsCampaignMode() && g_Director->campaign.in_mission) {
        std::vector<uint8_t> baseline;
        if (this->SerializeCharacterToBuffer(unit, baseline)) {
            uint64_t key = CampaignRuntime::MakeCharKey(player->hat_player_id, player->flags);
            g_Director->campaign.mission_new_char_baselines[key] = std::move(baseline);
        }
    }
#endif

    // Clear state fields.
    player->building_entered_from_yx = 0;
    player->mission_result = mission_result::in_progress;

    // Initialize diplomacy. Without a "Self" player the binary skips everything up to the
    // group setup (4fec02 JZ 4fefe8).
    Player* self = g_Director->players->FindByName("Self");
    if (self != nullptr) {
        int16_t partner_id = (int16_t)self->player_id;
        int16_t my_id      = (int16_t)player->player_id;

        for (int i = 2; i <= 15; ++i) {
            uint8_t val1 = g_Director->world->diplomacy.diplomacy[i][partner_id];
            g_Director->world->diplomacy.diplomacy[i][my_id] = val1;

            uint8_t val2 = g_Director->world->diplomacy.diplomacy[partner_id][i];
            g_Director->world->diplomacy.diplomacy[my_id][i] = val2;
        }

        g_Director->world->diplomacy.diplomacy[partner_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);

        // Set team pairing bytes and vision masks.
        for (Player* other : g_Director->players->list) {

            if (other != nullptr && other->is_ai == 0 && player->player_id != other->player_id) {
                int16_t other_id = other->player_id;
                int16_t my_id = player->player_id;

                switch (g_Director->server_config.gameType) {
                case GAME_TYPE_COOPERATIVE:
                    // Friendly: clear team slot bytes, remove from each other's vision mask
                    g_Director->world->diplomacy.diplomacy[other_id][my_id] = 0;
                    g_Director->world->diplomacy.diplomacy[my_id][other_id] = 0;
                    other->vision_sharing_mask &= (uint16_t)(~player->vision_sharing_id);
                    player->vision_sharing_mask &= (uint16_t)(~other->vision_sharing_id);
                    break;
                case GAME_TYPE_DEATHMATCH:
                case GAME_TYPE_ARENA:
                    // Deathmatch/arena: mark as enemy (1)
                    g_Director->world->diplomacy.diplomacy[other_id][my_id] = DIPLO_WAR;
                    g_Director->world->diplomacy.diplomacy[my_id][other_id] = DIPLO_WAR;
                    other->vision_sharing_mask &= (uint16_t)(~player->vision_sharing_id);
                    player->vision_sharing_mask &= (uint16_t)(~other->vision_sharing_id);
                    break;
                case GAME_TYPE_TEAMPLAY:
                    // Team play
                    if (player->team == other->team) {
                        // Same team: mark 0x12 (teammate), share vision
                        g_Director->world->diplomacy.diplomacy[other_id][my_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        g_Director->world->diplomacy.diplomacy[my_id][other_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                        player->vision_sharing_mask |= other->vision_sharing_id;
                        other->vision_sharing_mask |= player->vision_sharing_id;
                    } else {
                        // Different team: mark 1 (enemy), clear vision
                        g_Director->world->diplomacy.diplomacy[other_id][my_id] = DIPLO_WAR;
                        g_Director->world->diplomacy.diplomacy[my_id][other_id] = DIPLO_WAR;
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
    g_Director->world->IncrementJoinedCount();

    // Notify TerrainMap section
    g_Director->map->scan_presence_grid.RebuildPresenceGrid();

    // Add character unit to map.
    g_Director->map->AddUnitToMap(player->main_unit);

    // Set unit_attrs |= ATTR_PHASED_OUT.
    player->main_unit->unit_attrs |= Unit::ATTR_PHASED_OUT;

    // Remove player->main_unit from g_ServerUnits->unit_list.
    {
        std::list<Unit*>& lst = g_Director->server_units->unit_list;
        Unit* target = player->main_unit;

        // Find the node whose data == target
        auto pos = ListFind(g_Director->server_units->unit_list, target);
        if (pos != g_Director->server_units->unit_list.end()) {
            g_Director->server_units->unit_list.erase(pos);
        }
    }

    // Co-op mode: set starting enchantments.
    if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
        uint32_t& enchantments = player->main_unit->enchantments;
        enchantments |= (1u << spell::shield);
        enchantments |= (1u << spell::invisibility);
        enchantments |= (1u << spell::protection_from_fire);
        enchantments |= (1u << spell::protection_from_water);
        enchantments |= (1u << spell::protection_from_air);
        enchantments |= (1u << spell::protection_from_earth);
    }

    // Arena mode: name/stat lookup.
    if (g_Director->server_config.gameType == GAME_TYPE_ARENA) {
        this->GetArenaFrags(&player->name, &player->frags);
        this->AddArenaFrags(&player->name, 0);
    }

    // Server state update.
    this->UpdateHatAnnounce();

#ifndef A2CLIENT
    // imp_PIadd hook (4FF418): track the joined player in the Tangar
    // per-player info (mute state etc.)
    PI_Create(player);
#endif

    return 0;
}

// 4f94c0 (client: none)
void Server::SignalGameStart(int32_t start_kind) {
#ifndef A2CLIENT
    // SRV_EX.xck (4F94E5): save and kick all connected human players instead of sending GAME_START.
    LogMessage("Server::SignalGameStart\n");
    if ((g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH) || (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY)) {
        g_Director->net_main.SendTeamState(0);
    }
    int32_t was_started = this->game_started;
    this->game_started = 1;
    if (was_started == 0) {
        TangarKickAll(nullptr, false);
    }
#else
    LogMessage("Server::SignalGameStart\n");
    if ((g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH) || (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY)) {
        g_Director->net_main.SendTeamState(0);
    }
    g_Director->net_main.SendInfoPacket(GAME_START, start_kind, 0, nullptr);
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
    this->server_id = 0;
    this->login_timeout = 0x3c;
    this->reconnect_delay = 1;
    this->gameType = GAME_TYPE_COOPERATIVE;
    this->frag_limit = 0x7fffffff;
    this->map_range_check = 1;
    this->shutdown_delay = 5;
    this->always_load_sacks = 0;
    this->arena_time_limit = 0x7fffffff;
    this->treasure_probability = 100;
    this->astar_pathfinding = false;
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
                player->group_list->groups.push_back(grp);
                grp->AddUnit(unit);
            }
        }
        return player->main_unit;
    }

    // Create a new character.
    // Build file extension: ".f5" (default), or ".f"/".m" + (class & 0x3F)
    CharacterClassCode cls(character_class);
    std::string filename;
    if (cls.raw == 0) {
        filename = ".f5";
    } else {
        #ifndef A2CLIENT
        cls = FilterAllowedCharacterPicture(cls.raw);
        #endif
        const char* ext = cls.is_female ? ".f" : ".m";
        filename = StrFormat("%s%u", ext, static_cast<unsigned>(cls.portrait_index));
    }

    // Pick "Start_XX" prefix: bit6 = is_mage, bit7 = is_female
    bool is_mage   = cls.is_mage != 0;
    bool is_female = cls.is_female != 0;
    const char* prefix = (!is_mage && !is_female) ? "Start_MF"
                       : (!is_mage &&  is_female) ? "Start_FF"
                       : ( is_mage && !is_female) ? "Start_MM"
                       :                            "Start_FM";

    Human* unit = new Human(std::string(prefix) + filename, 1, nullptr);

#ifdef A2TANGAR_HAT
    if (this->IsCampaignMode()) {
        int32_t budget = 140 - StatLevelPoints(body) - StatLevelPoints(reaction) - StatLevelPoints(mind) - StatLevelPoints(spirit);
        bool stats_valid = (budget >= 0) &&
            (body >= 15 && body <= 45) &&
            (reaction >= 15 && reaction <= 45) &&
            (mind >= 15 && mind <= 45) &&
            (spirit >= 15 && spirit <= 45);
        if (stats_valid) {
            unit->body     = body;
            unit->reaction = reaction;
            unit->mind     = mind;
            unit->spirit   = spirit;
        } else {
            unit->body = unit->reaction = unit->mind = unit->spirit = 25;
        }
    } else {
        // skip_new_character_stats hook (501049 -> 50100B): accept stats from the hat.
        unit->body     = body;
        unit->reaction = reaction;
        unit->mind     = mind;
        unit->spirit   = spirit;
    }
#else
    // Validate stat budget: sum of point costs must not exceed 140
    int32_t budget = 140 - StatLevelPoints(body) - StatLevelPoints(reaction) - StatLevelPoints(mind) - StatLevelPoints(spirit);
    bool stats_valid = (budget >= 0);

#ifndef A2CLIENT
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
    #ifndef A2CLIENT
    if (main_skill < 1 || main_skill > 4) {
        main_skill = 1;
    }
    #endif

    int32_t main_skill_level = 20;
    #ifdef A2TANGAR_HAT
    // Starter weapon needs the name (solo characters '@', '_', '!' get nothing),
    // so set it here and give the weapon before stats are recalculated.
    unit->name = player->name;
    if (!this->IsCampaignMode()) {
        main_skill_level = unit->IsRegularCharacter() ? 1 : 0;
    }
    #endif
    unit->InitCreationSkills(main_skill, main_skill_level);
#ifdef A2TANGAR_HAT
    if (!this->IsCampaignMode()) {
        GiveStarterWeapon(unit);
    }
#endif
    unit->RecalcStats();

    unit->hp = unit->hp_max;
    unit->mp = unit->mp_max;
    unit->name = player->name;
    unit->building_id = BldIdSet_AllocBit() & 0xFFFF;
    unit->pOwner = player;
    player->unit_list->AddTail(unit);

    // Create a group and place the unit in it
    Group* grp = new Group();
    player->group_list->groups.push_back(grp);
    grp->AddUnit(unit);

    // Place the unit on the map at tile (8, 12)
    if (g_Director->map != nullptr) {
        new (unit->position) TokenPos(8, 12, g_Director->map);
    }

    player->main_unit = unit;
    if (this->multiplayer == 0) {
        unit->server_id = 21;
    }

    // Copy the player's vision-sharing ID into unit.
    unit->seen_by_mask = player->vision_sharing_id;

#ifdef A2CLIENT
    g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
#else
    player->min_server_level = 1;
    player->max_server_level = 1;
#endif
    return unit;
}

// Loads a `Human` unit from a saved character packet.
// 4ef4e7 (client: 4f346b) - Load character from saved packet.
Human* Server::LoadCharacter(void* data, int32_t size, Player* player) {
    MemoryFile file(static_cast<uint8_t*>(data), static_cast<size_t>(size));

    FileSectionBasicInfo* basic_info = nullptr;
    FileSectionStats* stats = nullptr;
    uint8_t* kill_stats = nullptr;
    PacketUnitStateVec* equipment = nullptr;
    PacketUnitStateVec* inventory = nullptr;
    uint8_t* section_40a = nullptr;
    uint32_t size_40a = 0;

    int32_t parse_ok = ParsePlayerFile(&file, &basic_info, &stats, &kill_stats, &equipment, &inventory, &section_40a, &size_40a);
    free(data);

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
    player->group_list->groups.push_back(group);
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
            if (item->special_flag != 0) {
                unit->has_flagged_item = 1;
            }
            unit->UseItemOrStash(item);
        } else {
            delete item;
        }
    }

    // Load the bag/inventory items.
    if (inventory != nullptr) {
        uint8_t* inv_data = inventory->data;
        while (inv_data < inventory->data + inventory->data_size) {
            Item* item = ReadItem(&inv_data);
            if (g_Director->server_config.gameType == GAME_TYPE_ARENA && item->item_id != 0 && item->world_equip != nullptr) {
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

static std::string FormatObstacleBits(uint8_t bits) {
    if (bits == 0) {
        return "none";
    }
    std::string out;
    auto add = [&](uint8_t mask, const char* name) {
        if ((bits & mask) != 0) {
            if (!out.empty()) {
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

static std::string FormatCellUnit(Unit* u) {
    if (u == nullptr) {
        return "null";
    }
    const char* owner_name = (u->pOwner != nullptr) ? u->pOwner->name.c_str() : "<no-owner>";
    int ux = (u->position != nullptr) ? u->position->GetX() : -1;
    int uy = (u->position != nullptr) ? u->position->GetY() : -1;
    int gx = (u->eye != nullptr) ? u->eye->guard_cell.x : -1;
    int gy = (u->eye != nullptr) ? u->eye->guard_cell.y : -1;
    bool in_srv = (g_Director->server_units != nullptr && ListContains(g_Director->server_units->unit_list, u));
    std::string s;
    s = StrFormat("%p id=%u owner='%s' pos=(%d,%d) guard=(%d,%d) hp=%d attrs=0x%x active=%d",
             (void*)u, (unsigned)u->building_id, owner_name, ux, uy, gx, gy, (int)u->hp, (unsigned)u->unit_attrs, in_srv ? 1 : 0);
    return s;
}

static void ExecuteCheckCellCommand(Server* srv, Player* player, std::string args) {
    auto emit = [player](const std::string& line) {
        LogMessage(line);
        if (player) {
            g_Director->net_main.AnnouncePlayerName(line, player);
        }
    };

    if (g_Director->map == nullptr) {
        emit("check_cell: MapStuff_Instance is null.");
        return;
    }

    StrTrimLeft(args);
    StrTrimRight(args);
    StrReplace(args, ',', ' ');
    StrReplace(args, ':', ' ');

    int x = -1;
    int y = -1;

    if (sscanf(args.c_str(), "%d %d", &x, &y) == 2 && x >= 0 && x <= 255 && y >= 0 && y <= 255) {
        // OK, valid direct coordinates.
    } else if (player != nullptr && player->main_unit != nullptr && player->main_unit->position != nullptr && !args.empty()) {
        x = player->main_unit->position->GetX();
        y = player->main_unit->position->GetY();

        for (int i = 0; i < IntSize(args); ++i) {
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

    TerrainMap* map = g_Director->map;
    PosYX yx((uint8_t)x, (uint8_t)y);
    uint8_t obs1 = map->ObstacleAt(yx).bits;
    uint8_t obs2 = map->DynamicObstacleAt(yx).bits;
    uint8_t wcost = map->WalkCostAt(yx);
    uint8_t hgt = map->height_map[yx.val];
    bool in_bounds = map->IsInMapBounds((uint8_t)x, (uint8_t)y);

    CellState cs;
    bool has_cs = MapLookup(map->cell_states, yx.val, cs) != 0;

    int pass_land = ((obs1 & path_mask::land) == 0 && (obs2 & path_mask::land) == 0) ? 1 : 0;
    int pass_amph = ((obs1 & path_mask::amphibious) == 0 && (obs2 & path_mask::amphibious) == 0) ? 1 : 0;
    int pass_air  = ((obs1 & path_mask::flying) == 0 && (obs2 & path_mask::flying) == 0) ? 1 : 0;

    std::string line;
    line = StrFormat("[cell (%d,%d) yx=0x%04x] in_bounds=%d (min=%u,%u max=%u,%u) hgt=%u walk_cost=%u",
                x, y, (unsigned)yx.val, in_bounds ? 1 : 0,
                (unsigned)map->map_min_x, (unsigned)map->map_min_y,
                (unsigned)map->map_max_x, (unsigned)map->map_max_y,
                (unsigned)hgt, (unsigned)wcost);
    emit(line);

    line = StrFormat("  obs_static=0x%02x (%s) | obs_dyn=0x%02x (%s) | pass(land/amph/air)=%d/%d/%d",
                (unsigned)obs1, FormatObstacleBits(obs1).c_str(),
                (unsigned)obs2, FormatObstacleBits(obs2).c_str(),
                pass_land, pass_amph, pass_air);
    emit(line);

    if (((obs1 & obstacle_flag::cell_state) != 0) != has_cs) {
        line = StrFormat("  WARN: cell_state bit in obs_static (%d) != cell_states.Lookup (%d)!",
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
        line = StrFormat("  cell_states: saved_obs=0x%02x (%s) saved_cost=%u is_empty=%d effect_cnt=%u",
                    (unsigned)cs.obstacle, FormatObstacleBits(cs.obstacle).c_str(),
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
            const char* bname = (b->building_info != nullptr) ? b->building_info->name.c_str() : "<unknown>";
            int bx = (b->position != nullptr) ? b->position->GetX() : 0;
            int by = (b->position != nullptr) ? b->position->GetY() : 0;
            int bit_idx = (y - by) * b->width + (x - bx);
            int unp_bit = (bit_idx >= 0 && bit_idx < 32) ? ((b->unpassable_mask >> bit_idx) & 1) : -1;
            line = StrFormat("    building: id=%u type=0x%02x ('%s') pos=(%d,%d) %ux%u unpass=0x%x bit[%d]=%d",
                        (unsigned)b->building_id, (unsigned)b->typeId, bname, bx, by,
                        (unsigned)b->width, (unsigned)b->height, (unsigned)b->unpassable_mask, bit_idx, unp_bit);
            emit(line);
        }
        if (cs.sack != nullptr) {
            int item_cnt = (cs.sack->inventory != nullptr) ? (int)IntSize(cs.sack->inventory->items) : -1;
            line = StrFormat("    sack: %p id=%u gold=%d items=%d",
                        (void*)cs.sack, (unsigned)cs.sack->building_id, (int)cs.sack->money, item_cnt);
            emit(line);
        }
        for (int i = 0; i < AreaEffect::LAYER_COUNT; i++) {
            if (cs.area_effects[i] != nullptr) {
                AreaEffect* ae = cs.area_effects[i];
                line = StrFormat("    area_effect[%d]: %p type=%u dur=%u expired=%u",
                            i, (void*)ae, (unsigned)ae->typeId, (unsigned)ae->duration, (unsigned)ae->expired);
                emit(line);
            }
        }
        if (cs.spell_id != 0) {
            line = StrFormat("    tile_spell: spell_id=%u dmg=%u src=(%u,%u) tp=(%u,%u)",
                        (unsigned)cs.spell_id, (unsigned)cs.spell_damage,
                        (unsigned)cs.spell_x, (unsigned)cs.spell_y,
                        (unsigned)cs.teleport_x, (unsigned)cs.teleport_y);
            emit(line);
        }
    }

    if (g_Director->server_units != nullptr) {
        for (Unit* u : g_Director->server_units->unit_list) {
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
                line = StrFormat("  live_unit(pos=%d,guard=%d,next=%d): %s",
                            on_pos ? 1 : 0, on_guard ? 1 : 0, on_pos1 ? 1 : 0,
                            FormatCellUnit(u).c_str());
                emit(line);
            }
        }
    }

    if (srv != nullptr && srv->object_lists != nullptr && srv->object_lists->building_list != nullptr) {
        for (Building* b : *srv->object_lists->building_list) {
            if (b == nullptr || b->position == nullptr) {
                continue;
            }
            int bx = b->position->GetX();
            int by = b->position->GetY();
            if (x >= bx && x < bx + b->width && y >= by && y < by + b->height) {
                if (!has_cs || cs.building != b) {
                    const char* bname = (b->building_info != nullptr) ? b->building_info->name.c_str() : "<unknown>";
                    line = StrFormat("  live_bld(not in cs): id=%u type=0x%02x ('%s') pos=(%d,%d) %ux%u",
                                (unsigned)b->building_id, (unsigned)b->typeId, bname, bx, by,
                                (unsigned)b->width, (unsigned)b->height);
                    emit(line);
                }
            }
        }
    }
}

// Apply a single outgoing diplomacy transition from `player` to `other`,
// enforcing GM diplomacy flags, logging transitions, syncing vision sharing
// and unit visibility updates, and notifying `other`. Returns true if the
// diplomacy slot was processed as a change.
static bool ApplyPlayerDiplomacyTransition(Player* player, Player* other, uint8_t requested_val) {
    int32_t player_id = player->player_id;
    int32_t other_id = other->player_id;
    if (other == player || player_id < 0 || player_id >= 70 || other_id < 0 || other_id >= 70) {
        return false;
    }

    uint8_t* diplo_slot = &g_Director->world->diplomacy.diplomacy[player_id][other_id];
    uint8_t old_val = *diplo_slot;
    uint8_t new_val = requested_val & 0x17;

    if (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN) {
        if (player->is_ai != 0 || other->is_ai != 0) {
            return false;
        }
        // Co-op campaign: human players are always allied and share vision (only mute is optional).
        new_val = (new_val & ~DIPLO_WAR) | DIPLO_ALLIANCE | DIPLO_VISION_SHARE;
    }

#ifndef A2CLIENT
    // log_dip_change hook (5081DC): enforce GMF_PLAYERS_VISION / GMF_PLAYERS_ALLY
    // toward target GMs and log individual diplomacy bit transitions.
    if ((other->flags & GMF_PLAYERS_VISION) == GMF_PLAYERS_VISION) {
        new_val |= 0x10;
    }
    if ((other->flags & GMF_PLAYERS_ALLY) == GMF_PLAYERS_ALLY) {
        new_val |= 0x02;
    }
#endif

    if (old_val == new_val) {
        return false;
    }

    *diplo_slot = new_val;

    if ((new_val & 0x10) == 0) {
        // Vision sharing disabled with `other`
        player->vision_sharing_mask &= ~other->vision_sharing_id;
        if (old_val & 0x10) {
            // Was sharing before --- revoke visibility
            if (player->main_unit != nullptr) {
                g_Director->net_main.SendUnitUpdate(player->main_unit, other, UNIT_UPD_SEND_EQUIPMENT, EQUIP_SLOTS_ALL, 0, 0);
            }
        }
    } else {
        // Vision sharing enabled with `other`
        player->vision_sharing_mask |= other->vision_sharing_id;
        if (!(old_val & 0x10)) {
            // Wasn't sharing before --- send full unit state for each of player's units
            if (player->unit_list != nullptr) {
                for (auto unit_it = player->unit_list->unit_list.begin(); unit_it != player->unit_list->unit_list.end();) {
                    g_Director->net_main.SendUnitUpdate(*unit_it++, other, UNIT_UPD_ALL_STATS_EQUIPMENT, EQUIP_SLOTS_ALL, 0, 0);
                }
            }
        }
    }
    g_Director->net_main.SendVisibilityState(other);
    return true;
}

// Processes a cheat/admin command string sent by a player.
//
// Admin commands (require ns2->is_local_player != 0):
//   #kick <name>:         disconnect a non-admin player
//   #locate <name>:       report a player's map position back to the caller
//
// Non-admin network commands (available to any connected player):
//   #set latency <ms>:    clamp the connection latency (50--10000 ms)
//   #show latency:        reply with current latency and packet-loss stats
//   #ready:               signal readiness for a team-game start (GAME_TYPE_TEAMPLAY)
//
// Cheat (elevated-privilege) commands --- require player->gm_level > 50, or the player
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
void Server::CheatCommand(Player* player, std::string cheat_string) {
#ifdef A2TANGAR_HAT
    if (player != nullptr) {
        LogMessage("Server::CheatCommand: player " + player->name + " sent cheat command: " + cheat_string);
    } else {
        LogMessage("Server::CheatCommand: <server> sent cheat command: " + cheat_string);
    }
#endif

    {
        std::string trimmed_cmd(cheat_string);
        StrTrimLeft(trimmed_cmd);
        StrTrimRight(trimmed_cmd);
        if (this->IsCampaignMode() && StrCompareNoCase(trimmed_cmd, "#startnewcampaign") == 0) {
            this->HandleCampaignStartNew(player);
            return;
        }
        if (StrCompareNoCase(trimmed_cmd, "#version") == 0) {
            std::string msg;
            msg = StrFormat("Server version: %s", (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown");
            LogMessage(msg);
            if (player != nullptr) {
                g_Director->net_main.AnnouncePlayerName(msg, player);
            }
            return;
        }
        if (StrCompareNoCase(trimmed_cmd, "#treasure") == 0) {
            int32_t treasure_mobs = 0;
            if (g_Director->server_units != nullptr) {
                for (Unit* unit : g_Director->server_units->unit_list) {
                    if (unit == nullptr || unit->pOwner == nullptr || unit->pOwner->is_ai == 0) {
                        continue;
                    }
                    if (unit->decay != Unit::DECAY_ALIVE || unit->exec_state == Unit::EXEC_DEAD || unit->hp <= 0) {
                        continue;
                    }
                    if ((unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0 || unit->inventory == nullptr) {
                        continue;
                    }
                    for (Item* item : unit->inventory->items) {
                        if (item != nullptr && item->item_id == ItemId::QUEST_TREASURE) {
                            treasure_mobs++;
                            break;
                        }
                    }
                }
            }
            std::string msg = StrFormat("There are %d mobs with a treasure", treasure_mobs);
            if (player != nullptr) {
                g_Director->net_main.AnnouncePlayerName(msg, player);
            } else {
                LogMessage(msg);
            }
            return;
        }
    }

#ifdef A2TANGAR_HAT
    // Selectively reconciled commands from the manager's cheat engine.
    // Player-facing settings commands come first (available to everyone).
    {
        std::string trimmed(cheat_string);
        StrTrimLeft(trimmed);
        if (trimmed.empty() || trimmed[0] != '#') {
            return;
        }

        std::string lowered(trimmed);
        StrMakeLower(lowered);

        if (StrFind(lowered, "#mapinfo") == 0) {
            // Tangar #mapinfo: current map, elapsed and total time (available to
            // everyone; the console path of the DLL falls back to Printf).
            uint32_t tme = (uint32_t)(g_Director->server->map_elapsed_time2 / 1000);
            uint32_t tm_h = tme / 3600;
            uint32_t tm_m = tme / 60 - tm_h * 60;
            uint32_t tm_s = tme - (tm_h * 3600 + tm_m * 60);
            uint32_t total_sec = g_Director->server_config.map_durations[(int)g_Director->server_config.current_map_index];
            uint32_t tt_h = total_sec / 3600;
            uint32_t tt_m = total_sec / 60 - tt_h * 60;
            uint32_t tt_s = total_sec - (tt_h * 3600 + tt_m * 60);

            std::string time_left = "infinite";
            if (!g_Director->config.Suspended && total_sec != 0x7FFFFFFF) {
                time_left = StrFormat("%u:%02u:%02u", tt_h, tt_m, tt_s);
            }

            if (player != nullptr) {
                std::string msg;
                msg = StrFormat("map: \"%s\" in \"%s\", time elapsed: %u:%02u:%02u, time total: %s",
                           g_Director->config.CurrentMapTitle.c_str(), g_Director->config.CurrentMapName.c_str(), tm_h, tm_m, tm_s, time_left.c_str());
                g_Director->net_main.AnnouncePlayerName(msg, player);
            } else {
                Printf("Map: \"%s\" in \"%s\", time elapsed: %u:%02u:%02u, time total: %s",
                       g_Director->config.CurrentMapTitle.c_str(), g_Director->config.CurrentMapName.c_str(), tm_h, tm_m, tm_s, time_left.c_str());
            }
            return;
        }

        if (lowered == "#check_cell" || StrFind(lowered, "#check_cell ") == 0) {
            ExecuteCheckCellCommand(this, player, StrMid(cheat_string, 11));
            return;
        }

        if (lowered == "#reborn") {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            // Tangar #reborn: reborn / reclass / ascend readiness report
            // (reborn_readiness.cpp).
            reborn::RebornReadinessInfo(g_Director->config.ServerID, player, false);
            return;
        }
        if (lowered == "#hell") {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            // Tangar #hell: force the hell-circle readiness report.
            reborn::RebornReadinessInfo(g_Director->config.ServerID, player, true);
            return;
        }
        if (lowered == "#vote_map" || StrFind(lowered, "#vote_map ") == 0) {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            // Tangar #vote_map (ProcessCheat_VoteMap): players vote for the next
            // map; the leading map is rotated into the slot after the current one.
            // Only active on servers 6-10.
            bool vote_applied = false;
            const int32_t vote_server_id = static_cast<int32_t>(g_Director->config.ServerID);
            if (vote_server_id >= 6 && vote_server_id <= 10) {
                std::vector<std::string>& map_files = g_Director->server_config.map_names;
                std::vector<uint32_t>& map_times = g_Director->server_config.map_durations;
                int32_t map_index = (int32_t)g_Director->server_config.current_map_index;

                if (map_index == IntSize(map_files) - 1) {
                    g_Director->net_main.AnnouncePlayerName("This is the last map in the pool, voting is closed. The next map will be chosen randomly.", player);
                } else if (map_index == IntSize(map_files) - 2) {
                    g_Director->net_main.AnnouncePlayerName("There is only one map left in the pool, voting is closed.", player);
                } else {
                    // Map basenames for easier matching.
                    std::vector<std::string> all_map_names;
                    for (std::string name : map_files) {
                        int32_t slash = StrReverseFind(name, '\\');
                        int32_t slash2 = StrReverseFind(name, '/');
                        if (slash2 > slash) {
                            slash = slash2;
                        }
                        if (slash >= 0) {
                            name = StrMid(name, slash + 1);
                        }
                        all_map_names.push_back(name);
                    }

                    std::string args = StrMid(cheat_string, 9);
                    StrTrimLeft(args);
                    StrTrimRight(args);

                    std::string voter_key = player->name;
                    size_t clan_pipe = voter_key.find('|');
                    if (clan_pipe != std::string::npos) {
                        voter_key = voter_key.substr(0, clan_pipe);
                    }

                    if (!args.empty()) {
                        std::vector<std::string> matching_maps;
                        for (int32_t i = map_index + 1; i < IntSize(map_files); i++) {
                            if (StrFind(all_map_names[i], args.c_str()) >= 0) {
                                matching_maps.push_back(all_map_names[i]);
                            }
                        }

                        if (matching_maps.size() == 0) {
                            std::string m;
                            m = StrFormat("Map '%s' is not available for selection", args.c_str());
                            g_Director->net_main.AnnouncePlayerName(m, player);
                        } else if (matching_maps.size() > 1) {
                            std::string names;
                            for (size_t i = 0; i < matching_maps.size(); i++) {
                                if (!names.empty()) {
                                    names += ", ";
                                }
                                names += matching_maps[i];
                            }
                            std::string m;
                            m = StrFormat("Multiple maps match '%s': %s", args.c_str(), names.c_str());
                            g_Director->net_main.AnnouncePlayerName(m, player);
                        } else {
                            std::string m;
                            m = StrFormat("You voted for map '%s'", matching_maps[0].c_str());
                            g_Director->net_main.AnnouncePlayerName(m, player);
                            g_Director->map_votes[voter_key] = matching_maps[0];
                        }
                    }

                    // Current votes.
                    std::map<std::string, int32_t> current_votes;
                    for (const auto& vote_entry : g_Director->map_votes) {
                        if (!vote_entry.second.empty()) {
                            current_votes[vote_entry.second]++;
                        }
                    }

                    if (args.empty()) {
                        // No vote cast: show the current tally.
                        for (auto vote_it = current_votes.begin(); vote_it != current_votes.end(); ++vote_it) {
                            std::string m;
                            m = StrFormat("Map '%s' has %d votes", vote_it->first.c_str(), vote_it->second);
                            g_Director->net_main.AnnouncePlayerName(m, player);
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
                            for (int32_t i = 0; i < IntSize(map_files); i++) {
                                if (strcmp(all_map_names[i].c_str(), next_map.c_str()) == 0) {
                                    next_map_index = i;
                                }
                            }

                            if (next_map_index != -1 && next_map_index > map_index + 1) {
                                // Rotate names and durations so the voted map follows
                                // the current one (std::rotate(begin, middle, end)).
                                std::string chosen_name = map_files[next_map_index];
                                uint32_t chosen_duration = map_times[next_map_index];
                                for (int32_t i = next_map_index; i > map_index + 1; i--) {
                                    map_files[i] = map_files[i - 1];
                                    map_times[i] = map_times[i - 1];
                                }
                                map_files[map_index + 1] = chosen_name;
                                map_times[map_index + 1] = (int32_t)chosen_duration;
                                vote_applied = true;
                            } else if (next_map_index != -1) {
                                std::string m;
                                m = StrFormat("The next map will be '%s' with %d vote(s).", next_map.c_str(), most_votes);
                                g_Director->net_main.AnnouncePlayerName(m, player);
                            }
                        }
                    }
                }
            }
            if (vote_applied) {
                g_Director->server_state.ThrottledSave(); // Map order has changed, save it.
            }
            return;
        }

        if (lowered == "#autobuff" || StrFind(lowered, "#autobuff ") == 0 || lowered == "#ab" || StrFind(lowered, "#ab ") == 0) {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            std::string args = StrMid(trimmed, StrFind(lowered, "#autobuff") == 0 ? 9 : 3);
            StrTrimLeft(args);
            StrMakeLower(args);
            // ProcessCheat_Autobuff from the manager: toggle one spell in the
            // player's persisted autobuff mask (prefix match on the name)
            settings::PlayerSettings* player_settings = settings::FindOrCreate(player->name.c_str());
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

            if (args.empty()) {
                player_settings->autobuff_mask = 0;
                player_settings->last_modified = time(nullptr);
                g_Director->net_main.AnnouncePlayerName("Autobuff mask reset, all spells are allowed", player);
            } else {
                const char* command = args.c_str();
                if (strcmp(command, "h") == 0) {
                    command = "heal"; // the only disambiguation needed
                }
                bool matched = false;
                for (const auto& spell : autobuff_spells) {
                    if (strncmp(spell.name, command, strlen(command)) == 0) {
                        uint32_t mask = 1u << spell.spell_number;
                        player_settings->autobuff_mask ^= mask;
                        player_settings->last_modified = time(nullptr);
                        std::string reply;
                        if ((player_settings->autobuff_mask & mask) != 0) {
                            reply = StrFormat("Filtered out *%s*, you will not cast it during autobuff", spell.name);
                        } else {
                            reply = StrFormat("You will cast *%s* during autobuff normally", spell.name);
                        }
                        g_Director->net_main.AnnouncePlayerName(reply, player);
                        matched = true;
                        break;
                    }
                }
                if (!matched) {
                    std::string reply;
                    reply = StrFormat("'%s' does not match any spells. Autobuff mask left unchanged.", command);
                    g_Director->net_main.AnnouncePlayerName(reply, player);
                }
            }
            g_Director->server_state.ThrottledSave(); // Save autobuff settings.
            return;
        }

        // ProcessCheat_Diplomacy from the manager: the player's default
        // diplomacy toward newly met players (persisted).
        auto describe_diplomacy = [](int diplomacy) -> std::string {
            std::string description;
            if (diplomacy & 1) {
                description += "war";
            }
            if (diplomacy & 2) {
                description += description.empty() ? "" : "+";
                description += "ally";
            }
            if (diplomacy & 4) {
                description += description.empty() ? "" : "+";
                description += "silent";
            }
            if (diplomacy & 16) {
                description += description.empty() ? "" : "+";
                description += "vision";
            }
            if (description.empty()) {
                description = "nothing";
            }
            return description;
        };

        bool is_diplomacy = false;
        std::string diplomacy_args;
        if (lowered == "#diplomacy" || StrFind(lowered, "#diplomacy ") == 0) {
            is_diplomacy = true;
            diplomacy_args = StrMid(trimmed, 10);
        } else if (lowered == "#fren" || StrFind(lowered, "#fren ") == 0) { // easter-egg alias
            is_diplomacy = true;
            diplomacy_args = "ally+vision";
        }
        if (is_diplomacy) {
            if (player == nullptr) {
                Printf("This command may not be used from the console.");
                return;
            }
            StrTrimLeft(diplomacy_args);
            StrTrimRight(diplomacy_args);
            StrMakeLower(diplomacy_args);
            settings::PlayerSettings* player_settings = settings::FindOrCreate(player->name.c_str());

            if (diplomacy_args.empty()) {
                std::string reply;
                reply = StrFormat("Your default diplomacy is: %s", describe_diplomacy(player_settings->default_diplomacy).c_str());
                g_Director->net_main.AnnouncePlayerName(reply, player);
                return;
            }

            uint8_t new_diplomacy = 0;
            if (CheckInt(diplomacy_args.c_str())) {
                new_diplomacy = StrToUInt(diplomacy_args.c_str()) & 0x17;
            } else {
                for (const auto& part : Explode(diplomacy_args.c_str(), "+")) {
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
                        std::string reply;
                        reply = StrFormat("Unknown diplomacy mode '%s'. Supported values: nothing, war, ally, silent, vision. Example: 'ally+vision'.", mode.c_str());
                        g_Director->net_main.AnnouncePlayerName(reply, player);
                        return;
                    }
                }
            }

            if (new_diplomacy & 2) {
                new_diplomacy &= ~1; // Can't be ally and at war.
            }

            player_settings->default_diplomacy = new_diplomacy;
            player_settings->last_modified = time(nullptr);
            if (g_Director->world != nullptr && g_Director->players != nullptr && (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE || g_Director->server_config.gameType == GAME_TYPE_ARENA)) {
                bool any_changed = false;
                for (Player* other : g_Director->players->list) {
                    if (other == nullptr) {
                        break;
                    }
                    if (other == player || other->is_ai != 0) {
                        continue;
                    }
#ifndef A2CLIENT
                    if ((other->flags & GMF_INVISIBLE) == GMF_INVISIBLE) {
                        continue;
                    }
                    if (other->is_logged_in == 0 && other->main_unit != nullptr && (other->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0 && other->building_entered_from_yx == 0) {
                        continue;
                    }
#endif
                    if (ApplyPlayerDiplomacyTransition(player, other, new_diplomacy)) {
                        any_changed = true;
                    }
                }
                if (any_changed) {
                    g_Director->net_main.SendVisibilityState(player);
                }
            }
            std::string reply;
            reply = StrFormat("Default diplomacy set to: %s", describe_diplomacy(player_settings->default_diplomacy).c_str());
            g_Director->net_main.AnnouncePlayerName(reply, player);
            g_Director->server_state.ThrottledSave(); // Save diplomacy settings.
            return;
        }

        // #quest_state/#qs and #quest/#q (cheat_codes_new.cpp:178-241, quests.cpp:144-160).
        std::string cmd_token = lowered;
        std::string cmd_rest;
        int first_space = StrFind(trimmed, ' ');
        if (first_space >= 0) {
            cmd_token = StrLeft(lowered, first_space);
            cmd_rest = StrMid(trimmed, first_space + 1);
        }

        if (cmd_token == "#quest_state" || cmd_token == "#qs") {
            if (player == nullptr) {
                return;
            }
            std::vector<std::string> messages = tangar_quests::QuestStateNMonsters(player);
            for (size_t i = 0; i < messages.size(); ++i) {
                g_Director->net_main.AnnouncePlayerName(messages[i].c_str(), player);
            }
            return;
        }
        if (cmd_token == "#quest" || cmd_token == "#q") {
            if (player == nullptr) {
                return;
            }
            if (!g_Director->config.AllowQuestFilters) {
                g_Director->net_main.AnnouncePlayerName("Quest filtering is disabled", player);
                return;
            }
            std::string args_str = cmd_rest;
            StrTrimLeft(args_str);
            StrMakeLower(args_str); // NormalizeMobName (lower + '-'->'_')
            StrReplace(args_str, '-', '_');

            std::string filter = args_str;
            int mob_count = 0;
            int spacepos = StrFind(filter, ' ');
            if (spacepos >= 0) {
                std::string raw_count = StrMid(filter, spacepos + 1);
                StrTrimLeft(raw_count);
                filter = StrLeft(filter, spacepos);
                if (CheckInt(raw_count.c_str())) {
                    mob_count = (int)StrToUInt(raw_count.c_str());
                } else {
                    std::string warn;
                    warn = StrFormat("'%s' is not an integer, ignored", raw_count.c_str());
                    g_Director->net_main.AnnouncePlayerName(warn, player);
                }
            }

            if (!filter.empty()) {
                if (tangar_quests::CountMatchingMobs(filter.c_str()) == 0) {
                    std::string nomatch;
                    nomatch = StrFormat("'%s' does not match any mobs, quest filter unchanged", filter.c_str());
                    g_Director->net_main.AnnouncePlayerName(nomatch, player);
                    return;
                }
            }

            settings::PlayerSettings* player_settings = settings::FindOrCreate(player->name.c_str());
            player_settings->quest_filter = filter.c_str();
            player_settings->quest_mob_count = mob_count;
            player_settings->last_modified = time(nullptr);

            std::string reply2;
            if (!filter.empty() && mob_count > 0) {
                reply2 = StrFormat("Quest filter set to '%s', mob count set to %d", filter.c_str(), mob_count);
            } else if (!filter.empty()) {
                reply2 = StrFormat("Quest filter set to '%s'", filter.c_str());
            } else {
                reply2 = "Quest filter reset";
            }
            g_Director->net_main.AnnouncePlayerName(reply2, player);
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
        if ((g_Director->config.CheatsAdditionalRights & 0xFF000000u) == GMF_ANY ||
            (g_Director->config.CheatsAdditionalRights & 0xFF000000u) == 0) {
            tangar_rights |= (g_Director->config.CheatsAdditionalRights & 0x00FFFFFFu);
        }
        auto has_gm = [tangar_rights](uint32_t flag) -> bool {
            return (tangar_rights & (flag & 0x00FFFFFFu)) != 0;
        };

        if (has_gm(GMF_CMD_CHAT)) {
            if (StrFind(trimmed, "#@") == 0) {
                std::string body = StrMid(trimmed, 2);
                std::string what;
                if (player == nullptr) {
                    what = StrFormat("[broadcast] <server%u>: %s", g_Director->config.ServerID, body.c_str());
                } else {
                    what = StrFormat("[broadcast] %s: %s", player->name.c_str(), body.c_str());
                }
                tangar_hat::NetCmdBroadcast(what.c_str());
                return;
            } else if (StrFind(trimmed, "#!") == 0) {
                std::string body = StrMid(trimmed, 2);
                std::string msg;
                if (player == nullptr) {
                    msg = StrFormat("<server>: %s", body.c_str());
                } else {
                    msg = StrFormat("%s: %s", player->name.c_str(), body.c_str());
                }
                g_Director->net_main.AnnouncePlayerName(msg, nullptr);
                return;
            }
        }

        if (has_gm(GMF_CMD_INFO)) {
            if (cmd_token == "#locate") {
                std::string target_name = cmd_rest;
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
                if (target != nullptr && target->main_unit != nullptr && target->main_unit->position != nullptr) {
                    uint32_t p_x = target->main_unit->position->x;
                    uint32_t p_y = target->main_unit->position->y;
                    if (player == nullptr) {
                        Printf("%s (%u:%u)", target->name.c_str(), p_x, p_y);
                    } else {
                        std::string msg;
                        msg = StrFormat("%s (%u:%u)", target->name.c_str(), p_x, p_y);
                        g_Director->net_main.AnnouncePlayerName(msg, player);
                    }
                }
                return;
            } else if (cmd_token == "#info") {
                std::string target_name = cmd_rest;
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
                if (target == nullptr || target->main_unit == nullptr) {
                    return;
                }

                const char* p_charname = target->name.c_str();
                const char* p_logname = target->login.c_str();
                NetClientPeer* netinf = g_Director->net_main.GetClientByPlayerID(target->player_id);
                std::string p_state;
                if (netinf != nullptr) {
                    p_state = StrFormat("connected (%s)", (const char*)netinf->buf);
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
                           p_charname, p_logname, p_state.c_str(),
                           (unsigned)p_body, (unsigned)p_reaction, (unsigned)p_mind, (unsigned)p_spirit, p_strong);
                } else {
                    std::string msg;
                    msg = StrFormat("nickname: \"%s\", login: \"%s\", state: %s, stats: [%u,%u,%u,%u], strong: %s\n",
                               p_charname, p_logname, p_state.c_str(),
                               (unsigned)p_body, (unsigned)p_reaction, (unsigned)p_mind, (unsigned)p_spirit, p_strong);
                    g_Director->net_main.AnnouncePlayerName(msg, player);
                }
                return;
            } else if (StrFind(lowered, "#show map") == 0) {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                g_Director->net_main.SendInfoPacket(MAP_REVEAL, 1, 0, player);
                return;
            } else if (StrFind(lowered, "#hide map") == 0) {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                g_Director->net_main.SendInfoPacket(MAP_REVEAL, 0, 0, player);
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
                std::string target_name = cmd_rest;
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
                if (target != nullptr && !target_god_protected(target)) {
                    tangar_gm::KillPlayerUnits(target, player);
                }
                return;
            } else if (cmd_token == "#murder") {
                std::string target_name = cmd_rest;
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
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
                std::string pickup_arg = cmd_rest;
                StrTrimLeft(pickup_arg);
                StrTrimRight(pickup_arg);
                StrMakeLower(pickup_arg);
                if ((pickup_arg.empty() || StrFind(pickup_arg, "all") == 0) && player->main_unit != nullptr &&
                    this->object_lists != nullptr && this->object_lists->sack_list != nullptr) {
                    SackList* sack_list = this->object_lists->sack_list;
                    auto pos = sack_list->list.begin();
                    while (pos != sack_list->list.end()) {
                        auto cur_pos = pos;
                        Sack* sack = *pos++;
                        this->PrepareSackPickup(sack);
                        g_Director->map->RemoveSack(sack);
                        g_Director->server->object_lists->sack_list->list.erase(cur_pos);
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
                if (p == nullptr && g_Director->players != nullptr) {
                    p = g_Director->players->FindByName(std::string(nick));
                }
                return p;
            };

            if (cmd_token == "#own") {
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                std::string from_name = cmd_rest;
                StrTrimLeft(from_name);
                Player* from = find_player_any(from_name.c_str());
                if (from != nullptr) {
                    tangar_gm::OwnUnits(from, player);
                }
                return;
            } else if (cmd_token == "#own_for") {
                auto reply_own_err = [player](const std::string& err) {
                    const char* usage = "Usage: #own_for <player-from> <player-to>";
                    if (player != nullptr) {
                        g_Director->net_main.AnnouncePlayerName(err.c_str(), player);
                        g_Director->net_main.AnnouncePlayerName(usage, player);
                    } else {
                        Printf("%s", err.c_str());
                        Printf("%s", usage);
                    }
                };

                std::vector<std::string> args;
                if (!tangar_gm::ParseSpaceDelimited(cmd_rest.c_str(), args) || args.size() != 2) {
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
                    std::string command = Trim(cmd_rest.c_str());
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
                    std::string unit_name(command.c_str());
                    for (uint32_t i = 0; i < count; i++) {
                        Unit* unit = this->SummonUnit(&unit_name, player->main_unit, 0);
                        if (unit != nullptr) {
                            g_Director->net_main.SendUnitUpdate(unit, nullptr, 0xFFFFFFFFu, 0xFFB, 0, 0);
                        }
                    }
                }
                return;
            } else if (cmd_token == "#repop") {
                auto reply = [player](const std::string& msg) {
                    if (player == nullptr) {
                        Printf("%s\n", msg.c_str());
                    } else {
                        g_Director->net_main.AnnouncePlayerName(msg, player);
                    }
                };

                std::string arg = Trim(cmd_rest.c_str());
                if (arg.empty() || !CheckInt(arg)) {
                    reply("Usage: #repop <group_id>");
                    return;
                }

                uint32_t group_id = StrToUInt(arg);
                bool found = false;
                if (this->object_lists != nullptr && this->object_lists->building_list != nullptr) {
                    for (Building* b : *this->object_lists->building_list) {
                        if (b == nullptr || !b->IsOutpost()) {
                            continue;
                        }
                        Outpost* outpost = static_cast<Outpost*>(b);
                        if (outpost->group_id != group_id) {
                            continue;
                        }
                        found = true;

                        size_t live_count = 0;
                        if (outpost->pOwner != nullptr && outpost->pOwner->group_list != nullptr) {
                            for (Group* g : outpost->pOwner->group_list->groups) {
                                if (g != nullptr && g->group_id == group_id) {
                                    live_count = g->unit_list.size();
                                    break;
                                }
                            }
                        }

                        if (live_count > 0) {
                            outpost->repop_countdown = 0;
                            reply(StrFormat("Group %u still has %u live unit(s); repop countdown set to 0.",
                                            group_id, static_cast<uint32_t>(live_count)));
                            continue;
                        }

                        for (Unit* u : outpost->units_original.unit_list) {
                            if (u != nullptr && u->decay < Unit::DECAY_REMOVED) {
                                u->hp = -601;
                                u->DecayTick();
                            }
                        }

                        outpost->is_awaiting_repop = 1;
                        outpost->repop_countdown = 0;
                        outpost->RegenTick();
                        reply(StrFormat("Repopped group %u.", group_id));
                    }
                }

                if (!found) {
                    reply(StrFormat("No outpost found for group %u.", group_id));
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
                tangar_gm::ExecuteCreateCommand(player, cmd_rest.c_str());
                return;
            }
        }
        if (has_gm(GMF_CMD_MODIFY)) {
            if (cmd_token == "#modify") {
                tangar_gm::ExecuteModifyCommand(player, cmd_rest.c_str());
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
            } else if (StrFind(lowered, "#kick_silent ") == 0) {
                std::string target_name = StrMid(trimmed, 12);
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
                if (target != nullptr) {
                    KickPlayer(target, true);
                }
                return;
            } else if (StrFind(lowered, "#disconnect ") == 0) {
                std::string target_name = StrMid(trimmed, 11);
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
                if (target != nullptr) {
                    DisconnectPlayer(target);
                }
                return;
            } else if (StrFind(lowered, "#kick ") == 0) {
                // The manager's #kick performs the real kick (the baseline
                // variant only announces).
                std::string target_name = StrMid(trimmed, 6);
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
                if (target != nullptr) {
                    KickPlayer(target, false);
                }
                return;
            }
        }

        if (has_gm(GMF_CMD_SCREENSHOT)) {
            if (lowered == "#screenshot" || StrFind(lowered, "#screenshot ") == 0) {
                auto reply_ss = [player](const std::string& msg) {
                    if (player != nullptr) {
                        g_Director->net_main.AnnouncePlayerName(msg, player);
                    } else {
                        Printf("%s", msg.c_str());
                    }
                };
                std::string target_name = StrMid(trimmed, 11);
                StrTrimLeft(target_name);
                Player* target = FindPlayerByNickname(target_name.c_str());
                if (target == nullptr) {
                    std::string msg;
                    msg = StrFormat("screenshot: Player %s not found", target_name.c_str());
                    reply_ss(msg);
                    return;
                }

                PlayerInfo* target_pi = PI_Get(target);
                if (target_pi == nullptr) {
                    std::string msg;
                    msg = StrFormat("screenshot: Player %s has no playerinfo!", target->name.c_str());
                    reply_ss(msg);
                    return;
                }

                SOCKET target_sock = INVALID_SOCKET;
                if (g_Director->ll_driver.connection_sockets != nullptr) {
                    for (uint32_t i = 0; i < g_Director->ll_driver.max_connections; i++) {
                        A2NetSock* conn = g_Director->ll_driver.connection_sockets + i;
                        if (conn->is_in_use != 0 && conn->manager != nullptr &&
                            conn->manager->player_id == target->player_id &&
                            conn->socket != INVALID_SOCKET && conn->socket != 0) {
                            target_sock = conn->socket;
                            break;
                        }
                    }
                }
                if (target_sock == INVALID_SOCKET) {
                    std::string msg;
                    msg = StrFormat("screenshot: Player %s has no socket (AI or disconnected?)", target->name.c_str());
                    reply_ss(msg);
                    return;
                }

                uint32_t uid = ClientScreenshot_Enqueue(player, target);
                ByteStream cmd;
                cmd.WriteUInt8(0x01);
                cmd.WriteString(target->login.c_str());
                cmd.WriteUInt32(uid);
                target_pi->EnqueuedPackets.push_back(cmd);

                std::string msg;
                msg = StrFormat("screenshot: Request sent to player %s", target->name.c_str());
                reply_ss(msg);
                return;
            }
        }

        // Map / server admin commands (GMF_CMD_SET gated), from the
        // manager's cheat engine (zxmgr::NextMap/PrevMap + timer helpers).
        if (has_gm(GMF_CMD_SET)) {
            if (lowered == "#nextmap") {
                g_Director->server_config.current_map_index += 1;
                if (g_Director->server_config.current_map_index >= (uint32_t)IntSize(g_Director->server_config.map_durations)) {
                    g_Director->server_config.current_map_index = 0;
                }
                this->SignalGameStart(0);
                return;
            } else if (lowered == "#prevmap") {
                if (g_Director->server_config.current_map_index > 0) {
                    g_Director->server_config.current_map_index -= 1;
                } else {
                    int32_t count = (int32_t)IntSize(g_Director->server_config.map_durations);
                    if (count > 0) {
                        g_Director->server_config.current_map_index = (uint32_t)(count - 1);
                    } else {
                        g_Director->server_config.current_map_index -= 1; // matches the DLL fallthrough
                    }
                }
                this->SignalGameStart(0);
                return;
            } else if (lowered == "#resetmap") {
                if (g_Director->config.Suspended) {
                    g_Director->server_config.map_durations[g_Director->server_config.current_map_index] = g_Director->config.OriginalTime;
                    g_Director->config.Suspended = false;
                }
                // zxmgr::ResetMap: request a map reload on the server loop.
                this->RequestMapReload();
                return;
            } else if (lowered == "#shutdown") {
                if (g_Director->multi_tenant) {
                    this->KickAllPlayers();
                    this->RequestShutdown();
                    return;
                }
#ifdef _WIN32
                TerminateProcess(GetCurrentProcess(), 100);
#else
                _exit(100);
#endif
                return;
            } else if (lowered == "#suspend") {
                if (!g_Director->config.Suspended) {
                    g_Director->config.OriginalTime = g_Director->server_config.map_durations[g_Director->server_config.current_map_index];
                    g_Director->server_config.map_durations[g_Director->server_config.current_map_index] = 0x7FFFFFFF;
                    if (player == nullptr) {
                        Printf("Map timer suspended.");
                    } else {
                        g_Director->net_main.AnnouncePlayerName("suspend: map timer suspended.", player);
                    }
                } else {
                    bool change_map = false;
                    uint32_t cur_time = this->map_elapsed_time2 / 1000;
                    if (cur_time >= g_Director->config.OriginalTime) {
                        change_map = true;
                    }

                    g_Director->server_config.map_durations[g_Director->server_config.current_map_index] = g_Director->config.OriginalTime;
                    g_Director->config.OriginalTime = 0;

                    if (player == nullptr) {
                        Printf("Map timer released.");
                    } else {
                        g_Director->net_main.AnnouncePlayerName("suspend: map timer released.", player);
                    }

                    if (change_map) {
                        Printf("Note: map timer beyond total map time. Changing map...");
                        g_Director->server_config.current_map_index += 1;
                        if (g_Director->server_config.current_map_index >= (uint32_t)IntSize(g_Director->server_config.map_durations)) {
                            g_Director->server_config.current_map_index = 0;
                        }
                        this->SignalGameStart(0);
                    }
                }
                g_Director->config.Suspended = !g_Director->config.Suspended;
                return;
            } else if (lowered == "#perf" || lowered == "#perf on" || lowered == "#perf off") {
                bool enable = (lowered == "#perf") ? !g_Director->server_perf.IsEnabled() : (lowered == "#perf on");
                g_Director->server_perf.SetEnabled(enable);
                Printf("[PERF] Tracing %s (10s window).", enable ? "enabled" : "disabled");
                return;
            } else if (StrFind(lowered, "#speed") == 0) {
                std::string speed_str = StrMid(trimmed, 6);
                StrTrimLeft(speed_str);
                StrTrimRight(speed_str);
                if (CheckInt(speed_str.c_str())) {
                    uint32_t speed = StrToUInt(speed_str.c_str());
                    if (speed == 0) {
                        speed = 1;
                    }
                    if (speed > 8) {
                        speed = 8;
                    }
                    this->SetSpeed(static_cast<int32_t>(speed));
                    g_Director->server_config.game_speed = this->game_speed;
                    g_Director->net_main.SendGameInfo(this->game_speed, nullptr);
                }
                return;
            } else if (StrFind(lowered, "#set mode") == 0) {
                std::string mode_str = StrMid(trimmed, 9);
                StrTrimLeft(mode_str);
                if (mode_str.empty()) {
                    if (player == nullptr) {
                        Printf("Mode is set to %08X.", g_Director->config.ServerFlags);
                    } else {
                        std::string reply;
                        reply = StrFormat("mode is set to %08X", g_Director->config.ServerFlags);
                        g_Director->net_main.AnnouncePlayerName(reply, player);
                    }
                } else {
                    int32_t add_flags = 0;
                    if (mode_str[0] == '+') {
                        add_flags = 1;
                        mode_str = StrMid(mode_str, 1);
                    } else if (mode_str[0] == '-') {
                        add_flags = -1;
                        mode_str = StrMid(mode_str, 1);
                    } else if (mode_str[0] != '=') {
                        return;
                    }
                    if (mode_str.empty() || mode_str[0] != '=') {
                        return;
                    }
                    mode_str = StrMid(mode_str, 1); // the '='
                    StrTrimLeft(mode_str);

                    uint32_t old_mode = g_Director->config.ServerFlags;
                    uint32_t flags = ParseFlags(mode_str.c_str());
                    if (add_flags == -1) {
                        g_Director->config.ServerFlags &= ~flags;
                    } else if (add_flags == 1) {
                        g_Director->config.ServerFlags |= flags;
                    } else {
                        g_Director->config.ServerFlags = flags;
                    }

                    if (old_mode != g_Director->config.ServerFlags) {
                        if (player == nullptr) {
                            Printf("Mode is set to %08X (was: %08X).", g_Director->config.ServerFlags, old_mode);
                        } else {
                            std::string reply;
                            reply = StrFormat("mode is set to %08X (was: %08X)", g_Director->config.ServerFlags, old_mode);
                            g_Director->net_main.AnnouncePlayerName(reply, player);
                        }
                        if (g_Director->config.ServerFlags & SVF_SOFTCORE) {
                            g_Director->config.max_skill = 110;
                            g_Director->config.ServerCaps |= SVC_SOFTCORE;
                        } else {
                            g_Director->config.max_skill = 100;
                            g_Director->config.ServerCaps &= ~SVC_SOFTCORE;
                        }
                    } else {
                        if (player == nullptr) {
                            Printf("Mode is set to %08X.", g_Director->config.ServerFlags);
                        } else {
                            std::string reply;
                            reply = StrFormat("mode is set to %08X", g_Director->config.ServerFlags);
                            g_Director->net_main.AnnouncePlayerName(reply, player);
                        }
                    }
                }
                return;
            } else if (lowered == "#mapwide" || StrFind(lowered, "#mapwide ") == 0) {
                // Tangar #mapwide (GMF_CMD_SET-gated in the manager): rain an area
                // spell over a 51x51 cell grid centered on the caster. Only a few
                // effect ids are allowed; anything else is ignored.
                if (player == nullptr) {
                    Printf("This command may not be used from the console.");
                    return;
                }
                uint32_t what = 7; // blizzard
                {
                    std::string arg = StrMid(trimmed, 8);
                    StrTrimLeft(arg);
                    StrTrimRight(arg);
                    if (!arg.empty() && CheckInt(arg.c_str())) {
                        what = StrToUInt(arg.c_str());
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
                int32_t p_mapwidth = g_Director->map->map_width;
                int32_t p_mapheight = g_Director->map->map_height;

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
                std::string msg;
                msg = StrFormat("%04x", unit->weapon->item_id.raw);
                g_Director->net_main.AnnouncePlayerName(msg, nullptr);
                return;
            }
        }
    }
#else
    if (this->multiplayer != 0) {
        // Non-admin commands.
        NetClientPeer* ns2 = g_Director->net_main.GetClientByPlayerID(player->player_id);
        if (ns2 == nullptr || ns2->is_local_player == 0) {
            if (StrFind(cheat_string, "#set latency ") == 0) {
                cheat_string = StrMid(cheat_string, 13);
                StrTrimLeft(cheat_string);
                int32_t lat = atoi(cheat_string.c_str());
                if (lat != 0) {
                    if (lat < 50 || lat > 10000) {
                        g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, player);
                        return;
                    }
                    NetClientPeer* ns2 = g_Director->net_main.GetClientByPlayerID(player->player_id);
                    if (ns2 != nullptr) {
                        g_Director->ll_driver.SetLatency(ns2->uid, lat);
                        g_Director->net_main.SendLatency(lat, player);
                    }
                }
            } else if (StrFind(cheat_string, "#show latency") == 0) {
                NetClientPeer* ns2 = g_Director->net_main.GetClientByPlayerID(player->player_id);
                if (ns2 != nullptr) {
                    int32_t lat  = g_Director->ll_driver.GetLatency(ns2->uid);
                    int32_t loss = g_Director->ll_driver.GetPacketLoss(ns2->uid);
                    cheat_string = StrFormat("%s: latency %dms, packet loss %d.%03d%%",
                        player->name.c_str(), lat, loss / 1000, loss % 1000);
                    g_Director->net_main.AnnouncePlayerName(cheat_string, player);
                }
            } else if (StrFind(cheat_string, "#ready") == 0) {
                if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
                    if (g_Director->players->AreTeamsStarted() == 0 && player->team_ready == 0) {
                        player->team_ready = 1;
                        g_Director->net_main.SendTeamState(0);
                        if (g_Director->players->AreTeamsStarted() != 0) {
                            // All players now ready --- start the match.
                            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_TEAMS_READY, 0, nullptr);
                            this->OnTeamsReady();
                            this->UpdateQuestRune(0, 0);
                            this->UpdateQuestRune(1, 0);
                        }
                    }
                }
            }
        } else {
            // Admin commands.
            if (StrFind(cheat_string, "#kick ") == 0) {
                cheat_string = StrMid(cheat_string, 6);
                StrTrimLeft(cheat_string);
                Player* target = g_Director->players->FindByName(cheat_string);
                if (target != nullptr) {
                    NetClientPeer* tns2 = g_Director->net_main.GetClientByPlayerID(target->player_id);
                    if (tns2 != nullptr && tns2->is_local_player == 0) {
                        g_Director->net_main.AnnouncePlayer(target);
                    }
                }
            } else if (StrFind(cheat_string, "#locate ") == 0) {
                cheat_string = StrMid(cheat_string, 8);
                StrTrimLeft(cheat_string);
                Player* target = g_Director->players->FindByName(cheat_string);
                if (target != nullptr && target->is_ai == 0) {
                    NetClientPeer* tns2 = g_Director->net_main.GetClientByPlayerID(target->player_id);
                    if (tns2 != nullptr) {
                        std::string msg;
                        msg = StrFormat("%s (%d,%d)",
                            target->name.c_str(),
                            target->main_unit->position->GetX(),
                            target->main_unit->position->GetY());
                        g_Director->net_main.AnnouncePlayerName(msg, player);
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
        if (this->coward_activation.CheckActivationKey(cheat_string.c_str()) == 1) {
            std::string msg = "Player " + player->name + " enable cheating.";
            LogMessage(msg);
            player->gm_level = 0xFF;
            if (!is_reconnect) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_FLAGGED, player->player_id, nullptr);
            }
        }
        return;
    }

    // player->gm_level > 50: elevated cheat commands available.
    if (StrFind(cheat_string, "#create ") == 0) {
        cheat_string = StrMid(cheat_string, 8);
        StrTrimLeft(cheat_string);

        if (player->main_unit->decay != Unit::DECAY_ALIVE) {
            // Unit is dead/decayed --- cannot receive items.
            if (!is_reconnect) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, nullptr);
            }
            return;
        }

        // ParseCountPrefix trims an optional leading integer from cheat_string and returns it.
        int32_t count = ParseCountPrefix(&cheat_string);

        if (_stricmp(cheat_string.c_str(), "Gold") == 0) {
            player->AddMoney(count, 0);
            if (!is_reconnect) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
            }
            return;
        }

        Item* item = GetGameDataRes().FindItemTemplate(&cheat_string);
        if (item == nullptr) {
            if (!is_reconnect) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, nullptr);
            }
            return;
        }

        if (!item->IsCheatCreatable()) {
            // Item cannot be freely created; destroy the template copy we got.
            delete item;
            if (!is_reconnect) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_FAILED, player->player_id, nullptr);
            }
            return;
        }

        item->count = (uint16_t)count;
        player->main_unit->inventory->PutItemIntoBagAtDefault(item);
        player->main_unit->AddCarriedWeight(0);
        g_Director->net_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
        if (!is_reconnect) {
            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, 0);
        }
    } else if (StrFind(cheat_string, "#modify ") == 0) {
        cheat_string = StrMid(cheat_string, 8);
        StrTrimLeft(cheat_string);

        int target_mode = 0; // 1 = self, 2 = army
        if (StrFind(cheat_string, "self") == 0) {
            cheat_string = StrMid(cheat_string, 4);
            StrTrimLeft(cheat_string);
            target_mode = 1;
        } else if (StrFind(cheat_string, "army") == 0) {
            cheat_string = StrMid(cheat_string, 4);
            StrTrimLeft(cheat_string);
            target_mode = 2;
        } else {
            return; // unknown target keyword
        }

        if (StrFind(cheat_string, "+god") == 0) {
            if (target_mode == 1) {
                player->main_unit->ApplyInvincibility();
                g_Director->net_main.SendUnitUpdate(player->main_unit, 0, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
            } else if (target_mode == 2) {
                for (auto node = player->unit_list->unit_list.begin(); node != player->unit_list->unit_list.end();) {
                    Unit* unit = *node++;
                    if (unit != nullptr) {
                        unit->ApplyInvincibility();
                        g_Director->net_main.SendUnitUpdate(unit, 0, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
                    }
                }
            }
            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        } else if (StrFind(cheat_string, "+spell ") == 0) {
            cheat_string = StrMid(cheat_string, 7);
            StrTrimLeft(cheat_string);
            if (target_mode == 1) {
                SpellBook* spell_book = player->main_unit->spell_book;
                if (spell_book == nullptr) {
                    return;
                }
                int32_t spell_id = atoi(cheat_string.c_str());
                if (spell_id > 0 && spell_id < IntSize(GetGameDataRes().spells)) {
                    Spell* sp = new Spell((uint8_t)spell_id);
                    spell_book->SetSpell(spell_id, sp);
                }
                g_Director->net_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
            }
        } else if (StrFind(cheat_string, "+spells") == 0) {
            if (target_mode == 1) {
                SpellBook* spell_book = player->main_unit->spell_book;
                if (spell_book == nullptr) {
                    return;
                }
                for (int i = 1; i <= 29; i++) {
                    Spell* sp = new Spell(i);
                    spell_book->SetSpell(i, sp);
                }
                g_Director->net_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL_STATS, EQUIP_SLOTS_ALL, 0, 0);
                if (!is_reconnect) {
                    g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
                }
            }
        }

        // +knowledge --- all above paths fall through here
        if (StrFind(cheat_string, "+knowledge") == 0) {
            g_Director->net_main.SendKillStats(0, player);
        }
    } else if (StrFind(cheat_string, "#summon ") == 0) {
        cheat_string = StrMid(cheat_string, 8);
        StrTrimLeft(cheat_string);

        if (player->main_unit == nullptr) {
            return;
        }

        int32_t count = ParseCountPrefix(&cheat_string);
        int32_t is_hero = 0;

        if (StrFind(cheat_string, "hero") == 0) {
            is_hero = 1;
            count = 1;
            cheat_string = StrMid(cheat_string, 5);
            StrTrimLeft(cheat_string);
        }

        for (int i = 1; i <= count; i++) {
            this->SummonUnit(&cheat_string, player->main_unit, is_hero);
        }
    } else if (StrFind(cheat_string, "#killall") == 0 || StrFind(cheat_string, "#kill all") == 0) {
        // Kill every enemy player.
        for (auto node = g_Director->players->list.begin(); node != g_Director->players->list.end();) {
            Player* p = *node++;
            if (p == nullptr) {
                continue;
            }
            // The listed player's stance toward the cheater (503f69-503f83: row p, column player).
            int diplomacy = g_Director->world->diplomacy.diplomacy[p->player_id][player->player_id];
            if (diplomacy & DIPLO_WAR) {
                p->KillAllUnits();
            }
        }
        if (!is_reconnect) {
            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }
    } else if (StrFind(cheat_string, "#kill cheaters") == 0) {
        for (auto node = g_Director->players->list.begin(); node != g_Director->players->list.end();) {
            Player* p = *node++;
            if (p != nullptr && p->gm_level > 50 && p != player) {
                p->gm_level = 0;
                p->KillAllUnits();
            }
        }
    } else if (StrFind(cheat_string, "#kill ") == 0) {
        cheat_string = StrMid(cheat_string, 6);
        StrTrimLeft(cheat_string);
        Player* target = g_Director->players->FindByName(cheat_string);
        if (target != nullptr) {
            target->KillAllUnits();
            if (target->hat_player_id != 0xF6D04773 || target->flags != 4) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, target->player_id, nullptr);
            }
        }
    } else if (StrFind(cheat_string, "#pickup all") == 0) {
        if (player->main_unit == nullptr) {
            return;
        }

        SackList* sack_list = this->object_lists->sack_list;
        auto pos = sack_list->list.begin();
        while (pos != sack_list->list.end()) {
            auto cur_pos = pos;
            Sack* sack = *pos++; // advances pos
            this->PrepareSackPickup(sack);
            g_Director->map->RemoveSack(sack);
            g_Director->server->object_lists->sack_list->list.erase(cur_pos);
            player->main_unit->PickUpSack(sack);
        }

        if (!is_reconnect) {
            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }

        LogMessage("All sacks picked up");
    } else if (StrFind(cheat_string, "#show map") == 0) {
        g_Director->net_main.SendInfoPacket(MAP_REVEAL, 1, 0, player);
        if (!is_reconnect) {
            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }
    } else if (StrFind(cheat_string, "#hide map") == 0) {
        g_Director->net_main.SendInfoPacket(MAP_REVEAL, 0, 0, player);
        if (!is_reconnect) {
            g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_CHEAT_OK, player->player_id, nullptr);
        }
    } else if (StrFind(cheat_string, "#victory") == 0) {
        g_Director->net_main.SendInfoPacket(MAP_REVEAL, 2, 0, player);
    } else if (StrFind(cheat_string, "#event ") == 0) {
        cheat_string = StrMid(cheat_string, 7);
        StrTrimLeft(cheat_string);
        int32_t event_id = atoi(cheat_string.c_str());
        g_Director->net_main.SendGameEvent(player, event_id, 0);
    }
#endif
}

// 502c50 (client: 4fc9f5)
Shop* Server::FindShopAt(TokenPos* pos) {
    Shop* shop = nullptr;
    if (this->use_default_shop != 0) {
        shop = &g_Director->DefaultShop();
    } else if (this->object_lists->building_list != nullptr) {
        Building* building = this->object_lists->building_list->FindNearby(pos);
        if (building != nullptr && dynamic_cast<const Shop*>(building) != nullptr) {
            shop = static_cast<Shop*>(building);
        }
    }
    return shop;
}

#ifndef A2CLIENT
Shop* Server::FindShopFor(Unit* unit) {
    Shop* shop = nullptr;
    if (this->use_default_shop != 0) {
        shop = &g_Director->DefaultShop();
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
        std::string msg;
        if (pkt->order_mode != 0) {
            msg = StrFormat("ProcessClientPacket [group 0x%x]: Packet type mismatch: incoming packet is '%s', but handler is '%s'", pkt->id, got_type, want_type);
        } else {
            msg = StrFormat("ProcessClientPacket [0x%x]: Packet type mismatch: incoming packet is '%s', but handler is '%s'", pkt->id, got_type, want_type);
        }
        LogMessage(msg);
    }
}

// 504a96 (client: 4fdea5)
void Server::ProcessClientPacket(Packet* pkt) {
#if defined(A2TANGAR_HAT) && !defined(A2CLIENT)
    if (pkt != nullptr) {
        netlog::logf("CLI-DISP", "player=%d id=0x%02X %s", pkt->from_player_id, pkt->id,
                     netlog::pkt_name(pkt->id));
    }
#endif
#ifndef A2CLIENT
    // packet_recvd hook (504ABC): validate client->server opcode and ENTER_GAME color slot.
    if (pkt == nullptr) {
        return;
    }
    if (!IsAllowedClientPacketId(pkt->id)) {
        Player* bad_player = g_Director->players ? g_Director->players->FindById(pkt->from_player_id) : nullptr;
        if (bad_player != nullptr) {
#ifdef A2TANGAR_HAT
            Printf("Invalid packet '%.2X' from '%s'", static_cast<unsigned int>(pkt->id), bad_player->login.c_str());
#else
            std::string inv_msg;
            inv_msg = StrFormat("Invalid packet '%.2X' from '%s'", static_cast<unsigned int>(pkt->id), bad_player->login.c_str());
            LogMessage(inv_msg);
#endif
            NetClientPeer* ns2 = g_Director->net_main.GetClientByPlayerID(bad_player->player_id);
            if (ns2 != nullptr && ns2->is_local_player == 0) {
                g_Director->net_main.AnnouncePlayer(bad_player);
                ns2->ReturnBuffers();
                g_Director->net_main.DisconnectClient(ns2);
            }
        }
        return;
    }
    if (pkt->id == ENTER_GAME) {
        PacketEnterGame* enter_pkt = reinterpret_cast<PacketEnterGame*>(pkt);
        uint8_t color_slot = enter_pkt->value3.color_slot;
        if (color_slot >= 0x11 && color_slot != 0xE1) {
            enter_pkt->value3.color_slot = 0;
            Player* crasher = g_Director->players ? g_Director->players->FindById(pkt->from_player_id) : nullptr;
            if (crasher != nullptr) {
#ifdef A2TANGAR_HAT
                Printf("Player %s tried to use color crash bug", crasher->name.c_str());
#else
                std::string crash_msg;
                crash_msg = StrFormat("Player %s tried to use color crash bug", crasher->name.c_str());
                LogMessage(crash_msg);
#endif
            }
        }
    }
#endif

    PacketGroupOrder* packet_order = reinterpret_cast<PacketGroupOrder*>(pkt);

    // PATH 1: Group order (pkt->order_mode >= 1 means multiple units)
    if (pkt->order_mode != 0) {
#ifndef A2CLIENT
        if (!g_Director->world || !g_Director->players || !g_Director->server_units || !this->object_lists || !this->object_lists->building_list || !g_Director->map) {
            return;
        }
#else
        if (!g_Director->world) {
            return;
        }
#endif
#ifndef A2CLIENT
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
        if (pkt->id != GROUP_STOP_AFK) {
            this->TouchCampaignPlayerActivity(player->player_id);
        }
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
        group_list->groups.push_back(group);

        Token* target = nullptr; // Unit or building.
        if (pkt->order_mode == 3) {
            // Unit target.
            target = g_Director->server_units->FindById(packet_order->param);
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
#ifndef A2CLIENT
            if (packet_order->slot >= BOOK_POS_TO_SPELL_ID.size()) {
                return;
            }
#endif
            uint8_t spell_id = BOOK_POS_TO_SPELL_ID[packet_order->slot];
            packet_order->slot = spell_id;
            // Find hero unit in group that matches the spell type
            for (Unit* u : group->unit_list) {
                // An empty book position (spell id 0) is skipped, and cast_spell keeps the last
                // non-null spell when a later member lacks this spell (504ec1-504ef4).
                if (u && u->spell_book && spell_id != 0) {
                    bool inv_changed = u->DiscardPendingScroll(true);
                    if (!u->IsCastInFlight() && u->CancelPendingScrollCast(true)) {
                        inv_changed = true;
                    }
                    if (inv_changed) {
                        g_Director->net_main.SendUnitUpdate(u, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                    }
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
            return g_Director->server_config.gameType != GAME_TYPE_TEAMPLAY || g_Director->players->AreTeamsStarted() != 0;
        };
#endif
        auto clear_pending_scrolls = [&]() {
            for (Unit* u : group->unit_list) {
                if (u != nullptr && u->DiscardPendingScroll(true)) {
                    g_Director->net_main.SendUnitUpdate(u, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                }
            }
        };

        switch (pkt->id) {
        case GROUP_STOP: // move to position?
            clear_pending_scrolls();
            g_Director->world->GroupStopCommand(group);
            player->ResetAfkTimer();
            break;
        case GROUP_GATHER:
            if (is_teamplay_ready()) {
                clear_pending_scrolls();
                g_Director->world->OrderGatherLoot(unit);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_GO_HOME:
            if (is_teamplay_ready()) {
                clear_pending_scrolls();
                g_Director->world->GroupGoHomeCommand(group);
                player->ResetAfkTimer();
            }
            break;                  
        case GROUP_MOVE:
            if (is_teamplay_ready()) {
                clear_pending_scrolls();
                g_Director->world->GroupMoveCommand(group, x, y);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_GUARD:
            clear_pending_scrolls();
            g_Director->world->GroupGuardCommand(group, 0);
            player->ResetAfkTimer();
            break;
        case GROUP_AGGRESSIVE:
            clear_pending_scrolls();
            g_Director->world->GroupAggressiveStance(group);
            player->ResetAfkTimer();
            break;
        case GROUP_ATTACK: // move to building?
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                break;
            }
#ifndef A2CLIENT
            // stop_unit_attack hook (505563): anti-invisibility target check
            if (StopUnitAttack(player, target)) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                clear_pending_scrolls();
                g_Director->world->GroupAttackCommand(group, static_cast<Unit*>(target));
                player->ResetAfkTimer();
            }
            break;
        case GROUP_ATTACK_MOVE: // attack-move to position?
            CheckPacketType(pkt, "PacketGroupOrder");
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                break;
            }
            if (is_teamplay_ready()) {
                clear_pending_scrolls();
                g_Director->world->GroupAttackMove(group, x, y);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_ATTACK_TARGET: // attack building?
            CheckPacketType(pkt, "PacketGroupOrder");
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                break;
            }
#ifndef A2CLIENT
            if (!target->IsUnit()) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                clear_pending_scrolls();
                g_Director->world->GroupAttackTargetCommand(group, static_cast<Unit*>(target), 0);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_DEFEND: // Defend location.
            CheckPacketType(pkt, "PacketGroupOrder");
            LogMessage("defend location comes");
            clear_pending_scrolls();
            g_Director->world->GroupMoveCommand(group, x, y);
            break;
        case GROUP_PATROL: // patrol?
            if (is_teamplay_ready()) {
                clear_pending_scrolls();
                g_Director->world->GroupPatrolCommand(group, x, y);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_CAST_UNIT: // cast at unit/building?
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                break;
            }
#ifndef A2CLIENT
            // stop_mage_cast hook (5055FD): anti-invisibility target check
            if (StopMageCast(player, target)) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                g_Director->world->GroupCastAtUnitCommand(group, static_cast<Unit*>(target), cast_spell);
                player->ResetAfkTimer();
            }
            break;
        case GROUP_CAST_POS: // cast at position?
            CheckPacketType(pkt, "PacketGroupOrder");
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                break;
            }
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
                if (cast_spell && cast_spell->IsAreaSpell(packet_order->x, packet_order->y)) {
                    g_Director->world->GroupCastAtPositionCommand(group, x, y, cast_spell);
                }
            }
            break;
        case GROUP_PICKUP:
            CheckPacketType(pkt, "PacketGroupOrder");
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
                Sack* sack = g_Director->map->GetSackAt(x, y);
                if (!sack) {
                    std::string msg;
                    msg = StrFormat("Sack not found at %d,%d", x, y);
                    LogMessage(msg);
                    break;
                }
#ifndef A2CLIENT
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
                g_Director->world->OrderSwarmTo(unit, x, y);
            }
            break;
        case GROUP_ENTER_BUILDING:
            CheckPacketType(pkt, "PacketGroupOrder");
            // enter_b hook (505353): no-op trampoline in srvmgr; ResetAfkTimer runs below.
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
                auto* building = this->object_lists->building_list->FindById(packet_order->param);
                if (!building) {
                    std::string msg;
                    msg = StrFormat("No building #%d", packet_order->param);
                    LogMessage(msg);
                    break;
                }
                g_Director->world->OrderEnterBuilding(unit, building);
            }
            break;
        case SCROLL_CAST_UNIT: // Cast point spell with a scroll.
        case SCROLL_CAST_POS: // Cast area spell with a scroll.
            CheckPacketType(pkt, "PacketGroupOrder");
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                break;
            }
#ifndef A2CLIENT
            // stop_unit_cast hook (50564D): anti-invisibility target check; runs
            // before TakeItemAt so a blocked scroll cast never consumes the scroll.
            if (StopUnitCast(player, target)) {
                break;
            }
#endif
            if (is_teamplay_ready()) {
                player->ResetAfkTimer();
                if (unit == nullptr || unit->inventory == nullptr) {
                    break;
                }
                const bool in_flight = unit->IsCastInFlight();
                if (in_flight && unit->pending_scroll_item != nullptr) {
                    // Slot 1 is already casting and Slot 2 (pending) is occupied; do nothing
                    // and resync only the bag so the current cast animation is untouched.
                    g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }
                uint16_t bag_slot = static_cast<uint16_t>(packet_order->slot) | (static_cast<uint16_t>(packet_order->slot_high) << 8);
                // fix_scroll_burn hook (5056E1): peek the scroll first; an invalid
                // or blocked cast discards the request without removing the item
                // from the bag.
                auto item_it = unit->inventory->items.end();
                Item* peeked = unit->inventory->PeekItemAt(bag_slot, &item_it);
                if (peeked == nullptr) {
                    g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }
                Effect* eff = peeked->_effects.empty() ? nullptr : peeked->_effects.front();
                if (!tangar_items::IsScroll(peeked) || eff == nullptr || eff->effect_id != 0x29
#ifdef A2TANGAR_HAT
                    // Tangar balance: only warriors cast from scrolls.
                    || (unit->unit_attrs & Unit::ATTR_MAGE) != 0
#endif
                ) {
                    g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }

                Spell* spell = new Spell(eff->spell_or_damage);
                spell->SetPower(eff->spell_value);
                if (packet_order->id != SCROLL_CAST_UNIT && !spell->IsAreaSpell(packet_order->x, packet_order->y)) {
                    delete spell;
                    g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }

                Item* item = unit->inventory->TakeItemAtPos(item_it, 1);
                if (item == nullptr) {
                    delete spell;
                    g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }

                if (in_flight) {
                    // Slot 1 has already started casting; buffer into Slot 2 (pending) without disturbing Slot 1.
                    unit->pending_scroll_item = item;
                    unit->pending_scroll_spell = spell;
                    unit->pending_scroll_target = (packet_order->id == SCROLL_CAST_UNIT) ? target : nullptr;
                    unit->pending_scroll_x = x;
                    unit->pending_scroll_y = y;
                    unit->pending_scroll_is_area = (packet_order->id == SCROLL_CAST_POS) ? 1 : 0;
                } else {
                    // Not casting yet (idle, walking to cast, or recovering): replace Slot 1 and store only one scroll.
                    bool returned_prev_scroll = unit->DiscardPendingScroll(true);
                    if (unit->CancelPendingScrollCast(true)) {
                        returned_prev_scroll = true;
                    }
                    unit->casting_item = item;
                    unit->queued_spell = spell;
                    if (packet_order->id == SCROLL_CAST_UNIT) {
                        g_Director->world->GroupCastAtUnitCommand(group, static_cast<Unit*>(target), spell);
                        if (unit->ai_state != nullptr) {
                            g_Director->world->BeginAutobuffCast(unit, static_cast<Unit*>(target), spell);
                        }
                    } else {
                        g_Director->world->GroupCastAtPositionCommand(group, x, y, spell);
                        if (unit->ai_state != nullptr) {
                            g_Director->world->BeginPositionCast(unit, PosYX(x, y).val, spell);
                        }
                    }
                    if (returned_prev_scroll) {
                        g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_SEND_INVENTORY, EQUIP_SLOTS_ALL, 0, 0);
                    }
                }
            }
            break;
        case GROUP_STOP_AFK:
            g_Director->world->GroupStopCommand(group);
            if (player && (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE ||
                           g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN)) {
#ifdef A2TANGAR_HAT
                // camp hook (50512E, superseding SRV_CMP.xck): forbid camping from inside buildings.
                if ((unit->unit_attrs & Unit::ATTR_PHASED_OUT) == 0) {
                    player->StartAfkTimer();
                    if (g_Director->config.LogMode & SVL_CAMPING) {
                        if (Player* p = g_Director->players->FindById(packet_order->from_player_id)) {
                            Printf("Player %s initiated camping.", p->name.c_str());
                        }
                    }
                } else {
                    if (g_Director->config.LogMode & SVL_CAMPING) {
                        if (Player* p = g_Director->players->FindById(packet_order->from_player_id)) {
                            Printf("Player %s tried to camp from building.", p->name.c_str());
                        }
                    }
                }
#elif !defined(A2CLIENT)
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

    if (this->IsCampaignMode() && pkt->from_player_id != 0) {
        switch (pkt->id) {
        case ITEM_OPERATION:
        case DROP_GOLD:
        case ENTER_SHOP:
        case SHOP_BUY:
        case SHOP_SELL:
        case SHOP_TAKE_BACK:
        case SHOP_CLOSE:
        case ENTER_INN:
        case EXIT_INN:
        case SET_DIPLOMACY:
        case SET_PARAMETER:
        case REQUEST_RESPAWN:
        case HURT_SELF:
        case CHAT:
        case CLIENT_SCENARIO_ACTION:
            this->TouchCampaignPlayerActivity(pkt->from_player_id);
            break;
        default:
            break;
        }
    }

    switch (pkt->id) {
    case ENTER_GAME: // Send player stat update?
#ifdef A2CLIENT
        //allods2 50001c
    {
        NetClientPeer* cli = g_Director->net_main.GetClientByLowUid(packet_enter_game->from_player_id);
        this->Allods2_JoinPlayer(packet_enter_game->value1, packet_enter_game->value2, packet_enter_game->text, cli, packet_enter_game->value3);
    }
#else
        CheckPacketType(pkt, "PacketEnterGame");

        player = this->FindPlayerById(packet_enter_game->from_player_id);
        if (player) {
            NetClientPeer* ns2 = g_Director->net_main.GetClientByPlayerID(packet_enter_game->from_player_id);
            if (ns2 && ns2->is_claimed != 0) {
                this->AssignPlayerSlot(player, packet_enter_game->value3);
            }
        }
#endif
        break;

    case JOIN_MISSION: // Join mission.
        CheckPacketType(pkt, "Packet2Dwords");
#ifndef A2CLIENT
        if (!g_Director->players) {
            break;
        }
#endif
        player = g_Director->players->FindById(packet_2dwords->from_player_id);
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
#ifndef A2CLIENT
            if (this->multiplayer != 0 || !g_Director->players || !g_Director->world) {
                break;
            }
#endif
            std::string cmd(packet_join->name);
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
#ifndef A2CLIENT
            if (!target_unit || !target_unit->IsHumanoid() || !target_unit->inventory || !target_unit->position) {
                break;
            }
#else
            if (!target_unit) {
                break;
            }
#endif
            if (this->IsCampaignMode() && target_unit->pOwner != nullptr && target_unit->pOwner->main_unit != target_unit) {
                // Campaign mercenaries keep their fixed chapter gear and cannot be stripped or traded.
                break;
            }

            Humanoid* human = static_cast<Humanoid*>(target_unit);

            uint8_t from_type = packet_transfer->type;  // 1=unequip, 2=from_bag, 3=pickup_ground, 4=from_shop
            uint8_t to_type = packet_transfer->subtype; // 1=equip,   2=to_bag,   3=drop_ground,   4=sell_shop

            // Both types in [4..8]: shop-slot interaction --- delegate entirely.
            if (from_type >= TRANSFER_SRC_SHOP && from_type <= TRANSFER_SRC_SHELF_4 && to_type >= TRANSFER_DST_SHOP && to_type <= TRANSFER_DST_SHELF_4) {
                #ifndef A2CLIENT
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
#ifndef A2CLIENT
                if (!g_Director->map) {
                    break;
                }
#endif
                Sack* sack = g_Director->map->GetSackAtPos(human->position);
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
                count_before = IntSize(human->inventory->items);
                // dont_eat_bad_food hook (505BDF): peek first when equipping from
                // the bag so forbidden items are never removed from the inventory.
                auto item_it = human->inventory->items.end();
                Item* peeked = human->inventory->PeekItemAt(packet_transfer->param1, &item_it);
                if (peeked == nullptr) {
                    break;
                }
                if (to_type == TRANSFER_DST_EQUIP && !tangar_items::CanEat(human, peeked)) {
                    g_Director->net_main.SendUnitUpdate(human, human->pOwner, 0xFFFFFFFF, EQUIP_SLOTS_ALL, 0, 0);
                    break;
                }
                item = human->inventory->TakeItemAtPos(item_it, packet_transfer->param3);
                if (item) {
                    update_mask |= UNIT_UPD_INVENTORY_WEIGHT_SPEED;
                    item->upgraded_at_inn = 0;
                }
            } else if (from_type == TRANSFER_SRC_SHOP) {
                // Buy item from shop.
                #ifndef A2CLIENT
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
                if (g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH || g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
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
                if (from_type == TRANSFER_SRC_BAG && IntSize(human->inventory->items) == count_before && item != prev) {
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
                #ifndef A2CLIENT
                Shop* shop = this->FindShopFor(human);
                #else
                Shop* shop = this->FindShopAt(human->position);
                #endif
                if (!shop) {
                    human->inventory->PutItemIntoBagAtDefault(item);
                    break;
                }
                shop->SellItemFor(human, packet_transfer->param2, item);
                update_mask |= UNIT_UPD_WEIGHT_SPEED;
            } else if (to_type == TRANSFER_DST_GROUND) {
                // Drop item on ground (create sack).
#ifndef A2CLIENT
                if (!g_Director->map || !this->object_lists || !this->object_lists->sack_list) {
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
                    TokenPos new_pos(drop_x, drop_y, g_Director->map);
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
            } else {
                human->inventory->PutItemIntoBagAtDefault(item);
                break;
            }

            g_Director->net_main.SendUnitUpdate(human, nullptr,
                                    update_mask | human->item_op_dirty_flags,
                                    equip_mask, bag_pos, bag_pos + bag_pos_delta);
            uint32_t tick = GetTicksMs();
            if (tick - human->pOwner->last_save_tick > 15000 || to_type == TRANSFER_DST_GROUND) {
                this->SaveCharacter(human);
            }
            break;
        }

    case DROP_GOLD: // Gold drop - create money sack on the ground
        CheckPacketType(pkt, "Packet2Dwords");
        {
#ifndef A2CLIENT
            if (!g_Director->players || !g_Director->map || !this->object_lists || !this->object_lists->sack_list) {
                break;
            }
#endif
            player = g_Director->players->FindById(packet_2dwords->from_player_id);
            if (!player) {
                std::string msg;
                msg = StrFormat("Order error: no such Player %d", packet_2dwords->from_player_id);
                LogMessage(msg);
                break;
            }

            UnitList* unit_list = player->unit_list;
            Unit* unit = (unit_list && !unit_list->unit_list.empty())
                        ? unit_list->unit_list.front()
                        : nullptr;

            int32_t amount = packet_2dwords->param1;
#ifndef A2CLIENT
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
                TokenPos drop_pos(drop_x, drop_y, g_Director->map);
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

            if (GetTicksMs() - unit->pOwner->last_save_tick > 15000) {
                this->SaveCharacter((Humanoid*)unit);
            }
            break;
        }

    case ENTER_SHOP: // Enter shop.
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifndef A2CLIENT
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
                #ifndef A2CLIENT
                Shop* shop = this->FindShopFor(unit);
                #else
                Shop* shop = this->FindShopAt(unit->position);
                #endif
            if (!shop) {
                break;
            }
            // enter_shop hook (50623D): require alive unit, log entry under SVL_BUILDINGS, and cancel camp.
            if (unit->hp <= 0) {
                break;
            }
            unit->CancelQueuedSpell();
            unit->pOwner->building_entered_from_yx = unit->position->GetY() * 0x100 + unit->position->GetX();
            if (g_Director->config.LogMode & SVL_BUILDINGS) {
                Printf("Player %s entered shop ID=%u from (%u, %u).",
                       unit->pOwner->name.c_str(),
                       static_cast<uint32_t>(shop->TokenID & 0xFFFF),
                       static_cast<uint32_t>(unit->position->GetX()),
                       static_cast<uint32_t>(unit->position->GetY()));
            }
            shop->AttachUnit(unit);
            if (unit->pOwner != nullptr) {
                unit->pOwner->ResetAfkTimer();
            }
            break;
        }

    case SHOP_BUY:
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifndef A2CLIENT
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifndef A2CLIENT
            Shop* shop = this->FindShopFor(unit);
            #else
            Shop* shop = this->FindShopAt(unit->position);
            #endif
            if (!shop) {
                break;
            }
            shop->ConfirmBuy(unit);
            if (GetTicksMs() - unit->pOwner->last_save_tick > 15000) {
                this->SaveCharacter((Humanoid*)unit);
            }
            break;
        }

    case SHOP_SELL:
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifndef A2CLIENT
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit || !unit->position) {
                break;
            }
#endif
            #ifndef A2CLIENT
            Shop* shop = this->FindShopFor(unit);
            #else
            Shop* shop = this->FindShopAt(unit->position);
            #endif
            if (!shop) {
                break;
            }
            shop->ConfirmSell(unit);
            if (GetTicksMs() - unit->pOwner->last_save_tick > 15000) {
                this->SaveCharacter((Humanoid*)unit);
            }
            break;
        }

    case SHOP_TAKE_BACK:
        CheckPacketType(pkt, "PacketWord");
        {
            Unit* unit = this->FindPlayerUnit(packet_word->from_player_id, packet_word->value);
#ifndef A2CLIENT
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifndef A2CLIENT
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
#ifndef A2CLIENT
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifndef A2CLIENT
            Shop* shop = this->FindShopFor(unit);
            #else
            Shop* shop = this->FindShopAt(unit->position);
            #endif
            if (!shop) {
                break;
            }
#ifndef A2CLIENT
            // left_shop hook (5065E5)
            if (g_Director->config.LogMode & SVL_BUILDINGS) {
                Printf("Player %s left shop.", unit->pOwner->name.c_str());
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
#ifndef A2CLIENT
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifndef A2CLIENT
            Inn* inn = this->FindInnFor(unit);
            #else
            Inn* inn = this->FindInnAt(unit->position);
            #endif
            if (!inn) {
                break;
            }
            // enter_inn hook (5062FB): require alive unit, log entry under SVL_BUILDINGS, and cancel camp.
            if (unit->hp <= 0) {
                break;
            }
            unit->CancelQueuedSpell();
            unit->pOwner->building_entered_from_yx = unit->position->GetY() * 0x100 + unit->position->GetX();
            if (g_Director->config.LogMode & SVL_BUILDINGS) {
                Printf("Player %s entered inn! ID=%u from (%u, %u).",
                       unit->pOwner->name.c_str(),
                       static_cast<uint32_t>(inn->TokenID & 0xFFFF),
                       static_cast<uint32_t>(unit->position->GetX()),
                       static_cast<uint32_t>(unit->position->GetY()));
            }
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                g_Director->net_main.SendScenarioState(unit->pOwner);
                this->SendCampaignInnPreviewUnits(unit->pOwner, ScenarioTownIdFromBuildingType(inn->typeId));
                g_Director->net_main.SendInfoPacket(OPEN_INN, inn->typeId, inn->building_id, unit->pOwner);
                if (unit->pOwner != nullptr) {
                    unit->pOwner->ResetAfkTimer();
                }
                break;
            }
            inn->UpdateQuests(unit);
            if (unit->pOwner != nullptr) {
                unit->pOwner->ResetAfkTimer();
            }
            break;
        }

    case CLIENT_SCENARIO_ACTION:
        CheckPacketType(pkt, "Packet2Dwords");
        {
#ifndef A2CLIENT
            if (!g_Director->players) {
                break;
            }
#endif
            player = g_Director->players->FindById(packet_2dwords->from_player_id);
            if (player != nullptr) {
                this->HandleClientScenarioAction(player, static_cast<uint32_t>(packet_2dwords->param1), static_cast<uint32_t>(packet_2dwords->param2));
            }
            break;
        }

    case REQUEST_MAP_INFO:
        CheckPacketType(pkt, "Packet2Dwords");
        {
#ifndef A2CLIENT
            if (!g_Director->players) {
                break;
            }
#endif
            player = g_Director->players->FindById(packet_2dwords->from_player_id);
            if (player) {
                this->SendMapInfo(player);
            }
            break;
        }

    case EXIT_INN:
        CheckPacketType(pkt, "Packet2Dwords");
        {
            Unit* unit = this->FindPlayerUnit(packet_2dwords->from_player_id, packet_2dwords->param1);
#ifndef A2CLIENT
            if (!unit || !unit->IsHumanoid() || !unit->inventory || !unit->position) {
                break;
            }
#else
            if (!unit) {
                break;
            }
#endif
            #ifndef A2CLIENT
            Inn* inn = this->FindInnFor(unit);
            #else
            Inn* inn = this->FindInnAt(unit->position);
            #endif
            if (!inn) {
                break;
            }
#ifndef A2CLIENT
            // left_inn hook (5063B6)
            if (g_Director->config.LogMode & SVL_BUILDINGS) {
                Printf("Player %s left inn.", unit->pOwner->name.c_str());
            }
#endif
            inn->RemoveUnit(static_cast<Humanoid*>(unit), packet_2dwords->param2);
            if (this->IsCampaignMode() && g_Director->campaign.is_city) {
                this->ClearCampaignInnPreviewUnits(unit->pOwner);
            }
            std::string m;
            m = StrFormat("Exit inn: player %d, unit %d, field: %x", packet_2dwords->from_player_id, packet_2dwords->param1, packet_2dwords->param2);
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

            if (this->loaded_map_data.empty()) {
                break;
            }

            int32_t file_start = packet_2dwords->param1;
            int32_t file_length = static_cast<int32_t>(this->loaded_map_data.size());
            if (file_start < 0 || file_start > file_length) {
                break;
            }

            PacketFileChunk& resp = g_Director->packets.packet_file_chunk;
            resp.to_player_id = player->player_id;
            resp.id = FILE_CHUNK;

            // Copy the map file name into preamble (prefix campaign missions so downloads
            // land in maps\campaign_a2_<id>.alm instead of cluttering maps\<id>.alm).
            std::string tail = FsFilename(this->current_map_name);
            if (this->IsCampaignMode() && this->map_loader.is_scenario != 0) {
                tail = "campaign_a2_" + tail;
            }
            std::strncpy(reinterpret_cast<char*>(resp.preamble), tail.c_str(), sizeof(resp.preamble) - 1);
            resp.preamble[sizeof(resp.preamble) - 1] = '\0';

            constexpr int32_t kMaxChunkSize = static_cast<int32_t>(sizeof(resp.var_data)); // 64 KiB
            int32_t chunk_size = kMaxChunkSize;
            if (file_length - file_start < kMaxChunkSize) {
                chunk_size = file_length - file_start;
            }

            resp.offset = file_start;
            resp.total_length = file_length;
            resp.count = chunk_size;
            if (chunk_size > 0) {
                std::memcpy(resp.var_data, this->loaded_map_data.data() + file_start, static_cast<size_t>(chunk_size));
            }

            g_Director->net_main.QueuePacketSend(&resp);
            g_Director->net_main.SendTickPacket(player);
            if (NetClientPeer* cli = g_Director->net_main.GetClientByPlayerID(player->player_id)) {
                cli->SendData();
            }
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
            g_Director->DefaultShop().GenerateAssortment();
        }
        break;

    case SET_DIPLOMACY: // Diplomacy bulk update
        CheckPacketType(pkt, "PacketTerrain");
        {
            if (!g_Director->world || !g_Director->players ||
                (g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE &&
                 g_Director->server_config.gameType != GAME_TYPE_ARENA &&
                 g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN)) {
                break;
            }

            player = g_Director->players->FindById(packet_terrain->from_player_id);
            if (!player) {
                break;
            }

            int32_t count = packet_terrain->count;
            if (count < 0 || count > 0x10000 || player->player_id >= 70) {
                break;
            }

            // Copy packet_terrain->buf before iterating: SendVisibilityState()
            // below reuses the PacketTerrain::Inst singleton and overwrites buf.
            std::vector<uint16_t> modification_copy;
            modification_copy.resize(count);
            if (count > 0) {
                memcpy(modification_copy.data(), packet_terrain->buf, static_cast<size_t>(count) * 2);
            }
            const uint16_t* modification = modification_copy.data();
            const bool is_campaign = (g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN);
            bool resync_sender = false;

            for (Player* other : g_Director->players->list) {
                if (!other) {
                    break;
                }

                int32_t other_id = other->player_id;
                if (other == player || other_id < 0 || other_id >= count || other_id >= 70) {
                    continue;
                }

                if (is_campaign && other->is_ai != 0) {
                    continue;
                }

                uint8_t req_val = static_cast<uint8_t>(modification[other_id] & 0x17);
                ApplyPlayerDiplomacyTransition(player, other, req_val);
                if (g_Director->world->diplomacy.diplomacy[player->player_id][other_id] != req_val) {
                    resync_sender = true;
                }
            }

            if (resync_sender) {
                g_Director->net_main.SendVisibilityState(player);
            }
            break;
        }

    case SET_PARAMETER: // Player parameter change
        CheckPacketType(pkt, "Packet2Dwords");
        {
            if (!g_Director->world) {
                break;
            }
            player = this->FindPlayerById(packet_2dwords->from_player_id);
            if (!player) {
                break;
            }

            int32_t param_type  = packet_2dwords->param1;
            int32_t param_value = packet_2dwords->param2;

            if (param_type >= set_param_op::hotkey_broadcast) {
                std::string msg;
                msg = StrFormat("Request to set unknown parameter %d unprocessed", param_type);
                LogMessage(msg);
                break;
            }

            int32_t val;

            switch (param_type) {
            case set_param_op::wimpy_mode:
                val = (param_value == 1) ? 10 : (param_value == 2) ? 30 : 0;
                g_Director->world->SetWithdrawThresholds(0, val * 2, val * 3, player);
                g_Director->world->SetWimpyThresholds(val, val, val, player);
                break;
            case set_param_op::formation:
                val = (param_value == 0) ? 0 : (param_value == 1) ? 2 : 1;
                g_Director->world->SetFormation(player, val);
                break;
            case set_param_op::autobuff: // Autobuff mask
                if (player->settings) {
                    player->settings->autobuff_mask = static_cast<uint8_t>(param_value);
                }
                break;
            case set_param_op::active_spell: {
                    Unit* unit = this->FindPlayerUnit(packet_2dwords->from_player_id, static_cast<uint16_t>(param_value));
#ifndef A2CLIENT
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
                        g_Director->net_main.SendUnitUpdate(human, human->pOwner, UNIT_UPD_SPELLS, EQUIP_SLOTS_ALL, 0, 0);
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
                        g_Director->net_main.SendUnitUpdate(human, human->pOwner, UNIT_UPD_SPELLS, EQUIP_SLOTS_ALL, 0, 0);
                    }
#endif
                    break;
                }
            default: {
                std::string msg;
                msg = StrFormat("Request to set unknown parameter %d unprocessed", param_type);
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
            g_Director->net_main.SendTickPacket(human->pOwner);

            if (GetTicksMs() - human->pOwner->last_save_tick > 15000) {
                this->SaveCharacter(human);
            }
        }
        break;
#else
            CheckPacketType(pkt, "Packet2Dwords");
            player = this->FindPlayerById(packet_2dwords->from_player_id);
            if (!player || !player->main_unit) {
                break;
            }

            if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE && (player->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
#ifdef A2TANGAR_HAT
                // imp_CheckShield hook (506A53): only grant JOIN_MAP spawn buffs once per map session.
                bool allow_join_buffs = false;
                PlayerInfo* pi = PI_Get(player);
                if (pi != nullptr && !pi->Casted) {
                    pi->Casted = true;
                    allow_join_buffs = true;
                } else {
                    Printf("Warning: player %s tried to use shield bug!", player->name.c_str());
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
                    delete eff;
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
                    delete eff;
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
                    delete eff;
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
                    delete eff;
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
                    delete eff;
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
                    delete eff;
                }
                }
            }

#ifdef A2TANGAR_HAT
            // imp_GMNoClip hook (5070EC): re-apply the noclip footprint clear
            // on return-to-map, then the full unit update
            TangarCheckPlayerNoClip(player);
#else
            g_Director->net_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
#endif
            if ((player->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                player->main_unit->ReturnToMap();
            }
            g_Director->net_main.SendGameInfo(g_Director->server_config.game_speed, player);
            break;
#endif
        }

    case CHEAT_SUMMON:
        CheckPacketType(pkt, "PacketJoin");
        {
            if (this->multiplayer != 0) {
                break;
            }
#ifndef A2CLIENT
            if (!g_Director->players) {
                break;
            }
#endif
            player = g_Director->players->FindById(packet_join->from_player_id);
            if (!player || !player->main_unit) {
                break;
            }

            int32_t idx = packet_join->__as_dword;
            if (idx <= 0 || idx >= IntSize(GetGameDataRes().humans)) {
                break;
            }

            Human* new_unit = this->SummonUnit(&GetGameDataRes().humans[idx].name, player->main_unit, 1);
            if (new_unit) {
                new_unit->name = std::string(packet_join->name);
                g_Director->net_main.SendUnitUpdate(new_unit, new_unit->pOwner, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
            }
            break;
        }

    case REQUEST_UNITS_RESEND:
        CheckPacketType(pkt, "Packet");
        {
#ifndef A2CLIENT
            if (!g_Director->players) {
                break;
            }
#endif
            player = g_Director->players->FindById(pkt->from_player_id);
            if (player) {
                g_Director->net_main.ResendPlayerUnits(player);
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
            if (!g_Director->world || (this->IsCampaignMode() && g_Director->campaign.is_city)) {
                break;
            }
            player = this->FindPlayerById(pkt->from_player_id);
            if (player) {
                player->ResetAfkTimer();

                if (player->main_unit && player->main_unit->hp > -1) {
#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
                    // self_damage hook (5084F5): don't attribute self-damage
                    // (zero damage_by / last_hit_by before the hit processes)
                    player->main_unit->last_hit_by = nullptr;
#endif
                    player->main_unit->hp -= 1;
                    g_Director->net_main.SendLevelUp(player->main_unit, 1);
                }
            }
            break;
        }

    case CHAT: // Chat message.
        CheckPacketType(pkt, "PacketJoin");
        {
#ifndef A2CLIENT
            // chat_crash_fix hook (50716D): control characters in the chat
            // text are replaced with spaces before further processing
            for (char* p = packet_join->name; *p != '\0'; p++) {
                if ((uint8_t)*p < 0x20) {
                    *p = ' ';
                }
            }
#endif
            std::string msg(packet_join->name);
            if (msg.empty()) {
                break;
            }

#ifndef A2CLIENT
            if (!g_Director->players) {
                break;
            }
#endif
            player = g_Director->players->FindById(packet_join->from_player_id);
            if (!player) {
                break;
            }

            uint8_t chat_type = packet_join->token_id;   // chat type (byte 0xb)
            uint8_t recipient_id = packet_join->player_id;  // private message target (byte 0xa)

            const bool is_chat_broadcast_cmd = (msg.size() >= 2 && msg[0] == '#' && (msg[1] == '!' || msg[1] == '@'));
            const ServerLogCategory chat_category = (msg[0] == '#' && !is_chat_broadcast_cmd)
                ? ServerLogCategory::kAll
                : ServerLogCategory::kChat;
#ifndef A2CLIENT
            // chat_log hook (50721C): format ally ("--> ") and private (">>>") chat lines.
            {
                char chat_line[5000];
                if (chat_type == CHAT_TYPE_ALLIES) {
                    std::snprintf(chat_line, sizeof(chat_line) - 1, "--> %s: %s", player->name.c_str(), msg.c_str());
                } else if (chat_type == CHAT_TYPE_PRIVATE) {
                    Player* to_player = g_Director->players->FindById(recipient_id);
                    const char* to_name = (to_player != nullptr) ? to_player->name.c_str() : "(null)";
                    std::snprintf(chat_line, sizeof(chat_line) - 1, "%s >>> %s: %s", player->name.c_str(), to_name, msg.c_str());
                } else {
                    std::snprintf(chat_line, sizeof(chat_line) - 1, "%s: %s", player->name.c_str(), msg.c_str());
                }
                chat_line[sizeof(chat_line) - 1] = '\0';
                PostConsoleLine(chat_line, chat_category);
            }
#else
            PostConsoleLine((player->name + ": " + msg).c_str(), chat_category);
#endif

            if (msg[0] == '#') {
                if (this->IsCampaignMode() && this->HandleCampaignChatCommand(player, msg)) {
                    break;
                }
                this->CheatCommand(player, msg);
                break;
            }

#ifndef A2CLIENT
            // public_chat/private_chat/shout_chat hooks: mute system - a
            // per-player timed mute (PI UnmuteDate) or the global SVF_MUTED
            // server flag suppress the message; GMs (GMF_ANY) bypass the
            // global flag only
            PlayerInfo* pi = PI_Get(player);
            if ((pi != nullptr && pi->UnmuteDate != 0 && time(nullptr) < (time_t)pi->UnmuteDate) ||
                ((g_Director->config.ServerFlags & SVF_MUTED) != 0 && (player->flags & GMF_ANY) != GMF_ANY)) {
                break;
            }
#endif

            PacketJoin out;
            out.id = packet_join->id;
            out.__as_dword = (uint32_t)(packet_join->from_player_id & 0xFF) | ((uint32_t)chat_type << 8);

            switch (chat_type) {
            case CHAT_TYPE_REGULAR: // Regular message: send to all non-AI players within range.
#ifndef A2CLIENT
                if (player->main_unit == nullptr || player->main_unit->position == nullptr) {
                    break;
                }
#endif
                for (auto node = g_Director->players->list.begin(); node != g_Director->players->list.end();) {
                    Player* other = *node++;
                    if (other->is_ai) { // the binary skips AI players here (50764a)
                        continue;
                    }
#ifndef A2CLIENT
                    // public_chat_2 hook: don't deliver to players without a
                    // main unit, or phased-out units (attrs bit 8)
                    if (other->main_unit == nullptr || other->main_unit->position == nullptr || (other->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                        continue;
                    }
#endif
                    if (player->main_unit->position->Distance(other->main_unit->position) <= g_Director->server_config.chat_range) {
                        out.to_player_id = other->player_id;
                        strcpy(out.name, packet_join->name);
                        g_Director->net_main.QueuePacketSend(&out);
                    }
                }
                break;
            case CHAT_TYPE_ALLIES: // Allies: send to players with diplomacy bit 2 set toward sender.
#ifndef A2CLIENT
                if (g_Director->world == nullptr || player->player_id >= 32) {
                    break;
                }
#endif
                for (auto node = g_Director->players->list.begin(); node != g_Director->players->list.end();) {
                    Player* other = *node++;
                    if (other->is_ai) { // the binary skips AI players here (507489)
                        continue;
                    }
#ifndef A2CLIENT
                    // private_chat_2 hook: don't deliver to players without a
                    // main unit, or phased-out units (attrs bit 8)
                    if (other->main_unit == nullptr || (other->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                        continue;
                    }
#endif
                    if ((g_Director->world->diplomacy.diplomacy[player->player_id][other->player_id] & DIPLO_ALLIANCE) != 0) {
                        out.to_player_id = other->player_id;
                        strcpy(out.name, packet_join->name);
                        g_Director->net_main.QueuePacketSend(&out);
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
                g_Director->net_main.QueuePacketSend(&out);
#ifndef A2CLIENT
                // private_chat_3 hook: don't deliver to a recipient whose
                // unit is missing or phased out (the sender CC stands)
                Player* recipient = g_Director->players->FindById(recipient_id);
                if (recipient == nullptr || recipient->main_unit == nullptr || (recipient->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) != 0) {
                    break;
                }
#endif
                // Deliver to target.
                out.to_player_id = (uint16_t)recipient_id;
                g_Director->net_main.QueuePacketSend(&out);
                break;
            }
            case CHAT_TYPE_YELL: // Yell: global with cooldown.
                if (player->shout_cooldown == 0) {
                    out.from_player_id = player->player_id;
                    out.player_id = player->player_id;
                    out.token_id = chat_type;
                    out.to_player_id = 0;
                    strcpy(out.name, packet_join->name);
                    g_Director->net_main.QueuePacketSend(&out);
                    player->shout_cooldown = g_Director->server_config.shout_delay;
                } else {
                    g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_SHOUT_COOLDOWN, player->shout_cooldown, player);
                }
                break;
            case CHAT_TYPE_GLOBAL: // Global broadcast (no cooldown)
                out.from_player_id = player->player_id;
                out.player_id = player->player_id;
                out.token_id = chat_type;
                out.to_player_id = 0;
                strcpy(out.name, packet_join->name);
                g_Director->net_main.QueuePacketSend(&out);
                break;
            default:
                break;
            }
            break;
        }

    case ANNOUNCEMENT: // Server-wide announcement
        CheckPacketType(pkt, "PacketJoin");
        {
#ifndef A2CLIENT
            if (this->multiplayer != 0) {
                break;
            }
#endif
            // WAT: Vanilla builds a local announcement packet but then sends the ORIGINAL packet. We send the constructed announcement instead.
            PacketJoin announcement;
            announcement.id = ANNOUNCEMENT;
            std::strncpy(announcement.name, packet_join->name, 1023);
#ifndef A2CLIENT
            announcement.name[1023] = '\0';
#endif
            g_Director->net_main.QueuePacketSend(&announcement);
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
                g_Director->net_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
                g_Director->net_main.SendTickPacket(player);
                break;
            }

            if (this->save_on_server == 0) {
                if (this->multiplayer != 0) {
                    char chr_path[256];
                    char lock_path[256];
                    lock_path[0] = '\0';
                    if (!player->login.empty()) {
                        snprintf(chr_path, sizeof(chr_path), "%schr\\%s\\%u%u.a2c", g_Director->server_config.chr_base.c_str(), player->login.c_str(), player->hat_player_id, player->flags);
                        snprintf(lock_path, sizeof(lock_path), "%schr\\%s\\lockflag", g_Director->server_config.chr_base.c_str(), player->login.c_str());
                    } else {
                        snprintf(chr_path, sizeof(chr_path), "%u%u.a2c", player->hat_player_id, player->flags);
                    }

                    DiskFile file;
                    TextFile lock_file;
                    if (lock_path[0] == '\0' || !file.Open(lock_path, BinaryFile::kRead)) {
                        if (file.Open(chr_path, BinaryFile::kRead)) {
                            uint32_t file_len = static_cast<uint32_t>(file.GetLength());
                            if (file_len > sizeof(packet_data->data)) {
                                file_len = sizeof(packet_data->data);
                            }
                            packet_data->count = file_len;
                            file.Read(packet_data->data, file_len);
                            file.Close();
                            void* buf = malloc(packet_data->count);
                            memcpy(buf, packet_data->data, packet_data->count);
                            unit = this->LoadCharacter(buf, packet_data->count, player);
                        }
                        if (lock_path[0] != '\0' && lock_file.Open(lock_path, TextFile::kWrite)) {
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
                    g_Director->net_main.SendInfoPacket(JOIN_ERROR, 0xB, 0, player);
                    g_Director->net_main.SendTickPacket(player);
                    player->Deactivate();
                    break;
                } else {
                    LogMessage("Invalid character joined the game.");
                    unit = this->CreatePlayerCharacter(player, 25, 25, 25, 25, 1, 1);
                    g_Director->net_main.SendTickPacket(player);
                    break;
                }
            }

            unit->building_id = BldIdSet_AllocBit() & 0xFFFF;
            unit->pOwner = player;
            player->main_unit = unit;
            player->unit_list->AddTail(unit);

            Group* grp = new Group();
            player->group_list->groups.push_back(grp);
            grp->AddUnit(unit);

            g_Director->net_main.SendUnitUpdate(unit, unit->pOwner, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
            g_Director->net_main.SendTickPacket(unit->pOwner);
            g_Director->net_main.SendKillStats(0, unit->pOwner);

            if (unit->has_flagged_item != 0) {
                g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_FLAGGED, player->player_id, nullptr);
                std::string msg;
                msg = StrFormat("Cheating detected! Player: %s file: %u%u.a2c", player->name.c_str(), player->hat_player_id, player->flags);
                LogMessage(msg);
            }
            break;
        }
#else
        player = this->FindPlayerById(packet_data->from_player_id);
        if (player != nullptr && player->main_unit != nullptr) {
            g_Director->net_main.SendUnitUpdate(player->main_unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
        }
        break;
#endif

    case LATENCY: // Set network latency for this connection?
        CheckPacketType(pkt, "PacketDword");
        {
            int32_t latency = packet_dword->value;
            if (latency == 0 || (50 <= latency && latency <= 10000)) {
                NetClientPeer* ns2 = g_Director->net_main.GetClientByLowUid(packet_dword->from_player_id);
                if (ns2) {
                    g_Director->ll_driver.SetLatency(ns2->uid, latency);
                }
            }
            break;
        }

    case HAT_TICKET: // Reconnect?
        CheckPacketType(pkt, "Packet2Dwords");
        {
            // Only handle if this connection has not yet claimed a player (ns2->is_claimed == 0)
            NetClientPeer* ns2 = g_Director->net_main.GetClientByLowUid(packet_2dwords->from_player_id);
            if (!ns2 || ns2->is_claimed != 0) {
                break;
            }

            // Find the target player by two identity fields carried in the packet
#ifndef A2CLIENT
            if (!g_Director->players) {
                break;
            }
#endif
            Player* target = g_Director->players->FindByHatCharId(packet_2dwords->param1, packet_2dwords->param2);
            // Only proceed if the target player has no active NetClientPeer yet
            if (target && g_Director->net_main.GetClientByPlayerID(target->player_id) == nullptr) {
                ns2->player_id = target->player_id;
                ns2->is_claimed = 1;
                ns2->str = target->login;
                g_Director->net_main.SendSpectatorState(ns2);
            }
                break;
        }
    }
}





// server: none (client: 4f9a78) - Allods2.exe Join Player
void Server::Allods2_JoinPlayer(int32_t id, int32_t arg, std::string name, NetClientPeer* client, uint32_t params) {
    //Allods2.exe 4f9a78    Join Player
    if (name.empty()) {
        std::string str;
        str = StrFormat("Illegal player %s ID: %d", name.c_str(), id);
        LogMessage(str);

        this->JoinErrorSend(client, 1, "Your name too short. At least 1 letter required.");
        return;
    }

    if (name == "Self" && this->multiplayer == 0) {
        name = g_Director->players->list.front()->name;
    }

    std::string nickname = name;

    int pipe_pos = StrFind(nickname, '|');

    if (pipe_pos != -1) {
        nickname = StrLeft(nickname, pipe_pos);
    }

    if (this->multiplayer) {
        for (int i = 0; i < IntSize(g_Director->server_config.banned_names); i++) {
            if (nickname == g_Director->server_config.banned_names[i]) {
                std::string str;
                str = StrFormat("Player %s rejected (banned name)", name.c_str());
                LogMessage(str);

                this->JoinErrorSend(client, 2, "Restricted name. Try different.");
                return;
            }
        }

        if (g_Director->ll_driver.provider == PROVIDER_HAT_TCP) {
            for (std::string banIP : g_Director->server_config.banned_ips) {
                if (false) { //banIP == )
                    std::string str;
                    str = StrFormat("Player %s rejected (banned ip)", name.c_str());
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

    for (auto pos = g_Director->players->list.begin(); pos != g_Director->players->list.end();) {
        Player* pl = *pos++;
        if (pl->name == name) {
            if ((pl->hat_player_id != id || pl->flags != arg || g_Director->net_main.GetClientByPlayerID(pl->player_id) != nullptr) 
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

        if (this->MapLevel != -1 && g_Director->ll_driver.provider != PROVIDER_HAT_TCP) {
            if (strong > this->MapLevel) {
                this->JoinErrorSend(client, 14, "Character is too strong for this map.");

                std::string str;
                str = StrFormat("Player %s rejected(too strong for this map)", name.c_str());
                LogMessage(str);                
                return;
            }
            if (weak < this->MapLevel) {
                this->JoinErrorSend(client, 15, "Character is too weak for this map.");

                std::string str;
                str = StrFormat("Player %s rejected (too weak for this map)", name.c_str());
                LogMessage(str);
                return;
            }
        }

        std::string str;
        str = StrFormat("Player %s returns to game.", player->name.c_str());
        LogMessage(str);

        player->drop_deadline_tick16 = 0;
    } else {
        player_not_exist = true;

        if (this->MapLevel != -1) {
            if (strong > this->MapLevel) {
                this->JoinErrorSend(client, 14, "Character is too strong for this map.");

                std::string str;
                str = StrFormat("Player %s rejected(too strong for this map)", name.c_str());
                LogMessage(str);
                return;
            }
            if (weak < this->MapLevel) {
                this->JoinErrorSend(client, 15, "Character is too weak for this map.");

                std::string str;
                str = StrFormat("Player %s rejected (too weak for this map)", name.c_str());
                LogMessage(str);
                return;
            }
        }

        if (cd_flag == 0) {
            int cds = g_Director->players->CountCD();
            if (this->send_full_state == 0) {
                cds++;
            }

            int humans = g_Director->players->CountHumanPlayers();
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

            for (Player* pl : g_Director->players->list) {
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

    PacketJoin& pkt = g_Director->packets.packet_join;
    strcpy(pkt.name, player->name.c_str());
    pkt.id = PLAYER_INFO;
    pkt.to_player_id = 0;
    pkt.player_id = player->player_id;
    pkt.token_id = player->token_id;
    pkt.color = player->color_slot - 1;
    pkt.flags = (player_not_exist ? 2 : 0) | (player->is_ai != 0 ? 1 : 0);

    g_Director->net_main.QueuePacketSend(&pkt);

    LogMessage("Player " + name + " joined.");

    if (player_not_exist) {
        g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_JOINED_NEW, player->player_id, nullptr);
    } else {
        g_Director->net_main.SendTeamNotify(TEAM_NOTIFY_PLAYER_JOINED, player->player_id, nullptr);
    }

    player->AddMoney(0, 1);

    g_Director->net_main.SendExistingPlayers(player);

    if (this->has_world_state != 0) {
        g_Director->net_main.SendBarePacket(ENTER_BUILDING, player);
    }
    
    g_Director->net_main.SendTickPacket(nullptr);

    if (this->send_full_state != 0) {
        g_Director->net_main.SendAllData();
    }
}

// 4fc4f3 (client: 4f992b)
void Server::JoinErrorSend(NetClientPeer* client, int32_t error_code, const std::string& str) {
    g_Director->net_main.SendAllData();
    Player pl;
    pl.player_id = 9999;
    client->player_id = 9999;
    if (!str.empty()) {
        g_Director->net_main.AnnouncePlayerName(str, &pl);
    }
    g_Director->net_main.SendInfoPacket(JOIN_ERROR, error_code, 0, &pl);
    g_Director->net_main.SendTickPacket(&pl);
    g_Director->net_main.SendAllData();
    pl.player_id = 0;
}


// 500792 (client: 4fb0f3) - not used in server, but used in Allods2
Player* Server::Allods2_CreatePlayer(std::string name) {
    Player* player = nullptr;
    if (this->multiplayer == 0) {
        player = g_Director->players->FindByName("Self");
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
        g_Director->players->AddPlayer(player);
    }

    return player;
}

// 4f0bef (client: none) - Connect to hat server
int32_t Server::ConnectToHat() {
    // imp_NetLayer_FirstConnect (4F0BEF): prepare the HAT control connection
    // endpoints whenever the server prepares its HAT connection.
    tangar_hat::NetHatPrepare();
    if (g_Director->ll_driver.provider != PROVIDER_HAT_TCP) {
        return 0;
    }

    if (g_Director->hat_ll_driver.listen_socket.is_in_use == 1) {
        return 1;
    }

    LogMessage("Connecting to hat...");

    int result = g_Director->hat_ll_driver.PrepareForConnect(g_Director->server_config.hat_address.c_str(), nullptr);
    if (result != 0) {
        result = g_Director->hat_ll_driver.Connect(g_Director->server_config.server_name.c_str(), nullptr);
    }

    if (result == 0) {
        LogMessage("Connection to hat failed.");
        return 0;
    }

    LogMessage("Connected. Logging in...");
    g_Director->hat_connector.ProcessConnections();
    g_Director->hat_connector.SendHatLogin(g_Director->server_config.ip_address, g_Director->server_config.server_id);
    return 1;
}

// 4f0ecf (client: none)
void Server::HatKeepaliveTick() {
    if (this->hat_disconnect_tick != 0 || this->hat_logged_in != 0) {
        return;
    }

    uint32_t tick_count = GetTicksMs();

    if (tick_count - this->hat_announce_tick > 60000) {
        this->hat_announce_tick = tick_count;

        if (g_Director->players->CountHumanPlayers() == 0 || g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE) {
            g_Director->hat_connector.SendHatKeepalive(0);
        } else {
            Player* player = nullptr;
            do {
                this->hat_announce_player_index += 1;
                if (this->hat_announce_player_index > 31) {
                    this->hat_announce_player_index = 16;
                }
                player = g_Director->players->FindById(this->hat_announce_player_index);
            } while (player == nullptr);

            std::string login(player->login);
            DiskFile file;
            std::string filename = g_Director->server_config.chr_base + login;

            if (file.Open(filename.c_str(), BinaryFile::kRead, nullptr)) {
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
                    if (!this->FileList.empty()) {
                        VecRemoveAt(this->FileList, 0);
                    }
                    return;
                }

                file.Seek(0, BinaryFile::kBegin);

                size_t file_size = file.GetLength();
                void* file_data = malloc(file_size);
                file.Read(file_data, file_size);

                g_Director->hat_connector.SendHatMessage(basic_info->id1, basic_info->id2, login, file_data, file_size, 0);
                free(file_data);
#ifndef A2TANGAR_HAT
                // skip_updating_character_log hook (4F117E): dropped from the
                // production log
                LogMessage("Updating character data file for " + login);
#endif
                file.Close();
            }
        }
    }

    if (this->FileList.empty()) {
        return;
    }

    if (this->hat_upload_tick != 0 && tick_count - this->hat_upload_tick <= 15000) {
        return;
    }

    std::string login(this->FileList[0]);
    DiskFile file;
    std::string filename = g_Director->server_config.chr_base + login;

    if (file.Open(filename.c_str(), BinaryFile::kRead, nullptr)) {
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
            VecRemoveAt(this->FileList, 0);
            return;
        }

        file.Seek(0, BinaryFile::kBegin);

        size_t file_size = file.GetLength();
        void* file_data = malloc(file_size);
        file.Read(file_data, file_size);

        g_Director->hat_connector.SendHatCharData(basic_info->id1, basic_info->id2, login, file_data, file_size, 0);
        free(file_data);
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
    g_Director->building_id_set.Clear();

#if defined(A2CLIENT) && defined(_WIN32)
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

    g_Director->server = this;

    g_Director->net_main.SetLLDriver(&g_Director->ll_driver);

#ifndef A2CLIENT
    if (mode == 0) {
        g_Director->hat_connector.SetLLDriver(&g_Director->hat_ll_driver);
        g_Director->hat_ll_driver.hl_driver = &g_Director->hat_connector;
        g_Director->hat_ll_driver.ResetProvider(PROVIDER_HAT_TCP);
    }
#endif

    if (GetGameDataRes().ParseWorldIn("World\\Data\\") != 0) {
        return 2;
    }

#ifndef A2CLIENT
    if (!this->IsCampaignMode() && GetGameDataRes().magics[3].Values()[0].mana_cost < 200) {
        return 2;
    }
#endif

    this->spells[0] = nullptr;

    for (int i = 1; i < 30; i++) {
        this->spells[i] = new Spell(i);
    }

    g_Director->server_units = new UnitList();
    g_Director->unit_pool = new UnitList();

    this->object_lists->units_list = new UnitList();

    g_Director->players = new PlayersList();

    for (int j = 0; j < 32; j++) {
        for (int i = 0; i < 32; i++) {
            g_Director->somewords[j][i] = 0;
        }
    }

#ifndef A2CLIENT
    this->FileList.clear();

    std::string pattern = g_Director->server_config.chr_base + "*.";
    for (const DirEntry& entry : FindMatchingFiles(pattern)) {
        if (!entry.is_directory) {
            this->FileList.push_back(entry.filename);
        }
    }

    if (!this->FileList.empty()) {
        std::string str;
        str = StrFormat("%d unsent characters found. Ordered to return to hat.", IntSize(this->FileList));
        LogMessage(str);
    }
#endif

    // imp_ServerStarted callback (4F09DB, srvmgr_new.cpp OnInitializeServer)
    tangar_crash::SetExceptionFilter();
    g_Director->config.ExitingCleanly = false;
    g_Director->config.MapLoaded = false;
    g_Director->config.ServerStarted = true;
    {
        std::string title;
        title = StrFormat("Server ID %u (map not loaded)", g_Director->config.ServerID);
        if (g_Director->ui != nullptr) {
            g_Director->ui->SetTitle(title.c_str());
        }
    }
    Printf("Server started (version: %s).", (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') ? g_BuildVersion : "unknown");

    return 0;
}

// Save a player's character data to file.
// 4EE028 client 4f2c57
// 4ee028 (client: 4f2c57)
void Server::SaveCharacter(Humanoid* humanoid) {
#ifdef A2CLIENT
    if (g_Director->server->save_on_server || g_Director->server->multiplayer == 0)
        return;
#endif
#ifndef A2CLIENT
    if (humanoid == nullptr || humanoid->pOwner == nullptr || !humanoid->IsHumanoid() || humanoid->inventory == nullptr) {
        return;
    }
#endif

    Player* player = humanoid->pOwner;
    player->last_save_tick = GetTicksMs();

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
    strncpy(basic_info.nick, player->name.c_str(), sizeof(basic_info.nick) - 1);
    basic_info.nick[sizeof(basic_info.nick) - 1] = '\0';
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
    auto pos = humanoid->inventory->items.begin();
    while (pos != humanoid->inventory->items.end()) {
        Item* item = *pos++;
        item->StoreToPacket(&inv_pkt, 0);
        inv_pkt.entry_count++;
    }

    // Format filename and save
    std::string filename;
#ifndef A2CLIENT
    if (player->login.empty() || player->login == "." || player->login == ".." ||
        player->login.find('/') != std::string::npos || player->login.find('\\') != std::string::npos) {
        LogMessage("Refusing to save character with empty/invalid login.");
        return;
    }
    filename = StrFormat("%s%s", g_Director->server_config.chr_base.c_str(), player->login.c_str());
#else
    if (player->login.empty()) {
        filename = StrFormat("%u%u.a2c", player->hat_player_id, player->flags);
    }
    else {
        filename = StrFormat("%schr\\%s\\%u%u.a2c", g_Director->server_config.chr_base.c_str(), player->login.c_str(), player->hat_player_id, player->flags);
        std::error_code ec;
        if (!std::filesystem::exists(filename.c_str(), ec)) {
            std::string dir = g_Director->server_config.chr_base + "chr\\" + player->login;
            std::filesystem::create_directory(dir.c_str(), ec);
        }
    }
#endif

    // part_of_save_char hook (4EE563): log character save start under SVL_SAVES.
    if (g_Director->config.LogMode & SVL_SAVES) {
        log_format("Saving character to file \"%s\"...\n", filename.c_str());
    }
    WritePlayerFile(filename.c_str(), &basic_info, &stats, player->kill_stats, &equip_pkt, &inv_pkt, nullptr, 0);
}


bool Server::LoadMapFileData(const std::string& alm_path) {
    this->loaded_map_data.clear();

    ResArchiveFile file;
    if (!file.Open(alm_path.c_str(), BinaryFile::kRead | BinaryFile::kShareDenyWrite, nullptr)) {
        return false;
    }

    const uint64_t len = file.GetLength();
    if (len > static_cast<uint64_t>(INT32_MAX)) {
        file.Close();
        return false;
    }

    this->loaded_map_data.resize(static_cast<size_t>(len));
    if (len > 0) {
        const uint32_t bytes_read = file.Read(this->loaded_map_data.data(), static_cast<uint32_t>(len));
        if (bytes_read < len) {
            this->loaded_map_data.resize(bytes_read);
        }
    }
    file.Close();
    return true;
}

// Load map (or a saved game?)
// 4f1471 (client: 4f44d5) - Load map / saved game
int Server::LoadGame(std::string map_name) {
    // Forget the per-player shop clones before the building list is reloaded.
    ClearShops();
    this->loaded_map_data.clear();
    // imp_LoadingMap callback (4F1471): track the map being loaded.
    g_Director->config.MapLoaded = false;
    {
        std::string title;
        title = StrFormat("Server ID %u (loading map...)", g_Director->config.ServerID);
        if (g_Director->ui != nullptr) {
            g_Director->ui->SetTitle(title.c_str());
        }
    }
    this->gap_0x8c = 0;
    this->game_started = 0;
    this->current_map_name = map_name;

    SrandInit();

    std::string map_code;

    if (this->map_code == 0) {
        std::string lower = this->current_map_name;
        StrMakeLower(lower);
        int ext = StrFind(lower, ".alm");
        if (ext == -1) {
            return 3;
        }
        map_code = StrLeft(lower, ext);
        int code = atoi(map_code.c_str());
        if (code > 0) {
            this->map_code = code;
        }
    } else {
        // I don't get this branch. Looks useless?
        std::string tmp;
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
        if (!this->loaded_map_data.empty()) {
            g_Director->map_file_checksum = CalcBufferChecksum(this->loaded_map_data.data(), this->loaded_map_data.size());
        } else {
            std::string checksum_path = (this->IsCampaignMode() && this->map_loader.is_scenario != 0)
                ? ("Scenario\\" + this->current_map_name)
                : this->current_map_name;
            g_Director->map_file_checksum = CalcFileChecksum(checksum_path);
        }
    }

    this->has_world_state = 1;
    g_Director->net_main.SendBarePacket(ENTER_BUILDING, nullptr);

    this->last_window_ms = 0;
    this->window_ms = 0;
    this->total_ms = 0;
    this->tic16 = 0;
    this->max_window_ms = 0;
    this->map_elapsed_time = 0;
    this->map_elapsed_time2 = 0;

    this->UpdateHatAnnounce();

#ifdef A2CLIENT
    LogMessage("Loaded map \"" + map_name + "\"");
#endif

    TextFile file;
    std::string info_map = g_Director->server_config.chr_base + "info.map";
    if (file.Open(info_map.c_str(), TextFile::kWrite)) {
        std::string content;
        content = StrFormat("%s\n%d\n", map_name.c_str(), g_Director->map_file_checksum);
        file.WriteString(content);
        file.Close();
    }

    for (int j = 0; j < 32; j++) {
        for (int i = 0; i < 32; i++) {
            g_Director->somewords[j][i] = 0;
        }
    }

    g_Director->quest_map.RemovePlayerQuests(0);

    if (IntSize(this->map_loader.drop_locations) < 3 && g_Director->server_config.gameType == GAME_TYPE_ARENA) {
        BuildingsList* building_list = this->object_lists->building_list;
        auto pos = building_list->begin();
        while (pos != building_list->end()) {
            Building* building = *pos++;
            if (dynamic_cast<const Inn*>(building) != nullptr || dynamic_cast<const Shop*>(building) != nullptr) {
                uint8_t x = building->position->GetX();
                uint8_t y = building->position->GetY();
                uint16_t cell = (x - 1) | ((y - 1) << 8);
                this->map_loader.drop_locations.push_back(cell);
            }
        }
    }

    if (g_Director->server_config.gameType == GAME_TYPE_ARENA) {
        this->SetupArenaFileList();
    }
    if (this->IsCampaignMode() && g_Director->campaign.is_city) {
        this->RefreshCampaignCityShops();
    } else if (this->IsCampaignMode() && g_Director->campaign.in_mission) {
        this->current_map_title = ScenarioGetMissionTitle(g_Director->campaign.active_mission_id);
    }

#ifndef A2CLIENT
    {
        // imp_LoadedMap callback (4F191D): track the loaded map & title, update
        // the window title, rebuild PlayerInfo, and clear per-player map votes.
        g_Director->config.CurrentMapName = (this->current_map_name).c_str();
        g_Director->config.CurrentMapTitle = (this->current_map_title).c_str();
        g_Director->config.MapLoaded = true;

        std::string map_title;
        if (g_Director->config.CurrentMapTitle.empty()) {
            g_Director->config.CurrentMapTitle = Basename(g_Director->config.CurrentMapName);
        } else if (g_Director->config.ServerFlags & SVF_PVM) {
            map_title = "PvM: ";
        }
        map_title += g_Director->config.CurrentMapTitle;

        std::string title;
        title = StrFormat("Server ID %u (%s)", g_Director->config.ServerID, map_title.c_str());
        if (g_Director->ui != nullptr) {
            g_Director->ui->SetTitle(title.c_str());
        }
        Printf("Loaded map \"%s\".", g_Director->config.CurrentMapName.c_str());
        PI_Reset();

#ifdef A2TANGAR_HAT
        ClearStapleCells();
        g_Director->map_votes.clear();
#endif
    }
#endif

    return 0;
}

// 4fbb79 (client: 4f967a)
void Server::ServerTic() {
    // imp_ServerTic callback (4FBB79): pump the HAT control connection.
    tangar_hat::NetRegularProc();
    // imp_ServerTic callback, part shared with the patched server: drain the
    // control-directory commands and retry failed main-unit map returns every 5s.
    tangar_ctl::PollControlActions();
    for (int i = 0; i < 32; i++) {
        if (!g_Director->player_info[i].Exists || g_Director->player_info[i].Class == nullptr) {
            continue;
        }
        if (g_Director->player_info[i].Class->is_ai || g_Director->player_info[i].Class->main_unit == nullptr) {
            continue;
        }
        if (g_Director->player_info[i].ShouldReturn && GetTicksMs() - g_Director->player_info[i].LastReturn > 5000) {
            if ((g_Director->player_info[i].Class->main_unit->unit_attrs & Unit::ATTR_PHASED_OUT) == 0 ||
                g_Director->player_info[i].Class->main_unit->ReturnToMap() != 0) {
                g_Director->player_info[i].ShouldReturn = false;
            }
        }
    }

    if (this->has_world_state == 0) {
        return;
    }

    int64_t perf_step_start = g_Director->server_perf.IsEnabled() ? ServerPerfTrace::NowQpc() : 0;

    uint32_t tick_count = GetTicksMs();

    if (tick_count - g_Director->tick_after_5min > 300000) {
        g_Director->tick_after_5min = tick_count;
        this->UpdateHatAnnounce();
    }

    if ((this->tick & 0xf) == 6) {
        g_Director->world->ProcessTick(g_Director->players);
    }

    if ((this->tick & 0xf) == 10) {
        this->ProcessHatConnections();
        this->HatKeepaliveTick();
    }

#ifndef A2CLIENT
    if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
        int teams_ready = g_Director->players->AreTeamsStarted();
        if ((this->tick & 0xff) == 0 && teams_ready == 0) {
            auto ppos = g_Director->players->list.begin();
            while (ppos != g_Director->players->list.end()) {
                Player* player = *ppos++;
                if (player->is_ai == 0 && player->is_in_world != 0 && player->team_ready == 0) {
                    g_Director->net_main.SendTeamNotify(0xb, 0, player);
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
                    g_Director->net_main.SendTeamNotify(i + 0x100, 0, nullptr);
                }
            }

            for (int i = 0; i < 2; i++) {
                if (this->ctf_carrying[i] != 0) {
                    Player* player = g_Director->players->FindById(this->ctf_carrying[i]);
                    if (player == nullptr || player->main_unit == nullptr) {
                        continue;
                    }

                    uint16_t yx = this->map_loader.drop_locations[1 - i];
                    uint8_t unit_x = player->main_unit->position->GetX();
                    if (abs((yx & 0xff) - unit_x) < 3) {
                        uint8_t unit_y = player->main_unit->position->GetY();
                        if (abs((yx >> 8) - unit_y) < 3) {
                            g_Director->net_main.SendTeamNotify(i + 0x106, this->ctf_carrying[i], nullptr);
                            this->UpdateQuestRune(i, 0);

                            auto ppos = g_Director->players->list.begin();
                            while (ppos != g_Director->players->list.end()) {
                                Player* p = *ppos++;
                                if (p->is_ai == 0 && p->team == 1 - i) {
                                    p->frags += g_Director->server_config.flag_score;
                                    this->ctf_score[1-i] += g_Director->server_config.flag_score;
                                }
                            }
                            g_Director->net_main.SendTeamState(0);
                        }
                    }
                }
            }
        }
    }
#endif

    if ((this->tick & 0xf) == 12) {
        g_Director->server_units->RegenTick();
        this->object_lists->UpdateMapObjects();
        g_Director->players->ProcessPlayerTimeouts();
        g_Director->net_main.UpdateConnStats();
        g_Director->quest_map.ProcessDeferredEvents();

        auto pos = g_Director->quest_map.flags.begin();
        while (pos != g_Director->quest_map.flags.end()) {
            uint32_t k, v;
            auto _cur_pos = pos++; k = _cur_pos->first; v = _cur_pos->second;
            Player* p = g_Director->players->FindById(k);
            if (v != 0 && p != nullptr) {
                g_Director->net_main.SendPlayerQuests(&g_Director->quest_map, p, 0);
                if ((v & QuestMap::FLAG_ACCEPTED) != 0) {
                    g_Director->net_main.SendTeamNotify(QuestMap::FLAG_ACCEPTED, 0, p);
                }
                if ((v & QuestMap::FLAG_COMPLETED) != 0) {
                    g_Director->net_main.SendTeamNotify(QuestMap::FLAG_COMPLETED, 0, p);
                }
                if ((v & QuestMap::FLAG_FAILED) != 0) {
                    g_Director->net_main.SendTeamNotify(QuestMap::FLAG_FAILED, 0, p);
                }
                if ((v & QuestMap::FLAG_KILLED_BY_OTHER) != 0) {
                    g_Director->net_main.SendTeamNotify(QuestMap::FLAG_KILLED_BY_OTHER, 0, p);
                }
            }
        }
        g_Director->quest_map.flags.clear();
    }

    this->Tick();
    if ((this->tick & 0xf) == 15) {
        this->MissionResultsTick();
        this->tick16++;
    }

    uint32_t dt = GetTicksMs();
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

    if (perf_step_start != 0) {
        g_Director->server_perf.Record(PerfBucket::kStep, ServerPerfTrace::NowQpc() - perf_step_start);
        g_Director->server_perf.MaybeFlush();
    }
}



// 509010 (client: 50106e)
void Server::ProcessAvailPackets() {
    while (true) {
        Packet* pkt = g_Director->net_main.ReceiveAnyPacket();
        if (!pkt) {
            break;
        }

        this->ProcessClientPacket(pkt);
    }
}

// 50907e (client: 5010a0)
void Server::PumpNetwork() {
    this->ProcessAvailPackets();
    g_Director->net_main.SendTickPacket(nullptr);
    g_Director->net_main.SendAllData();
}

// 4ece8b (client: 4f233b)
Server::Server()
: base_dir(""), object_lists(&g_Director->object_lists) {
    g_Director->world = nullptr;
    g_Director->server_units = nullptr;
    g_Director->unit_pool = nullptr;
    g_Director->players = nullptr;
    g_Director->map = nullptr;

    this->map_loader.srv_stru = this->object_lists;

    this->has_world_state = 0;
    this->send_full_state = 0;
    this->multiplayer = 0;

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
    g_Director->shutdown_in = 0x7fffffff;
    this->map_elapsed_time = 0;
    this->map_elapsed_time2 = 0;
    this->game_speed = 4;
    this->game_tic_time = 62;
    this->game_tic_counter = 0;
    this->last_tic_time = 0x7fffffff;
    this->shutdown_pending = false;
    this->map_reload_requested = false;
}

int32_t Server::SetSpeed(int32_t speed) {
    int32_t old_speed = this->game_speed;

    if (speed < 0) {
        speed = 0;
    }

    if (speed > 8) {
        speed = 8;
    }

    this->game_speed = speed;

    int32_t ticks_per_second = 16;
    switch (this->game_speed) {
    case 0:
        ticks_per_second = 8;
        break;
    case 1:
        ticks_per_second = 10;
        break;
    case 2:
        ticks_per_second = 12;
        break;
    case 3:
        ticks_per_second = 14;
        break;
    case 4:
        ticks_per_second = 16;
        break;
    case 5:
        ticks_per_second = 20;
        break;
    case 6:
        ticks_per_second = 24;
        break;
    case 7:
        ticks_per_second = 28;
        break;
    case 8:
        ticks_per_second = 32;
        break;
    }

    this->game_tic_time = 1000 / ticks_per_second;
    this->game_tic_counter = 0;
    this->last_tic_time = GetTicksMs();
    return old_speed != this->game_speed;
}

// 501b9e (client: 4fbe72)
void Server::DespawnScenarioUnits(int32_t var300, std::vector<uint32_t>& arr) {
    UnitList ulst;
    for (int i = 0; i < IntSize(arr); i++) {
        uint32_t serverID = arr[i] & 0xffff;
        bool bVar7 = true;

        if (serverID < 21 || serverID > 30) {
            bVar7 = false;
        }

        bool bVar2 = false;
        int32_t idx = GetGameDataRes().FindHumanByServerId(serverID * 10 + 10000);
        if (idx == 0) {
            idx = GetGameDataRes().FindMonsterByServerId(serverID * 10 + 10000);
            if (idx) {
                bVar2 = true;
            }
        }

        if (idx == 0) {
            idx = GetGameDataRes().FindHumanByServerId(serverID);
            if (idx == 0) {
                idx = GetGameDataRes().FindMonsterByServerId(serverID);
                bVar2 = true;
            }
        } else {
            for (int i = 1; i < 10; i++) {
                int32_t idd = 0;
                if (bVar2) {
                    idd = GetGameDataRes().FindMonsterByServerId(serverID * 10 + 10000 + i);
                } else {
                    idd = GetGameDataRes().FindHumanByServerId(serverID * 10 + 10000 + i);
                }

                if (idd != 0) {
                    if (bVar2) {
                        idd = GetGameDataRes().FindMonsterByServerId(serverID * 10 + 9998 + var300 / 10);
                    } else {
                        idd = GetGameDataRes().FindHumanByServerId(serverID * 10 + 9998 + var300 / 10);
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
            Player* pl = g_Director->players->list.front();
            for (Unit* u : pl->unit_list->unit_list) {
                if (u->server_id == serverID) {
                    has = true;
                    break;
                }
            }

            if (!has) {
                Human* hm = new Human(GetGameDataRes().humans[idx].name, 1, nullptr);
                hm->server_id = serverID;
                hm->building_id = g_Director->building_id_set.AllocBit();
                hm->pOwner = pl;
                pl->unit_list->AddTail(hm);

                Group* grp = new Group();
                pl->group_list->groups.push_back(grp);
                grp->AddUnit(hm);

                g_Director->world->ResetUnitToHold(hm);
                g_Director->world->ProcessAnimateDeadGroup(grp);
                g_Director->net_main.SendUnitUpdate(hm, pl, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
            }
        } else {
            Player* pl = g_Director->players->list.front();
            Unit* u;
            if (bVar2) {
                u = new Unit(GetGameDataRes().monsters[idx].name);
            } else {
                u = new Human(GetGameDataRes().humans[idx].name, 0, nullptr);
            }
            u->server_id = serverID;
            u->pOwner = pl;
            ulst.AddTailAllocId(u);
            g_Director->net_main.SendUnitUpdate(u, pl, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
        }
    }

    for (auto it = ulst.unit_list.begin(); it != ulst.unit_list.end();) {
        Unit* u = *it++;
        g_Director->building_id_set.Unset(u->building_id);
    }
    for (auto it = ulst.unit_list.begin(); it != ulst.unit_list.end();) {
        Unit* u = *it++;
        delete u;
    }
    ulst.unit_list.clear();

    g_Director->net_main.SendTickPacket(nullptr);
    g_Director->net_main.SendAllData();
}

// 4f0d58 (client: none)
void Server::ProcessHatConnections() {
    g_Director->hat_connector.ProcessConnections();
    if (g_Director->hat_ll_driver.IsListen()) {
        if (this->hat_logged_in != 0) {
            NetClientPeer* first_client;
            if (g_Director->hat_connector.active_connects.empty()) {
                first_client = nullptr;
            } else {
                first_client = g_Director->hat_connector.active_connects.front();
            }
            if ((first_client == nullptr || first_client->is_claimed == 0) && GetTicksMs() - this->hat_logged_in > 30000) {
                g_Director->hat_ll_driver.Close();
                g_Director->hat_connector.ProcessConnections();
                this->hat_disconnect_tick = GetTicksMs();
                this->hat_logged_in = 0;
                LogMessage(std::string("Login to hat failed. Hat does not respond."));
            }
        }
        if (GetTicksMs() - this->hat_ping_tick > 15000) {
            g_Director->hat_connector.SendServerTickFlush(1, 0);
            this->hat_ping_tick = GetTicksMs();
        }
    } else {
        if (this->hat_disconnect_tick != 0 && GetTicksMs() - this->hat_disconnect_tick > g_Director->server_config.reconnect_delay * 60000) {
            if (!this->ConnectToHat()) {
                this->hat_disconnect_tick = GetTicksMs();
            } else {
                this->hat_disconnect_tick = 0;
                this->hat_logged_in = GetTicksMs();
            }
        }
    }
}

// 5013d4 (client: 4fb99d)
void Server::EnsurePlayerGroup(Player* player) {
    Group* group;
    if (player->group_list->groups.empty()) {
        group = nullptr;
    } else {
        group = player->group_list->groups.front();
    }
    if (group == nullptr) {
        // Original builds a discarded "Oops - player has no groups" std::string (no logging).
        group = new Group();
        player->group_list->groups.push_back(group);
    }

    while (group->unit_list.empty() && IntSize(player->group_list->groups) > 1) {
        auto node = ListFind(player->group_list->groups, group);
        if (node != player->group_list->groups.end()) {
            player->group_list->groups.erase(node);
        }
        delete group;
        if (player->group_list->groups.empty()) {
            group = nullptr;
        } else {
            group = player->group_list->groups.front();
        }
    }

    uint8_t x = 0;
    uint8_t y = 0;
    if (this->IsCampaignMode() && g_Director->campaign.is_city) {
        this->FindCampaignTownPos(g_Director->campaign.current_town_id, x, y);
    } else if (this->multiplayer != 0 && player->building_entered_from_yx != 0 && g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
        x = player->building_entered_from_yx;
        y = player->building_entered_from_yx >> 8;
    } else {
        std::vector<uint16_t>& drop_locations = this->map_loader.drop_locations;
        if (!drop_locations.empty()) {
            int32_t index = Random0N(IntSize(drop_locations) - 1);
            if (g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
                index = player->team;
            }
            x = drop_locations[index];
            y = drop_locations[index] >> 8;
        }
    }

    if (x * y == 0) {
        x = Random0N(70) + 30;
        y = Random0N(70) + 30;
        LogMessage(std::string("Warning - no drop location in .alm - random used"));
    }

    double sqrt_count = std::sqrt((double)IntSize(player->unit_list->unit_list));
    double radius_f;
    if (sqrt_count + 4.0 < 5.0) {
        radius_f = 5.0;
    } else {
        radius_f = sqrt_count + 4.0;
    }
    int32_t radius = (int32_t)radius_f;

    auto unit_it = player->unit_list->unit_list.begin();
    if (unit_it == player->unit_list->unit_list.end()) {
        return;
    }

    Unit* unit = *unit_it++;
    while (unit != nullptr) {
        uint16_t yx = unit->position->CompatGetYX();
        if (g_Director->map->GetSmallUnitAt(yx) != unit && g_Director->map->GetLargeUnitAt(yx) != unit) {
            *unit->position = TokenPos(x, y, g_Director->map);

            int32_t placed = 0;
            if (this->IsCampaignMode()) {
                placed = this->PlaceCampaignUnit(unit, x, y);
            } else {
                if (unit == player->main_unit) {
                    placed = unit->PlaceOnMap(x, y, 0);
                }
                if (placed == 0) {
                    placed = unit->PlaceOnMap(x, y, radius);
                }
            }
            if (placed == 0) {
                LogMessage(std::string("Error - can't place hero from previous mission on map."));
            }

            if (!ListContains(g_Director->server_units->unit_list, unit)) {
                g_Director->server_units->AddTail(unit);
            }

            delete unit->eye;
            unit->eye = new UnitEye();

            uint8_t spell_id = unit->ai_state->spell_id;
            delete unit->ai_state;
            unit->ai_state = new UnitAiState();
            unit->ai_state->spell_id = spell_id;

            g_Director->world->ProcessAnimateDeadGroup(unit->group);
        }
        unit = (unit_it != player->unit_list->unit_list.end()) ? *unit_it++ : nullptr;
    }
}

// 4F4570
#ifndef A2CLIENT
// 4f4570 (client: 4f5e75)
void Server::UpdateHatAnnounce() {
    if (g_Director->ll_driver.provider != PROVIDER_HAT_TCP) {
        return;
    }
    int32_t map_range = 0;
    if (g_Director->map != nullptr) {
        map_range = g_Director->map->GetWidth() - 16;
    }
    if (g_Director->hat_ll_driver.IsListen()) {
        g_Director->hat_connector.SendHatLobbyInfo(g_Director->players->CountHumanPlayers(), this->current_map_title, this->MapLevel, g_Director->server_config.gameType, map_range);
    }
    if (g_Director->server_config.gameType == GAME_TYPE_DEATHMATCH || g_Director->server_config.gameType == GAME_TYPE_TEAMPLAY) {
        g_Director->net_main.SendTeamState(0);
    }
}
#else
// 4f4570 (client: 4f5e75)
void Server::UpdateHatAnnounce() {
    if (g_Director->ll_driver.provider == PROVIDER_DP_TCPIP) {
        std::string str;
        if (!current_map_name.empty()) {
            str = StrFormat("servername=%s&version=1.01&mapname=%s&mapsize=%dx%d&difficultyleve l=%d&players=%d&ip=%s",
                g_Director->server_config.server_name.c_str(), current_map_title.c_str(), g_Director->map->GetWidth() - 16, g_Director->map->GetHeight() - 16,
                MapLevel, g_Director->players->CountHumanPlayers(), g_Director->server_config.ip_address.c_str());
        }
        else {
            str = StrFormat("servername=%s&version=1.01&mapname=no map&mapsize=0x0&difficultylevel=9&players=-1&ip=%s",
                g_Director->server_config.server_name.c_str(), g_Director->server_config.ip_address.c_str());
        }

        for (int i = 0; i < IntSize(g_Director->server_config.report_to_www); i++) {
            SendWWWReport(g_Director->server_config.report_to_www[i], str, 1);
        }
    }

    if (!g_Director->srv_log_file.empty()) {
        TextFile fl;
        if (fl.Open(g_Director->srv_log_file.c_str(), TextFile::kWrite)) {
            fl.WriteString(current_map_title);
            std::string str;
            str = StrFormat("\n%d\n", g_Director->players->CountHumanPlayers());
            fl.WriteString(str);
            fl.Close();
        }
    }
}
#endif

// 4f8831 (client: none)
void Server::KickAllPlayers() {
    for (auto it = g_Director->players->list.begin(); it != g_Director->players->list.end();) {
        Player* player = *it++;
        if (!player->is_ai) {
            NetClientPeer* client = g_Director->net_main.GetClientByPlayerID(player->player_id);
            if (client != nullptr) {
                g_Director->net_main.DisconnectClient(client);
            }
            player->drop_deadline_tick16 = this->tick16 - 1;
        }
    }
    g_Director->net_main.ProcessConnections();
    g_Director->players->ProcessPlayerTimeouts();
}

// 4f8f86 (client: none) - Called when all team-game players are ready
void Server::OnTeamsReady() {
    this->ctf_score[0] = 0;
    this->ctf_score[1] = 0;
    if (g_Director->players != nullptr) {
        g_Director->players->ResetFrags();
    }
}

// 4f9ad3 (client: none) - Pre-process a sack before pickup
void Server::PrepareSackPickup(Sack* sack) {
    if (g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE) {
        return;
    }
    if (sack == nullptr || sack->position == nullptr) {
        return;
    }
    std::string filename;
    filename = StrFormat("%s%03d %03d .sck", g_Director->server_config.chr_base.c_str(), sack->position->GetX(), sack->position->GetY());

    std::error_code ec;
    std::filesystem::remove(filename.c_str(), ec);
}

// 4f9b9e (client: none) - Save sack to file
void Server::SaveSack(Sack* sack) {
    if (g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE) {
        return;
    }
    if (sack == nullptr || sack->position == nullptr) {
        return;
    }

    DiskFile file;
    PacketUnitStateVec packet;
    for (Item* item : sack->inventory->items) {
        item->StoreToPacket(&packet, 0);
        packet.entry_count++;
    }
    std::string filename;
    filename = StrFormat("%s%03d %03d .sck", g_Director->server_config.chr_base.c_str(), sack->position->GetX(), sack->position->GetY());

    if (!file.Open(filename.c_str(), BinaryFile::kWrite | BinaryFile::kCreate)) {
        LogMessage("Error saving sack file " + filename);
    } else {
        file.Write(&sack->money, 4);
        file.Write(&packet.building_id, packet.data_size + 9);
        file.Close();
    }
}

// 4f950f (client: none)
void Server::LoadSavedSacks() {
    if (g_Director->server_config.gameType != GAME_TYPE_COOPERATIVE || this->sacks_loaded != 0) {
        return;
    }

    TextFile info_file;
    std::string info_map_path = g_Director->server_config.chr_base + "info.map";
    if (!info_file.Open(info_map_path.c_str(), TextFile::kRead)) {
        LogMessage("Map info file not found, sacks ignored");
        return;
    }

    std::string saved_map_name;
    std::string saved_checksum_str;
    info_file.ReadString(saved_map_name);
    info_file.ReadString(saved_checksum_str);
    info_file.Close();

    int32_t saved_checksum = atoi(saved_checksum_str.c_str());
    if (saved_checksum != g_Director->map_file_checksum || saved_map_name != this->current_map_name) {
        LogMessage("Server restarted with new map, sacks ignored");
        return;
    }

    std::string sack_pattern = g_Director->server_config.chr_base + "*.sck";
    for (const DirEntry& entry : FindMatchingFiles(sack_pattern)) {
        if (entry.is_directory) {
            continue;
        }

        std::string file_path = entry.path;
        DiskFile file;
        if (!file.Open(file_path.c_str(), BinaryFile::kRead)) {
            LogMessage("Error opening sack file " + file_path);
            continue;
        }

        int32_t file_len = file.GetLength();
        if (file_len < 4) {
            file.Close();
            continue;
        }

        int32_t money = 0;
        file.Read(&money, 4);

        PacketUnitStateVec packet;
        uint32_t payload_len = (uint32_t)(file_len - 4);
        uint32_t max_payload = (uint32_t)(sizeof(PacketUnitStateVec) - sizeof(Packet));
        if (payload_len > max_payload) {
            payload_len = max_payload;
        }
        file.Read(&packet.building_id, payload_len);
        file.Close();

        uint32_t max_data_bytes = (uint32_t)sizeof(packet.data);
        uint32_t safe_data_size = (packet.data_size < max_data_bytes) ? packet.data_size : max_data_bytes;

        Inventory* inventory = new Inventory();

        uint8_t* p = packet.data;
        while (p < packet.data + safe_data_size) {
            Item* item = ReadItem(&p);
            if (item->item_id == 0) {
                delete item;
            } else {
                inventory->PutItemIntoBagAtDefault(item);
            }
        }

        std::string file_name = entry.filename;
        int32_t x = atoi(file_name.c_str());
        int32_t y = atoi(StrMid(file_name, 4).c_str());

        TokenPos pos(x, y, g_Director->map);
        this->object_lists->sack_list->DumpInventoryAt(&pos, inventory, money, 1);
    }

    this->sacks_loaded = 1;
}

// 4fa348 (client: none)
void Server::AddArenaFrags(std::string* name, int32_t flag) {
    for (int32_t i = 0; i < IntSize(this->arena_names); i++) {
        if (this->arena_names[i] == *name) {
            this->arena_scores[i] += flag;
            g_Director->net_main.SendArenaScore(this->arena_names[i], this->arena_scores[i], HAT_SCORE_UPDATE, nullptr);
            return;
        }
    }

    int32_t idx = IntSize(this->arena_names);
    VecSetAtGrow(this->arena_names, idx, *name);

    int32_t idx_23c = IntSize(this->arena_scores);
    this->arena_scores.resize(idx_23c + 1);
    this->arena_scores[idx_23c] = flag;

    g_Director->net_main.SendArenaScore(this->arena_names[idx], this->arena_scores[idx_23c], HAT_SCORE_UPDATE, nullptr);
    SendFragLimit(nullptr);
}

// 4fa4bb (client: none)
void Server::GetArenaFrags(std::string* name, int32_t* frags) {
    *frags = 0;
    for (int32_t i = 0; i < IntSize(this->arena_names); i++) {
        if (this->arena_names[i] == *name) {
            *frags = this->arena_scores[i];
            return;
        }
    }
}

// 5088df (client: none)
void Server::ProcessHatPacket(Packet* pkt) {
    if (g_Director->hat_connector.active_connects.empty()) {
        return;
    }

    NetClientPeer* hat_connection = g_Director->hat_connector.active_connects.front();
    if (hat_connection == nullptr) {
        return;
    }
    
    Packet2Dwords* packet_2dwords = reinterpret_cast<Packet2Dwords*>(pkt);
    PacketJoin* pkt_join = reinterpret_cast<PacketJoin*>(pkt);

    switch (pkt->id) {
    case SERVER_TICK: // no-op
        break;

    case HAT_CHAR_RETURN: { // 0xd3 - Character return confirmation from hat
            std::string login(pkt_join->name);
            if (this->FileList.empty()) {
                LogMessage("Confirmation from hat for non-sended character. Login: " + login);
                return;
            }

            if (this->FileList[0] != login) {
                LogMessage("Confirmation from hat for non-sended character. Login: " + login);
                return;
            }
        
            VecRemoveAt(this->FileList, 0);
            this->hat_upload_tick = 0;
            std::error_code ec;
            std::filesystem::remove(g_Director->server_config.chr_base + login, ec);
            LogMessage(login + "'s character returned to hat");
            this->UpdateHatAnnounce();
            if (this->FileList.empty() && this->hat_uploads_pending != 0) {
                g_Director->hat_connector.SendBarePacket(MISSION_ENTERED, nullptr);
                this->hat_uploads_pending = 0;
            }
            break;
        }
        
    case HAT_LOGIN_OK: // Login to hat successful
        hat_connection->is_claimed = 1;
        LogMessage("Login to hat successful.");
        this->hat_logged_in = 0;
        tangar_hat::NetHatOnConnected();
        this->UpdateHatAnnounce();
        if (packet_2dwords->param2 == 0 || g_Director->server_config.always_load_sacks != 0) {
            this->LoadSavedSacks();
        }
        this->hat_id = packet_2dwords->param1;
        if (this->FileList.empty()) {
            this->hat_uploads_pending = 0;
            g_Director->hat_connector.SendBarePacket(MISSION_ENTERED, nullptr);
        } else {
            this->hat_uploads_pending = 1;
        }
        break;

    case HAT_PLAYER_JOIN: { // New player join request from hat
            PacketData* pkt_data = reinterpret_cast<PacketData*>(pkt);
            if (pkt_data->count < 0x18 || pkt_data->count > sizeof(pkt_data->data)) {
                break;
            }
            const uint8_t* p = pkt_data->data;

            uint32_t id1 = 0;
            uint32_t id2 = 0;
            uint32_t login_len = 0;
            uint32_t name_len = 0;
            uint32_t block_size = 0;
            int32_t  team_id = 0;
            memcpy(&id1, p + 0x00, 4);
            memcpy(&id2, p + 0x04, 4);
            memcpy(&login_len, p + 0x08, 4);
            memcpy(&name_len, p + 0x0C, 4);
            memcpy(&block_size, p + 0x10, 4);
            memcpy(&team_id, p + 0x14, 4);
            const char* data = reinterpret_cast<const char*>(p + 0x18);

            if ((uint64_t)0x18 + (uint64_t)block_size + (uint64_t)login_len + (uint64_t)name_len > pkt_data->count) {
                g_Director->hat_connector.SendHatJoinFail(id1, id2, 1);
                break;
            }

            void*    block      = malloc(block_size);
            if (block != nullptr && block_size > 0) {
                memcpy(block, data, block_size);
            }

            std::string login(data + block_size, login_len);
            std::string name(data + block_size + login_len, name_len);

            uint8_t completed_circles = 0;
            uint8_t ascended = 0;
            uint64_t collected_treasures = 0;
            const uint64_t tail_off = (uint64_t)0x18 + (uint64_t)block_size + (uint64_t)login_len + (uint64_t)name_len;
            if (tail_off + 16 <= pkt_data->count) {
                const uint8_t* tail = pkt_data->data + tail_off;
                uint32_t magic = 0;
                memcpy(&magic, tail, 4);
                if (magic == 0x54524541u) { // "TREA"
                    completed_circles = tail[4];
                    ascended = tail[5];
                    uint32_t lo = 0;
                    uint32_t hi = 0;
                    memcpy(&lo, tail + 8, 4);
                    memcpy(&hi, tail + 12, 4);
                    collected_treasures = static_cast<uint64_t>(lo) | (static_cast<uint64_t>(hi) << 32);
                }
            }

            bool restored_dead = false;
            uint32_t restored_respawn_ms = 0;
            if (this->IsCampaignMode() && g_Director->campaign.in_mission) {
                uint64_t ckey = CampaignRuntime::MakeCharKey(id1, id2);
                auto snap_it = g_Director->campaign.mission_live_snapshots.find(ckey);
                if (snap_it != g_Director->campaign.mission_live_snapshots.end() && !snap_it->second.char_data.empty()) {
                    if (block != nullptr) {
                        free(block);
                    }
                    block_size = static_cast<uint32_t>(snap_it->second.char_data.size());
                    block = malloc(block_size);
                    if (block != nullptr) {
                        memcpy(block, snap_it->second.char_data.data(), block_size);
                    }
                    restored_dead = snap_it->second.was_dead;
                    restored_respawn_ms = snap_it->second.respawn_remaining_ms;
                    g_Director->campaign.mission_live_snapshots.erase(snap_it);
                    LogMessage("[campaign] Restored mid-mission live snapshot for " + login);
                }
            }

            int32_t result = this->JoinPlayer(id1, id2, name, login, block, block_size, team_id);
            if (result == 0) {
                if (Player* joined = g_Director->players->FindByHatCharId(id1, id2)) {
#ifdef A2TANGAR_HAT
                    if (PlayerInfo* pi = PI_Get(joined)) {
                        pi->CompletedCircles = completed_circles;
                        pi->Ascended = ascended;
                        pi->CollectedTreasures = collected_treasures;
                        // JoinPlayer calculated carrying capacity before the hat supplied circle progress.
                        if (completed_circles != 0 && joined->main_unit != nullptr) {
                            joined->main_unit->RecalcStats();
                        }
                    }
#endif
                    if (restored_dead && joined->main_unit != nullptr) {
                        joined->main_unit->hp = -50;
                        joined->main_unit->decay = Unit::DECAY_CORPSE;
                        joined->mission_result = mission_result::hero_died;
                        g_Director->campaign.player_respawn_ready_ms[joined->player_id] = GetTicksMs() + restored_respawn_ms;
                    } else {
                        g_Director->campaign.player_respawn_ready_ms.erase(joined->player_id);
                    }
                }
                LogMessage("New player " + name + " has logged in as " + login);
                g_Director->hat_connector.SendHatJoinOk(id1, id2);
            } else {
                g_Director->hat_connector.SendHatJoinFail(id1, id2, result);
            }
            break;
        }

    case HAT_CONTROL: { // 0xe3 - Merged control-layer packet from hat
            PacketData* pkt_data = reinterpret_cast<PacketData*>(pkt);
            tangar_hat::NetHatHandleControlPacket(pkt_data->data, pkt_data->count);
            break;
        }

    case HAT_PLAYER_CHECK: { // 0xe1 - Player existence check from hat
            int32_t id1 = packet_2dwords->param1;
            int32_t id2 = packet_2dwords->param2;
            Player* player = g_Director->players->FindByHatCharId(id1, id2);
            if (player == nullptr) {
                g_Director->hat_connector.SendHatPlayerCheck(id1, id2, 1, 0);
                return;
            }

            NetClientPeer* client = g_Director->net_main.GetClientByPlayerID(player->player_id);
            if (client != nullptr) {
                g_Director->hat_connector.SendHatPlayerCheck(id1, id2, 2, 0);
            } else {
                g_Director->hat_connector.SendHatPlayerCheck(id1, id2, 0, 0);
                int32_t login_timeout = (g_Director->server_config.login_timeout > 0) ? static_cast<int32_t>(g_Director->server_config.login_timeout) : 60;
                int32_t min_deadline = this->tick16 + login_timeout;
                if (player->drop_deadline_tick16 <= 0 || player->drop_deadline_tick16 < min_deadline) {
                    player->drop_deadline_tick16 = min_deadline;
                }
            }
            break;
        }

    default: {
            std::string msg;
            msg = StrFormat("Invalid command <%d> from hat", pkt->id);
            LogMessage(msg);
            break;
        }
    }
}

// 4fa551 (client: none) - Arena mode player entry handler
void Server::HandleArenaPlayer(Player* player) {
    for (int32_t i = 0; i < IntSize(this->arena_names); i++) {
        g_Director->net_main.SendArenaScore(this->arena_names[i], this->arena_scores[i], HAT_SCORE_UPDATE, player);
    }
    SendFragLimit(player);
}

// 4fa78e (client: none)
void Server::ResetArenaRound(int32_t end_reason) {
    g_Director->net_main.SendInfoPacket(HAT_SCORE_LIST, g_Director->server_config.frag_limit, end_reason, nullptr);
    this->SendArenaResults();
    this->tick = 0;
    this->SetupArenaFileList();
    for (auto pos = g_Director->players->list.begin(); pos != g_Director->players->list.end();) {
        Player* player = *pos++;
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
    // key[100] stores 10 rows of 10 bytes (row 0 is the cipher key, rows 1..9 are encrypted strings).
    for (int32_t i = 1; i < 10; i++) {
        this->enabled = 1;

        int32_t j = 0;
        while (j < 10 && i * 10 + j < 100 && this->key[i * 10 + j] != '\0') {
            if (str[j] == '\0') {
                this->enabled = 0;
                break;
            }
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
        while (!this->building_list->empty()) {
            Building* building = ListPopBack(*this->building_list);
            delete building;
        }
        delete this->building_list;
        this->building_list = nullptr;
    }

    if (this->effects_list) {
        while (!this->effects_list->list.empty()) {
            SpellEffect* effect = ListPopBack(this->effects_list->list);
            delete effect;
        }
        delete this->effects_list;
        this->effects_list = nullptr;
    }

    if (this->units_list) {
        for (auto it = this->units_list->unit_list.begin(); it != this->units_list->unit_list.end();) {
            Unit* unit = *it++;
            delete unit;
        }
        this->units_list->unit_list.clear();
    }

    while (!this->virtual_casters_list.empty()) {
        VirtualCaster* caster = ListPopBack(this->virtual_casters_list);
        delete caster;
    }

    // The original calls UnitList::Remove here, which removes the unit from
    // the list AND deletes it.
    while (!this->dummy_casters_list.empty()) {
        Unit* unit = this->dummy_casters_list.front();
        delete unit;

        this->dummy_casters_list.pop_front();
    }
}

// 4fab1d (client: none)
void ServerObjectLists::Deinit() {
    if (this->sack_list) {
        tangar_crash::ScopedCrashPhase phase("ServerObjectLists::Deinit::sack_list");
        delete this->sack_list;
        this->sack_list = nullptr;
    }

    std::unordered_set<Unit*> deleted_units;
    if (this->units_list) {
        tangar_crash::ScopedCrashPhase phase("ServerObjectLists::Deinit::units_list");
        for (auto it = this->units_list->unit_list.begin(); it != this->units_list->unit_list.end();) {
            Unit* unit = *it++;
            if (unit != nullptr && deleted_units.insert(unit).second) {
                delete unit;
            }
        }
        this->units_list->unit_list.clear();

        delete this->units_list;
        this->units_list = nullptr;
    }

    if (this->effects_list) {
        tangar_crash::ScopedCrashPhase phase("ServerObjectLists::Deinit::effects_list");
        delete this->effects_list;
        this->effects_list = nullptr;
    }

    if (this->building_list) {
        tangar_crash::ScopedCrashPhase phase("ServerObjectLists::Deinit::building_list");
        std::unordered_set<Building*> deleted_buildings;
        for (auto it = this->building_list->begin(); it != this->building_list->end();) {
            Building* bld = *it++;
            if (bld != nullptr && deleted_buildings.insert(bld).second) {
                delete bld;
            }
        }
        this->building_list->clear();

        delete this->building_list;
        this->building_list = nullptr;
    }

    if (!this->virtual_casters_list.empty()) {
        tangar_crash::ScopedCrashPhase phase("ServerObjectLists::Deinit::virtual_casters");
        std::unordered_set<VirtualCaster*> deleted_casters;
        for (auto it = this->virtual_casters_list.begin(); it != this->virtual_casters_list.end();) {
            VirtualCaster* caster = *it++;
            if (caster != nullptr && deleted_casters.insert(caster).second) {
                delete caster;
            }
        }
        this->virtual_casters_list.clear();
    }

    if (!this->dummy_casters_list.empty()) {
        tangar_crash::ScopedCrashPhase phase("ServerObjectLists::Deinit::dummy_casters");
        for (auto it = this->dummy_casters_list.begin(); it != this->dummy_casters_list.end();) {
            Unit* unit = *it++;
            if (unit != nullptr && deleted_units.insert(unit).second) {
                delete unit;
            }
        }
        this->dummy_casters_list.clear();
    }

    // Detach any already-deleted Unit* from live player groups (via live
    // g_Director->players, never dereferencing unit->group) so
    // PlayersList::~PlayersList() -> Group::~Group() cannot double-delete them.
    if (!deleted_units.empty() && g_Director->players != nullptr) {
        for (Player* pl : g_Director->players->list) {
            if (pl == nullptr || pl->group_list == nullptr) {
                continue;
            }
            for (Group* grp : pl->group_list->groups) {
                if (grp == nullptr) {
                    continue;
                }
                for (auto it = grp->unit_list.begin(); it != grp->unit_list.end();) {
                    if (deleted_units.count(*it) != 0) {
                        it = grp->unit_list.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
        }
    }
}

// 4fb8cd (client: 4f9466)
Unit* ServerObjectLists::AddDummyUnitWithSpell(int32_t xpos, int32_t ypos, int32_t spellID, int16_t SpellDmg) {
    Unit* unit = new Unit();
    unit->building_id = 0;

    this->dummy_casters_list.push_back(unit);

    unit->position->Set(xpos, ypos, g_Director->map);

    unit->spell_book = new SpellBook();

    Spell* spl = new Spell(spellID);

    unit->mind = 30;

    unit->hit_values.skill_levels[ spl->GetSphere() ] = SpellDmg;

    VecSetAtGrow(unit->spell_book->spells, spellID, spl);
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
#ifndef A2CLIENT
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
    auto it = ListFind(old_unit_list->unit_list, unit);
    if (it != old_unit_list->unit_list.end()) {
        old_unit_list->unit_list.erase(it);
    }

    unit->pOwner = new_owner;
    new_owner->unit_list->AddTail(unit);

    Group* new_group = new Group();
    new_owner->group_list->groups.push_back(new_group);
    new_group->AddUnit(unit);

    g_Director->world->ProcessAnimateDeadGroup(new_group);

    uint16_t old_vision_mask = ~old_owner->vision_sharing_id;
    unit->sent_to_mask = unit->sent_to_mask & old_vision_mask;

    uint16_t new_vision_mask = ~new_owner->vision_sharing_id;
    unit->sent_to_mask = unit->sent_to_mask & new_vision_mask;

    g_Director->net_main.SendUnitUpdate(unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);

    unit->ownership_changed = 1;
}

// 4fb273 (client: 4f9289)
void ServerObjectLists::ProcessTick() {
    auto unit_it = this->dummy_casters_list.begin();
    while (unit_it != this->dummy_casters_list.end()) {
        auto cur = unit_it;
        Unit* unit = *unit_it++;
        unit->ProcessEffects();
        if (unit->attack_ready != 0) {
            this->dummy_casters_list.erase(cur);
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
    for (Sack* sack : this->list) {
        
        if (sack) {
            sack->sent_to_mask = sack->sent_to_mask & ~player->vision_sharing_id;
        }
    }
}

// 554927 (client: 534a18)
void SackList::DropInventoryAt(TokenPos* pos, Inventory* inventory, int money, int is_main_player_unit) {
    if (this->DumpInventoryAt(pos, inventory, money, is_main_player_unit)) {
        Sack* sack = g_Director->map->GetSackAtPos(pos);
        g_Director->net_main.BroadcastTokenState(sack, nullptr, 0);
    }
}

// 55496e (client: 534a5f) - Add sack to list and map
int32_t SackList::AddSack(Sack* sack) {
    // Validate sack can be placed on map
    if (!g_Director->map->CanPlaceSack(sack)) {
        delete sack;
        return 0;
    }
    
    this->list.push_back(sack);
    return 1;
}

// 554460 (client: 534829)
int32_t SackList::DumpInventoryAt(TokenPos* pos, Inventory* inventory, int money, int force_save) {
    Sack* sack = g_Director->map->GetSackAtPos(pos);
    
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
        auto found_pos = ListFind(this->list, sack);
        if (found_pos != this->list.end()) {
            this->list.erase(found_pos);
            this->list.push_back(sack);
            sack->inventory->TransferFrom(inventory);
        } else {
            delete inventory;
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
        if (g_Director->server->multiplayer == 0) {
            g_Director->net_main.BroadcastTokenState(sack, nullptr, 0);
        } else {
            sack->resend_mask = 0xFFFF;
        }
    }

    if (sack->needs_save) {
        g_Director->server->SaveSack(sack);
    }
    
    return 1;
}

// 55bc58 (client: 5372d4) - Serialize
void SackList::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << IntSize(this->list);
        for (Sack* sack : this->list) {
            ar.WriteObject(sack);
        }
    } else {
        for (Sack* existing : this->list) {
            delete existing;
        }
        this->list.clear();
        int32_t count;
        ar >> count;
        for (int32_t i = 0; i < count; i++) {
            Sack* sack = (Sack*)ar.ReadObject(SERIAL_CLASS(Sack));
            this->list.push_back(sack);
        }
    }
}

// 554bc3 (client: 534b1d)
SackList::~SackList() {
    std::unordered_set<Sack*> deleted_sacks;
    for (auto it = this->list.begin(); it != this->list.end();) {
        Sack* sac = *it++;
        if (sac != nullptr && deleted_sacks.insert(sac).second) {
            delete sac;
        }
    }

    this->list.clear();
}

// 5540ed (client: 534615)
void SackList::UpdateSackVisibility() {
#ifndef A2CLIENT
    const int32_t max_sacks = g_Director->server->map_loader.GetMapCenterX() / (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE ? 1 : 8);
#else
    const int32_t max_sacks = g_Director->server->map_loader.GetMapCenterX();
#endif

    for (auto it = this->list.begin(); it != this->list.end();) {
        auto it_before = it;
        Sack* sack = *it++;
        
        if (!sack) {
            break;
        }
        
        // Update sack's seen_by_mask based on map region
        uint8_t x = sack->position->GetX();
        uint8_t y = sack->position->GetY();
        sack->seen_by_mask = g_Director->map->scan_presence_grid.sector_grid[1 + (x >> 3)][1 + (y >> 3)];
        
        // If seen_by_mask changed and fog of war is enabled, broadcast to newly visible players
        if (sack->seen_by_mask != sack->seen_by_mask_prev && g_Director->server->multiplayer != 0) {
            for (int32_t i = 0; i < 16; i++) {
                // Check if bit i is set in new mask but not in old mask
                if ((sack->seen_by_mask & (1 << i)) && !(sack->seen_by_mask_prev & (1 << i))) {
                    Player* player = g_Director->players->FindById(i + 0x10);
                    if (player) {
                        // Check if player can see this sack (not masked) or it's marked for visibility
                        bool player_cannot_see = !(sack->sent_to_mask & player->vision_sharing_id);
                        bool marked_visible = (sack->resend_mask & player->vision_sharing_id) != 0;
                        if (player_cannot_see || marked_visible) {
                            g_Director->net_main.BroadcastTokenState(sack, player, 0);
                        }
                    }
                }
            }
            sack->seen_by_mask_prev = sack->seen_by_mask;
        }
        
        // Check if sack count exceeds limit and remove sacks with `needs_save == 0`.
        if (g_Director->server->multiplayer != 0 && g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN) {
            if (IntSize(this->list) > max_sacks && sack->needs_save == 0) {
                g_Director->map->RemoveSack(sack);
                g_Director->net_main.UntrackToken(sack);
                this->list.erase(it_before);
                
                delete sack;
            }
        }
    }
    
    // Random chance to spawn new sacks if count is too low
    if (g_Director->server->multiplayer != 0 && g_Director->server_config.gameType != GAME_TYPE_CAMPAIGN && Random0N(20) == 0) {
        if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
            if (IntSize(this->list) < max_sacks) {
                g_Director->server->map_loader.SpawnRandomSacks(1);
            }
        } else {
            if (IntSize(this->list) < max_sacks) {
                g_Director->server->SpawnRandomSack();
            }
        }
    }
}

// 55837d (client: 535f0b)
SpellEffectList::SpellEffectList() {}

// 55c213 (client: 537309)
void SpellEffectList::FixupPointers() {
    for (SpellEffect* eff : this->list) {
        if (eff != nullptr) {
            eff->FixupPointers();
        }
    }
}

// 5583ed (client: 535f2d)
SpellEffectList::~SpellEffectList() {
    std::unordered_set<SpellEffect*> deleted_effects;
    for (auto it = this->list.begin(); it != this->list.end();) {
        SpellEffect* eff = *it++;
        if (eff != nullptr && deleted_effects.insert(eff).second) {
            delete eff;
        }
    }

    this->list.clear();
}

// 55bf31 (client: 5372ed) - Serialize
void SpellEffectList::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar << IntSize(this->list);
        for (SpellEffect* effect : this->list) {
            ar.WriteObject(effect);
        }
    } else {
        for (SpellEffect* existing : this->list) {
            delete existing;
        }
        this->list.clear();
        int32_t count;
        ar >> count;
        for (int32_t i = 0; i < count; i++) {
            SpellEffect* effect = (SpellEffect*)ar.ReadObject(SERIAL_CLASS(SpellEffect));
            this->list.push_back(effect);
        }
    }
}

// 5585f2 (client: 535f9b)
void SpellEffectList::ProcessTick() {
    for (auto it = this->list.begin(); it != this->list.end();) {
        auto current_it = it;
        SpellEffect* effect = *it++;

        if (effect->caster != nullptr && effect->caster->pOwner == nullptr) {
            effect->caster = nullptr;
        }

        if (effect->seen_by_mask != effect->seen_by_mask_prev && dynamic_cast<const AreaEffect*>(effect) != nullptr && g_Director->server->multiplayer != 0) {
            for (int32_t i = 0; i < 16; i++) {
                if ((effect->seen_by_mask & (1 << i)) != 0 && (effect->seen_by_mask_prev & (1 << i)) == 0) {
                    Player* player = g_Director->players->FindById(i + 16);
                    if (player != nullptr) {
                        g_Director->net_main.SendAreaEffect((AreaEffect*)effect, 1, player);
                    }
                }
            }
            effect->seen_by_mask_prev = effect->seen_by_mask;
        }

        effect->ProcessEffects();

        if (effect->expired != 0) {
            this->list.erase(current_it);
            delete effect;
        }
    }
}

// 502b4a (client: 4fc8f1)
Player* Server::FindPlayerById(uint16_t player_id) {
#ifndef A2CLIENT
    if (!g_Director->players) {
        return nullptr;
    }
#endif
    Player* player = g_Director->players->FindById(player_id);
    if (!player) {
        std::string id_str;
        IntToCString(&id_str, (int16_t)player_id);
        LogMessage("Order error: no such Player " + id_str);
        return nullptr;
    }
    return player;
}

// 502ad1 (client: 4fc761)
Unit* Server::FindPlayerUnit(uint16_t player_ref, uint16_t unit_id) {
    Player* player = this->FindPlayerById(player_ref);
#ifndef A2CLIENT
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
    if (dynamic_cast<const Inn*>(building) == nullptr) {
        return nullptr;
    }
    return static_cast<Inn*>(building);
}

#ifndef A2CLIENT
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
    std::string send_name = (this->IsCampaignMode() && this->map_loader.is_scenario != 0)
        ? ("Scenario\\" + this->current_map_name)
        : this->current_map_name;
    PacketJoin* pkt = new PacketJoin(send_name);
    pkt->id = MAP_INFO;
    pkt->__as_dword = (uint32_t)g_Director->map_file_checksum;
    pkt->to_player_id = player->player_id;
    g_Director->net_main.QueuePacketSend(pkt);
    delete pkt;
    g_Director->net_main.SendTickPacket(player);
    if (NetClientPeer* cli = g_Director->net_main.GetClientByPlayerID(player->player_id)) {
        cli->SendData();
    }
}

// 5090a7 (client: 5010c9)
void Server::Tick() {
    this->tick++;
    {
        ScopedPerfSample perf_packets(PerfBucket::kPackets);
        this->ProcessAvailPackets();
        this->ProcessHatPackets();
    }
    {
        ScopedPerfSample perf_objects(PerfBucket::kObjects);
        this->object_lists->ProcessTick();
    }
    {
        ScopedPerfSample perf_units(PerfBucket::kUnits);
        g_Director->server_units->ProcessTick();
    }
    {
        ScopedPerfSample perf_flush(PerfBucket::kNetFlush);
        g_Director->net_main.SendServerTickFlush(this->tick, 0);
    }
}

// 50979a (client: 501511)
void Server::MissionResultsTick() {
    this->UpdateMissionResults();
}

// 509042 (client: none)
void Server::ProcessHatPackets() {
    g_Director->hat_connector.ProcessConnections();
    Packet* pkt;
    while ((pkt = g_Director->hat_connector.ReceiveAnyPacket()) != nullptr) {
        this->ProcessHatPacket(pkt);
    }
}

// 5090fa (client: 501114)
void Server::UpdateMissionResult(Player* player) {
    if (player->is_in_world == 0 || player->is_ai) {
        return;
    }

    if (this->IsCampaignMode() && player->main_unit != nullptr &&
        player->main_unit->decay == Unit::DECAY_ALIVE && player->main_unit->hp > 0) {
        if (player->mission_result >= mission_result::hero_died) {
            player->mission_result = mission_result::in_progress;
        }
        g_Director->campaign.player_respawn_ready_ms.erase(player->player_id);
    }

    if (player->mission_result < mission_result::hero_died) {
        const bool is_dead = this->IsCampaignMode()
            ? (player->main_unit == nullptr || player->main_unit->hp <= -40)
            : (player->main_unit == nullptr || player->main_unit->decay != Unit::DECAY_ALIVE);
        if (is_dead) {
            player->mission_result = mission_result::hero_died;
            if (this->IsCampaignMode()) {
                if (!g_Director->campaign.handling_mission_end) {
                    g_Director->campaign.player_respawn_ready_ms[player->player_id] = GetTicksMs() + 30000;
                    g_Director->net_main.AnnouncePlayerName("You died! Respawning at mission start in 30 seconds (no item/XP/gold loss).", player);
                }
            } else {
                g_Director->net_main.SendInfoPacket(MISSION_RESULT, player->mission_result, 0, player);
                if (player->is_logged_in != 0 && this->multiplayer == 0) {
                    g_Director->net_main.SendInfoPacket(MISSION_RESULT, mission_result::in_progress, 0, player);
                }
            }
        } else if (g_Director->world->mission_fail > 0) {
            if (!this->IsCampaignMode() && player->mission_result < mission_result::hero_died) {
                LogMessage("Logic - Mission Failed");
                g_Director->net_main.SendInfoPacket(MISSION_RESULT, g_Director->world->mission_fail, 0, player);
                player->mission_result = (uint8_t)g_Director->world->mission_fail;
            }
        } else if (g_Director->world->mission_complete != 0 && player->mission_result != mission_result::victory) {
            if (!this->IsCampaignMode()) {
                LogMessage("Logic - Mission Complete");
                g_Director->net_main.SendInfoPacket(MISSION_COMPLETE, 0, 0, player);
                player->mission_result = mission_result::victory;
            }
        }
    } else {
        bool campaign_respawn_ready = false;
        if (this->IsCampaignMode() && !g_Director->campaign.handling_mission_end &&
            player->is_active != 0 && player->main_unit != nullptr && player->main_unit->hp <= -40) {
            auto it = g_Director->campaign.player_respawn_ready_ms.find(player->player_id);
            if (it == g_Director->campaign.player_respawn_ready_ms.end()) {
                g_Director->campaign.player_respawn_ready_ms[player->player_id] = GetTicksMs() + 30000;
            } else if (static_cast<int32_t>(GetTicksMs() - it->second) >= 0) {
                campaign_respawn_ready = true;
                g_Director->campaign.player_respawn_ready_ms.erase(it);
            }
        }
        if (this->multiplayer != 0 && player->is_active != 0 && player->main_unit != nullptr && player->main_unit->hp <= -40 &&
            ((!this->IsCampaignMode() && player->respawn_requested != 0) || campaign_respawn_ready)) {
            player->respawn_requested = 0;
            Humanoid* unit = player->main_unit;
            if (unit->inventory == nullptr) {
                unit->inventory = new Inventory();
            }
            auto pos = ListFind(this->object_lists->units_list->unit_list, unit);
            if (pos != this->object_lists->units_list->unit_list.end()) {
                this->object_lists->units_list->unit_list.erase(pos);
            }
            unit->sent_to_mask = 0;
            uint8_t saved_spell_id = unit->ai_state->spell_id;
            this->CreatePlayerCharacter(player, 0, 0, 0, 0, 0, 0);
            this->EnsurePlayerGroup(player);
            player->mission_result = mission_result::in_progress;
#ifndef A2CLIENT
            unit->ai_state->spell_id = saved_spell_id;
            if (g_Director->server->multiplayer != 0 && (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE ||
                g_Director->server_config.gameType == GAME_TYPE_ARENA || g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN)) {
#else
            if (g_Director->server->multiplayer != 0) {
#endif
                Player* self_player = g_Director->players->FindByName("Self");
                if (self_player != nullptr) {
                    for (int32_t i = 2; i < 16; i++) {
                        g_Director->world->diplomacy.diplomacy[i][player->player_id] = g_Director->world->diplomacy.diplomacy[i][self_player->player_id];
                        g_Director->world->diplomacy.diplomacy[player->player_id][i] = g_Director->world->diplomacy.diplomacy[self_player->player_id][i];
                    }
                    g_Director->world->diplomacy.diplomacy[self_player->player_id][player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                    g_Director->world->diplomacy.diplomacy[player->player_id][self_player->player_id] = (DIPLO_VISION_SHARE | DIPLO_ALLIANCE);
                    g_Director->net_main.SendVisibilityState(player);
                }
            }
            g_Director->net_main.SendUnitUpdate(unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);

#ifndef A2CLIENT
            Packet2Dwords& packet_2dwords = g_Director->packets.packet_2dwords;
            packet_2dwords.id = VIEW_POSITION;
            packet_2dwords.to_player_id = player->player_id;
            packet_2dwords.param1 = player->main_unit->position->GetX() & 0xFF;
            packet_2dwords.param2 = player->main_unit->position->GetY() & 0xFF;
            g_Director->net_main.QueuePacketSend(&packet_2dwords);
#endif
        }
    }
}

// 5096e4 (client: 5014cc)
void Server::UpdateMissionResults() {
    auto pos = g_Director->players->list.begin();
    while (pos != g_Director->players->list.end()) {
        Player* player = *pos++;
        this->UpdateMissionResult(player);
    }

#ifndef A2CLIENT
    if (this->IsCampaignMode() && !g_Director->campaign.handling_mission_end) {
        this->CheckCampaignMainPlayerAfk();
    }
    if (this->IsCampaignMode() && g_Director->campaign.in_mission && g_Director->campaign.pending_fail_rollback) {
        CampaignRuntime& rt = g_Director->campaign;
        int32_t connected_humans = 0;
        for (Player* p : g_Director->players->list) {
            if (p != nullptr && p->is_ai == 0) {
                connected_humans++;
            }
        }
        if (connected_humans == 0 || static_cast<int32_t>(GetTicksMs() - rt.pending_fail_deadline_ms) >= 0) {
            this->ExecuteCampaignMissionFailRollback();
        }
    } else if (this->IsCampaignMode() && g_Director->campaign.in_mission && !g_Director->campaign.handling_mission_end) {
        CampaignRuntime& rt = g_Director->campaign;
        int32_t connected_humans = 0;
        int32_t online_humans = 0;
        int32_t alive_humans = 0;
        for (Player* p : g_Director->players->list) {
            if (p == nullptr || p->is_ai != 0) {
                continue;
            }
            connected_humans++;
            if (p->is_in_world == 0 || p->is_active == 0) {
                continue;
            }
            online_humans++;
            if (p->main_unit != nullptr && p->main_unit->decay == Unit::DECAY_ALIVE && p->main_unit->hp > 0) {
                alive_humans++;
            }
        }
        if (connected_humans > 0 || !this->FileList.empty()) {
            if (connected_humans > 0) {
                rt.mission_had_players = true;
            }
            rt.mission_empty_timer_active = false;
            rt.mission_empty_since_ms = 0;
        } else if (ScenarioIsTownAvailable(0) != 0 || rt.mission_had_players) {
            const uint32_t kEmptyMissionRollbackMs = 15u * 60u * 1000u;
            uint32_t now_ms = GetTicksMs();
            if (!rt.mission_empty_timer_active) {
                rt.mission_empty_timer_active = true;
                rt.mission_empty_since_ms = now_ms;
            } else if (static_cast<uint32_t>(now_ms - rt.mission_empty_since_ms) >= kEmptyMissionRollbackMs) {
                Printf("[campaign] Mission %d empty for 15 minutes; rolling back to city checkpoint.", rt.active_mission_id);
                this->HandleCampaignMissionFail("Mission empty for 15 minutes - rolling back to city checkpoint.", 0, 0);
                return;
            }
        }
        if (online_humans > 0 && alive_humans == 0) {
            this->HandleCampaignMissionFail("All heroes have fallen! Mission failed - rolling back to city checkpoint in 5 seconds...", 0, 5000);
        } else if (g_Director->world != nullptr && g_Director->world->mission_fail > 0) {
            this->HandleCampaignMissionFail("Mission failed! Rolling back to city checkpoint in 5 seconds...", g_Director->world->mission_fail, 5000);
        } else if (this->map_elapsed_time2 >= 10000) {
            // After a 10s join grace window, assign any remaining unclaimed hired mercenaries to the main player.
            for (Player* p : g_Director->players->list) {
                if (p != nullptr && p->is_ai == 0 && p->is_in_world != 0 && this->IsCampaignMainPlayer(p)) {
                    this->SpawnCampaignMercenariesForPlayer(p, true);
                    break;
                }
            }
        }
    }
#endif
}

// 4fa5c4 (client: none)
void Server::SendArenaResults() {
    LogMessage("Sending arena results to hat");
    std::tm t = DateTime::Now().ToLocalTm();
    int32_t sec = t.tm_sec;
    int32_t min = t.tm_min;
    int32_t hour = t.tm_hour;
    int32_t year = t.tm_year + 1900;
    int32_t month = t.tm_mon + 1;
    int32_t day = t.tm_mday;
    std::string line;
    std::string result;
    result = StrFormat("Arena scores %02d.%02d.%02d %02d:%02d:%02d\n", day, month, year, hour, min, sec);
    int32_t count = IntSize(this->arena_names);
    for (int32_t i = 0; i < count; i++) {
        line = StrFormat("\"%s\" %d\n", this->arena_names[i].c_str(), this->arena_scores[i]);
        result += line;
    }
    result += "\n";
    g_Director->hat_connector.SendHatRawString(result.c_str(), IntSize(result));
}

// 4fa01f (client: none) - Arena mode file list setup
void Server::SetupArenaFileList() {
    this->arena_names.clear();
    this->arena_scores.clear();
    g_Director->net_main.SendBarePacket(HAT_SCORE_CLEAR, nullptr);
    this->map_elapsed_time2 = 0;
}

// 4ed2dc (client: 4f25d6)
void Server::SaveGame(std::string* filename) {
    LogMessage("Saving to:" + *filename);

    // Drop empty groups from every human player's group_list before saving.
    auto player_it = g_Director->players->list.begin();
    while (player_it != g_Director->players->list.end()) {
        Player* player = *player_it++;
        if (player->is_ai) {
            continue;
        }
        std::list<Group*>& groups = player->group_list->groups;
        auto group_it = groups.begin();
        while (group_it != groups.end()) {
            auto cur = group_it;
            Group* g = *group_it++;
            if (g->unit_list.empty()) {
                groups.erase(cur);
                delete g;
            }
        }
    }

    DiskFile file;
    if (!file.Open((*filename).c_str(), BinaryFile::kCreate | BinaryFile::kWrite | BinaryFile::kShareExclusive, nullptr)) {
        return;
    }

    MemoryFile mem_file;
    BinaryArchive ar(&mem_file, BinaryArchive::kStore);
    this->SerializeGame(ar);
    ar.Close();

    uint32_t mem_size = static_cast<uint32_t>(mem_file.GetLength());
    if (mem_size & 1) {
        ++mem_size;
        uint8_t pad = 0;
        mem_file.Write(&pad, 1);
    }

    int32_t num_words = mem_size / 2;
    // Pad by one extra zero word so src[1] lookahead on the final word stays in-bounds.
    mem_file.Buffer().push_back(0);
    mem_file.Buffer().push_back(0);
    uint16_t* src_base = reinterpret_cast<uint16_t*>(mem_file.Buffer().data());

    uint8_t* out_buf = new uint8_t[num_words * 3 + 16];
    *(uint32_t*)out_buf = num_words;
    uint8_t* out_ptr = out_buf + 4;

    uint16_t* src = src_base;
    int32_t i = 0;
    while (i < num_words) {
        if (i + 1 < num_words && src[0] == src[1]) {
            uint16_t* p = src;
            uint8_t count = 1;
            while ((i + count) < num_words && count < 0x7F && *p == *(p + 1)) {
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
            while ((i + count) < num_words && count < 0x7F && *p != *(p + 1)) {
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

    uint32_t compressed_size = static_cast<uint32_t>(out_ptr - out_buf);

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
    file.Seek(4, BinaryFile::kBegin);
    file.Write(&end_pos, 4);
    file.Close();
}

// 4f3188 (client: 4f54f6) - deserialise saved game state from archive
void Server::SerializeGame(BinaryArchive& ar) {
    this->ResetSavePtrMaps();
    this->saved_ptr_map[0] = nullptr;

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

        g_Director->players->Serialize(ar);
        this->object_lists->units_list->Serialize(ar);

        uint8_t has_world_state = (this->has_world_state != 0) ? 1 : 0;
        ar.Write(&has_world_state, 1);

        if (this->has_world_state != 0) {
            this->object_lists->building_list->Serialize(ar);
            this->object_lists->effects_list->Serialize(ar);
            g_Director->map->Serialize(ar);
            g_Director->world->Serialize(ar);
            this->object_lists->sack_list->Serialize(ar);

            int32_t caster_count = IntSize(this->object_lists->virtual_casters_list);
            ar << caster_count;
            auto pos = this->object_lists->virtual_casters_list.begin();
            while (pos != this->object_lists->virtual_casters_list.end()) {
                VirtualCaster* caster = *pos++;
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

        g_Director->players->Serialize(ar);
        this->object_lists->units_list->Serialize(ar);

        uint8_t has_world_state = 0;
        ar.Read(&has_world_state, 1);
        if (has_world_state == 0) {
            this->has_world_state = 0;
        } else {
            auto player_it = g_Director->players->list.begin();
            while (player_it != g_Director->players->list.end()) {
                Player* player = *player_it++;
                if (player->unit_list == nullptr) {
                    continue;
                }

                auto unit_it = player->unit_list->unit_list.begin();
                while (unit_it != player->unit_list->unit_list.end()) {
                    Unit* unit = *unit_it++;
                    if ((unit->unit_attrs & Unit::ATTR_PHASED_OUT) == 0) {
                        if (!ListContains(g_Director->server_units->unit_list, unit)) {
                            g_Director->server_units->AddTail(unit);
                        }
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

            std::string map_name = this->current_map_name;
            if (this->map_code != 0) {
                map_name = "Scenario\\" + map_name;
            }

            std::unique_ptr<MapAlm> alm;
            if (this->LoadMapFileData(map_name)) {
                static const uint8_t kEmpty = 0;
                const uint8_t* map_bytes = this->loaded_map_data.empty()
                    ? &kEmpty
                    : this->loaded_map_data.data();
                alm.reset(new MapAlm(map_bytes, this->loaded_map_data.size()));
            } else {
                alm.reset(new MapAlm(nullptr, 0));
            }
            delete g_Director->map;
            g_Director->map = new TerrainMap(alm.get(), g_Director->server_units);
            g_Director->map->Serialize(ar);

            if (g_Director->world == nullptr) {
                g_Director->world = new World(g_Director->map, g_Director->players);
                g_Director->world->Serialize(ar);
            }

            if (this->object_lists->sack_list == nullptr) {
                this->object_lists->sack_list = new SackList();
            }
            this->object_lists->sack_list->Serialize(ar);

            while (!this->object_lists->virtual_casters_list.empty()) {
                delete ListPopBack(this->object_lists->virtual_casters_list);
            }
            int32_t caster_count = 0;
            ar >> caster_count;
            for (int32_t i = 0; i < caster_count; i++) {
                Serializable* obj = ar.ReadObject(SERIAL_CLASS(VirtualCaster));
                this->object_lists->virtual_casters_list.push_back(static_cast<VirtualCaster*>(obj));
            }

            this->map_loader.LoadTriggers(alm.get(), 0);

            this->has_world_state = 1;
        }

        if (has_world_state != 0) {
            g_Director->server_units->FixupPointers();
            this->object_lists->units_list->FixupPointers();
            g_Director->map->RelinkAfterLoad();
            g_Director->world->RelinkPointers();
            this->object_lists->effects_list->FixupPointers();
        } else {
            auto player_it = g_Director->players->list.begin();
            while (player_it != g_Director->players->list.end()) {
                Player* player = *player_it++;
                if (player->unit_list == nullptr) {
                    continue;
                }

                auto unit_it = player->unit_list->unit_list.begin();
                while (unit_it != player->unit_list->unit_list.end()) {
                    Unit* unit = *unit_it++;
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
    this->ResetSavePtrMaps();
}

// 4edb83 (client: 4f2955) - Load saved game file
int32_t Server::LoadSavedGame(const std::string& filename) {
    LogMessage("Loading from:" + filename);
    DiskFile file;
    if (!file.Open(filename.c_str(), BinaryFile::kRead | BinaryFile::kShareDenyWrite, nullptr)) {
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
    if (compressed_size < 4) {
        delete[] buffer;
        return 1;
    }
    uint32_t num_words = *(uint32_t*)buffer;
    size_t out_bytes = static_cast<size_t>(num_words) * 2;
    uint8_t* out_base = new uint8_t[out_bytes]();
    uint8_t* out_ptr = out_base;
    uint8_t* out_end = out_base + out_bytes;
    const uint8_t* in_ptr = buffer + 4;
    uint32_t in_offset = 4;
    while (in_offset < compressed_size && out_ptr < out_end) {
        uint8_t ctrl = *in_ptr;
        if (ctrl & 0x80) {
            // RLE: repeat next uint16_t (ctrl & 0x7F) times
            if (in_offset + 3 > compressed_size) {
                break;
            }
            int32_t count = ctrl & 0x7F;
            uint16_t val16 = *(uint16_t*)(in_ptr + 1);
            for (int32_t i = 0; i < count && out_ptr + 2 <= out_end; i++) {
                *(uint16_t*)out_ptr = val16;
                out_ptr += 2;
            }
            in_ptr += 3;
            in_offset += 3;
        } else {
            // Literal: copy next (ctrl) uint16_t words verbatim
            int32_t count = ctrl;
            uint32_t byte_count = (uint32_t)count * 2;
            if (in_offset + 1 + byte_count > compressed_size) {
                break;
            }
            size_t avail_out = (size_t)(out_end - out_ptr);
            size_t copy_bytes = (byte_count < avail_out) ? byte_count : avail_out;
            if (copy_bytes > 0) {
                memcpy(out_ptr, in_ptr + 1, copy_bytes);
                out_ptr += copy_bytes;
            }
            in_ptr += byte_count + 1;
            in_offset += byte_count + 1;
        }
    }
    delete[] buffer;

    MemoryFile mem_file(out_base, static_cast<size_t>(num_words) * 2);
    BinaryArchive ar(&mem_file, BinaryArchive::kLoad);
#ifndef A2CLIENT
    try {
#endif
        this->SerializeGame(ar);
        ar.Close();
        mem_file.Close();
#ifndef A2CLIENT
    } catch (const ArchiveException&) {
        delete[] out_base;
        return 1;
    }
#endif

    delete[] out_base;
    return 0;
}

// 509879 (client: 50157b) - Summon a unit; returns the new unit (or nullptr on failure)
Human* Server::SummonUnit(std::string* unit_name, Unit* origin, int32_t is_hero) {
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
        g_Director->server_units->AddTailAllocId(unit);
    } else {
        unit->building_id = BldIdSet_AllocBit() & 0xffff;
    }

    Player* player = origin->pOwner;
    unit->pOwner = player;
    player->unit_list->AddTail(unit);

    Group* group = new Group();
    player->group_list->groups.push_back(group);

    group->AddUnit(unit);
    g_Director->world->ResetUnitToHold(unit);
    g_Director->world->ProcessAnimateDeadGroup(group);

    if (this->has_world_state == 0) {
        g_Director->net_main.SendUnitUpdate(unit, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    } else {
        g_Director->net_main.SendUnitUpdate(unit, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
    }

    return static_cast<Human*>(unit);
}

// 4f8b74 (client: none) - Spawn random sack on map
void Server::SpawnRandomSack() {
    uint8_t x = (uint8_t)(Random0N(g_Director->map->GetWidth() - 20) + 10);
    uint8_t y = (uint8_t)(Random0N(g_Director->map->GetHeight() - 20) + 10);
    int32_t scroll_type = Random0N(4);
    static const char* scroll_names[] = {
        "SuperScroll Teleport",
        "SuperScroll Fire Wall",
        "SuperScroll Poison Cloud",
        "SuperScroll Stone Curse",
        "SuperScroll Prismatic Spray",
    };
    Item* item = new Item(std::string(scroll_names[scroll_type]));
    if (!item) {
        return;
    }
    Inventory* inv = new Inventory();
    inv->PutItemIntoBagAtDefault(item);
    TokenPos pos(x, y, g_Director->map);
    this->object_lists->sack_list->DumpInventoryAt(&pos, inv, 0, 0);
}

// 4f8fbf (client: none) - Called when all team-game players are ready (sub-step)
void Server::UpdateQuestRune(int32_t team, int32_t picked_up) {
    const char* rune_name = team ? "Quest RuneA" : "Quest RuneF";

    if (picked_up) {
        // Rune was picked up: find it in a ground sack and remove it.
        SackList* sack_list = this->object_lists->sack_list;
        for (auto sack_it = sack_list->list.begin(); sack_it != sack_list->list.end();) {
            Sack* sack = *sack_it++;
            Item* rune_item = sack->inventory->FindItemByName(rune_name);
            if (!rune_item) {
                continue;
            }
            // Find and remove the inventory node that holds the rune.
            ListRemoveFirst(sack->inventory->items, rune_item);
            delete rune_item;
            if (sack->inventory->items.empty()) {
                // Sack is now empty: remove it from the map and the list.
                g_Director->map->RemoveSack(sack);
                g_Director->net_main.UntrackToken(sack);
                ListRemoveFirst(sack_list->list, sack);
                delete sack;
            } else {
                g_Director->net_main.BroadcastTokenState(sack, nullptr, 0);
            }
        }
    }

    // Rune was put back: reset flags and place it on the map at its spawn point.
    this->ctf_dropped[team] = 0;
    this->ctf_carrying[team] = 0;
    Item* item = new Item(rune_name);
    Inventory* inv = new Inventory();
    inv->PutItemIntoBagAtDefault(item);
    uint16_t yx = this->map_loader.drop_locations[team];
    uint8_t x = yx & 0xFF;
    uint8_t y = (yx >> 8) & 0xFF;
    TokenPos pos(x, y, g_Director->map);
    this->object_lists->sack_list->DropInventoryAt(&pos, inv, 0, 1);
}

// ============================================================
// Multiplayer Co-op Campaign (GAME_TYPE_CAMPAIGN)
// ============================================================

bool Server::IsCampaignMode() const {
    return g_Director != nullptr && g_Director->server_config.gameType == GAME_TYPE_CAMPAIGN;
}

Player* Server::GetCampaignMainPlayer() const {
    if (!this->IsCampaignMode() || g_Director == nullptr || g_Director->players == nullptr) {
        return nullptr;
    }
    const CampaignRuntime& rt = g_Director->campaign;
    Player* first_human = nullptr;
    for (Player* p : g_Director->players->list) {
        if (p == nullptr || p->is_ai != 0 || p->is_in_world == 0) {
            continue;
        }
        if (first_human == nullptr) {
            first_human = p;
        }
        if (rt.main_player_id != 0 && p->player_id == rt.main_player_id) {
            return p;
        }
    }
    return first_human;
}

bool Server::IsCampaignMainPlayer(const Player* player) const {
    if (player == nullptr || player->is_ai != 0 || !this->IsCampaignMode()) {
        return false;
    }
    Player* main_pl = this->GetCampaignMainPlayer();
    if (main_pl != nullptr) {
        g_Director->campaign.main_player_id = main_pl->player_id;
        return main_pl == player;
    }
    return g_Director->campaign.main_player_id == player->player_id;
}

void Server::SetCampaignMainPlayer(Player* new_main, const char* announcement) {
    if (!this->IsCampaignMode() || new_main == nullptr || new_main->is_ai != 0) {
        return;
    }
    CampaignRuntime& rt = g_Director->campaign;
    rt.main_player_id = new_main->player_id;
    rt.main_player_votes.clear();
    if (new_main->main_unit != nullptr) {
        int32_t is_mage = (new_main->main_unit->unit_attrs & Unit::ATTR_MAGE) ? 1 : 0;
        int32_t is_female = (new_main->main_unit->typeId == unit_type::hero_fighter_female ||
                             new_main->main_unit->typeId == unit_type::hero_mage_female) ? 1 : 0;
        rt.state.isMage = is_mage;
        rt.state.isFemale = is_female;
    }
    rt.scenario_dirty = true;
    LogMessage("[campaign] Active main player: " + new_main->name);
    if (announcement != nullptr && announcement[0] != '\0') {
        g_Director->net_main.AnnouncePlayerName(announcement, nullptr);
    }
    if (g_Director->players != nullptr) {
        for (Player* p : g_Director->players->list) {
            if (p != nullptr && p->is_ai == 0 && p->is_in_world != 0) {
                g_Director->net_main.SendScenarioState(p);
            }
        }
    }
}

void Server::TouchCampaignPlayerActivity(uint16_t player_id) {
    if (!this->IsCampaignMode() || player_id == 0) {
        return;
    }
    g_Director->campaign.player_last_activity_ms[player_id] = GetTicksMs();
}

void Server::ClearCampaignPlayerTracking(uint16_t player_id) {
    if (!this->IsCampaignMode() || player_id == 0) {
        return;
    }
    CampaignRuntime& rt = g_Director->campaign;
    rt.player_last_activity_ms.erase(player_id);
    rt.main_player_votes.erase(player_id);
    for (auto it = rt.main_player_votes.begin(); it != rt.main_player_votes.end(); ) {
        if (it->second == player_id) {
            it = rt.main_player_votes.erase(it);
        } else {
            ++it;
        }
    }
}

void Server::CheckCampaignMainPlayerAfk() {
    if (!this->IsCampaignMode() || g_Director->players == nullptr || g_Director->campaign.handling_mission_end) {
        return;
    }
    CampaignRuntime& rt = g_Director->campaign;
    Player* cur_main = this->GetCampaignMainPlayer();
    if (cur_main == nullptr) {
        return;
    }

    const uint32_t kMainAfkAutoHandoffMs = 2u * 60u * 1000u;
    uint32_t now_ms = GetTicksMs();
    auto main_it = rt.player_last_activity_ms.find(cur_main->player_id);
    if (main_it == rt.player_last_activity_ms.end()) {
        rt.player_last_activity_ms[cur_main->player_id] = now_ms;
        return;
    }
    uint32_t main_idle_ms = static_cast<uint32_t>(now_ms - main_it->second);
    if (main_idle_ms < kMainAfkAutoHandoffMs) {
        return;
    }

    Player* best_candidate = nullptr;
    uint32_t best_idle_ms = kMainAfkAutoHandoffMs;
    for (Player* p : g_Director->players->list) {
        if (p == nullptr || p == cur_main || p->is_ai != 0 || p->is_in_world == 0 || p->is_active == 0) {
            continue;
        }
        auto it = rt.player_last_activity_ms.find(p->player_id);
        if (it == rt.player_last_activity_ms.end()) {
            continue;
        }
        uint32_t idle_ms = static_cast<uint32_t>(now_ms - it->second);
        if (idle_ms < best_idle_ms) {
            best_idle_ms = idle_ms;
            best_candidate = p;
        }
    }

    if (best_candidate != nullptr) {
        std::string msg = StrFormat("%s is AFK. %s is now the main player.",
                                    cur_main->name.c_str(), best_candidate->name.c_str());
        this->SetCampaignMainPlayer(best_candidate, msg.c_str());
    }
}

void Server::HandleCampaignMainCommand(Player* requester, const std::string& arg) {
    if (!this->IsCampaignMode() || requester == nullptr || requester->is_ai != 0 || g_Director->players == nullptr) {
        return;
    }

    auto strip_clan = [](const std::string& full_name) -> std::string {
        size_t pipe = full_name.find('|');
        if (pipe == std::string::npos) {
            return full_name;
        }
        return full_name.substr(0, pipe);
    };

    Player* target = nullptr;
    std::string target_arg = arg;
    StrTrimLeft(target_arg);
    StrTrimRight(target_arg);

    if (target_arg.empty()) {
        target = requester;
    } else {
        std::string lowered_arg = target_arg;
        StrMakeLower(lowered_arg);
        Player* prefix_match = nullptr;
        int32_t prefix_count = 0;

        for (Player* p : g_Director->players->list) {
            if (p == nullptr || p->is_ai != 0 || p->is_in_world == 0 || p->is_active == 0) {
                continue;
            }
            std::string full_lower = p->name;
            StrMakeLower(full_lower);
            std::string short_lower = strip_clan(p->name);
            StrMakeLower(short_lower);

            if (full_lower == lowered_arg || short_lower == lowered_arg) {
                target = p;
                break;
            }
            if (full_lower.compare(0, lowered_arg.size(), lowered_arg) == 0 ||
                short_lower.compare(0, lowered_arg.size(), lowered_arg) == 0) {
                prefix_match = p;
                prefix_count++;
            }
        }
        if (target == nullptr) {
            if (prefix_count == 1) {
                target = prefix_match;
            } else if (prefix_count > 1) {
                g_Director->net_main.AnnouncePlayerName(
                    StrFormat("Multiple players match '%s'; please be more specific.", target_arg.c_str()),
                    requester);
                return;
            } else {
                g_Director->net_main.AnnouncePlayerName(
                    StrFormat("Player '%s' not found.", target_arg.c_str()),
                    requester);
                return;
            }
        }
    }

    CampaignRuntime& rt = g_Director->campaign;
    Player* cur_main = this->GetCampaignMainPlayer();
    if (target == cur_main) {
        if (requester == cur_main) {
            g_Director->net_main.AnnouncePlayerName(
                "You are already the main player. Use #main <player> to transfer leadership.",
                requester);
        } else {
            g_Director->net_main.AnnouncePlayerName(
                StrFormat("%s is already the main player.", cur_main->name.c_str()),
                requester);
        }
        return;
    }

    // 1. Voluntary transfer by current main player (or no main player online).
    if (cur_main == nullptr || cur_main == requester) {
        std::string msg = StrFormat("%s transferred main player to %s.",
                                    requester->name.c_str(), target->name.c_str());
        this->SetCampaignMainPlayer(target, msg.c_str());
        return;
    }

    // 2. Immediate claim if the current main player has been idle for >= 60s.
    const uint32_t kMainAfkClaimMs = 60u * 1000u;
    uint32_t now_ms = GetTicksMs();
    auto main_it = rt.player_last_activity_ms.find(cur_main->player_id);
    if (main_it != rt.player_last_activity_ms.end() &&
        static_cast<uint32_t>(now_ms - main_it->second) >= kMainAfkClaimMs) {
        std::string msg = StrFormat("%s is AFK. %s is now the main player.",
                                    cur_main->name.c_str(), target->name.c_str());
        this->SetCampaignMainPlayer(target, msg.c_str());
        return;
    }

    // 3. Majority vote (> 50% of online active human players).
    rt.main_player_votes[requester->player_id] = target->player_id;
    int32_t online_humans = 0;
    int32_t votes_for_target = 0;
    for (Player* p : g_Director->players->list) {
        if (p == nullptr || p->is_ai != 0 || p->is_in_world == 0 || p->is_active == 0) {
            continue;
        }
        online_humans++;
        auto vit = rt.main_player_votes.find(p->player_id);
        if (vit != rt.main_player_votes.end() && vit->second == target->player_id) {
            votes_for_target++;
        }
    }

    int32_t needed = (online_humans / 2) + 1;
    if (votes_for_target >= needed) {
        std::string msg = StrFormat("Vote passed (%d/%d): %s is now the main player.",
                                    votes_for_target, online_humans, target->name.c_str());
        this->SetCampaignMainPlayer(target, msg.c_str());
    } else {
        std::string short_target = strip_clan(target->name);
        std::string msg = StrFormat("%s voted for %s as main player (%d/%d needed; type #main %s to vote).",
                                    requester->name.c_str(), target->name.c_str(),
                                    votes_for_target, needed, short_target.c_str());
        g_Director->net_main.AnnouncePlayerName(msg, nullptr);
    }
}

bool Server::IsCampaignQuestItem(uint16_t item_id) const {
    if (item_id == 0) {
        return false;
    }
    const CampaignRuntime& rt = g_Director->campaign;
    if (rt.mission_quest_item_ids.count(item_id) > 0) {
        return true;
    }
    return item_id >= ItemId::SCRIPT_ITEM_OFFSET && item_id < ItemId::GOLD_PSEUDO_MIN;
}

void Server::DropCampaignQuestItems(Humanoid* unit) {
    if (unit == nullptr || unit->inventory == nullptr || unit->position == nullptr ||
        this->object_lists == nullptr || this->object_lists->sack_list == nullptr) {
        return;
    }

    Inventory* dropped = nullptr;
    for (auto it = unit->inventory->items.begin(); it != unit->inventory->items.end();) {
        Item* item = *it;
        if (item != nullptr && this->IsCampaignQuestItem(item->item_id)) {
            it = unit->inventory->items.erase(it);
            if (dropped == nullptr) {
                dropped = new Inventory();
            }
            dropped->PutItemIntoBagAtDefault(item);
        } else {
            ++it;
        }
    }

    if (dropped != nullptr) {
        this->object_lists->sack_list->DropInventoryAt(unit->position, dropped, 0, 1);
        if (unit->pOwner != nullptr) {
            g_Director->net_main.SendMonsterInventory(unit, unit->pOwner, 0, 0);
        }
    }
}

bool Server::SerializeCharacterToBuffer(Humanoid* humanoid, std::vector<uint8_t>& out) {
    out.clear();
    if (humanoid == nullptr || humanoid->pOwner == nullptr || humanoid->pOwner->login.empty()) {
        return false;
    }
    this->SaveCharacter(humanoid);
    std::string filename = g_Director->server_config.chr_base + humanoid->pOwner->login;
    DiskFile file;
    if (!file.Open(filename.c_str(), BinaryFile::kRead, nullptr)) {
        return false;
    }
    size_t len = static_cast<size_t>(file.GetLength());
    if (len == 0 || len > 0x100000) {
        file.Close();
        return false;
    }
    out.resize(len);
    file.Read(out.data(), len);
    file.Close();
    return true;
}

void Server::SnapshotCampaignPlayer(Player* player) {
    if (player == nullptr || player->is_ai != 0 || player->main_unit == nullptr || player->login.empty()) {
        return;
    }
    MissionPlayerSnapshot snap;
    snap.id = player->hat_player_id;
    snap.flags = player->flags;
    snap.login = player->login;
    if (!this->SerializeCharacterToBuffer(player->main_unit, snap.char_data)) {
        return;
    }
    snap.was_dead = (player->main_unit->decay != Unit::DECAY_ALIVE || player->main_unit->hp <= 0);
    if (snap.was_dead) {
        auto it = g_Director->campaign.player_respawn_ready_ms.find(player->player_id);
        if (it != g_Director->campaign.player_respawn_ready_ms.end()) {
            int32_t rem = static_cast<int32_t>(it->second - GetTicksMs());
            snap.respawn_remaining_ms = (rem > 0) ? static_cast<uint32_t>(rem) : 0;
        } else {
            snap.respawn_remaining_ms = 30000;
        }
    }
    uint64_t key = CampaignRuntime::MakeCharKey(snap.id, snap.flags);
    g_Director->campaign.mission_live_snapshots[key] = std::move(snap);
}

void Server::RefreshCampaignCityShops() {
    if (!this->IsCampaignMode() || this->object_lists == nullptr || this->object_lists->building_list == nullptr) {
        return;
    }
    for (Building* b : *this->object_lists->building_list) {
        Shop* shop = dynamic_cast<Shop*>(b);
        if (shop == nullptr) {
            continue;
        }
        int32_t town_id = ScenarioTownIdFromBuildingType(shop->typeId);
        AssortGenParams* params = ScenarioGetShopAssortmentForTown(town_id);
        if (params == nullptr) {
            continue;
        }
        for (int32_t k = 0; k < 4; k++) {
            shop->gen_params[k] = params[k];
        }
        shop->GenerateAssortment();
    }
}

bool Server::FindCampaignTownPos(int32_t town_id, uint8_t& out_x, uint8_t& out_y) {
    if (town_id < 1 || town_id > 3) {
        town_id = 1;
    }
    // 1. Prefer an explicit drop_location slot (0=Plagat, 1=Kaarg, 2=Druids).
    if (town_id - 1 < IntSize(this->map_loader.drop_locations)) {
        uint16_t yx = this->map_loader.drop_locations[town_id - 1];
        out_x = static_cast<uint8_t>(yx & 0xFF);
        out_y = static_cast<uint8_t>((yx >> 8) & 0xFF);
        if (out_x > 0 && out_y > 0) {
            return true;
        }
    }
    // 2. Fall back to spawning adjacent to that town's Inn or Shop building.
    if (this->object_lists != nullptr && this->object_lists->building_list != nullptr) {
        for (Building* b : *this->object_lists->building_list) {
            if (b == nullptr || b->position == nullptr) {
                continue;
            }
            if (ScenarioTownIdFromBuildingType(b->typeId) == town_id) {
                out_x = b->position->GetX();
                out_y = b->position->GetY();
                return true;
            }
        }
    }
    // 3. Last resort: first drop_location on the map.
    if (!this->map_loader.drop_locations.empty()) {
        uint16_t yx = this->map_loader.drop_locations[0];
        out_x = static_cast<uint8_t>(yx & 0xFF);
        out_y = static_cast<uint8_t>((yx >> 8) & 0xFF);
        return true;
    }
    return false;
}

bool Server::StartCampaignMission(int32_t mission_id) {
    if (!this->IsCampaignMode() || g_Director->campaign.in_mission || g_Director->campaign.handling_mission_end) {
        return false;
    }
    if (!ScenarioIsMissionAvailable(mission_id)) {
        return false;
    }
    CampaignRuntime& rt = g_Director->campaign;
    rt.handling_mission_end = true;

    // Leaving Plagat (town 1) removes it from available locations just like SP.
    if (rt.current_town_id == 1) {
        ScenarioLocation* plagat = ScenarioFindLocation(2, 1);
        if (plagat != nullptr) {
            ScenarioEnterLocation(plagat);
            int32_t dummy = -1;
            ScenarioLeaveLocation(&dummy);
        }
    }

    // Commit current city state + characters before launching the mission.
    rt.pending_next_mission_id = mission_id;
#ifndef A2CLIENT
    tangar_hat::NetCmdCampaignSetInMission(false);
    tangar_hat::NetCmdCampaignSave(0, false);
#endif

    std::string msg = StrFormat("Starting %s (#%d)...", ScenarioGetMissionTitle(mission_id), mission_id);
    g_Director->net_main.AnnouncePlayerName(msg, nullptr);
    this->SignalGameStart(0);
    return true;
}

void Server::HandleCampaignVictory(Player* requester) {
    if (!this->IsCampaignMode() || !g_Director->campaign.in_mission || g_Director->campaign.handling_mission_end) {
        return;
    }
    if (!this->IsCampaignMainPlayer(requester)) {
        g_Director->net_main.AnnouncePlayerName("Only the main player can complete the mission with #victory.", requester);
        return;
    }
    if (g_Director->world == nullptr || g_Director->world->mission_complete == 0) {
        g_Director->net_main.AnnouncePlayerName("Mission objectives are not complete yet.", requester);
        return;
    }

    CampaignRuntime& rt = g_Director->campaign;
    rt.handling_mission_end = true;

    int32_t finished_id = rt.active_mission_id;
    int32_t cutscene_id = -1;
    ScenarioLocation* mloc = ScenarioFindLocation(1, finished_id);
    if (mloc != nullptr) {
        ScenarioEnterLocation(mloc);
    }
    ScenarioLeaveLocation(&cutscene_id);
    rt.ClearMercenaryAssignments();

    int32_t campaign_status = (finished_id == 110) ? 1 : 0;
    if (ScenarioIsTownAvailable(2) && rt.current_town_id < 2) {
        rt.current_town_id = 2;
    }

    // Online players are saved on return via TangarKickAll once CampaignInMission=false;
    // remove them from mission_live_snapshots so only disconnected players are batch-saved via HAT_CONTROL.
    if (g_Director->players != nullptr) {
        for (Player* p : g_Director->players->list) {
            if (p != nullptr && p->is_ai == 0) {
                rt.mission_live_snapshots.erase(CampaignRuntime::MakeCharKey(p->hat_player_id, p->flags));
            }
        }
    }

#ifndef A2CLIENT
    if (rt.owner_login.empty()) {
        Player* owner_candidate = nullptr;
        if (requester != nullptr && requester->is_ai == 0 && !requester->login.empty() &&
            (requester->flags & 0xFF000000u) != GMF_ANY) {
            owner_candidate = requester;
        } else if (g_Director->players != nullptr) {
            for (Player* p : g_Director->players->list) {
                if (p != nullptr && p->is_ai == 0 && !p->login.empty() &&
                    (p->flags & 0xFF000000u) != GMF_ANY) {
                    owner_candidate = p;
                    break;
                }
            }
        }
        if (owner_candidate != nullptr) {
            rt.owner_login = owner_candidate->login;
            tangar_hat::NetCmdCampaignClaimOwner(rt.campaign_id, rt.owner_login);
            LogMessage("[campaign] Campaign owner claimed on mission victory by: " + owner_candidate->name);
        }
    }
    tangar_hat::NetCmdCampaignSetInMission(false);
    tangar_hat::NetCmdCampaignSave(campaign_status, true);
#endif
    rt.mission_live_snapshots.clear();
    rt.mission_new_char_baselines.clear();

    // Mission 10 -> Mission 20 direct transition (no city available yet, checkpoint already committed above).
    if (ScenarioIsTownAvailable(0) == 0 && ScenarioIsMissionAvailable(20) != 0) {
        rt.pending_next_mission_id = 20;
        g_Director->net_main.AnnouncePlayerName("Mission 10 complete! Checkpoint saved. Advancing to Mission 20...", nullptr);
    } else if (finished_id == 110) {
        rt.pending_next_mission_id = 0;
        g_Director->net_main.AnnouncePlayerName("Campaign complete! Congratulations! Returning to city...", nullptr);
    } else {
        rt.pending_next_mission_id = 0;
        g_Director->net_main.AnnouncePlayerName("Mission complete! Returning to city and saving progress...", nullptr);
    }

    this->SignalGameStart(0);
}

void Server::HandleCampaignAbandon(Player* requester) {
    if (!this->IsCampaignMode() || !g_Director->campaign.in_mission || g_Director->campaign.handling_mission_end) {
        return;
    }
    if (!this->IsCampaignMainPlayer(requester)) {
        g_Director->net_main.AnnouncePlayerName("Only the main player can abandon the mission with #abandon.", requester);
        return;
    }
    this->HandleCampaignMissionFail("Mission abandoned by main player. Rolling back to city checkpoint in 5 seconds...", 0, 5000);
}

void Server::HandleCampaignStartNew(Player* requester) {
    if (!this->IsCampaignMode()) {
        return;
    }
    CampaignRuntime& rt = g_Director->campaign;
    if (rt.reset_in_progress || rt.handling_mission_end || this->game_started != 0) {
        return;
    }

    auto reply = [requester](const std::string& msg) {
        if (requester != nullptr) {
            g_Director->net_main.AnnouncePlayerName(msg, requester);
        } else {
            Printf("%s", msg.c_str());
        }
    };

    bool is_admin = (requester == nullptr);
#ifndef A2CLIENT
    if (!is_admin && requester != nullptr && requester->is_ai == 0) {
        if ((requester->flags & 0xFF000000u) == GMF_ANY || tangar_ctl::IsFullRightsOverride()) {
            is_admin = true;
        }
    }
#endif

    // Protect active in-progress campaigns (at least 1 completed mission, not yet finished,
    // and last mission completed within the last 7 days): only the original creator or an admin can reset.
    if (!is_admin && requester != nullptr) {
        constexpr int64_t kCampaignProtectionWindowSec = 7LL * 24 * 60 * 60;
        uint32_t completed_missions = rt.CountCompletedMissions();
        bool is_finished = (rt.state.completedLocationFlags[110] != 0);
        int64_t now_sec = static_cast<int64_t>(std::time(nullptr));
        bool recently_active = (rt.last_activity_at > 0 && now_sec >= rt.last_activity_at &&
                                (now_sec - rt.last_activity_at) < kCampaignProtectionWindowSec);
        if (completed_missions > 0 && !is_finished && recently_active) {
            bool is_owner = (!rt.owner_login.empty() && StrCompareNoCase(requester->login, rt.owner_login) == 0);
            if (!is_owner) {
                reply("This campaign is in progress, it can only be reset by the player who started it (or after a week of inactivity).");
                return;
            }
        }
    }

    // Require a 2nd confirmation within 30 seconds for in-game callers to prevent accidental wipes.
    if (requester != nullptr) {
        uint32_t now = GetTicksMs();
        bool confirmed = (rt.pending_reset_player_id == requester->player_id) &&
            (static_cast<int32_t>(rt.pending_reset_deadline_ms - now) > 0);
        if (!confirmed) {
            rt.pending_reset_player_id = requester->player_id;
            rt.pending_reset_deadline_ms = now + 30000u;
            reply("WARNING: This will archive the current campaign and all its characters, and start a fresh campaign! Type #startnewcampaign again within 30 seconds to confirm.");
            return;
        }
        rt.pending_reset_player_id = 0;
        rt.pending_reset_deadline_ms = 0;
    }

    int32_t archive_status = (rt.state.completedLocationFlags[110] != 0) ? 1 : 2;
    const char* actor = (requester != nullptr) ? requester->name.c_str() : "<server>";
    Printf("[campaign] Starting new campaign requested by %s (archiving campaign #%u with status=%d).",
           actor, rt.campaign_id, archive_status);
    g_Director->net_main.AnnouncePlayerName(
        "Starting a new campaign! Current campaign archived; resetting to Plagat...", nullptr);

    rt.handling_mission_end = true;
    rt.pending_next_mission_id = 0;

#ifndef A2CLIENT
    // Queue campaign_reset_req BEFORE SignalGameStart/TangarKickAll on the FIFO hat_connector stream
    // so HAT archives the old campaign and allocates the new ActiveCampaignId before kicked clients return to HAT.
    if (tangar_hat::NetCmdCampaignReset(archive_status)) {
        rt.reset_in_progress = true;
        rt.reset_requested_ms = GetTicksMs();
        g_Director->hat_connector.ProcessConnections();
    } else {
        rt.ResetForNewCampaign(0, 1);
        ScenarioNewGame();
        rt.active = true;
        rt.loaded_from_hat = false;
    }
#else
    rt.ResetForNewCampaign(0, 1);
    ScenarioNewGame();
    rt.active = true;
    rt.loaded_from_hat = false;
#endif

    this->SignalGameStart(0);
}

void Server::HandleCampaignMissionFail(const char* reason, int32_t failure_code, uint32_t delay_ms) {
    if (!this->IsCampaignMode() || !g_Director->campaign.in_mission || g_Director->campaign.handling_mission_end) {
        return;
    }
    CampaignRuntime& rt = g_Director->campaign;
    rt.handling_mission_end = true;

    if (g_Director->players != nullptr) {
        for (Player* p : g_Director->players->list) {
            if (p == nullptr || p->is_ai != 0 || p->is_in_world == 0) {
                continue;
            }
            if (failure_code >= 2) {
                g_Director->net_main.SendInfoPacket(MISSION_RESULT, static_cast<uint32_t>(failure_code), 0, p);
            } else if (delay_ms > 0) {
                g_Director->net_main.SendInfoPacket(GAME_EVENT, 254, 0, p);
            }
        }
    }

    if (reason != nullptr && reason[0] != '\0') {
        g_Director->net_main.AnnouncePlayerName(reason, nullptr);
    }

    if (delay_ms > 0) {
        rt.pending_fail_rollback = true;
        rt.pending_fail_deadline_ms = GetTicksMs() + delay_ms;
        return;
    }

    this->ExecuteCampaignMissionFailRollback();
}

void Server::ExecuteCampaignMissionFailRollback() {
    if (!this->IsCampaignMode() || !g_Director->campaign.in_mission) {
        return;
    }
    CampaignRuntime& rt = g_Director->campaign;
    rt.pending_fail_rollback = false;
    rt.pending_fail_deadline_ms = 0;

    // Keep HAT CampaignInMission=true during TangarKickAll so returning logins are unlocked WITHOUT overwriting DB.
#ifndef A2CLIENT
    tangar_hat::NetCmdCampaignSetInMission(true);
#endif
    rt.mission_live_snapshots.clear();
    if (!rt.mission_start_scenario_blob.empty()) {
        ScenarioLoadFromBuffer(rt.mission_start_scenario_blob.data(), rt.mission_start_scenario_blob.size());
    }

    // If no town is open yet (wiped on Mission 20 after Mission 10 checkpoint), restart Mission 20.
    if (ScenarioIsTownAvailable(0) == 0 && ScenarioIsMissionAvailable(20) != 0) {
        rt.pending_next_mission_id = 20;
    } else {
        rt.pending_next_mission_id = 0;
    }

    this->SignalGameStart(0);
}

void Server::ReturnToCampaignCity(bool commit_progress) {
    if (!this->IsCampaignMode()) {
        return;
    }
    CampaignRuntime& rt = g_Director->campaign;
    rt.pending_next_mission_id = 0;
#ifndef A2CLIENT
    tangar_hat::NetCmdCampaignSetInMission(!commit_progress);
    if (commit_progress) {
        tangar_hat::NetCmdCampaignSave(0, true);
    }
#endif
    this->SignalGameStart(0);
}

bool Server::HandleCampaignChatCommand(Player* player, const std::string& text) {
    if (!this->IsCampaignMode() || player == nullptr) {
        return false;
    }
    std::string trimmed = text;
    StrTrimLeft(trimmed);
    StrTrimRight(trimmed);
    std::string lowered = trimmed;
    StrMakeLower(lowered);

    if (lowered == "#victory") {
        this->HandleCampaignVictory(player);
        return true;
    }
    if (lowered == "#abandon" || lowered == "#retreat") {
        this->HandleCampaignAbandon(player);
        return true;
    }
    if (lowered == "#startnewcampaign") {
        this->HandleCampaignStartNew(player);
        return true;
    }
    if (lowered == "#main") {
        this->HandleCampaignMainCommand(player, "");
        return true;
    }
    if (lowered.size() > 6 && lowered.compare(0, 6, "#main ") == 0) {
        this->HandleCampaignMainCommand(player, trimmed.substr(6));
        return true;
    }
    return false;
}

void Server::HandleClientScenarioAction(Player* player, uint32_t action_kind, uint32_t param) {
    if (!this->IsCampaignMode() || player == nullptr) {
        return;
    }

    if (action_kind == CAMPAIGN_ACTION_VICTORY) {
        this->HandleCampaignVictory(player);
        return;
    }

    if (!g_Director->campaign.is_city) {
        return;
    }

    if (action_kind == CAMPAIGN_ACTION_TALK_INN) {
        // Any player in the campaign city may talk to tavern visitors, unlock missions, or hire/release mercenaries.
        bool valid_entry = false;
        for (int32_t town_id = 1; town_id <= 3; town_id++) {
            if (!ScenarioIsTownAvailable(town_id) && !(town_id == 1 && g_Director->campaign.current_town_id == 1)) {
                continue;
            }
            int32_t ids[32];
            int32_t count = 0;
            ScenarioEnterInnForTown(town_id, ids, &count);
            for (int32_t i = 0; i < count; i++) {
                uint32_t raw_id = static_cast<uint32_t>(ids[i]);
                if ((raw_id & ~ScenarioTavernEntryId::HIRED_FLAG) == (param & ~ScenarioTavernEntryId::HIRED_FLAG)) {
                    valid_entry = true;
                    break;
                }
            }
            if (valid_entry) {
                break;
            }
        }
        if (!valid_entry) {
            return;
        }

        CampaignRuntime& rt = g_Director->campaign;
        ScenarioTavernEntryId talk(param);
        bool mission_was_available = false;
        if (talk.kind == ScenarioTavernEntryId::KIND_UNLOCK_MISSION) {
            mission_was_available = (ScenarioIsMissionAvailable(static_cast<int32_t>(talk.talk_or_mission_id)) != 0);
        }
        uint32_t before_druid_flags = rt.shops_assortment[3][3].flags.raw;

        ScenarioTalkTo(param);

        if (talk.kind == ScenarioTavernEntryId::KIND_HIREABLE_ALLY && talk.entry_id >= 1 && talk.entry_id <= 20) {
            int32_t slot = static_cast<int32_t>(talk.entry_id) - 1;
            bool now_hired = (rt.state.locationEntrySelectionFlags[slot] != 0);
            if (now_hired) {
                rt.merc_hired_by_id1[slot] = player->hat_player_id;
                g_Director->net_main.AnnouncePlayerName(
                    StrFormat("%s hired a mercenary for the next mission.", player->name.c_str()), nullptr);
            } else {
                rt.merc_hired_by_id1[slot] = 0;
                g_Director->net_main.AnnouncePlayerName(
                    StrFormat("%s released a mercenary.", player->name.c_str()), nullptr);
            }
        } else if (talk.kind == ScenarioTavernEntryId::KIND_UNLOCK_MISSION && !mission_was_available &&
                   ScenarioIsMissionAvailable(static_cast<int32_t>(talk.talk_or_mission_id)) != 0) {
            g_Director->net_main.AnnouncePlayerName(
                StrFormat("%s unlocked %s (#%u)!", player->name.c_str(),
                          ScenarioGetMissionTitle(static_cast<int32_t>(talk.talk_or_mission_id)),
                          talk.talk_or_mission_id),
                nullptr);
        }

        if (rt.shops_assortment[3][3].flags.raw != before_druid_flags) {
            this->RefreshCampaignCityShops();
            g_Director->net_main.AnnouncePlayerName(
                StrFormat("%s unlocked Elven gear in the Druid shop!", player->name.c_str()), nullptr);
        }
#ifndef A2CLIENT
        tangar_hat::NetCmdCampaignSave(0, false);
#endif
        rt.scenario_dirty = false;
        g_Director->net_main.SendScenarioState(nullptr);
    } else if (action_kind == CAMPAIGN_ACTION_ENTER_LOCATION) {
        int32_t mission_id = static_cast<int32_t>(param);
        if (ScenarioIsMissionAvailable(mission_id) == 0) {
            return;
        }
        if (!this->IsCampaignMainPlayer(player)) {
            g_Director->net_main.AnnouncePlayerName(
                StrFormat("%s wants %s (#%d).", player->name.c_str(), ScenarioGetMissionTitle(mission_id), mission_id),
                nullptr);
            return;
        }
        this->StartCampaignMission(mission_id);
    } else if (action_kind == CAMPAIGN_ACTION_TRAVEL_TOWN) {
        int32_t town_id = static_cast<int32_t>(param);
        if (player->main_unit == nullptr || (town_id != 2 && town_id != 3)) {
            return;
        }
        if (!ScenarioIsTownAvailable(town_id)) {
            g_Director->net_main.AnnouncePlayerName(
                StrFormat("%s is not yet unlocked.", ScenarioGetTownTitle(town_id)), player);
            return;
        }
        uint8_t tx = 0, ty = 0;
        if (this->FindCampaignTownPos(town_id, tx, ty)) {
            g_Director->map->TeleportUnit(player->main_unit, tx, ty);
            g_Director->net_main.SendInfoPacket(VIEW_POSITION, tx, ty, player);
            g_Director->net_main.AnnouncePlayerName(
                StrFormat("Traveled to %s.", ScenarioGetTownTitle(town_id)), player);
        }
    } else if (action_kind == CAMPAIGN_ACTION_OPEN_GLOBAL_MAP) {
        int32_t town_id = g_Director->campaign.current_town_id;
        if (player->main_unit != nullptr && player->main_unit->position != nullptr) {
            int32_t px = static_cast<int32_t>(player->main_unit->position->x);
            int32_t py = static_cast<int32_t>(player->main_unit->position->y);
            int32_t best_dist = 0x7FFFFFFF;
            for (int32_t tid = 1; tid <= 3; tid++) {
                uint8_t tx = 0, ty = 0;
                if (this->FindCampaignTownPos(tid, tx, ty)) {
                    int32_t dx = px - static_cast<int32_t>(tx);
                    int32_t dy = py - static_cast<int32_t>(ty);
                    int32_t d2 = dx * dx + dy * dy;
                    if (d2 < best_dist) {
                        best_dist = d2;
                        town_id = tid;
                    }
                }
            }
        }
        g_Director->net_main.SendScenarioState(player);
        g_Director->net_main.SendInfoPacket(OPEN_GLOBAL_MAP, town_id, 0, player);
    }
}

Unit* Server::CreateCampaignMercenaryUnit(int32_t uid, int32_t chapter, bool* out_is_human) const {
    if (uid <= 0) {
        return nullptr;
    }

    int32_t unit_info_id = GetGameDataRes().FindHumanByServerId(uid * 10 + 10000);
    bool not_human = (unit_info_id == 0);
    if (not_human) {
        unit_info_id = GetGameDataRes().FindMonsterByServerId(uid * 10 + 10000);
    }
    if (unit_info_id == 0) {
        return nullptr;
    }

    for (int32_t j = 1; j < 10; j++) {
        int32_t id_variant = not_human
            ? GetGameDataRes().FindMonsterByServerId(uid * 10 + 10000 + j)
            : GetGameDataRes().FindHumanByServerId(uid * 10 + 10000 + j);
        if (id_variant > 0) {
            int32_t scaled_id = not_human
                ? GetGameDataRes().FindMonsterByServerId(uid * 10 + 9998 + chapter / 10)
                : GetGameDataRes().FindHumanByServerId(uid * 10 + 9998 + chapter / 10);
            if (scaled_id != 0) {
                unit_info_id = scaled_id;
            }
            break;
        }
    }

    Unit* unit = nullptr;
    if (not_human) {
        unit = new Unit(GetGameDataRes().monsters[unit_info_id].name);
    } else {
        unit = new Human(GetGameDataRes().humans[unit_info_id].name, 0, nullptr);
    }
    if (unit != nullptr) {
        unit->server_id = static_cast<uint16_t>(uid);
        // "Doesn't give exp" flag: zero XP when attacked/killed and zero loot drop on death.
        unit->summoned = 1;
        unit->worth = 0;
    }
    if (out_is_human != nullptr) {
        *out_is_human = !not_human;
    }
    return unit;
}

void Server::SendCampaignInnPreviewUnits(Player* player, int32_t town_id) {
    if (player == nullptr || !this->IsCampaignMode()) {
        return;
    }
    this->ClearCampaignInnPreviewUnits(player);

    int32_t ids[32];
    int32_t count = 0;
    ScenarioEnterInnForTown(town_id, ids, &count);
    if (count <= 0) {
        return;
    }

    Player* preview_owner = g_Director->players->FindByName("Self");
    if (preview_owner == nullptr) {
        preview_owner = player;
    }

    int32_t chapter = ScenarioGetVar(0x300);
    int32_t sent_count = 0;
    for (int32_t i = 0; i < count; i++) {
        uint32_t server_id = static_cast<uint32_t>(ids[i]) & 0xFFFFu;
        Unit* preview = this->CreateCampaignMercenaryUnit(static_cast<int32_t>(server_id), chapter);
        if (preview == nullptr) {
            int32_t idx = GetGameDataRes().FindHumanByServerId(static_cast<int32_t>(server_id));
            bool is_monster = false;
            if (idx == 0) {
                idx = GetGameDataRes().FindMonsterByServerId(static_cast<int32_t>(server_id));
                is_monster = (idx != 0);
            }
            if (idx == 0) {
                continue;
            }
            if (is_monster) {
                preview = new Unit(GetGameDataRes().monsters[idx].name);
            } else {
                preview = new Human(GetGameDataRes().humans[idx].name, 0, nullptr);
            }
            preview->server_id = static_cast<uint16_t>(server_id);
        }

        preview->pOwner = preview_owner;
        preview->seen_by_mask = player->vision_sharing_id;
        preview->unit_attrs |= Unit::ATTR_PHASED_OUT;
        preview->building_id = static_cast<uint16_t>(0x7F00 + sent_count);
        g_Director->net_main.SendUnitUpdate(preview, player, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);
        delete preview;
        sent_count++;
    }

    if (sent_count > 0) {
        g_Director->campaign.inn_preview_count_by_player[player->player_id] = sent_count;
    }
}

void Server::ClearCampaignInnPreviewUnits(Player* player) {
    if (player == nullptr) {
        return;
    }
    auto it = g_Director->campaign.inn_preview_count_by_player.find(player->player_id);
    if (it == g_Director->campaign.inn_preview_count_by_player.end()) {
        return;
    }
    int32_t count = it->second;
    g_Director->campaign.inn_preview_count_by_player.erase(it);
    for (int32_t i = 0; i < count; i++) {
        PacketWord& pkt = g_Director->packets.packet_word;
        pkt.id = TOKEN_REMOVE;
        pkt.to_player_id = player->player_id;
        pkt.value = static_cast<uint16_t>(0x7F00 + i);
        g_Director->net_main.QueuePacketSend(&pkt);
    }
}

void Server::SpawnCampaignMercenariesForPlayer(Player* player, bool claim_unassigned_for_main) {
    if (!this->IsCampaignMode() || !g_Director->campaign.in_mission ||
        player == nullptr || player->is_ai != 0 || player->unit_list == nullptr || player->group_list == nullptr) {
        return;
    }

    CampaignRuntime& rt = g_Director->campaign;
    int32_t chapter = ScenarioGetVar(0x300);
    uint8_t spawn_x = 16;
    uint8_t spawn_y = 16;
    if (!this->map_loader.drop_locations.empty()) {
        uint16_t yx = this->map_loader.drop_locations[0];
        spawn_x = static_cast<uint8_t>(yx & 0xFF);
        spawn_y = static_cast<uint8_t>((yx >> 8) & 0xFF);
    } else if (player->main_unit != nullptr && player->main_unit->position != nullptr) {
        spawn_x = player->main_unit->position->GetX();
        spawn_y = player->main_unit->position->GetY();
    }

    bool is_main = this->IsCampaignMainPlayer(player);
    for (int32_t i = 0; i < 20; i++) {
        if (rt.state.locationEntryStates[i] == 0 || rt.state.locationEntrySelectionFlags[i] == 0) {
            continue;
        }
        if (rt.merc_spawned_in_mission[i]) {
            continue;
        }

        bool owns_slot = (rt.merc_hired_by_id1[i] != 0 &&
                          rt.merc_hired_by_id1[i] == player->hat_player_id);
        bool unclaimed_for_main = (is_main && (rt.merc_hired_by_id1[i] == 0 || claim_unassigned_for_main));
        if (!owns_slot && !unclaimed_for_main) {
            continue;
        }

        int32_t uid = i + 1;
        Unit* merc = this->CreateCampaignMercenaryUnit(uid, chapter);
        if (merc == nullptr) {
            continue;
        }

        if (this->PlaceCampaignUnit(merc, spawn_x, spawn_y) == 0) {
            delete merc;
            continue;
        }

        g_Director->server_units->AddTailAllocId(merc);
        merc->pOwner = player;
        player->unit_list->AddTail(merc);

        Group* grp = new Group();
        player->group_list->groups.push_back(grp);
        grp->AddUnit(merc);

        g_Director->world->ResetUnitToHold(merc);
        g_Director->world->ProcessAnimateDeadGroup(grp);
        g_Director->net_main.SendUnitUpdate(merc, nullptr, UNIT_UPD_ALL, EQUIP_SLOTS_ALL, 0, 0);

        rt.merc_spawned_in_mission[i] = true;
        LogMessage(StrFormat("[campaign] Spawned mercenary uid=%d (chapter=%d) for %s", uid, chapter, player->name.c_str()));
    }
}

int32_t Server::PlaceCampaignUnit(Unit* unit, uint8_t x, uint8_t y) {
    if (unit == nullptr || unit->position == nullptr || g_Director->map == nullptr) {
        return 0;
    }

    auto try_cell = [&](int32_t tx, int32_t ty) -> bool {
        int32_t cx = (std::max)(0, (std::min)(tx, 255));
        int32_t cy = (std::max)(0, (std::min)(ty, 255));
        unit->position->ClampToMap(cx, cy);
        if (this->multiplayer != 0 &&
            !g_Director->map->IsCellVisibleFromTop(unit->position->GetX(), unit->position->GetY(), 5)) {
            return false;
        }
        return g_Director->map->CanPlaceUnit(unit) != 0;
    };

    // 1. Try the exact drop location cell first.
    if (try_cell(x, y)) {
        return g_Director->map->PlaceUnit(unit);
    }

    // 2. Ten random tries within radius 5 around the drop location.
    for (int32_t i = 0; i < 10; i++) {
        int32_t tx = static_cast<int32_t>(x) - 5 + Random0N(10);
        int32_t ty = static_cast<int32_t>(y) - 5 + Random0N(10);
        if (try_cell(tx, ty)) {
            return g_Director->map->PlaceUnit(unit);
        }
    }

    // 3. Exhaustive ring-by-ring scan up to range 7 (closest cells first).
    for (int32_t r = 1; r <= 7; r++) {
        for (int32_t dx = -r; dx <= r; dx++) {
            for (int32_t dy = -r; dy <= r; dy++) {
                if (std::abs(dx) != r && std::abs(dy) != r) {
                    continue;
                }
                if (try_cell(static_cast<int32_t>(x) + dx, static_cast<int32_t>(y) + dy)) {
                    return g_Director->map->PlaceUnit(unit);
                }
            }
        }
    }

    return 0;
}
