#include "checkpoint.h"
#include "circle.h"
#include "constants.h"
#include "login.h"
#include "sql.h"
#include "utils.h"
#include "config.h"
#include "kill_stats.h"
#include "merge_items.h"
#include "relic.h"
#include "server_id.h"
#include "shelf.h"
#include "thresholds.h"
#include "update_character.h"

#include "sha1.h"

#include <cinttypes>
#include <stdint.h>
#include <windows.h>
#include <limits>

#include <cstdlib> // For std::rand()

std::string Login_MakePassword(std::string password)
{
    //Printf("Login_MakePassword()\n");
    if(!Config::UseSHA1) return password;
    static unsigned char hash[20];
    static char hexstring[41];
    hexstring[40] = 0;
    sha1::calc(password.c_str(), password.length(), hash);
    sha1::toHexString(hash, hexstring);
    return std::string(hexstring);
}

bool Login_UnlockOne(std::string login)
{
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_unlockone = Format("UPDATE `logins` SET `locked_hat`='0' WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        if(SQL_Query(query_unlockone.c_str()) != 0)
        {
            return false;
        }

    }
    catch(...)
    {
        return false;
    }

    return true;
}

bool Login_UnlockAll()
{
    if(!SQL_CheckConnected()) return false;

    try
    {
        std::string query_unlockall = "UPDATE `logins` SET `locked_hat`='0'";
        if(SQL_Query(query_unlockall.c_str()) != 0)
        {
            return false;
        }

    }
    catch(...)
    {
        return false;
    }

    return true;
}

bool Login_Exists(std::string login)
{
    //Printf("Login_Exists()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `name` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result) {
            return false;
        }

        int rows = result->NumRows();

        return (rows > 0);
    }
    catch(...)
    {
        return true;
    }
}

bool Login_Create(std::string login, std::string password)
{
    //Printf("Login_Create()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        if(Login_Exists(login)) return false;
        login = SQL_Escape(login);

        std::string pass_new = SQL_Escape(Login_MakePassword(password));

        std::string query_createlgn = Format("INSERT INTO `logins` (`ip_filter`, `name`, `banned`, `banned_date`, `banned_unbandate`, `banned_reason`, `locked`, `locked_id1`, `locked_id2`, `locked_srvid`, `password`) VALUES \
                                            ('', '%s', '0', '0', '0', '', '0', '0', '0', '0', '%s')", login.c_str(), pass_new.c_str());

        if(SQL_Query(query_createlgn.c_str()) != 0)
        {
            return false;
        }
        int rows = SQL_AffectedRows();

        if(rows != 1) return false; // sql error

        return true; // login created
    }
    catch(...)
    {
        return false;
    }
}

bool Login_Delete(std::string login)
{
    //Printf("Login_Delete()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        int login_id = result->GetInt("id");
        result.reset();

        std::string query_deletelgn = Format("DELETE FROM `logins` WHERE LOWER(`name`)=LOWER('%s') AND `id`='%u'", login.c_str(), login_id);
        if(SQL_Query(query_deletelgn.c_str()) != 0)
        {
            return false;
        }

        if(SQL_AffectedRows() != 1)
        {
            return false;
        }

        if(login_id == -1)
        {
            return true; // Unclear if this should be `true` or `false`. On the one hand, the login was deleted, on the other --- the DB entry is clearly wrong.
        }

        std::string query_deletecharacters = Format("DELETE FROM `characters` WHERE `login_id`='%d'", login_id);
        if(SQL_Query(query_deletecharacters.c_str()) != 0)
        {
            return false;
        }

    }
    catch(...)
    {
        return false;
    }
    return true;
}

bool Login_GetPassword(std::string login, std::string& password)
{
    //Printf("Login_GetPassword()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        if(!Login_Exists(login)) return false;
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `password` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        password = result->GetString("password");
    }
    catch(...)
    {
        return false;
    }
    return true;
}

bool Login_SetPassword(std::string login, std::string password)
{
    //Printf("Login_SetPassword()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        if(!Login_Exists(login)) return false;
        login = SQL_Escape(login);

        std::string pass_new = SQL_Escape(Login_MakePassword(password));
        std::string query_setpasswd = Format("UPDATE `logins` SET `password`='%s' WHERE LOWER(`name`)=LOWER('%s')", pass_new.c_str(), login.c_str());
        if(SQL_Query(query_setpasswd.c_str()) != 0)
        {
            return false;
        }

        if(SQL_AffectedRows() != 1)
        {
            return false;
        }

    }
    catch(...)
    {
        return false;
    }

    return true;
}

bool Login_SetLocked(std::string login, bool locked_hat, bool locked, unsigned long id1, unsigned long id2, ServerIDType srvid)
{
    //Printf("Login_SetLocked()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        if(!Login_Exists(login)) return false;
        login = SQL_Escape(login);

        std::string query_setlockd = Format("UPDATE `logins` SET `locked_hat`='%u', `locked`='%u', `locked_id1`='%u', `locked_id2`='%u', `locked_srvid`='%u' WHERE LOWER(`name`)=LOWER('%s')",
                                                (unsigned int)locked_hat, (unsigned int)locked, id1, id2, srvid, login.c_str());
        if(SQL_Query(query_setlockd.c_str()) != 0)
        {
            return false;
        }

        /*
        if(SQL_AffectedRows() != 1)
        {
            return false;
        }
        */

    }
    catch(...)
    {
        return false;
    }
    return true;
}

bool Login_GetLocked(std::string login, bool& locked_hat, bool& locked, unsigned long& id1, unsigned long& id2, ServerIDType& srvid)
{
    //Printf("Login_GetLocked()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `locked_hat`, `locked`, `locked_id1`, `locked_id2`, `locked_srvid` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        locked_hat = (result->GetInt("locked_hat") != 0);
        locked = (result->GetInt("locked") != 0);
        id1 = result->GetInt("locked_id1");
        id2 = result->GetInt("locked_id2");
        srvid = static_cast<ServerIDType>(result->GetInt("locked_srvid"));

        return true;
    }
    catch(...)
    {
        return false;
    }
}

bool Login_SetBanned(std::string login, bool banned, unsigned long date_ban, unsigned long date_unban, std::string reason)
{
    //Printf("Login_SetBanned()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        if(!Login_Exists(login)) return false;
        login = SQL_Escape(login);
        reason = SQL_Escape(reason);


        std::string query_setlockd = Format("UPDATE `logins` SET `banned`='%u', `banned_date`='%u', `banned_unbandate`='%u', `banned_reason`='%s' WHERE LOWER(`name`)=LOWER('%s')",
                                                (unsigned int)banned, date_ban, date_unban, reason.c_str(), login.c_str());
        if(SQL_Query(query_setlockd.c_str()) != 0)
        {
            return false;
        }

        if(SQL_AffectedRows() != 1)
        {
            return false;
        }

    }
    catch(...)
    {
        return false;
    }
    return true;
}

bool Login_GetBanned(std::string login, bool& banned, unsigned long& date_ban, unsigned long& date_unban, std::string& reason)
{
    //Printf("Login_GetBanned()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `id`, `banned`, `banned_date`, `banned_unbandate`, `banned_reason` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        banned = (result->GetInt("banned") != 0);
        date_ban = result->GetInt("banned_date");
        date_unban = result->GetInt("banned_unbandate");
        reason = result->GetString("banned_reason");

        return true;
    }
    catch(...)
    {
        return false;
    }
}

bool Login_SetMuted(std::string login, bool muted, unsigned long date_mute, unsigned long date_unmute, std::string reason)
{
    //Printf("Login_SetMuted()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        if(!Login_Exists(login)) return false;
        login = SQL_Escape(login);
        reason = SQL_Escape(reason);


        std::string query_setlockd = Format("UPDATE `logins` SET `muted`='%u', `muted_date`='%u', `muted_unmutedate`='%u', `muted_reason`='%s' WHERE LOWER(`name`)=LOWER('%s')",
                                                (unsigned int)muted, date_mute, date_unmute, reason.c_str(), login.c_str());
        if(SQL_Query(query_setlockd.c_str()) != 0)
        {
            return false;
        }

        if(SQL_AffectedRows() != 1)
        {
            return false;
        }

    }
    catch(...)
    {
        return false;
    }
    return true;
}

bool Login_GetMuted(std::string login, bool& muted, unsigned long& date_mute, unsigned long& date_unmute, std::string& reason)
{
    //Printf("Login_GetMuted()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `id`, `muted`, `muted_date`, `muted_unmutedate`, `muted_reason` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        muted = (result->GetInt("muted") != 0);
        date_mute = result->GetInt("muted_date");
        date_unmute = result->GetInt("muted_unmutedate");
        reason = result->GetString("muted_reason");

        return true;
    }
    catch(...)
    {
        return false;
    }
}

#include "CCharacter.h"

std::string Login_SerializeItems(CItemList& list)
{
    std::string out;
    out = Format("[%u,%u,%u,%u]", list.UnknownValue0, list.UnknownValue1, list.UnknownValue2, list.Items.size());
    for(std::vector<CItem>::iterator it = list.Items.begin(); it != list.Items.end(); ++it)
    {
        CItem& item = (*it);
        out += Format(";[%u,%u,%u,%u", item.Id, (uint32_t)item.IsMagic, item.Price, item.Count);
        if(item.IsMagic)
        {
            for(std::vector<CEffect>::iterator jt = item.Effects.begin(); jt != item.Effects.end(); ++jt)
            {
                CEffect& effect = (*jt);
                out += Format(",{%u:%u:%u:%u}", effect.Id1, effect.Value1, effect.Id2, effect.Value2);
            }
        }
        out += "]";
    }
    return SQL_Escape(out);
}

CItemList Login_UnserializeItems(std::string list)
{
    CItemList items;
    items.UnknownValue0 = 0;
    items.UnknownValue1 = 0;
    items.UnknownValue2 = 0;

    std::vector<std::string> f_str = Explode(list, ";");
    std::string of_listdata = Trim(f_str[0]);
    if(of_listdata[0] != '[' || of_listdata[of_listdata.length()-1] != ']') return items;
    of_listdata.erase(0, 1);
    of_listdata.erase(of_listdata.length()-1, 1);
    std::vector<std::string> f_listdata = Explode(of_listdata, ",");
    if(f_listdata.size() != 4) return items;

    items.UnknownValue0 = static_cast<uint8_t>(StrToInt(Trim(f_listdata[0])));
    items.UnknownValue1 = static_cast<uint8_t>(StrToInt(Trim(f_listdata[1])));
    items.UnknownValue2 = static_cast<uint8_t>(StrToInt(Trim(f_listdata[2])));
    items.Items.resize(StrToInt(Trim(f_listdata[3])));

    f_str.erase(f_str.begin());

    for(std::vector<CItem>::iterator it = items.Items.begin(); it != items.Items.end(); ++it)
    {
        CItem& item = (*it);
        item.Id = 0;
        item.Count = 1;
        item.IsMagic = false;
        item.Price = 0;
        item.Effects.clear();

        if(!f_str.size()) return items;
        std::string of_itemdata = Trim(f_str[0]);
        if(of_itemdata[0] != '[' || of_itemdata[of_itemdata.length()-1] != ']') return items;
        of_itemdata.erase(0, 1);
        of_itemdata.erase(of_itemdata.length()-1, 1);
        std::vector<std::string> f_itemdata = Explode(of_itemdata, ",");
        if(f_itemdata.size() < 4) return items;
        item.Id = StrToInt(Trim(f_itemdata[0]));
        item.IsMagic = (StrToInt(Trim(f_itemdata[1])));
        item.Price = StrToInt(Trim(f_itemdata[2]));
        item.Count = static_cast<uint16_t>(StrToInt(Trim(f_itemdata[3])));
        if(item.IsMagic)
        {
            for(size_t i = 4; i < f_itemdata.size(); i++)
            {
                std::string of_efdata = f_itemdata[i];
                if(of_efdata[0] != '{' || of_efdata[of_efdata.length()-1] != '}') return items;
                of_efdata.erase(0, 1);
                of_efdata.erase(of_efdata.length()-1, 1);
                std::vector<std::string> f_efdata = Explode(of_efdata, ":");
                if(f_efdata.size() != 4) return items;
                CEffect effect;
                effect.Id1 = static_cast<uint8_t>(StrToInt(Trim(f_efdata[0])));
                effect.Value1 = static_cast<uint8_t>(StrToInt(Trim(f_efdata[1])));
                effect.Id2 = static_cast<uint8_t>(StrToInt(Trim(f_efdata[2])));
                effect.Value2 = static_cast<uint8_t>(StrToInt(Trim(f_efdata[3])));
                item.Effects.push_back(effect);
            }
        }
        f_str.erase(f_str.begin());
    }
    return items;
}

int AllowMage(const char* login) {
    int allow_mage = 0;

    std::string query_get_allow = Format("SELECT `allow_mage` FROM `logins` WHERE LOWER(`name`) = LOWER('%s')", SQL_Escape(login).c_str());
    auto res_allow = SQL_Select(query_get_allow);
    if (!res_allow) {
        Printf(LOG_Warning, "[DB] Failed to select `allow_mage` for login `%s`: %s\n", login, SQL_Error().c_str());
        return 0;
    }

    if (res_allow->NumRows() > 0) {
        res_allow->NextRow();
        allow_mage = res_allow->GetInt("allow_mage");
    }

    return allow_mage;
}

int AllowFemale(const std::string& login) {
    SimpleSQL query{Format("SELECT `allow_female` FROM `logins` WHERE LOWER(`name`) = LOWER('%s')", SQL_Escape(login).c_str())};
    if (!query) {
        return -1;
    }

    if (query.result->NumRows() > 0) {
        query.result->NextRow();
        return query.result->GetInt("allow_female");
    }

    return -1;
}

// Highest Discord role of an account as a number, -1 if none. Roles come from `logins`.`discordRole`
// (comma-separated, e.g. "Knight,Guard")
static int DiscordRoleNumber(const std::string& roles) {
    static const char* const ladder[] = {"Guard", "Knight", "Lord", "Magister", "Great Mage", "Keeper", "Maiar", "Demiurg", "Eternity"};
    int number = -1;
    for (int i = 0; i < 9; ++i) {
        if (("," + roles + ",").find(std::string(",") + ladder[i] + ",") != std::string::npos) {
            number = i;
        }
    }
    return number;
}

bool Login_SetCharacter(std::string login, unsigned long id1, unsigned long id2, unsigned long size, char* data, std::string nickname, ServerIDType srvid)
{
    //Printf("Login_SetCharacter()\n");
    if(!SQL_CheckConnected()) return false; // Check if SQL connection is active

    try
    {
        login = SQL_Escape(login); // Escape SQL characters in login string
        nickname = SQL_Escape(nickname); // Escape SQL characters in nickname string


        // Query to check if login exists
        std::string query_checklgn = Format("SELECT `id`, COALESCE(`discordRole`, '') AS `discordRole` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        int login_id = result->GetInt("id");
        const int discord_role = DiscordRoleNumber(result->GetString("discordRole"));
        result.reset();

        // Check if login id is valid
        if (login_id == -1) {
            return false;
        }

        // Query to check if character exists
        std::string query_checkchr = Format(
            "SELECT `id`, `ascended`, `completed_circles`, `collected_treasures` FROM `characters` WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u'",
            login_id, id1, id2);
        int character_id = -1;
        uint32_t db_ascended = 0;
        uint8_t db_completed_circles = 0;
        uint64_t db_collected_treasures = 0;
        result = SQL_Select(query_checkchr);
        if (!result) {
            return false;
        }

        // FLAG to determine if character needs to be created
        bool create = true;
        if (result->NumRows() == 1) {
            result->NextRow();
            character_id = result->GetInt("id");
            db_ascended = static_cast<uint32_t>(result->GetInt("ascended"));
            db_completed_circles = static_cast<uint8_t>(result->GetInt("completed_circles"));
            db_collected_treasures = static_cast<uint64_t>(result->GetInt64("collected_treasures"));
            create = false;
        }
        result.reset();

        // RETARDED CHARACTER
        if(size == 0x30 && *(unsigned long*)(data) == 0xFFDDAA11)
        {
            // Extract character attributes from data
            uint8_t p_nickname_length = *(uint8_t*)(data + 4);
            if (p_nickname_length > 0x30 - 20) {
                p_nickname_length = 0x30 - 20;
            }
            uint8_t p_body = *(uint8_t*)(data + 5);
            uint8_t p_reaction = *(uint8_t*)(data + 6);
            uint8_t p_mind = *(uint8_t*)(data + 7);
            uint8_t p_spirit = *(uint8_t*)(data + 8);
            uint8_t p_base = *(uint8_t*)(data + 9);
            uint8_t p_picture = *(uint8_t*)(data + 10);
            uint8_t p_sex = *(uint8_t*)(data + 11);
            uint32_t p_id1 = *(uint32_t*)(data + 12);
            uint32_t p_id2 = *(uint32_t*)(data + 16);
            std::string p_nickname(data+20, p_nickname_length);
            std::string p_nick, p_clan;

            // Check for clan separator in nickname
            size_t splw = p_nickname.find('|');
            if(splw != std::string::npos)
            {
                p_nick = p_nickname;
                p_clan = p_nickname;
                p_nick.erase(splw); // Separate nickname
                p_clan.erase(0, splw+1); // Separate clan
            }
            else
            {
                p_nick = p_nickname;
                p_clan = "";
            }

            // SQL query for creating or updating a character
            std::string chr_query_create1;

            // if create FLAG is true - create a new character
            if(create)
            {
                chr_query_create1 = Format("INSERT INTO `characters` (`login_id`, `retarded`, `body`, `reaction`, `mind`, `spirit`, \
                                           `mainskill`, `picture`, `class`, `id1`, `id2`, `nick`, `clan`, `clantag`, `deleted`) VALUES \
                                           ('%u', '1', '%u', '%u', '%u', '%u', '%u', '%u', '%u', '%u', '%u', '%s', '%s', '', '0')", login_id,
                                                p_body, p_reaction, p_mind, p_spirit, p_base, p_picture, p_sex, p_id1, p_id2,
                                                SQL_Escape(p_nick).c_str(), SQL_Escape(p_clan).c_str());
            }
            // create FLAG is false - update an existing character
            else
            {
                chr_query_create1 = Format("UPDATE `characters` SET `login_id`='%u', `retarded`='1', `body`='%u', `reaction`='%u', `mind`='%u', `spirit`='%u', \
                                           `mainskill`='%u', `picture`='%u', `class`='%u', `id1`='%u', `id2`='%u', `nick`='%s', `clan`='%s', `clantag`='', `deleted`='0' \
                                           WHERE `login_id`='%u' AND `id1`='%u' AND `id2`='%u'", login_id,
                                                p_body, p_reaction, p_mind, p_spirit, p_base, p_picture, p_sex, p_id1, p_id2,
                                                SQL_Escape(p_nick).c_str(), SQL_Escape(p_clan).c_str(), login_id, id1, id2);
            }

            if(SQL_Query(chr_query_create1) != 0) // Execute character creation/update query
            {
                return false;
            }
        }
        // REGULAR CHARACTER
        else
        {
            BinaryStream strm; // Stream for handling binary data
            std::vector<uint8_t>& buf = strm.GetBuffer();
            for(size_t i = 0; i < size; i++)
                buf.push_back(data[i]); // Fill buffer with data

            strm.Seek(0);
            CCharacter chr;
            if(!chr.LoadFromStream(strm)) // Load character data from stream
            {
                return false;
            }
            chr.LoginID = login_id;
            chr.ID = character_id;
            chr.Ascended = db_ascended;
            chr.CompletedCircles = db_completed_circles;
            chr.CollectedTreasures = db_collected_treasures;

            if(chr.Clan.size() > 0) // Process clan data
            {
                int cpos = chr.Clan.find("[");
                if(cpos >= 0)
                {
                    if(cpos > 0 && chr.Clan[cpos-1] == '|')
                        cpos--;
                    chr.Clan = std::string(chr.Clan);
                    chr.Clan.erase(cpos);
                }
            }

            // Giga-characters are restored from a checkpoint if they've died.
            if (chr.Nick[0] == '_') {
                checkpoint::Checkpoint saved(character_id);
                bool can_restore = true;

                if (saved.load_failed) {
                    // Don't wipe the character based on unknown data.
                    Printf(LOG_Error, "[checkpoint] failed to load checkpoint for %d at server %d, not restoring\n", character_id, srvid);
                    can_restore = false;
                } else if (!saved.loaded_from_db && srvid != EASY) {
                    // Legends outside EASY must always have a checkpoint. If there's none, saving it has failed earlier.
                    Printf(LOG_Error, "[checkpoint] no checkpoint for %d at server %d, not restoring\n", character_id, srvid);
                    can_restore = false;

                    // Recreate the missing checkpoint from the current state, so the next death is restored to it.
                    if (!create && srvid != UNDEFINED) {
                        Printf(LOG_Info, "[checkpoint] recreating missing checkpoint for %d at server %d\n", character_id, srvid);
                        checkpoint::Checkpoint(chr, false, srvid >= NIGHTMARE).SaveToDB(character_id);
                    }
                } else if (!saved.loaded_from_db) {
                    // Character died on EASY before saving for the first time. Create a fake checkpoint from scratch.
                    saved.body = chr.Body;
                    saved.reaction = chr.Reaction;
                    saved.mind = chr.Mind;
                    saved.spirit = chr.Spirit;
                    saved.monsters_kills = 0;
                    saved.players_kills = 0;
                    saved.frags = 0;
                    saved.deaths = 0; // Set deaths to 0, so `chr.Deaths > saved.deaths` below will trigger.
                    saved.exp_fire_blade = 0;
                    saved.exp_water_axe = 0;
                    saved.exp_air_bludgeon = 0;
                    saved.exp_earth_pike = 0;
                    saved.exp_astral_shooting = 0;
                    saved.dress = "[0,0,40,12];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1];[0,0,0,1]";
                    saved.bag = "[0,0,0,0]";
                }

                if (can_restore && chr.Deaths > saved.deaths) {
                    Printf(LOG_Info, "[checkpoint] restoring character %d at server %d from %s checkpoint (deaths: character=%u, checkpoint=%u)\n",
                        character_id, srvid, saved.loaded_from_db ? "saved" : "fake", chr.Deaths, saved.deaths);
                    Printf(LOG_Info, "[checkpoint] character %d before restore: %s\n", character_id, checkpoint::DescribeCharacter(chr).c_str());
                    Printf(LOG_Info, "[checkpoint] character %d checkpoint: %s\n", character_id, saved.Describe().c_str());
                    if (srvid != EASY) { // On EASY server the base stats are preserved.
                        chr.Body = saved.body;
                        chr.Reaction = saved.reaction;
                        chr.Mind = saved.mind;
                        chr.Spirit = saved.spirit;
                    }
                    chr.ExpFireBlade = saved.exp_fire_blade;
                    chr.ExpWaterAxe = saved.exp_water_axe;
                    chr.ExpAirBludgeon = saved.exp_air_bludgeon;
                    chr.ExpEarthPike = saved.exp_earth_pike;
                    chr.ExpAstralShooting = saved.exp_astral_shooting;
                    chr.Dress = Login_UnserializeItems(saved.dress);
                    chr.Bag = Login_UnserializeItems(saved.bag);
                    chr.CollectedTreasures = saved.collected_treasures;
                    chr.Money = 0; // <-- reset money! other way it's dupe
                    update_character::ClearMonsterKills(chr); // reset info about killed mobs

                    if (chr.IsWizard()) {
                        update_character::WipeSpells(chr);
                    }

                    Printf(LOG_Info, "[checkpoint] character %d after restore: %s\n", character_id, checkpoint::DescribeCharacter(chr).c_str());

                    if (saved.loaded_from_db) { // If the character is new, we'll create a new checkpoint in `UpdateCharacter` anyway.
                        checkpoint::UpdateDeaths(character_id, chr.Deaths);
                    }
                }
            }

            // SQL query for updating a character
            std::string chr_query_update;

            // Extract sections from character data
            std::vector<uint8_t>& data_40A40A40 = chr.Section40A40A40.GetBuffer();
            std::vector<uint8_t>& data_55555555 = chr.Section55555555.GetBuffer();

            // if create FLAG is true - create a new character
            if(create)
            {
                // Query to insert character with all attributes
                // (((NOTE: `ascended`/`reclassed` fields are not at the server. It's DB-only field so we can update it only
                // when we receive character from the server (down below))). Here we just init it as 0.
                chr_query_update = Format("INSERT INTO `characters` ( \
                                                `login_id`, `id1`, `id2`, `hat_id`, \
                                                `unknown_value_1`, `unknown_value_2`, `unknown_value_3`, \
                                                `nick`, `clan`, \
                                                `picture`, `body`, `reaction`, `mind`, `spirit`, \
                                                `class`, `mainskill`, `flags`, `color`, \
                                                `monsters_kills`, `players_kills`, `frags`, `deaths`, \
                                                `spells`, `active_spell`, `money`, \
                                                `exp_fire_blade`, `exp_water_axe`, \
                                                `exp_air_bludgeon`, `exp_earth_pike`, \
                                                `exp_astral_shooting`, `bag`, `dress`, `clantag`, \
                                                `sec_55555555`, `sec_40A40A40`, `retarded`, `deleted`, \
                                                `ascended`, `reclassed`,\
                                                `points`) VALUES ( \
                                                    '%u', '%u', '%u', '%u', \
                                                    '%u', '%u', '%u', \
                                                    '%s', '%s', \
                                                    '%u', '%u', '%u', '%u', '%u', \
                                                    '%u', '%u', '%u', '%u', \
                                                    '%u', '%u', '%u', '%u', \
                                                    '%u', '%u', '%u', \
                                                    '%u', '%u', '%u', '%u', '%u', \
                                                    '%s', '%s', '%s', %s, %s, '0', '0', '0', '0', '0')",
                                                        login_id, chr.Id1, chr.Id2, chr.HatId,
                                                        chr.UnknownValue1, chr.UnknownValue2, chr.UnknownValue3,
                                                        SQL_Escape(chr.Nick).c_str(), SQL_Escape(chr.Clan).c_str(),
                                                        chr.Picture, chr.Body, chr.Reaction, chr.Mind, chr.Spirit,
                                                        chr.Sex, chr.MainSkill, chr.Flags, chr.Color,
                                                        chr.MonstersKills, chr.PlayersKills, chr.Frags, chr.Deaths,
                                                        chr.Spells, chr.ActiveSpell, chr.Money,
                                                        chr.ExpFireBlade, chr.ExpWaterAxe,
                                                        chr.ExpAirBludgeon, chr.ExpEarthPike,
                                                        chr.ExpAstralShooting,
                                                        Login_SerializeItems(chr.Bag).c_str(),
                                                        Login_SerializeItems(chr.Dress).c_str(),
                                                        SQL_Escape(chr.ClanTag).c_str(),
                                                        SQL_FormatBlob(data_55555555).c_str(),
                                                        SQL_FormatBlob(data_40A40A40).c_str());
            }
            // create FLAG is false - update an existing character
            else
            {
                auto update_result = UpdateCharacter(chr, srvid, shelf::StoreOnShelf, true, discord_role);
                update_character::SaveTreasurePoints(chr.ID, srvid, update_result.points);

                // Query to update character with new attributes
                // (((NOTE: ascended field is not at the server. It's DB-only field so we can update it only
                // when we receive character from the server - in this query)))
                chr_query_update = Format("UPDATE `characters` SET \
                                                `id1`='%u', `id2`='%u', `hat_id`='%u', \
                                                `unknown_value_1`='%u', `unknown_value_2`='%u', `unknown_value_3`='%u', \
                                                `nick`='%s', `clan`='%s', \
                                                `picture`='%u', `body`='%u', `reaction`='%u', `mind`='%u', `spirit`='%u', \
                                                `class`='%u', `mainskill`='%u', `flags`='%u', `color`='%u', \
                                                `monsters_kills`='%u', `players_kills`='%u', `frags`='%u', `deaths`='%u', \
                                                `spells`='%u', `active_spell`='%u', `money`='%u', \
                                                `exp_fire_blade`='%u', `exp_water_axe`='%u', \
                                                `exp_air_bludgeon`='%u', `exp_earth_pike`='%u', \
                                                `exp_astral_shooting`='%u', `bag`='%s', `dress`='%s', `deleted`='0', \
                                                `ascended` = `ascended` + %u, `reclassed` = `reclassed` + %u, \
                                                `completed_circles`='%u', `collected_treasures`='%" PRIu64 "', \
                                                `sec_55555555`=%s, `sec_40A40A40`=%s, `retarded`='0' \
                                                WHERE `login_id`='%u' AND `id1`='%u' AND `id2`='%u'",
                                                    chr.Id1, chr.Id2, chr.HatId,
                                                    chr.UnknownValue1, chr.UnknownValue2, chr.UnknownValue3,
                                                    SQL_Escape(chr.Nick).c_str(), SQL_Escape(chr.Clan).c_str(),
                                                    chr.Picture, chr.Body, chr.Reaction, chr.Mind, chr.Spirit,
                                                    chr.Sex, chr.MainSkill, chr.Flags, chr.Color,
                                                    chr.MonstersKills, chr.PlayersKills, chr.Frags, chr.Deaths,
                                                    chr.Spells, chr.ActiveSpell, chr.Money,
                                                    chr.ExpFireBlade, chr.ExpWaterAxe,
                                                    chr.ExpAirBludgeon, chr.ExpEarthPike,
                                                    chr.ExpAstralShooting,
                                                    Login_SerializeItems(chr.Bag).c_str(),
                                                    Login_SerializeItems(chr.Dress).c_str(),
                                                    update_result.ascended ? 1 : 0,
                                                    update_result.reclassed ? 1 : 0,
                                                    static_cast<unsigned>(chr.CompletedCircles),
                                                    chr.CollectedTreasures,
                                                    SQL_FormatBlob(data_55555555).c_str(),
                                                    SQL_FormatBlob(data_40A40A40).c_str(),
                                                    login_id, id1, id2);
            }

            if(SQL_Query(chr_query_update) != 0) // Execute update query
            {
                Printf(LOG_Error, "[SQL] %s\n", SQL_Error().c_str());

                return false;
            }

            Printf(LOG_Info, "[update] Character '%s' saved to the database\n", chr.GetFullName().c_str());
        }

        return true;
    }
    catch(...)
    {
        Printf(LOG_Error, "[SQL] Caught\n");

        return false;
    }

    return true; // Default return true
}


/**
 * Retrieves character data in binary format.
 *
 * @param login The login name of the user.
 * @param id1 The first part of the character's ID.
 * @param id2 The second part of the character's ID.
 * @param size Reference to store the size of the binary data.
 * @param data Reference to store the pointer to the binary data.
 * @param nickname Reference to store the character's nickname.
 * @param genericId Flag to determine whether to use a generic HatID.
 * @return true if the character data was successfully retrieved, false otherwise.
 */
// Called for operations like sending data over the network or saving it in a compact form.
bool Login_GetCharacter(std::string login, unsigned long id1, unsigned long id2, unsigned long& size, char*& data, std::string& nickname, bool genericId, CharacterProgress* progress)
{
    //Printf("Login_GetCharacter()\n");

    // Check if SQL connection is active
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login); // Escape SQL characters in login string


        // Query to check if login exists
        std::string query_checklgn = Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        int login_id = result->GetInt("id");
        result.reset();

        // Check if login id is valid
        if (login_id == -1) {
            return false;
        }

        // Query to get character data
        std::string query_character = Format("SELECT * FROM `characters` WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u' AND `deleted`='0'", login_id, id1, id2);
        result = SQL_Select(query_character);
        if (!result || result->NumRows() != 1) {
            return false;
        }

        result->NextRow();

        if (progress != nullptr) {
            progress->completed_circles = static_cast<uint8_t>(result->GetInt("completed_circles"));
            progress->ascended = static_cast<uint8_t>(result->GetInt("ascended"));
            progress->collected_treasures = static_cast<uint64_t>(result->GetInt64("collected_treasures"));
        }

        // Check if character is flagged as "retarded"
        bool p_retarded = (result->GetInt("retarded") != 0);
        if (p_retarded) {
            size = 0x30; // Set size for binary data
            data = new char[size]; // Allocate memory for binary data
            memset(data, 0, size);
            std::string p_nick = result->GetString("nick");
            std::string p_clan = result->GetString("clan");
            std::string p_nickname = p_nick; // Combine nickname and clan if clan exists
            if (p_clan.length()) {
                p_nickname += "|" + p_clan;
            }
            size_t copy_len = p_nickname.size();
            if (copy_len > 0x30 - 20) {
                copy_len = 0x30 - 20;
            }
            *(uint32_t*)(data) = 0xFFDDAA11; // Set magic number for binary data
            *(uint8_t*)(data + 4) = (uint8_t)copy_len;
            *(uint8_t*)(data + 5) = (uint8_t)result->GetInt("body");
            *(uint8_t*)(data + 6) = (uint8_t)result->GetInt("reaction");
            *(uint8_t*)(data + 7) = (uint8_t)result->GetInt("mind");
            *(uint8_t*)(data + 8) = (uint8_t)result->GetInt("spirit");
            *(uint8_t*)(data + 9) = (uint8_t)result->GetInt("mainskill");
            *(uint8_t*)(data + 10) = (uint8_t)result->GetInt("picture");
            *(uint8_t*)(data + 11) = (uint8_t)result->GetInt("class");
            *(uint32_t*)(data + 12) = (uint32_t)result->GetInt("id1");
            *(uint32_t*)(data + 16) = (uint32_t)result->GetInt("id2");
            memcpy(data + 20, p_nickname.data(), copy_len); // Copy nickname to binary data
            nickname = p_nick; // Set nickname
        }
        // Handle normal characters
        else {
            CCharacter chr;
            chr.LoginID = result->GetInt("login_id");
            chr.Id1 = result->GetInt("id1");
            chr.Id2 = result->GetInt("id2");
            chr.HatId = (genericId ? Config::HatID : result->GetInt("hat_id"));
            chr.UnknownValue1 = static_cast<uint8_t>(result->GetInt("unknown_value_1"));
            chr.UnknownValue2 = static_cast<uint8_t>(result->GetInt("unknown_value_2"));
            chr.UnknownValue3 = static_cast<uint8_t>(result->GetInt("unknown_value_3"));
            chr.Nick = result->GetString("nick");
            chr.Clan = result->GetString("clan");
            chr.ClanTag = result->GetString("clantag");
            chr.Picture = static_cast<uint8_t>(result->GetInt("picture"));
            chr.Body = static_cast<uint8_t>(result->GetInt("body"));
            chr.Reaction = static_cast<uint8_t>(result->GetInt("reaction"));
            chr.Mind = static_cast<uint8_t>(result->GetInt("mind"));
            chr.Spirit = static_cast<uint8_t>(result->GetInt("spirit"));
            chr.Sex = static_cast<uint8_t>(result->GetInt("class"));
            chr.MainSkill = static_cast<uint8_t>(result->GetInt("mainskill"));
            chr.Flags = static_cast<uint8_t>(result->GetInt("flags"));
            chr.Color = static_cast<uint8_t>(result->GetInt("color"));
            chr.MonstersKills = result->GetInt("monsters_kills");
            chr.PlayersKills = result->GetInt("players_kills");
            chr.Frags = result->GetInt("frags");
            chr.Deaths = result->GetInt("deaths");
            chr.Money = result->GetInt("money");
            chr.Spells = result->GetInt("spells");
            chr.ActiveSpell = result->GetInt("active_spell");
            chr.ExpFireBlade = result->GetInt("exp_fire_blade");
            chr.ExpWaterAxe = result->GetInt("exp_water_axe");
            chr.ExpAirBludgeon = result->GetInt("exp_air_bludgeon");
            chr.ExpEarthPike = result->GetInt("exp_earth_pike");
            chr.ExpAstralShooting = result->GetInt("exp_astral_shooting");

            // Handle additional sections
            std::string data_55555555 = result->GetString("sec_55555555");
            std::string data_40A40A40 = result->GetString("sec_40A40A40");
            chr.Section55555555.Reset();
            chr.Section55555555.WriteFixedString(data_55555555, data_55555555.size());
            chr.Section40A40A40.Reset();
            chr.Section40A40A40.WriteFixedString(data_40A40A40, data_40A40A40.size());

            chr.Bag = Login_UnserializeItems(result->GetString("bag"));
            chr.Dress = Login_UnserializeItems(result->GetString("dress"));

            // Serialize character to binary stream
            BinaryStream strm;
            if (!chr.SaveToStream(strm)) {
                return false;
            }

            // Copy binary stream to data
            std::vector<uint8_t>& buf = strm.GetBuffer();
            size = buf.size();
            data = new char[size];
            for (uint32_t i = 0; i < size; i++) {
                data[i] = buf[i];
            }

            nickname = chr.Nick; // Set nickname
        }

        return true;
    }
    catch(...)
    {
        return false;
    }

    return true; // Default return true
}

/**
 * Retrieves character data directly into a CCharacter object.
 *
 * @param login The login name of the user.
 * @param id1 The first part of the character's ID.
 * @param id2 The second part of the character's ID.
 * @param character Reference to store the retrieved character object.
 * @return true if the character data was successfully retrieved, false otherwise.
 */
// Called to get direct access to character attributes.
// It returns a populated CCharacter object that can be manipulated or accessed within the application.
bool Login_GetCharacter(std::string login, unsigned long id1, unsigned long id2, CCharacter& character)
{
    // Check if SQL connection is active
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login); // Escape SQL characters in login string


        // Query to check if login exists
        std::string query_checklgn = Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        int login_id = result->GetInt("id");
        result.reset();

        // Check if login id is valid
        if (login_id == -1) {
            return false;
        }

        // Query to get character data
        std::string query_character = Format("SELECT * FROM `characters` WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u' AND `deleted`='0'", login_id, id1, id2);
        result = SQL_Select(query_character);
        if (!result || result->NumRows() != 1) {
            return false;
        }

        result->NextRow();

        // Populate CCharacter object with character data
        bool p_retarded = (result->GetInt("retarded") != 0);
        CCharacter chr;
        chr.Retarded = p_retarded;
        chr.ID = result->GetInt("id");
        chr.LoginID = result->GetInt("login_id");
        chr.Ascended = static_cast<uint32_t>(result->GetInt("ascended"));
        chr.CompletedCircles = static_cast<uint8_t>(result->GetInt("completed_circles"));
        chr.CollectedTreasures = static_cast<uint64_t>(result->GetInt64("collected_treasures"));
        chr.Id1 = result->GetInt("id1");
        chr.Id2 = result->GetInt("id2");
        chr.HatId = result->GetInt("hat_id");
        chr.UnknownValue1 = static_cast<uint8_t>(result->GetInt("unknown_value_1"));
        chr.UnknownValue2 = static_cast<uint8_t>(result->GetInt("unknown_value_2"));
        chr.UnknownValue3 = static_cast<uint8_t>(result->GetInt("unknown_value_3"));
        chr.Nick = result->GetString("nick");
        chr.Clan = result->GetString("clan");
        chr.ClanTag = result->GetString("clantag");
        chr.Picture = static_cast<uint8_t>(result->GetInt("picture"));
        chr.Body = static_cast<uint8_t>(result->GetInt("body"));
        chr.Reaction = static_cast<uint8_t>(result->GetInt("reaction"));
        chr.Mind = static_cast<uint8_t>(result->GetInt("mind"));
        chr.Spirit = static_cast<uint8_t>(result->GetInt("spirit"));
        chr.Sex = static_cast<uint8_t>(result->GetInt("class"));
        chr.MainSkill = static_cast<uint8_t>(result->GetInt("mainskill"));
        chr.Flags = static_cast<uint8_t>(result->GetInt("flags"));
        chr.Color = static_cast<uint8_t>(result->GetInt("color"));
        chr.MonstersKills = result->GetInt("monsters_kills");
        chr.PlayersKills = result->GetInt("players_kills");
        chr.Frags = result->GetInt("frags");
        chr.Deaths = result->GetInt("deaths");
        chr.Money = result->GetInt("money");
        chr.Spells = result->GetInt("spells");
        chr.ActiveSpell = result->GetInt("active_spell");
        chr.ExpFireBlade = result->GetInt("exp_fire_blade");
        chr.ExpWaterAxe = result->GetInt("exp_water_axe");
        chr.ExpAirBludgeon = result->GetInt("exp_air_bludgeon");
        chr.ExpEarthPike = result->GetInt("exp_earth_pike");
        chr.ExpAstralShooting = result->GetInt("exp_astral_shooting");

        // Handle additional sections
        std::string data_55555555 = result->GetString("sec_55555555");
        std::string data_40A40A40 = result->GetString("sec_40A40A40");
        chr.Section55555555.Reset();
        chr.Section55555555.WriteFixedString(data_55555555, data_55555555.size());
        chr.Section40A40A40.Reset();
        chr.Section40A40A40.WriteFixedString(data_40A40A40, data_40A40A40.size());

        chr.Bag = Login_UnserializeItems(result->GetString("bag"));
        chr.Dress = Login_UnserializeItems(result->GetString("dress"));

        character = chr; // Set the character object

        return true;
    }
    catch(...)
    {
        return false;
    }

    return true; // Default return true
}


bool Login_GetCharacterList(std::string login, std::vector<CharacterInfo>& info, int hatId)
{
    //Printf("Login_GetCharacterList()\n");
    info.clear();

    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        int login_id = result->GetInt("id");
        result.reset();
        if (login_id == -1) {
            return false;
        }

        std::string query_character = Format("SELECT `id1`, `id2` FROM `characters` WHERE `login_id`='%d' AND `deleted`='0' AND `retarded`='0'", login_id);
        if (hatId > 0) {
            query_character += Format(" AND (`hat_id`='%d' or (`id2`&0x3F000000)=0x3F000000)", hatId);
        }
        result = SQL_Select(query_character);
        if (!result) {
            return false;
        }

        while (result->NextRow()) {
            CharacterInfo inf;
            inf.ID1 = result->GetInt("id1");
            inf.ID2 = result->GetInt("id2");
            info.push_back(inf);
        }

        return true;
    }
    catch(...)
    {
        return true;
    }
}

bool Login_NickExists(std::string nickname, int hatId) {
    if(!SQL_CheckConnected()) return false;

    std::string query_nickheck = Format("SELECT `nick` FROM `characters` WHERE LOWER(`nick`) = LOWER('%s') AND `deleted`='0'", SQL_Escape(nickname).c_str());
    if (hatId > 0) {
        query_nickheck += Format(" AND `hat_id`='%d'", hatId);
    }

    SimpleSQL result(query_nickheck);
    if (!result) {
        return false;
    }

    if (result.result->NumRows() == 0) {
        return false; // nick does not exist
    }

    return true; // nick exists
}

// True if the nick is already used by ANOTHER (not deleted) character with the same hat.
static bool NickTakenByOther(const std::string& nickname, int character_id, int hatId) {
    if (!SQL_CheckConnected()) return false;

    std::string query_text = Format("SELECT `id` FROM `characters` WHERE LOWER(`nick`) = LOWER('%s') AND `deleted`='0' AND `retarded`='0' AND `id` <> %d",
                                    SQL_Escape(nickname).c_str(), character_id);
    if (hatId > 0) {
        query_text += Format(" AND `hat_id`='%d'", hatId);
    }

    SimpleSQL query(query_text);
    if (!query) {
        return false;
    }

    return query.result->NumRows() > 0;
}

// Advancing to a circle changes the nick (digit prefix, see circle::SetCircleNick). Refuse the advance
// if the resulting nick already belongs to another character, so nicks never become duplicated.
static bool CircleNickIsFree(const CCharacter& chr, int target_circle) {
    std::string new_nick = circle::SetCircleNick(chr.Nick, target_circle);
    if (NickTakenByOther(new_nick, chr.ID, static_cast<int>(chr.HatId))) {
        Printf(LOG_Warning, "[update] character '%s' can't advance to circle %d: nick '%s' is already taken\n",
               chr.GetFullName().c_str(), target_circle, new_nick.c_str());
        return false;
    }
    return true;
}

bool Login_DelCharacter(std::string login, unsigned long id1, unsigned long id2)
{
    //Printf("Login_DelCharacter()\n");
    if(!SQL_CheckConnected()) return false;
    try
    {
        login = SQL_Escape(login);
        std::string query_checklgn = Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }
        result->NextRow();
        int login_id = result->GetInt("id");
        result.reset();
        if(login_id == -1)
        {
            return false;
        }
        //std::string query_delchar = Format("DELETE FROM `characters` WHERE `login_id`=%d AND `id1`=%u AND `id2`=%u", login_id, id1, id2);
        // Mark character as deleted
        std::string query_delchar = Format("UPDATE `characters` SET `deleted`=1 WHERE `login_id`=%d AND `id1`=%u AND `id2`=%u", login_id, id1, id2);
        if(SQL_Query(query_delchar.c_str()) != 0)
        {
            return false;
        }
        if(SQL_AffectedRows() != 1)
        {
            return false;
        }
        
        // Delete from treasure table by character_id
        std::string query_deltreasure = Format(
            "DELETE FROM `treasure` WHERE `character_id` = "
            "(SELECT `id` FROM `characters` WHERE `login_id`=%d AND `id1`=%u AND `id2`=%u)", 
            login_id, id1, id2);

        SQL_Query(query_deltreasure.c_str());
        
        return true;
    }
    catch(...)
    {
        return false;
    }
}

bool Login_CharExists(std::string login, unsigned long id1, unsigned long id2, bool onlyNormal)
{
    //Printf("Login_CharExists()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_checklgn = Format("SELECT `id` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_checklgn);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        int login_id = result->GetInt("id");
        result.reset();
        if (login_id == -1) {
            return false;
        }

        std::string query_char = Format("SELECT `login_id` FROM `characters` WHERE `login_id`='%d' AND `id1`='%u' AND `id2`='%u' AND `deleted`='0'", login_id, id1, id2);
        if (onlyNormal) {
            query_char += " AND `retarded`='0'";
        }
        result = SQL_Select(query_char);
        if (!result || result->NumRows() == 0) {
            return false;
        }

        return true;
    }
    catch(...)
    {
        return true;
    }
}

bool Login_GetIPF(std::string login, std::string& ipf)
{
    //Printf("Login_GetIPF()\n");
    if(!SQL_CheckConnected()) return false;

    try
    {
        login = SQL_Escape(login);

        std::string query_getipf = Format("SELECT `ip_filter` FROM `logins` WHERE LOWER(`name`)=LOWER('%s')", login.c_str());
        auto result = SQL_Select(query_getipf);
        if (!result || result->NumRows() == 0) {
            return false; // login does not exist
        }

        result->NextRow();
        ipf = result->GetString("ip_filter");
        return true;
    }
    catch(...)
    {
        return true;
    }
}

bool Login_SetIPF(std::string login, std::string ipf)
{
    //Printf("Login_SetIPF()\n");
    try
    {
        if(!Login_Exists(login)) return false;

        login = SQL_Escape(login);
        ipf = SQL_Escape(ipf);

        std::string query_setipf = Format("UPDATE `logins` SET `ip_filter`='%s' WHERE LOWER(`name`)=LOWER('%s')", ipf.c_str(), login.c_str());
        if(SQL_Query(query_setipf.c_str()) != 0)
        {
            return false;
        }

        if(!SQL_AffectedRows())
        {
            return false;
        }

        return true;
    }
    catch(...)
    {
        return false;
    }
}

bool Login_LogAuthentication(std::string login, std::string ip, std::string uuid)
{
    try
    {
        login = SQL_Escape(login);
        ip = SQL_Escape(ip);
        uuid = SQL_Escape(uuid);

        std::string query_logauth = Format("INSERT INTO `authlog` (`login_name`, `ip`, `uuid`, `date`) VALUES ('%s', '%s', '%s', NOW())", login.c_str(), ip.c_str(), uuid.c_str());
        if (SQL_Query(query_logauth.c_str()) != 0)
        {
            return false;
        }

        return true;
    }
    catch(...)
    {
        return false;
    }
}

/** Update the character in the database, after creation or after leaving a map.
 *
 *  Parameters:
 *      chr: the character. Will be updated inplace.
 *      srvid: the ID of a server the character was on. For example: 2 means the character was at #2 (so, 15 <= reaction <= 20).
 */
UpdateCharacterResult UpdateCharacter(CCharacter& chr, ServerIDType srvid, shelf::StoreOnShelfFunction store_on_shelf, bool emboss_relics, int discord_role) {
    UpdateCharacterResult result{.ascended = false, .reclassed = false, .points = 0};

    const std::string chr_full_name = chr.GetFullName();
    const char* full_name = chr_full_name.c_str();
    Printf(LOG_Info, "[update] character '%s' on s%d\n", full_name, srvid);

    MergeItems(chr.Bag, srvid);

    auto consumed = update_character::ConsumeTreasures(chr, srvid);
    int haveTreasures = consumed.count;
    result.points = haveTreasures;

    Printf(LOG_Info, "[update] character '%s' has %d treasures (mask=0x%" PRIx64 ")\n", full_name, haveTreasures, consumed.unique_mask);

    update_character::VisitShelf(chr, srvid);

    Printf(LOG_Info, "[update] character '%s' visited shelf\n", full_name);

    bool reborn = update_character::IsAttemptingReborn(chr, srvid);
    if (reborn) {
        Printf(LOG_Info, "[update] character '%s' is attempting reborn\n", full_name);
        // The player wanted to do a reborn, but doesn't meet criteria: revert the stats, so the player is left on the same server.
        if (!update_character::MeetsRebornCriteria(chr, srvid, haveTreasures)) {
            Printf(LOG_Info, "[update] character '%s' does not meet reborn criteria\n", full_name);
            reborn = false;
            update_character::FailReborn(chr, srvid);
        }
    }

    if (reborn) {
        if (srvid == EASY) {
            Printf(LOG_Info, "[update] character '%s' does reborn from EASY, gets new face\n", full_name);
            // Male characters become zombies on first reborn (except Ironman, Pure, Legend and Discord roles Guard and higher)
            if (!chr.IsFemale() && chr.Nick[0] != '@' && chr.Nick[0] != '!' && chr.Nick[0] != '_' && discord_role < 0) {
                chr.Picture = 64;
            }

        // allow to create mages only if managed to finish HARD
        // (fill allow_mage DB field on rebirth)
        // allow_mage levels: 0 = not unlocked, 1 = ironman (@), 2 = pure (!), 3 = legend (_)
        } else if (srvid == HARD) {
            Printf(LOG_Info, "[update] character '%s' does reborn from HARD, unlocks mages\n", full_name);
            if (chr.Nick[0] == '@') { // for @ chars: make it 1 if it's 0
                std::string query_update_allow = Format("UPDATE `logins` SET `allow_mage` = 1 WHERE `id` = '%u' AND `allow_mage` = 0", chr.LoginID);

                if (SQL_Query(query_update_allow.c_str()) != 0)
                {
                     Printf(LOG_Error, "[DB] Failed to update allow_mage: %s\n", SQL_Error().c_str());
                }
            } else if (chr.Nick[0] == '!') { // for ! chars: set to 2 if less than 2
                std::string query_update_allow = Format("UPDATE `logins` SET `allow_mage` = 2 WHERE `id` = '%u' AND `allow_mage` < 2", chr.LoginID);

                if (SQL_Query(query_update_allow.c_str()) != 0)
                {
                     Printf(LOG_Error, "[DB] Failed to update allow_mage: %s\n", SQL_Error().c_str());
                }
            } else if (chr.Nick[0] == '_') { // for _ chars: always set to 3
                std::string query_update_allow = Format("UPDATE `logins` SET `allow_mage` = 3 WHERE `id` = '%u'", chr.LoginID);

                if (SQL_Query(query_update_allow.c_str()) != 0)
                {
                     Printf(LOG_Error, "[DB] Failed to update allow_mage: %s\n", SQL_Error().c_str());
                }
            }
        }

        Printf(LOG_Info, "[update] character '%s' performs reborn\n", full_name);
        update_character::PerformReborn(chr, srvid, store_on_shelf, emboss_relics);

        // Create a checkpoint for giga-characters on reborn.
        // On HARD -> NIGHTMARE, save_bag=true to preserve auto-returned relics.
        // Note that the bag doesn't have anything but relics at this point.
        if (chr.Nick[0] == '_') {
            Printf(LOG_Info, "[checkpoint] saving %d on reborn from server %d\n", chr.ID, srvid);
            checkpoint::Checkpoint(chr, false, srvid == HARD).SaveToDB(chr.ID);
        }
    }

    // Create a checkpoint for giga-characters on EASY server always but only with stats.
    if (chr.Nick[0] == '_' && !reborn && srvid == EASY) {
        Printf(LOG_Info, "[checkpoint] saving stats for %d\n", chr.ID);
        checkpoint::Checkpoint(chr, true).SaveToDB(chr.ID);
    }

    if (srvid >= NIGHTMARE) {
        // Apply any unique treasures carried out of servers 6-10.
        const uint64_t treasures_before = chr.CollectedTreasures;
        if (consumed.unique_mask != 0) {
            Printf(LOG_Info, "[update] character '%s' drinks unique treasures 0x%" PRIx64 "\n", full_name, consumed.unique_mask);
            update_character::DrinkTreasure(chr, srvid, consumed.unique_mask);
        }

        // Explicit one-time Ascension on Circle 0 when camping with clan `ascend` and all 31 treasures.
        if (update_character::TryAscend(chr, srvid, store_on_shelf, emboss_relics)) {
            result.ascended = true;
            if (IsLegend(chr)) {
                Printf(LOG_Info, "[checkpoint] saving %d on ascend\n", chr.ID);
                checkpoint::Checkpoint(chr, false).SaveToDB(chr.ID);
            }
        } else if (consumed.unique_mask != 0 && IsLegend(chr)) {
            const char* completed_server = update_character::NightmareCheckpoint(chr, treasures_before);
            if (completed_server) {
                Printf(LOG_Info, "[checkpoint] saving %d on %s\n", chr.ID, completed_server);
                checkpoint::Checkpoint(chr, false, true).SaveToDB(chr.ID);
            }
        }

        // Two-step circle completion:
        //    - `|hell_step`: claim current circle's relic in-place (costs 1B gold, keeps stats/gear).
        //    - `|hell` / `|hell<1..7>`: enter lowest/chosen uncompleted circle (if current circle is
        //      unclaimed, also deducts 1B gold and claims/shelves its relic).
        int target_circle = 0;
        bool needs_claim = false;
        if (circle::CanClaimStep(chr)) {
            int cur = circle::Circle(chr);
            uint32_t hell_price = thresholds::Value("hell.money", chr, NIGHTMARE);
            Printf(LOG_Info, "[update] character '%s' performs hell_step on circle %d\n", full_name, cur);
            chr.Money -= hell_price;
            circle::MarkCompleted(chr, cur);

            CItem reward = circle::Reward(chr.Sex, cur);
            if (reward.Id != 0) {
                if (emboss_relics) {
                    uint32_t sigil = BestowSigil(chr);
                    if (sigil && EmbossSigil(reward, sigil)) {
                        chr.Bag.Items.insert(chr.Bag.Items.begin(), reward);
                    }
                } else {
                    chr.Bag.Items.insert(chr.Bag.Items.begin(), reward);
                }
            }

            if (IsLegend(chr)) {
                Printf(LOG_Info, "[checkpoint] saving %d on hell_step\n", chr.ID);
                checkpoint::Checkpoint(chr, false, true).SaveToDB(chr.ID);
            }
        } else if (circle::AllowedAdvance(chr, &target_circle, &needs_claim) && CircleNickIsFree(chr, target_circle)) {
            int cur = circle::Circle(chr);
            Printf(LOG_Info, "[update] character '%s' advances to circle %d (needs_claim=%d)\n", full_name, target_circle, needs_claim ? 1 : 0);

            if (needs_claim) {
                uint32_t hell_price = thresholds::Value("hell.money", chr, NIGHTMARE);
                chr.Money -= hell_price;
                circle::MarkCompleted(chr, cur);

                // Regular / Ironman characters receive the claimed circle relic onto the NIGHTMARE shelf.
                // Legends & Pures do not get a shelf duplicate; they auto-receive it on next HARD -> NIGHTMARE.
                if (!IsLegend(chr) && !IsPure(chr)) {
                    CItem reward = circle::Reward(chr.Sex, cur);
                    if (reward.Id != 0) {
                        if (emboss_relics) {
                            uint32_t sigil = BestowSigil(chr);
                            if (sigil && EmbossSigil(reward, sigil)) {
                                chr.Bag.Items.insert(chr.Bag.Items.begin(), reward);
                            }
                        } else {
                            chr.Bag.Items.insert(chr.Bag.Items.begin(), reward);
                        }
                    }
                }
            }

            circle::AdvanceTo(chr, target_circle);
            update_character::ClearMonsterKills(chr);
            chr.CollectedTreasures = 0;

            update_character::StoreOnShelf(srvid, chr, true, store_on_shelf);

            if (chr.Deaths == 0) {
                chr.Money = 133; // HC: leave 133 gold to buy a bow
            }

            chr.Body = chr.Reaction = chr.Mind = chr.Spirit = 1;
            chr.ExpFireBlade = chr.ExpWaterAxe = chr.ExpAirBludgeon = chr.ExpEarthPike = chr.ExpAstralShooting = 0;

            if (chr.IsWizard()) {
                update_character::WipeSpells(chr);
            }

            if (chr.Nick[0] == '_') {
                Printf(LOG_Info, "[checkpoint] saving %d on circle\n", chr.ID);
                checkpoint::Checkpoint(chr, false).SaveToDB(chr.ID);
            }
        }
    }

    update_character::ExperienceLimit(chr, srvid);

    Printf(LOG_Info, "[update] character '%s' updated successfully: {ascended=%d, reclassed=%d, points=%d}\n", full_name, result.ascended, result.reclassed, result.points);
    return result;
}