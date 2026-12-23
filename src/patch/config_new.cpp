// Tangar server configuration (config v2.0), ported from
// srvmgr/config_new.cpp. In the patched binary this replaces the stock
// config parser (imp_ParseConfig @ 0x4F7188).
//
// The original wrote parsed values straight into the server binary's config
// block at hardcoded addresses; those writes are re-targeted here at the
// named g_ServerConfig fields (ServerConfig @ 0x6D15A0, see server.h), each
// carrying its original address in a comment.

#include "config_new.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "flags.h"
#include "server_state.h"
#include "tangar_log.h"
#include "../core/parse_util.h"

#include "../director.h"
#include "../game_app.h"

uint32_t ParseLogFlags(std::string flags_line)
{
    if (CheckHex(flags_line)) {
        return HexToInt(flags_line);
    }

    uint32_t flags = 0;
    std::vector<std::string> v = Explode(flags_line, "|");
    for (std::vector<std::string>::iterator it = v.begin(); it != v.end(); ++it) {
        std::string par = ToLower(Trim((*it)));
        if (!par.length()) {
            continue;
        }
        uint32_t flag = 0;
        bool erase = false;
        if (par[0] == '-') {
            erase = true;
            par.erase(0, 1);
        }

        if (par == "camping") {
            flag = SVL_CAMPING;
        } else if (par == "buildings") {
            flag = SVL_BUILDINGS;
        } else if (par == "saves") {
            flag = SVL_SAVES;
        } else if (par == "diplomacy") {
            flag = SVL_DIPLOMACY;
        } else if (par == "all") {
            flag = SVL_ALL;
        }

        if (!flag) {
            continue;
        }
        if (!erase) {
            flags |= flag;
        } else {
            flags &= ~flag;
        }
    }

    return flags;
}

// Ported from srvmgr/cheat_codes_new.cpp (used for the serverflags key).
uint32_t ParseFlags(std::string flags_str)
{
    if (CheckHex(flags_str)) {
        return HexToInt(flags_str);
    }

    uint32_t flags = 0;
    std::vector<std::string> v = Explode(flags_str, "|");
    for (std::vector<std::string>::iterator it = v.begin(); it != v.end(); ++it) {
        std::string par = ToLower(Trim((*it)));
        if (!par.length()) {
            continue;
        }
        uint32_t flag = 0;
        bool erase = false;
        if (par[0] == '-') {
            erase = true;
            par.erase(0, 1);
        }

        if (par == "pvm") {
            flag = SVF_PVM;
        } else if (par == "muted") {
            flag = SVF_MUTED;
        } else if (par == "closed") {
            flag = SVF_CLOSED;
        } else if (par == "advanced_pvm") {
            flag = SVF_ADVPVM;
        } else if (par == "nohealing") {
            flag = SVF_NOHEALING;
        } else if (par == "noobsrv") {
            flag = SVF_NOOBSRV;
        } else if (par == "softcore") {
            flag = SVF_SOFTCORE;
        } else if (par == "nodrop") {
            flag = SVF_NODROP;
        } else if (par == "fnodrop") {
            flag = SVF_FNODROP;
        } else if (par == "nosaving") {
            flag = SVF_NOSAVING;
        } else if (par == "sandbox") {
            flag = SVF_SANDBOX;
        } else if (par == "entermage") {
            flag = SVF_ENTERMAGE;
        } else if (par == "enterwarrior") {
            flag = SVF_ENTERWARRIOR;
        }

        if (!flag) {
            continue;
        }
        if (!erase) {
            flags |= flag;
        } else {
            flags &= ~flag;
        }
    }

    return flags;
}

int32_t ReadIntegerParameter(std::string value, int32_t MinValue, int32_t MaxValue)
{
    int32_t val = StrToUInt(value);
    if (val < MinValue) {
        val = MinValue;
    }
    if (val > MaxValue) {
        val = MaxValue;
    }
    return val;
}

float ReadFloatParameter(std::string value, float MinValue, float MaxValue)
{
    float val = StrToFloat(value);
    if (val < MinValue) {
        val = MinValue;
    }
    if (val > MaxValue) {
        val = MaxValue;
    }
    return val;
}

#ifndef A2TANGAR_HAT
// Retail server.cfg compatibility: [settings] ipaddress / ipaddress2 /
// hataddress. The stock parser took any string; the split fields are only
// filled when the value has the "ip[:port]" shape.
static void ReadSettingsAddress(const std::string& parameter, const std::string& value)
{
    if (parameter == "ipaddress") {
        g_Director->server_config.ip_address = value.c_str();
    } else if (parameter == "ipaddress2") {
        g_Director->server_config.ip_address2 = value.c_str();
    } else {
        g_Director->server_config.hat_address = value.c_str();
    }

    std::vector<std::string> ipd = Explode(value, ":");
    if (ipd.size() != 1 && ipd.size() != 2) {
        return;
    }
    uint32_t port = 8001;
    if (ipd.size() == 2) {
        if (!CheckInt(ipd[1]) || StrToUInt(ipd[1]) > 65535) {
            return;
        }
        port = StrToUInt(ipd[1]);
    }
    if (parameter == "ipaddress") {
        g_Director->config.IPAddress = ipd[0];
        g_Director->config.IPAddressP = port;
    } else if (parameter == "ipaddress2") {
        g_Director->config.IPAddress2 = ipd[0];
        g_Director->config.IPAddress2P = port;
    } else {
        g_Director->config.HatAddress = ipd[0];
        g_Director->config.HatAddressP = port;
    }
}

// Retail "teamplay". GAMEMODE_SOFTCORE shares its numeric value with
// GAME_TYPE_TEAMPLAY, so the mode gets a value of its own.
static const uint32_t GAMEMODE_TEAMPLAY = 0xFFFFFFFFu;
#endif

namespace {

std::string ResolveIncludePath(const char* current_cfg, const std::string& inc) {
    const std::string norm_inc = FsNormalizePath(inc);
    if (norm_inc.empty() || FsIsAbsolutePath(norm_inc)) {
        return norm_inc;
    }
    if (current_cfg != nullptr && current_cfg[0] != '\0') {
        const std::string cur_dir = FsParentPath(FsNormalizeDirectoryPath(current_cfg));
        if (!cur_dir.empty()) {
            const std::string cand = FsJoinPath(cur_dir, norm_inc);
            if (FsExists(cand.c_str())) {
                return cand;
            }
        }
    }
    return ResolveTenantPath(norm_inc, true);
}

int ReadConfigInternal(const char* filename, bool is_root)
{
    if (is_root) {
        g_Director->SetBaseDirFromConfigPath(filename);
        // A* pathfinding is on by default
        g_Director->server_config.astar_pathfinding = true;
#ifdef A2TANGAR_HAT
        // set defaults
        g_Director->server_config.ip_address = "127.0.0.1:8001";   // 0x6D15B0
        g_Director->server_config.ip_address2 = "";                // 0x6D15B4 (unused; ephemeral port)
        g_Director->server_config.hat_address = "127.0.0.1:7999";  // 0x6D15B8
        g_Director->server_config.chr_base = "chr\\";              // 0x6D15BC
#else
        // Patched server without the Tangar balance changes: a retail
        // server.cfg relies on the ServerConfig defaults (no loopback
        // address, no ChrBase fallback), and the map list is only shuffled
        // when the config asks for it.
        g_Director->config.shuffle_maps = false;
#endif
    }

    std::ifstream f_cfg;
    const std::string resolved_cfg = FsResolvePath(filename);
    f_cfg.open(resolved_cfg.c_str(), std::ios::in);
    if (!f_cfg.is_open()) {
        return -1;
    }

    std::string line;
    int32_t lnid = 0;
    std::string section = "root";

    std::vector<std::pair<std::string, uint32_t>> maps;

    while (std::getline(f_cfg, line)) {
        lnid++;
        bool enc = false;
        for (size_t i = 0; i < line.length(); i++) {
            if (line[i] == '"') {
                enc = !enc;
            }
            if (enc) {
                continue;
            }
            if (line[i] == '#' || line[i] == ';' ||
                (line[i] == '/' && i != line.length() - 1 && line[i + 1] == '/')) {
                line.erase(i);
                break;
            }
        }

        line = Trim(line);
        if (!line.length()) {
            continue;
        }

        if (line[0] == '!') {
            if (line.find("!include ") == 0) {
                line.erase(0, 9);
                line = Trim(line);
                if (line.length() >= 2 && line[0] == '"' && line[line.length() - 1] == '"') {
                    line.erase(0, 1);
                    line.erase(line.length() - 1, 1);
                }

                std::string resolved_inc = ResolveIncludePath(filename, line);
                if (std::find(g_Director->config.Includes.begin(), g_Director->config.Includes.end(), resolved_inc) == g_Director->config.Includes.end()) {
                    g_Director->config.Includes.push_back(resolved_inc);
                    int32_t result = ReadConfigInternal(resolved_inc.c_str(), false);
                    if (result == -1) {
                        Printf("ReadConfig: file not found in \"%s\"!", resolved_inc.c_str());
                    } else if (result > 0) {
                        Printf("ReadConfig: syntax error at \"%s\":%u!", resolved_inc.c_str(), result);
                    }
                } else {
                    Printf("ReadConfig: recursive inclusion detected in \"%s\":%u.", filename, lnid);
                }
            }
            continue;
        }

        if (line[0] == '[') {
            line.erase(0, 1);
            size_t whs = line.find_first_of(']');
            if (whs == std::string::npos) {
                return lnid;
            }
            line.erase(whs);
            section = ToLower(Trim(line));

            if (section == "bannedips" ||
                section == "bannedplayers" ||
                section == "reporttowww") {
                Printf("ReadConfig: obsolete section (%s)", section.c_str());
            } else if (section != "settings" &&
                       section != "maps" &&
                       section != "network" &&
                       section != "mysql") {
                return lnid;
            }
        } else {
            std::string parameter, value;
            size_t whd = line.find_first_of('=');
            if (whd != std::string::npos) {
                parameter = line;
                parameter.erase(whd);
                value = line;
                value.erase(0, whd + 1);
            } else {
                value = "";
                parameter = line;
            }

            parameter = ToLower(Trim(parameter));
            value = Trim(value);
            if (!value.empty() && value[0] == '"') {
                if (value.length() < 2 || value[value.length() - 1] != '"') {
                    return lnid;
                }

                value.erase(0, 1);
                value.erase(value.length() - 1, 1);
            }

            if (section == "settings") {
                if (parameter == "chrbase") {
                    if (!value.empty() && value[value.length() - 1] != '\\') {
                        value += '\\';
                    }
                    g_Director->config.ChrBase = value;
                    g_Director->server_config.chr_base = value.c_str(); // 0x6D15BC
                } else if (parameter == ToLower("QuestRollInterval")) {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    g_Director->config.QuestRollInterval = ReadIntegerParameter(value, 1, 0xFF);
                } else if (parameter == ToLower("MagePvpDmgFactor")) {
                    if (!CheckFloat(value)) {
                        return lnid;
                    }
                    g_Director->config.mage_pvp_dmg_factor = ReadFloatParameter(value, 0, 100);
                } else if (parameter == ToLower("MaxPvpDmg")) {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    // value, int32_t MinValue, int32_t MaxValue
                    g_Director->config.max_pvp_dmg = ReadIntegerParameter(value, 1, 500);
                } else if (parameter == ToLower("ShopPotionsFactor")) {
                    if (!CheckFloat(value)) {
                        return lnid;
                    }
                    g_Director->config.shop_potions_factor = ReadFloatParameter(value, 0, 100);
                } else if (parameter == ToLower("ServerRotateMaps")) {
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    g_Director->config.server_rotate_maps = StrToBool(value);
                } else if (parameter == ToLower("ShuffleMaps")) {
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    g_Director->config.shuffle_maps = StrToBool(value);
                } else if (parameter == "server_restart_on_map_change") {
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    g_Director->config.server_restart_on_map_change = StrToBool(value);
                } else if (parameter == "description") {
#ifdef A2TANGAR_HAT
                    g_Director->server_config.server_name = value.c_str(); // 0x6D15C0
#else
                    // Retail server.cfg compatibility: the stock parser replaced
                    // markup and non-ASCII characters with '*'.
                    std::string description;
                    for (char c : value) {
                        description += (c == '&' || c == '%' || c == '|' || c == '?' ||
                                        static_cast<unsigned char>(c) >= 0x80)
                                           ? '*'
                                           : c;
                    }
                    g_Director->server_config.server_name = description.c_str(); // 0x6D15C0
#endif
                } else if (parameter == "repopdelay") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 20) {
                        val = 20;
                    }
                    if (val > 500) {
                        val = 500;
                    }
                    g_Director->server_config.repop_delay = val; // 0x6D15A0
                } else if (parameter == "gamespeed") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 0 || val > 8) {
                        val = 4;
                    }
                    g_Director->server_config.game_speed = val; // 0x6D15A8
                } else if (parameter == "logfile") {
                    g_Director->config.LogFile = value;
                } else if (parameter == "logmode") {
                    g_Director->config.LogMode = ParseLogFlags(value);
                } else if (parameter == "serverid") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    uint32_t val = StrToUInt(value);
                    g_Director->config.ServerID = static_cast<ServerIDType>(val);
                    g_Director->server_config.server_id = val; // 0x6D15C4
                } else if (parameter == "sayrange") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    uint32_t val = StrToUInt(value);
                    if (val > 255 || !val) {
                        val = 255;
                    }
                    g_Director->server_config.chat_range = val; // 0x6D162C
                } else if (parameter == "shoutdelay") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 0) {
                        val = 0;
                    }
                    g_Director->server_config.shout_delay = val; // 0x6D1630
                } else if (parameter == "maxplayers") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    uint32_t val = StrToUInt(value);
#ifndef A2TANGAR_HAT
                    if (val < 1) {
                        val = 16; // Retail server.cfg compatibility: the stock parser fell back to 16
                    }
#endif
                    if (val > 32) {
                        val = 32;
                    }
                    g_Director->config.MaxPlayers = val;
                    g_Director->server_config.max_players = val; // 0x6D163C
                } else if (parameter == "gametype" ||
                           parameter == "gamemode") {
                    uint32_t gmode = 0;
                    if (CheckInt(value)) {
                        uint32_t val = StrToUInt(value);
                        if (val > 3) {
                            return lnid;
                        }
                        gmode = val;
                    } else {
                        value = ToLower(value);
                        if (value == "cooperative") {
                            gmode = GAMEMODE_COOPERATIVE;
                        } else if (value == "deathmatch") {
                            gmode = GAMEMODE_DEATHMATCH;
                        } else if (value == "softcore") {
                            gmode = GAMEMODE_SOFTCORE;
                        } else if (value == "arena") {
                            gmode = GAMEMODE_ARENA;
                        } else if (value == "sandbox") {
                            gmode = GAMEMODE_SANDBOX;
#ifndef A2TANGAR_HAT
                        } else if (value == "teamplay") {
                            // Retail server.cfg compatibility
                            gmode = GAMEMODE_TEAMPLAY;
#endif
                        } else {
                            return lnid;
                        }
                    }

                    g_Director->config.GameMode = gmode;
#ifndef A2TANGAR_HAT
                    if (gmode == GAMEMODE_TEAMPLAY) {
                        g_Director->server_config.gameType = GAME_TYPE_TEAMPLAY; // 0x6D1648
                    } else
#endif
                    if (gmode == GAMEMODE_SANDBOX || gmode == GAMEMODE_SOFTCORE) {
                        g_Director->server_config.gameType = GAME_TYPE_COOPERATIVE; // 0x6D1648; для сервера это кооп
                    } else {
                        g_Director->server_config.gameType = static_cast<GameType>(gmode); // 0x6D1648
                    }
                } else if (parameter == "logintimeout") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 10) {
                        val = 10;
                    }
                    if (val > 300) {
                        val = 300;
                    }

                    g_Director->server_config.login_timeout = val; // 0x6D1640
                } else if (parameter == "reconnectdelay") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
#ifdef A2TANGAR_HAT
                    if (val < 1) {
                        val = 0;
                    }
#else
                    if (val < 1) {
                        val = 1; // Retail server.cfg compatibility: the stock parser clamped to 1
                    }
#endif
                    g_Director->server_config.reconnect_delay = val; // 0x6D1644
                } else if (parameter == "shutdowndelay") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 1 || val > 60) {
                        val = 5;
                    }
                    g_Director->server_config.shutdown_delay = val; // 0x6D1658
                } else if (parameter == "fraglimit") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 1) {
                        val = 2147483647;
                    }
                    g_Director->server_config.frag_limit = val; // 0x6D164C
                } else if (parameter == "arenatimelimit" ||
                           parameter == "timelimit") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 1) {
                        val = 2147483647;
                    }
                    g_Director->server_config.arena_time_limit = val; // 0x6D1660
                } else if (parameter == "scaledmaps") {
#ifdef A2TANGAR_HAT
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    bool bv = StrToBool(value);
                    if (bv) {
                        g_Director->server_config.map_range_check = 1; // 0x6D1654
                    }
#else
                    // Retail server.cfg compatibility: the stock parser spelled it
                    // "on" / "off" and cleared the flag as well.
                    std::string scaled = ToLower(value);
                    if (scaled == "on" || scaled == "yes" || scaled == "true" || scaled == "1") {
                        g_Director->server_config.map_range_check = 1; // 0x6D1654
                    } else if (scaled == "off" || scaled == "no" || scaled == "false" || scaled == "0") {
                        g_Director->server_config.map_range_check = 0; // 0x6D1654
                    } else {
                        return lnid;
                    }
#endif
                } else if (parameter == "treasureprobability") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 0) {
                        val = 0;
                    }
                    if (val > 100) {
                        val = 100;
                    }
                    g_Director->server_config.treasure_probability = val; // 0x6D1664
                } else if (parameter == "serverflags") {
                    g_Director->config.ServerFlags = ParseFlags(value);
                    if (g_Director->config.ServerFlags & SVF_SOFTCORE) {
                        g_Director->config.max_skill = 110;
                        g_Director->config.max_exp_on_skill = 35742360;
                        g_Director->config.ServerCaps |= SVC_SOFTCORE;
                    }
                } else if (parameter == "maxpaletteallowed") {
                    int32_t val = StrToUInt(value);
                    if (val < 0) {
                        val = 0;
                    }
                    g_Director->config.MaxPaletteAllowed = val;
                } else if (parameter == "deathexpmult") {
                    float val = StrToFloat(value);
                    if (val < 0) {
                        val = 0;
                    }
                    if (val > 1) {
                        val = 1;
                    }
                    g_Director->config.DeathExpMult = val;
                } else if (parameter == "killedexpmult") {
                    float val = StrToFloat(value);
                    if (val < 0) {
                        val = 0;
                    }
                    if (val > 1) {
                        val = 1;
                    }
                    g_Director->config.KilledExpMult = val;
                } else if (parameter == "pkexpmult") {
                    float val = StrToFloat(value);
                    if (val < 0) {
                        val = 0;
                    }
                    if (val > 1) {
                        val = 1;
                    }
                    g_Director->config.PKExpMult = val;
                } else if (parameter == "respawnexpmult2") {
                    float val = StrToFloat(value);
                    if (val < 0) {
                        val = 0;
                    }
                    if (val > 1) {
                        val = 1;
                    }
                    g_Director->config.RespawnExpMult2 = val;
                } else if (parameter.rfind(ToLower("CharParams."), 0) == 0) {
                    // string.rfind is used as .startsWith()
                    const char delim = '.';

                    std::vector<std::string> out;
                    tokenize(parameter, delim, out);
                    int statValue = ReadIntegerParameter(value, 1, 200);
                    if (out.size() == 3) {
                        std::string clazz = out[1];
                        std::string stat = out[2];
                        MainCharacterParameters* params = NULL;
                        if (clazz == ToLower("WarriorMale")) {
                            params = &g_Director->config.WarriorMaleMaxParameters;
                        } else if (clazz == ToLower("WarriorFemale")) {
                            params = &g_Director->config.WarriorFemaleMaxParameters;
                        } else if (clazz == ToLower("MageMale")) {
                            params = &g_Director->config.MageMaleMaxParameters;
                        } else if (clazz == ToLower("MageFemale")) {
                            params = &g_Director->config.MageFemaleMaxParameters;
                        } else {
                            Printf("Error while reading '%s' part of '%s' config", clazz.c_str(), parameter.c_str());
                        }

                        if (stat == ToLower("MaxBody")) {
                            params->Body = statValue;
                        } else if (stat == ToLower("MaxReaction")) {
                            params->Reaction = statValue;
                        } else if (stat == ToLower("MaxMind")) {
                            params->Mind = statValue;
                        } else if (stat == ToLower("MaxSpirit")) {
                            params->Spirit = statValue;
                        } else if (stat == ToLower("MaxResistFire")) {
                            params->ResistFire = statValue;
                        } else if (stat == ToLower("MaxResistWater")) {
                            params->ResistWater = statValue;
                        } else if (stat == ToLower("MaxResistAir")) {
                            params->ResistAir = statValue;
                        } else if (stat == ToLower("MaxResistEarth")) {
                            params->ResistEarth = statValue;
                        } else if (stat == ToLower("MaxResistAstral")) {
                            params->ResistAstral = statValue;
                        } else {
                            Printf("Error while reading '%s' part of '%s' config", stat.c_str(), parameter.c_str());
                        }
                    }
                } else if (parameter == ToLower("MinQuestReward")) {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    g_Director->config.MinQuestReward = ReadIntegerParameter(value, 250, 16383000);
                } else if (parameter == ToLower("MaxQuestReward")) {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    g_Director->config.MaxQuestReward = ReadIntegerParameter(value, g_Director->config.MinQuestReward, 16383000);
                } else if (parameter == ToLower("InventoryDropProbability")) {
                    if (!CheckFloat(value)) {
                        return lnid;
                    }
                    g_Director->config.InventoryDropProbability = ReadFloatParameter(value, 0, 1);
                } else if (parameter == ToLower("WearDropProbability")) {
                    if (!CheckFloat(value)) {
                        return lnid;
                    }
                    g_Director->config.WearDropProbability = ReadFloatParameter(value, 0, 1);
                } else if (parameter == ToLower("AllowOnlyOneQuest_KillNMonsters")) {
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    g_Director->config.AllowOnlyOneQuest_KillNMonsters = StrToBool(value);
                } else if (parameter == ToLower("AllowOnlyOneQuest_KillTheMonster")) {
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    g_Director->config.AllowOnlyOneQuest_KillTheMonster = StrToBool(value);
                } else if (parameter == ToLower("AllowOnlyOneQuest_KillTheGroup")) {
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    g_Director->config.AllowOnlyOneQuest_KillTheGroup = StrToBool(value);
                } else if (parameter == ToLower("AllowQuestFilters")) {
                    if (!CheckBool(value)) {
                        return lnid;
                    }
                    g_Director->config.AllowQuestFilters = StrToBool(value);
                } else if (parameter == "cheats_additional_rights") {
                    try {
                        g_Director->config.CheatsAdditionalRights = std::stoi(value, nullptr, 16);
                    } catch (const std::exception& e) {
                        Log() << "ReadConfig: ignored invalid hex value for cheats_additional_rights: " << value << " (" << e.what() << ")";
                    }
                } else if (parameter == "servercaps") {
                    value = Trim(ToLower(value));
                    std::vector<std::string> svcap = Explode(value, "|");
                    uint32_t caps = 0;
                    for (std::vector<std::string>::iterator it = svcap.begin(); it != svcap.end(); ++it) {
                        std::string& cap = (*it);
                        if (!cap.length()) {
                            continue;
                        }
                        uint32_t flag = 0;
                        bool erase = false;
                        if (cap[0] == '-') {
                            erase = true;
                            cap.erase(0, 1);
                        }

                        if (cap == "all") {
                            flag = SVC_ALL;
                        } else if (cap == "detailed_info") {
                            flag = SVC_DETAILED_INFO;
                        } else if (cap == "fixed_maplist") {
                            flag = SVC_FIXED_MAPLIST;
                        } else if (cap == "save_database") {
                            flag = SVC_SAVE_DATABASE;
                        }

                        if (!flag) {
                            return lnid;
                        }
                        if (!erase) {
                            caps |= flag;
                        } else {
                            caps &= ~flag;
                        }
                    }

                    g_Director->config.ServerCaps &= SVC_SOFTCORE;
                    g_Director->config.ServerCaps |= caps & ~SVC_SOFTCORE;
                } else if (parameter == "controldirectory") {
                    g_Director->config.ControlDirectory = value;
                } else if (parameter == "serverstatefile" || parameter == "statefile") {
                    g_Director->config.ServerStateFile = value;
                } else if (parameter == "resourcedir") {
                    g_Director->config.ResourceDir = value;
                } else if (parameter == "worldres") {
                    g_Director->config.WorldRes = value;
                } else if (parameter == "astar_pathfinding" || parameter == "astarpathfinding") {
                    std::string mode = ToLower(Trim(value));
                    if (mode == "on" || mode == "yes" || mode == "y" || mode == "true" || mode == "1") {
                        g_Director->server_config.astar_pathfinding = true;
                    } else if (mode == "off" || mode == "no" || mode == "n" || mode == "false" || mode == "0") {
                        g_Director->server_config.astar_pathfinding = false;
                    } else {
                        return lnid;
                    }
#ifndef A2TANGAR_HAT
                // Retail server.cfg compatibility: keys the stock ParseConfig read
                // from [settings]. Tangar treats them as obsolete.
                } else if (parameter == "ipaddress" ||
                           parameter == "ipaddress2" ||
                           parameter == "hataddress") {
                    ReadSettingsAddress(parameter, value);
                } else if (parameter == "save") {
                    std::string mode = ToLower(value);
                    if (mode == "client") {
                        g_Director->server_config.save_is_server = 0;
                    } else if (mode == "server") {
                        g_Director->server_config.save_is_server = 1;
                    } else {
                        return lnid;
                    }
                } else if (parameter == "flagscore") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 1) {
                        val = 1;
                    }
                    g_Director->server_config.flag_score = val;
                } else if (parameter == "alwaysloadsacks") {
                    std::string sacks = ToLower(value);
                    if (sacks == "on" || sacks == "yes" || sacks == "true" || sacks == "1") {
                        g_Director->server_config.always_load_sacks = 1;
                    } else if (sacks == "off" || sacks == "no" || sacks == "false" || sacks == "0") {
                        g_Director->server_config.always_load_sacks = 0;
                    } else {
                        return lnid;
                    }
#endif
                } else if (parameter == "flagscore" ||
                           parameter == "protocol" ||
                           parameter == "ipaddress" ||
                           parameter == "ipaddress2" ||
                           parameter == "save" ||
                           parameter == "hataddress") {
                    Printf("ReadConfig: obsolete parameter (settings/%s)", parameter.c_str());
                }
            } else if (section == "network") {
                if (parameter == "protocolversion") {
                    if (!CheckInt(value)) {
                        return lnid;
                    }
                    int32_t val = StrToUInt(value);
                    if (val < 8) {
                        val = 8;
                    }
                    if (val > 20) {
                        val = 20;
                    }
                    g_Director->config.ProtocolVersion = val;
                } else if (parameter == "ipaddress" ||
                           parameter == "ipaddress2" ||
                           parameter == "hataddress") {
                    std::vector<std::string> ipd = Explode(value, ":");
                    if (ipd.size() > 2) {
                        return lnid;
                    }
                    if (!CheckIP(ipd[0])) {
                        return lnid;
                    }
                    uint32_t port = 8001;
                    if (ipd.size() == 2) {
                        if (!CheckInt(ipd[1])) {
                            return lnid;
                        }
                        port = StrToUInt(ipd[1]);
                        if (port > 65535) {
                            return lnid;
                        }
                    }

                    if (parameter == "ipaddress") {
                        g_Director->server_config.ip_address = value.c_str(); // 0x6D15B0
                        g_Director->config.IPAddress = ipd[0];
                        g_Director->config.IPAddressP = port;
                    } else if (parameter == "ipaddress2") {
                        g_Director->server_config.ip_address2 = value.c_str(); // 0x6D15B4
                        g_Director->config.IPAddress2 = ipd[0];
                        g_Director->config.IPAddress2P = port;
                    } else {
                        g_Director->server_config.hat_address = value.c_str(); // 0x6D15B8
                        g_Director->config.HatAddress = ipd[0];
                        g_Director->config.HatAddressP = port;
                    }
                }
            } else if (section == "mysql") {
                if (parameter == "server") {
                    std::vector<std::string> ipd = Explode(value, ":");
                    if (ipd.size() > 2) {
                        return lnid;
                    }
                    if (!CheckIP(ipd[0])) {
                        return lnid;
                    }
                    uint32_t port = 3306;
                    g_Director->config.SqlAddress = ipd[0];
                    g_Director->config.SqlPort = port;
                } else if (parameter == "login") {
                    g_Director->config.SqlLogin = value;
                } else if (parameter == "password") {
                    g_Director->config.SqlPassword = value;
                } else if (parameter == "database") {
                    g_Director->config.SqlDatabase = value;
                } else {
                    return lnid;
                }
            } else if (section == "maps") {
                std::string m_filename = parameter;
                uint32_t m_time = 2147483647;
                if (value.length()) {
                    m_time = static_cast<uint32_t>(StrToFloat(value) * 60.0);
                }
                maps.emplace_back(std::move(m_filename), m_time);
#ifndef A2TANGAR_HAT
            } else if (section == "bannedips" ||
                       section == "bannedplayers" ||
                       section == "reporttowww") {
                // Retail server.cfg compatibility: the stock parser filled the
                // ban lists from these sections (names keep their case).
                std::string entry = line;
                size_t eq_pos = entry.find_first_of('=');
                if (eq_pos != std::string::npos) {
                    entry.erase(eq_pos);
                }
                entry = Trim(entry);
                if (!entry.empty()) {
                    std::vector<std::string>& banned = section == "bannedips"
                                               ? g_Director->server_config.banned_ips
                                               : (section == "bannedplayers"
                                                      ? g_Director->server_config.banned_names
                                                      : g_Director->server_config.report_to_www);
                    banned.push_back((section == "bannedplayers" ? entry : ToLower(entry)).c_str());
                }
#endif
            } else {
                Printf("ReadConfig: unknown parameter (%s/%s)", section.c_str(), parameter.c_str());
            }
        }
    }

    if (g_Director->config.GameMode == GAMEMODE_SOFTCORE) {
        g_Director->config.ServerFlags = g_Director->config.ServerFlags & ~(SVF_SANDBOX) | SVF_SOFTCORE;
    } else if (g_Director->config.GameMode == GAMEMODE_SANDBOX) {
        g_Director->config.ServerFlags = g_Director->config.ServerFlags & ~(SVF_SOFTCORE) | SVF_SANDBOX;
    }

    f_cfg.close();

    if (is_root) {
        if (!g_Director->config.LogFile.empty()) {
            g_Director->config.LogFile = ResolveTenantPath(g_Director->config.LogFile, false);
        }
        if (!g_Director->server_config.chr_base.empty()) {
            std::string resolved_chr = ResolveTenantDirPath(g_Director->server_config.chr_base, true);
            g_Director->config.ChrBase = resolved_chr;
            g_Director->server_config.chr_base = resolved_chr;
        }
        if (!g_Director->config.ControlDirectory.empty()) {
            g_Director->config.ControlDirectory = ResolveTenantPath(g_Director->config.ControlDirectory, false);
        }
        if (!g_Director->srv_log_file.empty()) {
            g_Director->srv_log_file = ResolveTenantPath(g_Director->srv_log_file, false);
        }
    }

#ifdef A2TANGAR_HAT
    if (is_root) {
        // The map order and index come back from server_state.dat, which only the
        // Tangar map rotation writes. When multiple tenants share the same base
        // directory, derive a unique state file per tenant if none was configured.
        if (g_Director->multi_tenant && g_Director->shared_base_dir &&
            g_Director->config.ServerStateFile == "server_state.dat") {
            uint32_t tag = (g_Director->config.ServerID != UNDEFINED)
                ? static_cast<uint32_t>(g_Director->config.ServerID)
                : static_cast<uint32_t>(g_Director->config.IPAddressP);
            g_Director->config.ServerStateFile = "server_state_" + std::to_string(tag) + ".dat";
        }
        if (!g_Director->config.ServerStateFile.empty()) {
            g_Director->config.ServerStateFile = ResolveTenantPath(g_Director->config.ServerStateFile, false);
        }
        g_Director->server_state.Load();

        if (g_Director->config.server_restart_on_map_change) {
            if (g_Director->server_state.map_index < static_cast<int>(maps.size())) {
                Log() << "Setting map index to " << g_Director->server_state.map_index << " from server state";
                g_Director->server_config.current_map_index = g_Director->server_state.map_index; // 0x6D1634
            } else {
                Log() << "Saved map index " << g_Director->server_state.map_index << " is out of range, ignoring";
            }
        }
    }
#endif

    if (is_root && g_Director->config.shuffle_maps && g_Director->server_config.current_map_index == 0) { // 0x6D1634
        Log() << "Randomizing map order";
        auto device = std::random_device{};
        std::mt19937 generator(device());
        std::shuffle(maps.begin(), maps.end(), generator);
    }
#ifdef A2TANGAR_HAT
    else if (is_root && !g_Director->server_state.map_order.empty()) {
        Log() << "Restoring map order from server state with " << g_Director->server_state.map_order.size() << " maps";

        std::unordered_map<std::string, std::size_t> order;
        order.reserve(g_Director->server_state.map_order.size());
        for (std::size_t i = 0; i < g_Director->server_state.map_order.size(); ++i) {
            order[g_Director->server_state.map_order[i]] = i + 1;
        }

        std::sort(maps.begin(), maps.end(),
            [&](const auto& a, const auto& b) {
                auto order_a = order[a.first];
                auto order_b = order[b.first];
                if (!order_a) {
                    Log() << "Map " << a.first << " not found in saved map order";
                }
                if (!order_b) {
                    Log() << "Map " << b.first << " not found in saved map order";
                }
                return (order_a && order_b) ? order_a < order_b : order_a > 0;
            }
        );
    }
#endif

    for (auto& map_and_time : maps) {
        // 0x6D15F0 map_names / 0x6D1618 map_durations appends (AppendMaplist)
        g_Director->server_config.map_names.push_back(map_and_time.first);
        g_Director->server_config.map_durations.push_back(map_and_time.second);
    }

    return 0;
}

} // namespace

int ReadConfig(const char* filename)
{
    return ReadConfigInternal(filename, true);
}