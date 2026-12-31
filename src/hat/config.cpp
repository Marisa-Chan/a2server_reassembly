#include "config.h"
#include "core/ini_reader.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include "core/fs_util.h"
#include "utils.h"
#include "server.h"
#include "server_id.h"

namespace Config
{
    std::string ControlDirectory = "ctl";
    uint32_t ControlRescanDelay = 2500;
    std::string LogFile = "redhat.log";
    uint32_t LogLevel = LOG_Trivial; // all messages
    bool UseSHA1 = true;
    bool AutoRegister = false;
    uint32_t HatID = 1000;
    uint32_t HatIDSoftcore = 2000;
    uint32_t HatIDSandbox = 3000;
    uint32_t HatIDCampaign = 4000;

    std::string HatAddress = "0.0.0.0";
    uint16_t HatPort = 8000;
    std::string IHatAddress = "0.0.0.0";
    uint16_t IHatPort = 7999;
    uint32_t ProtocolVersion = 15;
    uint32_t AcceptBacklog = 64;
    uint32_t SendTimeout = 15;
    uint32_t RecvTimeout = 15;
    uint32_t ClientTimeout = 5;
    uint32_t ClientActiveTimeout = 60;
    uint32_t LoginMaxFailedAttempts = 3;
    uint32_t LoginBanSeconds = 60;
    uint32_t LoginFailureWindowSeconds = 300;

    std::string PathPlayernum = "playernum.txt";
    std::string PathStatus = "playerstat.xml";

    std::string SqlType = "mysql";
    std::string SqlAddress = "localhost";
    unsigned short SqlPort = 3306;
    std::string SqlLogin = "root";
    std::string SqlPassword = "";
    std::string SqlDatabase = "logins";

    std::vector<HatServer> Servers;

    bool UseFirewall = false;
    std::string AccessLog = "";
    std::string ErrorLog = "";

    std::vector<std::string> Includes;

    std::vector<uint32_t> ExecutableCRC;
    std::vector<uint32_t> LibraryCRC;
    std::vector<uint32_t> PatchCRC;
    std::vector<uint32_t> WorldCRC;
    //std::vector<uint32_t> GraphicsCRC;

    std::string OnlineLog = "redhat.ohd";

    bool ReportDatabaseErrors = false;
    bool RestoreRelicsOnStartup = false;

    std::string BaseDir = "";
    std::string IpFilterFile = "redhat.ipf";
}

namespace {

std::string ResolveHatPath(const std::string& base_dir, const std::string& rel) {
    return FsJoinPath(base_dir, rel);
}

std::string ResolveHatInclude(const std::string& current_cfg, const std::string& inc) {
    return ini_reader::ResolveRelativePath(current_cfg, inc, Config::BaseDir);
}

struct ServerCfgPeek {
    bool has_server_id = false;
    ServerIDType server_id = UNDEFINED;
    std::string description;
    std::string address;
    uint16_t port = 0;
    std::string iaddress;
    uint16_t iport = 0;
};

bool PeekServerCfg(const std::string& cfg_path, ServerCfgPeek* out) {
    if (cfg_path.empty() || out == nullptr) {
        return false;
    }
    std::error_code ec;
    std::string root_dir = std::filesystem::absolute(std::filesystem::path(cfg_path), ec)
        .lexically_normal().parent_path().string();

    ini_reader::Callbacks cb;
    cb.strict_brackets = false;
    cb.strict_quotes = false;
    cb.require_equals = true;
    cb.canonicalize_visited = true;
    cb.record_root_in_visited = true;
    cb.resolve_include = [&](const std::string& cur, const std::string& inc) {
        return ini_reader::ResolveRelativePath(cur, inc, root_dir);
    };
    cb.on_entry = [&](const std::string&,
                      const std::string& section,
                      const std::string& parameter,
                      const std::string& value,
                      const std::string&,
                      int32_t) -> bool {
        if (section == "settings") {
            if (parameter == "serverid") {
                if (CheckInt(value)) {
                    out->server_id = static_cast<ServerIDType>(StrToInt(value));
                    out->has_server_id = true;
                }
            } else if (parameter == "description") {
                out->description = value;
            } else if (parameter == "ipaddress") {
                ini_reader::ParseHostPort(value, 8001, &out->address, &out->port);
            } else if (parameter == "ipaddress2") {
                ini_reader::ParseHostPort(value, 8001, &out->iaddress, &out->iport);
            }
        } else if (section == "network") {
            if (parameter == "ipaddress") {
                ini_reader::ParseHostPort(value, 8001, &out->address, &out->port);
            } else if (parameter == "ipaddress2") {
                ini_reader::ParseHostPort(value, 8001, &out->iaddress, &out->iport);
            }
        }
        return true;
    };

    return ini_reader::ReadFile(cfg_path, cb) == 0;
}

void ApplyServerCfgDefaults(HatServer* srv) {
    if (srv == nullptr || srv->ConfigPath.empty()) {
        return;
    }
    bool need_peek = srv->Name.empty() ||
        srv->Address.empty() || srv->Port == 0 ||
        srv->IAddress.empty() || srv->IPort == 0;
    if (!need_peek) {
        return;
    }

    ServerCfgPeek peek;
    if (!PeekServerCfg(srv->ConfigPath, &peek)) {
        Printf(LOG_Warning, "[HC] ReadConfig: unable to read server config \"%s\" for Server.%u.\n",
            srv->ConfigPath.c_str(), static_cast<uint32_t>(srv->Number));
        if (srv->Name.empty()) {
            srv->Name = Format("Server %u", static_cast<uint32_t>(srv->Number));
        }
        return;
    }

    if (srv->Name.empty()) {
        srv->Name = !peek.description.empty()
            ? peek.description
            : Format("Server %u", static_cast<uint32_t>(srv->Number));
    }
    if (srv->Address.empty() && !peek.address.empty()) {
        srv->Address = peek.address;
    }
    if (srv->Port == 0 && peek.port != 0) {
        srv->Port = peek.port;
    }
    if (srv->IAddress.empty() && !peek.iaddress.empty()) {
        srv->IAddress = peek.iaddress;
    }
    if (srv->IPort == 0 && peek.iport != 0) {
        srv->IPort = peek.iport;
    }
}

bool ReadConfigInternal(std::string filename, bool is_root)
{
    using namespace std;
    if (is_root) {
        Config::Includes.clear();
        Config::ExecutableCRC.clear();
        Config::LibraryCRC.clear();
        Config::PatchCRC.clear();
        Config::WorldCRC.clear();
        for (HatServer* existing : Servers) {
            delete existing;
        }
        Servers.clear();
        std::error_code ec;
        std::filesystem::path abs_cfg = std::filesystem::absolute(std::filesystem::path(filename), ec).lexically_normal();
        Config::BaseDir = abs_cfg.parent_path().string();
    }

    std::unique_ptr<HatServer> srv;
    bool in_server_section = false;

    auto flush_srv = [&]() {
        if (in_server_section && srv) {
            Servers.push_back(srv.release());
        }
        in_server_section = false;
    };

    ini_reader::Callbacks cb;
    cb.resolve_include = [](const std::string& cur, const std::string& inc) {
        return ResolveHatInclude(cur, inc);
    };
    cb.on_before_include = [&](const std::string&, const std::string&, int32_t) {
        flush_srv();
    };
    cb.on_include_cycle = [](const std::string& cur, const std::string&, int32_t line_no) {
        Printf(LOG_Error, "[HC] ReadConfig: recursive inclusion detected in \"%s\":%d.\n",
               cur.c_str(), line_no);
    };
    cb.on_section = [&](const std::string& next_section, int32_t) -> bool {
        flush_srv();
        if (next_section.find("server.") == 0) {
            std::string num_str = next_section.substr(7);
            if (!CheckInt(num_str)) {
                return false;
            }
            if (!srv) {
                srv = std::make_unique<HatServer>();
            }
            srv->Number = static_cast<ServerIDType>(StrToInt(num_str));
            srv->Address = "";
            srv->IAddress = "";
            srv->Port = 0;
            srv->IPort = 0;
            srv->Name = "";
            srv->Connection = NULL;
            srv->HatId = -1;
            srv->ConfigPath = "";
            in_server_section = true;
        }
        return true;
    };
    cb.is_raw_section = [](const std::string& sec) {
        return sec == "servers";
    };
    cb.on_raw_line = [&](const std::string& cur_file, const std::string&, const std::string& line, int32_t) -> bool {
        std::string cfg_entry = line;
        if (!cfg_entry.empty() && cfg_entry[0] != '"') {
            size_t eq_pos = cfg_entry.find('=');
            if (eq_pos != string::npos) {
                cfg_entry = Trim(cfg_entry.substr(eq_pos + 1));
            }
        }
        std::string unquoted;
        if (!ini_reader::Unquote(cfg_entry, &unquoted, true)) {
            return false;
        }
        cfg_entry = Trim(unquoted);
        if (!cfg_entry.empty()) {
            std::string resolved_cfg = ResolveHatInclude(cur_file, cfg_entry);
            ServerCfgPeek peek;
            if (!PeekServerCfg(resolved_cfg, &peek)) {
                Printf(LOG_Warning, "[HC] ReadConfig: [Servers] entry \"%s\" could not be read; skipping.\n",
                    resolved_cfg.c_str());
            } else if (!peek.has_server_id || peek.server_id == UNDEFINED) {
                Printf(LOG_Warning, "[HC] ReadConfig: [Servers] entry \"%s\" has no valid ServerID; skipping.\n",
                    resolved_cfg.c_str());
            } else {
                HatServer* entry_srv = new HatServer();
                entry_srv->Number = peek.server_id;
                entry_srv->Name = !peek.description.empty()
                    ? peek.description
                    : Format("Server %u", static_cast<uint32_t>(peek.server_id));
                entry_srv->Address = peek.address;
                entry_srv->Port = peek.port;
                entry_srv->IAddress = peek.iaddress;
                entry_srv->IPort = peek.iport;
                entry_srv->Connection = NULL;
                entry_srv->HatId = -1;
                entry_srv->ShuttingDown = false;
                entry_srv->ConfigPath = resolved_cfg;
                Servers.push_back(entry_srv);
            }
        }
        return true;
    };
    cb.on_entry = [&](const std::string& cur_file,
                      const std::string& section,
                      const std::string& parameter,
                      const std::string& value,
                      const std::string&,
                      int32_t) -> bool {
            if(section == "settings.base")
            {
                if(parameter == "controldirectory")
                    Config::ControlDirectory = value;
                else if(parameter == "controlrescandelay")
                {
                    if(CheckInt(value))
                        Config::ControlRescanDelay = StrToInt(value);
                }
                else if(parameter == "logfile")
                    Config::LogFile = value;
/*                else if(parameter == "silent")
                {
                    if(CheckBool(value))
                        Config::Silent = StrToBool(value);
                }*/
                else if(parameter == "loglevel")
                {
                    if(CheckInt(value))
                        Config::LogLevel = StrToInt(value);
                }
                else if(parameter == "usesha1")
                {
                    if(CheckBool(value))
                        Config::UseSHA1 = StrToBool(value);
                }
                else if(parameter == "autoregister")
                {
                    if(CheckBool(value))
                        Config::AutoRegister = StrToBool(value);
                }
                else if(parameter == "hatid")
                {
                    if(CheckInt(value))
                        Config::HatID = StrToInt(value);
                }
                else if(parameter == "hatidsoftcore")
                {
                    if(CheckInt(value))
                        Config::HatIDSoftcore = StrToInt(value);
                }
                else if(parameter == "hatidsandbox")
                {
                    if(CheckInt(value))
                        Config::HatIDSandbox = StrToInt(value);
                }
                else if(parameter == "hatidcampaign")
                {
                    if(CheckInt(value))
                        Config::HatIDCampaign = StrToInt(value);
                }
                else if(parameter == "usefirewall")
                {
                    if(CheckBool(value))
                        Config::UseFirewall = StrToBool(value);
                }
                else if(parameter == "accesslog")
                    Config::AccessLog = value;
                else if(parameter == "errorlog")
                    Config::ErrorLog = value;
                else if(parameter == "onlinelog")
                    Config::OnlineLog = value;
            }
            else if(section == "settings.network")
            {
                if(parameter == "hataddress")
                {
                    vector<string> ipd = Explode(value, ":");
                    Config::HatAddress = ipd[0];
                    if(ipd.size() == 2)
                        Config::HatPort = static_cast<unsigned short>(StrToInt(ipd[1]));
                }
                else if(parameter == "inthataddress")
                {
                    vector<string> ipd = Explode(value, ":");
                    Config::IHatAddress = ipd[0];
                    if(ipd.size() == 2)
                        Config::IHatPort = static_cast<unsigned short>(StrToInt(ipd[1]));
                }
                else if(parameter == "protocolversion")
                {
                    if(CheckInt(value))
                        Config::ProtocolVersion = StrToInt(value);
                }
                else if(parameter == "acceptbacklog")
                {
                    if(CheckInt(value))
                        Config::AcceptBacklog = StrToInt(value);
                }
                else if(parameter == "sendtimeout")
                {
                    if(CheckInt(value))
                        Config::SendTimeout = StrToInt(value);
                }
                else if(parameter == "recvtimeout")
                {
                    if(CheckInt(value))
                        Config::RecvTimeout = StrToInt(value);
                }
                else if(parameter == "clienttimeout")
                {
                    if(CheckInt(value))
                        Config::ClientTimeout = StrToInt(value);
                }
                else if(parameter == "clientactivetimeout")
                {
                    if(CheckInt(value))
                        Config::ClientActiveTimeout = StrToInt(value);
                }
                else if (parameter == "loginmaxfailedattempts") {
                    if (CheckInt(value)) {
                        Config::LoginMaxFailedAttempts = StrToInt(value);
                    }
                } else if (parameter == "loginbanseconds") {
                    if (CheckInt(value)) {
                        Config::LoginBanSeconds = StrToInt(value);
                    }
                } else if (parameter == "loginfailurewindowseconds") {
                    if (CheckInt(value)) {
                        Config::LoginFailureWindowSeconds = StrToInt(value);
                    }
                }
            }
            else if(section == "settings.status")
            {
                if(parameter == "pathplayernum")
                    Config::PathPlayernum = value;
                else if(parameter == "pathstatus")
                    Config::PathStatus = value;
            }
            else if(section == "settings.sql")
            {
                if(parameter == "type" || parameter == "driver")
                    Config::SqlType = value;
                else if(parameter == "server")
                {
                    vector<string> ipd = Explode(value, ":");
                    Config::SqlAddress = ipd[0];
                    if(ipd.size() == 2)
                        Config::SqlPort = static_cast<unsigned short>(StrToInt(ipd[1]));
                }
                else if(parameter == "login")
                    Config::SqlLogin = value;
                else if(parameter == "password")
                    Config::SqlPassword = value;
                else if(parameter == "database" || parameter == "file")
                    Config::SqlDatabase = value;
                else if(parameter == "reportdatabaseerrors")
                {
                    if(CheckBool(value))
                        Config::ReportDatabaseErrors = StrToBool(value);
                }
            }
            else if(section == "settings.version")
            {
                if(parameter == "executablecrc")
                {
                    std::vector<std::string> str = Explode(value, ",");
                    for(std::vector<std::string>::iterator kt = str.begin(); kt != str.end(); ++kt)
                    {
                        std::string st = (*kt);
                        st = Trim(st);
                        if(!st.length()) continue;
                        if(!CheckHex(st)) continue;
                        Config::ExecutableCRC.push_back(HexToInt(st));
                    }
                }
                else if(parameter == "librarycrc")
                {
                    std::vector<std::string> str = Explode(value, ",");
                    for(std::vector<std::string>::iterator kt = str.begin(); kt != str.end(); ++kt)
                    {
                        std::string st = (*kt);
                        st = Trim(st);
                        if(!st.length()) continue;
                        if(!CheckHex(st)) continue;
                        Config::LibraryCRC.push_back(HexToInt(st));
                    }
                }
                else if(parameter == "patchcrc")
                {
                    std::vector<std::string> str = Explode(value, ",");
                    for(std::vector<std::string>::iterator kt = str.begin(); kt != str.end(); ++kt)
                    {
                        std::string st = (*kt);
                        st = Trim(st);
                        if(!st.length()) continue;
                        if(!CheckHex(st)) continue;
                        Config::PatchCRC.push_back(HexToInt(st));
                    }
                }
                else if(parameter == "worldcrc")
                {
                    std::vector<std::string> str = Explode(value, ",");
                    for(std::vector<std::string>::iterator kt = str.begin(); kt != str.end(); ++kt)
                    {
                        std::string st = (*kt);
                        st = Trim(st);
                        if(!st.length()) continue;
                        if(!CheckHex(st)) continue;
                        Config::WorldCRC.push_back(HexToInt(st));
                    }
                }
                /*else if(parameter == "graphicscrc")
                {
                    std::vector<std::string> str = Explode(value, ",");
                    for(std::vector<std::string>::iterator kt = str.begin(); kt != str.end(); ++kt)
                    {
                        std::string st = (*kt);
                        st = Trim(st);
                        if(!st.length()) continue;
                        if(!CheckHex(st)) continue;
                        Config::GraphicsCRC.push_back(HexToInt(st));
                    }
                }*/
            }
            else if (section == "settings.special")
            {
                if (parameter == "restorerelicsonstartup") {
                    if (CheckBool(value)) {
                        Config::RestoreRelicsOnStartup = StrToBool(value);
                    }
                }
            }
            else if (in_server_section)
            {
                if(parameter == "name")
                    srv->Name = value;
                else if(parameter == "serveraddr")
                {
                    vector<string> ipd = Explode(value, ":");
                    srv->Address = ipd[0];
                    if(ipd.size() == 2)
                        srv->Port = static_cast<unsigned short>(StrToInt(ipd[1]));
                }
                else if(parameter == "intserveraddr")
                {
                    vector<string> ipd = Explode(value, ":");
                    srv->IAddress = ipd[0];
                    if(ipd.size() == 2)
                        srv->IPort = static_cast<unsigned short>(StrToInt(ipd[1]));
                }
                else if(parameter == "hatid")
                {
                    if(CheckInt(value))
                        srv->HatId = StrToInt(value);
                }
                else if(parameter == "config" || parameter == "cfg")
                {
                    srv->ConfigPath = ResolveHatInclude(cur_file, value);
                }
            }
            return true;
    };

    if (ini_reader::ReadFile(filename, cb, &Config::Includes) != 0) {
        return false;
    }

    flush_srv();

    if (is_root && !Config::BaseDir.empty()) {
        Config::ControlDirectory = ResolveHatPath(Config::BaseDir, Config::ControlDirectory);
        Config::LogFile = ResolveHatPath(Config::BaseDir, Config::LogFile);
        Config::PathPlayernum = ResolveHatPath(Config::BaseDir, Config::PathPlayernum);
        Config::PathStatus = ResolveHatPath(Config::BaseDir, Config::PathStatus);
        Config::AccessLog = ResolveHatPath(Config::BaseDir, Config::AccessLog);
        Config::ErrorLog = ResolveHatPath(Config::BaseDir, Config::ErrorLog);
        Config::OnlineLog = ResolveHatPath(Config::BaseDir, Config::OnlineLog);
        Config::IpFilterFile = ResolveHatPath(Config::BaseDir, Config::IpFilterFile);
        std::string sql_type = ToLower(Trim(Config::SqlType));
        if ((sql_type == "sqlite" || sql_type == "sqlite3") &&
            !Config::SqlDatabase.empty() && Config::SqlDatabase != ":memory:") {
            Config::SqlDatabase = ResolveHatPath(Config::BaseDir, Config::SqlDatabase);
        }
        for (HatServer* s : Servers) {
            if (s != nullptr && !s->ConfigPath.empty()) {
                s->ConfigPath = ResolveHatPath(Config::BaseDir, s->ConfigPath);
                ApplyServerCfgDefaults(s);
            }
        }
    }

    return true;
}

} // namespace

bool ReadConfig(std::string filename)
{
    if (!ReadConfigInternal(std::move(filename), true)) {
        for (HatServer* s : Servers) {
            delete s;
        }
        Servers.clear();
        return false;
    }
    return true;
}
