#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "shop_assortment.h"

struct ScenarioLocation;

struct ScenarioState {
    int32_t vars[512];
    int32_t locationEntrySelectionFlags[20];
    int32_t locationEntryStates[20];
    int32_t locationEntryLocationIds[20];
    int32_t reserved23cTo2ef[180];
    int32_t currentLocationTransientFlags[16];
    int32_t scenarioChapter;
    int32_t startMissionAllowed;
    int32_t specialDialogStateLowConfidence;
    int32_t innSceneUnlockedLowConfidence;
    int32_t followupLocationUnlockFlagLowConfidence;
    int32_t locationTransitionStateLowConfidence;
    int32_t laterSceneStateLowConfidence;
    int32_t rebuildAvailableLocationsPending;
    int32_t isMage;
    int32_t unk;
    int32_t pairedObjectiveBCompletedLowConfidence;
    int32_t endingVariantFlagLowConfidence;
    int32_t mission31UnlockedLowConfidence;
    int32_t isFemale;
    int32_t reserved30eTo37f[114];
    int32_t completedLocationFlags[128];
};

static_assert(sizeof(ScenarioState) == 0x1000, "ScenarioState must be 0x1000 bytes");
static_assert(offsetof(ScenarioState, completedLocationFlags) == 0xE00, "completedLocationFlags must be at offset 0xE00");

enum CampaignActionKind : uint32_t {
    CAMPAIGN_ACTION_TALK_INN        = 1,
    CAMPAIGN_ACTION_ENTER_LOCATION  = 2,
    CAMPAIGN_ACTION_TRAVEL_TOWN     = 3,
    CAMPAIGN_ACTION_VICTORY         = 4,
    CAMPAIGN_ACTION_OPEN_GLOBAL_MAP = 5,
};

struct MissionPlayerSnapshot {
    uint32_t id = 0;
    uint32_t flags = 0;
    std::string login;
    std::vector<uint8_t> char_data;
    bool was_dead = false;
    uint32_t respawn_remaining_ms = 0;
};

// Per-Director (per-tenant) campaign state and multiplayer mission runtime.
struct CampaignMissionDialogEntry {
    uint32_t event_id = 0;
    std::string title;
    bool unread = true;
};

struct CampaignRuntime {
    // Core scenario.dll state (formerly process globals).
    ScenarioState state = {};
    ScenarioLocation* current_location = nullptr;
    std::list<ScenarioLocation*> all_locations;
    std::list<ScenarioLocation*> available_locations;
    AssortGenParams shops_assortment[4][4] = {};

    // Multiplayer campaign metadata.
    uint32_t campaign_id = 0;
    int32_t current_town_id = 1;
    std::string owner_login;
    int64_t last_activity_at = 0;
    std::string town_map_name = "maps\\campaign_a2_town.alm";

    bool active = false;
    bool loaded_from_hat = false;
    bool is_city = true;
    bool in_mission = false;
    bool scenario_dirty = false;
    bool mission_complete_notified = false;
    uint16_t main_player_id = 0;

    // Mission-scoped state (cleared on mission start/end).
    int32_t active_mission_id = 0;
    int32_t pending_next_mission_id = 0;
    bool handling_mission_end = false;
    bool pending_fail_rollback = false;
    uint32_t pending_fail_deadline_ms = 0;
    bool mission_had_players = false;
    bool mission_empty_timer_active = false;
    uint32_t mission_empty_since_ms = 0;
    std::unordered_set<uint16_t> mission_quest_item_ids;
    std::vector<uint8_t> mission_start_scenario_blob;
    std::unordered_map<uint64_t, MissionPlayerSnapshot> mission_live_snapshots;
    std::unordered_map<uint64_t, std::vector<uint8_t>> mission_new_char_baselines;
    std::unordered_map<uint16_t, uint32_t> player_respawn_ready_ms;
    std::unordered_map<uint16_t, int32_t> inn_preview_count_by_player;
    std::unordered_map<uint16_t, uint32_t> player_last_activity_ms;
    std::unordered_map<uint16_t, uint16_t> main_player_votes;

    // Campaign Inn mercenaries (slots 0..19 correspond to uid 1..20).
    uint32_t merc_hired_by_id1[20] = {};
    bool merc_spawned_in_mission[20] = {};

    // Pending #startnewcampaign confirmation & HAT reset handshake.
    uint16_t pending_reset_player_id = 0;
    uint32_t pending_reset_deadline_ms = 0;
    bool reset_in_progress = false;
    uint32_t reset_requested_ms = 0;

    // Client-side metadata received from SERVER_SCENARIO_STATE.
    bool client_synced = false;
    bool client_is_city = false;
    bool client_mission_complete = false;
    uint16_t client_main_player_id = 0;
    int32_t client_current_kind = 0;
    int32_t client_current_id = 0;
    int32_t client_loaded_mission_text_id = 0;
    int32_t client_dialogs_mission_id = 0;
    std::vector<CampaignMissionDialogEntry> client_mission_dialogs;
    uint32_t client_last_dialog_notify_ms = 0;

    static uint64_t MakeCharKey(uint32_t id1, uint32_t id2) {
        return (static_cast<uint64_t>(id1) << 32) | static_cast<uint64_t>(id2);
    }

    void ClearMercenaryAssignments() {
        for (int32_t i = 0; i < 20; i++) {
            this->merc_hired_by_id1[i] = 0;
            this->merc_spawned_in_mission[i] = false;
        }
    }

    void ResetClientState() {
        this->client_synced = false;
        this->client_is_city = false;
        this->client_mission_complete = false;
        this->client_main_player_id = 0;
        this->client_current_kind = 0;
        this->client_current_id = 0;
        this->client_loaded_mission_text_id = 0;
        this->client_dialogs_mission_id = 0;
        this->client_mission_dialogs.clear();
        this->client_last_dialog_notify_ms = 0;
    }

    void ResetMissionRuntime() {
        this->mission_quest_item_ids.clear();
        this->mission_start_scenario_blob.clear();
        this->mission_live_snapshots.clear();
        this->mission_new_char_baselines.clear();
        this->player_respawn_ready_ms.clear();
        this->inn_preview_count_by_player.clear();
        this->player_last_activity_ms.clear();
        this->main_player_votes.clear();
        this->mission_complete_notified = false;
        this->handling_mission_end = false;
        this->pending_fail_rollback = false;
        this->pending_fail_deadline_ms = 0;
        this->mission_had_players = false;
        this->mission_empty_timer_active = false;
        this->mission_empty_since_ms = 0;
        for (int32_t i = 0; i < 20; i++) {
            this->merc_spawned_in_mission[i] = false;
        }
    }

    uint32_t CountCompletedMissions() const {
        uint32_t count = 0;
        for (int32_t i = 10; i < 128; i++) {
            if (this->state.completedLocationFlags[i] != 0) {
                count++;
            }
        }
        return count;
    }

    void ResetForNewCampaign(uint32_t new_campaign_id, int32_t town_id) {
        this->campaign_id = new_campaign_id;
        this->current_town_id = (town_id >= 1 && town_id <= 3) ? town_id : 1;
        this->owner_login.clear();
        this->last_activity_at = 0;
        this->is_city = true;
        this->in_mission = false;
        this->main_player_id = 0;
        this->active_mission_id = 0;
        this->pending_next_mission_id = 0;
        this->pending_reset_player_id = 0;
        this->pending_reset_deadline_ms = 0;
        this->reset_in_progress = false;
        this->reset_requested_ms = 0;
        this->ClearMercenaryAssignments();
        this->ResetMissionRuntime();
    }
};

CampaignRuntime& ActiveCampaign();

void ScenarioEnterInnForTown(int32_t town_id, int32_t* ids, int32_t* ids_num);
ScenarioLocation* ScenarioFindLocation(int32_t kind, int32_t id);
AssortGenParams* ScenarioGetShopAssortmentForTown(int32_t town_id);
int32_t ScenarioTownIdFromBuildingType(uint8_t type_id);
bool ScenarioIsCampaignHeroUnitId(uint32_t unit_script_id);
const char* ScenarioGetMissionTitle(int32_t mission_id);
const char* ScenarioGetTownTitle(int32_t town_id);

bool ScenarioSaveToBuffer(std::vector<uint8_t>& out);
bool ScenarioLoadFromBuffer(const uint8_t* data, size_t size);
bool ScenarioBuildSyncPayload(std::vector<uint8_t>& out);
bool ScenarioApplySyncPayload(const uint8_t* data, size_t size);
