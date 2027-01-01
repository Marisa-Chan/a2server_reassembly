#include "campaign_db.h"

#include <cstring>
#include <ctime>

#include "config.h"
#include "sql.h"
#include "utils.h"

namespace {

bool ParseCampaignRow(db::Result* res, CampaignRecord& out) {
    if (res == nullptr) {
        return false;
    }
    out.id = static_cast<uint32_t>(res->GetInt("id"));
    out.server_id = res->GetInt("server_id");
    out.status = res->GetInt("status");
    out.current_town_id = res->GetInt("current_town_id");
    if (out.current_town_id < 1 || out.current_town_id > 3) {
        out.current_town_id = 1;
    }
    out.owner_login = res->GetString("owner_login");
    out.last_activity_at = res->GetInt64("last_activity_at");
    std::string blob = res->GetString("scenario_blob");
    out.scenario_blob.assign(blob.begin(), blob.end());
    return true;
}

void MarkArchivedCampaignCharactersDeleted(int32_t server_id) {
    // Soft-delete non-GM characters belonging to archived campaigns on this server
    // so their nicknames can be reused in a fresh campaign.
    std::string del_chars_q = Format(
        "UPDATE `characters` SET `deleted`='1' "
        "WHERE `campaign_id` IN (SELECT `id` FROM `campaigns` WHERE `server_id`='%d' AND `status`!='0') "
        "AND `deleted`='0' AND (`id2`&0x3F000000)!=0x3F000000",
        server_id);
    if (SQL_Query(del_chars_q) != 0) {
        Printf(LOG_Error, "[campaign] Failed to mark archived campaign characters deleted for server %d: %s\n",
               server_id, SQL_Error().c_str());
    }

    // Repair any active campaign characters whose hat_id was clobbered by a pre-fix batch save.
    std::string fix_hat_q = Format(
        "UPDATE `characters` SET `hat_id`='%u' "
        "WHERE `campaign_id` IN (SELECT `id` FROM `campaigns` WHERE `server_id`='%d' AND `status`='0') "
        "AND `deleted`='0' AND (`id2`&0x3F000000)!=0x3F000000 AND `hat_id`!='%u'",
        Config::HatIDCampaign, server_id, Config::HatIDCampaign);
    if (SQL_Query(fix_hat_q) != 0) {
        Printf(LOG_Error, "[campaign] Failed to repair campaign character hat_id for server %d: %s\n",
               server_id, SQL_Error().c_str());
    }
}

} // namespace

uint32_t Campaign_CountCompletedMissions(const std::vector<uint8_t>& scenario_blob) {
    // ScenarioState is 0x1000 bytes at offset 0 of scenario_blob, and
    // completedLocationFlags[128] sits at the final 0x200 bytes (offset 0xE00).
    constexpr size_t kScenarioStateSize = 0x1000;
    constexpr size_t kCompletedOffset = 0xE00;
    if (scenario_blob.size() < kScenarioStateSize) {
        return 0;
    }
    uint32_t count = 0;
    for (size_t i = 10; i < 128; i++) {
        int32_t flag = 0;
        std::memcpy(&flag, scenario_blob.data() + kCompletedOffset + i * sizeof(int32_t), sizeof(int32_t));
        if (flag != 0) {
            count++;
        }
    }
    return count;
}

bool Campaign_LoadById(uint32_t campaign_id, CampaignRecord& out) {
    if (!SQL_CheckConnected() || campaign_id == 0) {
        return false;
    }
    std::string query = Format(
        "SELECT `id`, `server_id`, `status`, `current_town_id`, `owner_login`, `last_activity_at`, `scenario_blob` "
        "FROM `campaigns` WHERE `id`='%u' LIMIT 1",
        campaign_id);
    auto res = SQL_Select(query);
    if (!res || res->NumRows() == 0) {
        return false;
    }
    res->NextRow();
    return ParseCampaignRow(res.get(), out);
}

bool Campaign_LoadOrCreateActive(int32_t server_id, CampaignRecord& out) {
    if (!SQL_CheckConnected()) {
        return false;
    }

    MarkArchivedCampaignCharactersDeleted(server_id);

    std::string select_q = Format(
        "SELECT `id`, `server_id`, `status`, `current_town_id`, `owner_login`, `last_activity_at`, `scenario_blob` "
        "FROM `campaigns` WHERE `server_id`='%d' AND `status`='0' ORDER BY `id` DESC LIMIT 1",
        server_id);
    auto res = SQL_Select(select_q);
    if (res && res->NumRows() > 0) {
        res->NextRow();
        return ParseCampaignRow(res.get(), out);
    }

    std::string insert_q = Format(
        "INSERT INTO `campaigns` (`server_id`, `status`, `current_town_id`, `owner_login`, `last_activity_at`, `scenario_blob`) "
        "VALUES ('%d', '0', '1', '', '0', X'')",
        server_id);
    if (SQL_Query(insert_q) != 0) {
        Printf(LOG_Error, "[campaign] Failed to create active campaign for server %d: %s\n",
               server_id, SQL_Error().c_str());
        return false;
    }

    res = SQL_Select(select_q);
    if (!res || res->NumRows() == 0) {
        return false;
    }
    res->NextRow();
    return ParseCampaignRow(res.get(), out);
}

bool Campaign_SaveState(const CampaignRecord& rec) {
    if (!SQL_CheckConnected() || rec.id == 0) {
        return false;
    }

    int64_t activity_ts = (rec.last_activity_at > 0) ? rec.last_activity_at : static_cast<int64_t>(std::time(nullptr));
    std::string q = Format(
        "UPDATE `campaigns` SET "
        "`status`='%d', `current_town_id`='%d', `last_activity_at`='%lld', `scenario_blob`=%s, "
        "`updated_at`=CURRENT_TIMESTAMP "
        "WHERE `id`='%u'",
        rec.status,
        rec.current_town_id,
        static_cast<long long>(activity_ts),
        SQL_FormatBlob(rec.scenario_blob).c_str(),
        rec.id);

    if (SQL_Query(q) != 0) {
        Printf(LOG_Error, "[campaign] Failed to save campaign %u: %s\n",
               rec.id, SQL_Error().c_str());
        return false;
    }
    return true;
}

bool Campaign_ClaimOwnerIfEmpty(uint32_t campaign_id, const std::string& owner_login) {
    if (!SQL_CheckConnected() || campaign_id == 0 || owner_login.empty()) {
        return false;
    }
    std::string esc_login = SQL_Escape(owner_login);
    std::string q = Format(
        "UPDATE `campaigns` SET `owner_login`='%s' "
        "WHERE `id`='%u' AND `owner_login`=''",
        esc_login.c_str(), campaign_id);
    if (SQL_Query(q) != 0) {
        Printf(LOG_Error, "[campaign] Failed to claim owner for campaign %u: %s\n",
               campaign_id, SQL_Error().c_str());
        return false;
    }
    return true;
}

bool Campaign_ResetActive(int32_t server_id, int32_t archive_status, CampaignRecord& out_new) {
    if (!SQL_CheckConnected()) {
        return false;
    }
    if (archive_status == 0) {
        archive_status = 2;
    }
    std::string archive_q = Format(
        "UPDATE `campaigns` SET `status`='%d', `updated_at`=CURRENT_TIMESTAMP "
        "WHERE `server_id`='%d' AND `status`='0'",
        archive_status, server_id);
    if (SQL_Query(archive_q) != 0) {
        Printf(LOG_Error, "[campaign] Failed to archive active campaign for server %d: %s\n",
               server_id, SQL_Error().c_str());
        return false;
    }
    MarkArchivedCampaignCharactersDeleted(server_id);
    return Campaign_LoadOrCreateActive(server_id, out_new);
}

bool Campaign_SetCharacterCampaignId(const std::string& login, uint32_t id1, uint32_t id2, uint32_t campaign_id, uint32_t hat_id, uint32_t* out_char_id) {
    if (!SQL_CheckConnected()) {
        return false;
    }
    std::string esc_login = SQL_Escape(login);
    auto lres = SQL_Select(Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", esc_login.c_str()));
    if (!lres || lres->NumRows() == 0) {
        return false;
    }
    lres->NextRow();
    int login_id = lres->GetInt("id");
    lres.reset();
    if (login_id < 0) {
        return false;
    }

    std::string upd = Format(
        "UPDATE `characters` SET `campaign_id`='%u', `hat_id`='%u' "
        "WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u'",
        campaign_id, hat_id, login_id, id1, id2);
    if (SQL_Query(upd) != 0) {
        Printf(LOG_Error, "[campaign] Failed to stamp campaign_id=%u on char (%u,%u): %s\n",
               campaign_id, id1, id2, SQL_Error().c_str());
        return false;
    }

    if (out_char_id != nullptr) {
        auto cres = SQL_Select(Format(
            "SELECT `id` FROM `characters` WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u' LIMIT 1",
            login_id, id1, id2));
        if (cres && cres->NumRows() > 0) {
            cres->NextRow();
            *out_char_id = static_cast<uint32_t>(cres->GetInt("id"));
        }
    }
    return true;
}

uint32_t Campaign_GetCharacterCampaignId(const std::string& login, uint32_t id1, uint32_t id2) {
    if (!SQL_CheckConnected()) {
        return 0;
    }
    std::string esc_login = SQL_Escape(login);
    auto lres = SQL_Select(Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", esc_login.c_str()));
    if (!lres || lres->NumRows() == 0) {
        return 0;
    }
    lres->NextRow();
    int32_t login_id = lres->GetInt("id");
    lres.reset();
    if (login_id < 0) {
        return 0;
    }

    auto cres = SQL_Select(Format(
        "SELECT `campaign_id` FROM `characters` "
        "WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u' AND `deleted`='0' AND `retarded`='0' LIMIT 1",
        login_id, id1, id2));
    if (!cres || cres->NumRows() == 0) {
        return 0;
    }
    cres->NextRow();
    int32_t camp_id = cres->GetInt("campaign_id");
    return camp_id > 0 ? static_cast<uint32_t>(camp_id) : 0;
}

bool Campaign_IsCharacterArchivedOrDeleted(const std::string& login, uint32_t id1, uint32_t id2, uint32_t active_campaign_id) {
    if (!SQL_CheckConnected()) {
        return false;
    }
    std::string esc_login = SQL_Escape(login);
    auto lres = SQL_Select(Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", esc_login.c_str()));
    if (!lres || lres->NumRows() == 0) {
        return false;
    }
    lres->NextRow();
    int32_t login_id = lres->GetInt("id");
    lres.reset();
    if (login_id < 0) {
        return false;
    }

    auto cres = SQL_Select(Format(
        "SELECT `campaign_id`, `deleted` FROM `characters` "
        "WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u' LIMIT 1",
        login_id, id1, id2));
    if (!cres || cres->NumRows() == 0) {
        return false;
    }
    cres->NextRow();
    if (cres->GetInt("deleted") != 0) {
        return true;
    }
    int32_t camp_id = cres->GetInt("campaign_id");
    if (camp_id > 0 && active_campaign_id != 0 && static_cast<uint32_t>(camp_id) != active_campaign_id) {
        return true;
    }
    return false;
}
