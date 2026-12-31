#pragma once

#include <array>
#include <cstdint>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "bitset.h"
#include "campaign.h"
#include "net.h"
#include "packet.h"
#include "perf.h"
#include "player_file.h"
#include "quest_map.h"
#include "server.h"
#include "patch/config_new.h"
#include "patch/ctl_handle.h"
#include "patch/hat_net.h"
#include "patch/player_info.h"
#include "patch/screenshots.h"
#include "patch/server_state.h"

struct GameDataRes;
class IServerUI;
class PlayersList;
struct Resources;
class Shop;
struct TerrainMap;
class UnitList;
struct World;

// Holds all per-server/per-map mutable runtime state and tenant-scoped assets
// (Resources overlay, GameDataRes, base directory). Shared read-only text tables
// (TxtFile, g_DistTable, Thresholds) and client-only UI/GFX/Sound state stay
// outside Director so they can be shared across tenants.
struct Director {
    struct PacketScratch {
        Packet packet;
        PacketJoin packet_join;
        Packet2Dwords packet_2dwords;
        PacketTerrain packet_terrain;
        PacketUnitUpdate packet_unit_update;
        PacketWord packet_word;
        PacketGroupOrder packet_group_order;
        PacketItemTransfer packet_item_transfer;
        PacketEnterGame packet_enter_game;
        PacketDword packet_dword;
        PacketUnitAction packet_unit_action;
        PacketSack packet_sack;
        PacketMoveBroadcast packet_move_broadcast;
        PacketEffect packet_effect;
        PacketAoeZone packet_aoe_zone;
        PacketRangedAttack packet_ranged_attack;
        PacketFileChunk packet_file_chunk;
        PacketData packet_data;
        PacketUnitStateVec packet_unit_state_vec;
        PacketBuildingHp packet_building_hp;
        PacketUnitEquipment packet_unit_equipment;
        PacketUnitHp packet_unit_hp;
    };

    struct NetScratch {
        uint8_t recv_databuf[51200] = {};
    };

    struct PlayerFileScratch {
        static constexpr int32_t kKillStatsSize = 0x0A00;

        PacketUnitStateVec equip_packet;
        PacketUnitStateVec inv_packet;
        FileSectionBasicInfo basic_info_buf = {};
        FileSectionStats stats_buf = {};
        uint8_t kill_stats_buf[kKillStatsSize] = {};
        uint8_t section_40a_buf[kKillStatsSize] = {};
        uint32_t section_40a_size = 0;
        uint8_t compressed_buf[kKillStatsSize] = {};
    };

    // Core simulation & world state.
    Server* server = nullptr;
    IServerUI* ui = nullptr;
    bool multi_tenant = false;
    bool shared_base_dir = false;
    std::string base_dir;
    std::unique_ptr<Resources> resources;
    std::shared_ptr<GameDataRes> game_data;
    World* world = nullptr;
    TerrainMap* map = nullptr;
    PlayersList* players = nullptr;
    UnitList* server_units = nullptr;
    UnitList* unit_pool = nullptr;
    QuestMap quest_map;
    BitSet<0x6000> building_id_set;
    ServerObjectLists object_lists;
    uint16_t somewords[32][32] = {};
    int32_t shutdown_in = 0x7FFFFFFF;
    int32_t map_file_checksum = 0;
    std::unique_ptr<Shop> default_shop;
    PasswordManager password_manager;
    std::string srv_log_file;
    uint32_t tick_after_5min = 0;
    ServerPerfTrace server_perf;

    // Networking & HAT.
    // Declaration order matters: ll_driver references net_main, hat_ll_driver references hat_connector.
    uint32_t spectator_state = 0;
    CHlDriver hat_connector;
    CHlDriver net_main;
    CHlDriver net_local;
    CLlDriver ll_driver;
    CLlDriver hat_ll_driver;
    NetScratch net_scratch;

    // Reusable packet & player-file scratch buffers.
    PacketScratch packets;
    PlayerFileScratch player_file;

    // Server & Tangar patch configuration.
    ServerConfig server_config;
    PatchConfig config;

    // Campaign runtime state (scoped per-Director for multi-tenant isolation).
    CampaignRuntime campaign;

    // Tangar patch runtime state.
    PlayerInfo player_info[32] = {};
    ServerState server_state;
    std::mutex server_state_save_mutex;
    time_t server_state_last_save = 0;
    bool block_invis = false;
    std::unordered_map<uint16_t, uint32_t> staple_cells;
    std::unordered_map<std::string, std::string> map_votes;
    std::map<uint32_t, Shop*> shop_replacements;
    std::vector<ClientScreenshot> screenshots;
    uint32_t screenshot_uid = 0;
#ifdef _WIN32
    HANDLE server_instance_mutex_win = nullptr;
#else
    int32_t server_instance_mutex_linux = -1;
#endif
    tangar_hat::HatControlState hat_ctrl;
    tangar_ctl::ControlState ctl;

    Director();
    ~Director();

    Director(const Director&) = delete;
    Director& operator=(const Director&) = delete;
    Director(Director&&) = delete;
    Director& operator=(Director&&) = delete;

    Shop& DefaultShop();
    void ResetDefaultShop();

    void SetBaseDirFromConfigPath(const char* cfg_path);
    bool InitResources(std::string* error_out = nullptr);
    bool LoadGameData(std::string* error_out = nullptr);
};

extern thread_local Director* g_Director;

Director& GetPrimaryDirector();
void InitPrimaryDirector();
GameDataRes& GetGameDataRes();

bool IsAbsolutePath(const std::string& path);
std::string GetExeDirectory();
std::string NormalizeDirectoryPath(const std::string& path);
std::string ResolveTenantPath(const std::string& path, bool fallback_to_exe = false);
std::string ResolveTenantDirPath(const std::string& path, bool trailing_slash = true);

class ScopedDirector {
public:
    explicit ScopedDirector(Director* next) : prev_(g_Director) {
        g_Director = next;
    }

    ~ScopedDirector() {
        g_Director = this->prev_;
    }

    ScopedDirector(const ScopedDirector&) = delete;
    ScopedDirector& operator=(const ScopedDirector&) = delete;

private:
    Director* prev_;
};
