#ifndef CAMPAIGN_DB_H_INCLUDED
#define CAMPAIGN_DB_H_INCLUDED

#include <cstdint>
#include <string>
#include <vector>

struct CampaignRecord {
    uint32_t id = 0;
    int32_t server_id = 0;
    int32_t status = 0; // 0 = active, 1 = completed, 2 = abandoned
    int32_t current_town_id = 1;
    std::string owner_login;
    int64_t last_activity_at = 0;
    std::vector<uint8_t> scenario_blob;
};

uint32_t Campaign_CountCompletedMissions(const std::vector<uint8_t>& scenario_blob);
bool Campaign_LoadOrCreateActive(int32_t server_id, CampaignRecord& out);
bool Campaign_LoadById(uint32_t campaign_id, CampaignRecord& out);
bool Campaign_SaveState(const CampaignRecord& rec);
bool Campaign_ClaimOwnerIfEmpty(uint32_t campaign_id, const std::string& owner_login);
bool Campaign_ResetActive(int32_t server_id, int32_t archive_status, CampaignRecord& out_new);
bool Campaign_SetCharacterCampaignId(const std::string& login, uint32_t id1, uint32_t id2, uint32_t campaign_id, uint32_t hat_id, uint32_t* out_char_id = nullptr);
uint32_t Campaign_GetCharacterCampaignId(const std::string& login, uint32_t id1, uint32_t id2);
bool Campaign_IsCharacterArchivedOrDeleted(const std::string& login, uint32_t id1, uint32_t id2, uint32_t active_campaign_id);

#endif // CAMPAIGN_DB_H_INCLUDED
