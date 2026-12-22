#include "config.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include "utils.h"
#include "server.h"
#include "server_id.h"

namespace Config
{
    std::string ControlDirectory = "ctl";
    unsigned long ControlRescanDelay = 2500;
    std::string LogFile = "redhat.log";
    unsigned long LogLevel = LOG_Trivial; // all messages
    bool UseSHA1 = true;
    bool AutoRegister = false;
    unsigned long HatID = 1000;
    unsigned long HatIDSoftcore = 2000;
    unsigned long HatIDSandbox = 3000;

    std::string HatAddress = "0.0.0.0";
    unsigned short HatPort = 8000;
    std::string IHatAddress = "0.0.0.0";
    unsigned short IHatPort = 7999;
    unsigned long ProtocolVersion = 15;
    unsigned long AcceptBacklog = 64;
    unsigned long SendTimeout = 15;
    unsigned long RecvTimeout = 15;
    unsigned long ClientTimeout = 5;
    unsigned long ClientActiveTimeout = 60;
    unsigned long LoginMaxFailedAttempts = 3;
    unsigned long LoginBanSeconds = 60;
    unsigned long LoginFailureWindowSeconds = 300;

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

bool IsAbsPath(const std::string& p) {
    if (p.empty()) {
        return false;
    }
    if (p[0] == '\\' || p[0] == '/') {
        return true;
    }
    return p.size() >= 2 && p[1] == ':';
}

std::string NormalizeRelSlashes(std::string s) {
#ifndef _WIN32
    for (char& c : s) {
        if (c == '\\') {
            c = '/';
        }
    }
#endif
    return s;
}

std::string ResolveHatPath(const std::string& base_dir, const std::string& rel) {
    std::string norm_rel = NormalizeRelSlashes(rel);
    if (norm_rel.empty() || IsAbsPath(norm_rel) || base_dir.empty()) {
        return norm_rel;
    }
    return (std::filesystem::path(base_dir) / norm_rel).lexically_normal().string();
}

std::string ResolveHatInclude(const std::string& current_cfg, const std::string& inc) {
    std::string norm_inc = NormalizeRelSlashes(inc);
    if (norm_inc.empty() || IsAbsPath(norm_inc)) {
        return norm_inc;
    }
    std::error_code ec;
    std::filesystem::path cur_dir = std::filesystem::absolute(std::filesystem::path(current_cfg), ec)
        .lexically_normal().parent_path();
    if (!cur_dir.empty()) {
        std::filesystem::path cand = (cur_dir / norm_inc).lexically_normal();
        if (std::filesystem::exists(cand, ec)) {
            return cand.string();
        }
    }
    return ResolveHatPath(Config::BaseDir, norm_inc);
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

void StripConfigComments(std::string* line) {
    bool in_quotes = false;
    for (size_t i = 0; i < line->length(); ++i) {
        char c = (*line)[i];
        if (c == '"') {
            in_quotes = !in_quotes;
        }
        if (in_quotes) {
            continue;
        }
        if (c == '#' || c == ';' ||
            (c == '/' && i + 1 < line->length() && (*line)[i + 1] == '/')) {
            line->erase(i);
            break;
        }
    }
}

bool ParseHostPort(const std::string& value, uint16_t default_port, std::string* host_out, uint16_t* port_out) {
    std::vector<std::string> parts = Explode(value, ":");
    if (parts.empty() || parts.size() > 2) {
        return false;
    }
    std::string host = Trim(parts[0]);
    if (host.empty()) {
        return false;
    }
    uint32_t port = default_port;
    if (parts.size() == 2) {
        std::string port_str = Trim(parts[1]);
        if (!CheckInt(port_str)) {
            return false;
        }
        unsigned long parsed = StrToInt(port_str);
        if (parsed == 0 || parsed > 65535) {
            return false;
        }
        port = static_cast<uint32_t>(parsed);
    }
    *host_out = host;
    *port_out = static_cast<uint16_t>(port);
    return true;
}

std::string ResolveServerCfgInclude(const std::string& current_cfg, const std::string& root_dir, const std::string& inc) {
    if (inc.empty() || IsAbsPath(inc)) {
        return inc;
    }
    std::error_code ec;
    std::filesystem::path cur_dir = std::filesystem::absolute(std::filesystem::path(current_cfg), ec)
        .lexically_normal().parent_path();
    if (!cur_dir.empty()) {
        std::filesystem::path cand = (cur_dir / inc).lexically_normal();
        if (std::filesystem::exists(cand, ec)) {
            return cand.string();
        }
    }
    return ResolveHatPath(root_dir, inc);
}

bool PeekServerCfgInternal(const std::string& cfg_path, const std::string& root_dir,
                           std::vector<std::string>* visited, ServerCfgPeek* out) {
    std::error_code ec;
    std::string norm_path = std::filesystem::absolute(std::filesystem::path(cfg_path), ec)
        .lexically_normal().string();
    std::string visit_key = ToLower(norm_path);
    if (std::find(visited->begin(), visited->end(), visit_key) != visited->end()) {
        return true;
    }
    visited->push_back(visit_key);

    std::ifstream f_cfg(cfg_path.c_str(), std::ios::in);
    if (!f_cfg.is_open()) {
        return false;
    }

    std::string line;
    std::string section = "root";
    bool first_line = true;
    while (std::getline(f_cfg, line)) {
        if (first_line) {
            first_line = false;
            if (line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
        }

        StripConfigComments(&line);
        line = Trim(line);
        if (line.empty()) {
            continue;
        }

        if (line[0] == '!') {
            if (line.size() >= 9 && ToLower(line.substr(0, 9)) == "!include ") {
                std::string inc = Trim(line.substr(9));
                if (inc.size() >= 2 && inc.front() == '"' && inc.back() == '"') {
                    inc = inc.substr(1, inc.size() - 2);
                }
                if (!inc.empty()) {
                    std::string resolved_inc = ResolveServerCfgInclude(cfg_path, root_dir, inc);
                    PeekServerCfgInternal(resolved_inc, root_dir, visited, out);
                }
            }
            continue;
        }

        if (line[0] == '[') {
            size_t close_pos = line.find(']');
            if (close_pos != std::string::npos) {
                section = ToLower(Trim(line.substr(1, close_pos - 1)));
            }
            continue;
        }

        size_t eq_pos = line.find('=');
        if (eq_pos == std::string::npos) {
            continue;
        }

        std::string parameter = ToLower(Trim(line.substr(0, eq_pos)));
        std::string value = Trim(line.substr(eq_pos + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }

        if (section == "settings") {
            if (parameter == "serverid") {
                if (CheckInt(value)) {
                    out->server_id = static_cast<ServerIDType>(StrToInt(value));
                    out->has_server_id = true;
                }
            } else if (parameter == "description") {
                out->description = value;
            } else if (parameter == "ipaddress") {
                ParseHostPort(value, 8001, &out->address, &out->port);
            } else if (parameter == "ipaddress2") {
                ParseHostPort(value, 8001, &out->iaddress, &out->iport);
            }
        } else if (section == "network") {
            if (parameter == "ipaddress") {
                ParseHostPort(value, 8001, &out->address, &out->port);
            } else if (parameter == "ipaddress2") {
                ParseHostPort(value, 8001, &out->iaddress, &out->iport);
            }
        }
    }

    return true;
}

bool PeekServerCfg(const std::string& cfg_path, ServerCfgPeek* out) {
    if (cfg_path.empty() || out == nullptr) {
        return false;
    }
    std::error_code ec;
    std::string root_dir = std::filesystem::absolute(std::filesystem::path(cfg_path), ec)
        .lexically_normal().parent_path().string();
    std::vector<std::string> visited;
    return PeekServerCfgInternal(cfg_path, root_dir, &visited, out);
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
    ifstream f_cfg;
    f_cfg.open(filename.c_str(), ios::in);
    if(!f_cfg.is_open()) return false;

    string line;
    unsigned long lnid = 0;
    std::string section = "root";

    std::unique_ptr<HatServer> srv;

    while(getline(f_cfg, line))
    {
        bool enc = false;
        for(size_t i = 0; i < line.length(); i++)
        {
            if(line[i] == '"') enc = !enc;
            if(enc) continue;
            if(line[i] == '#' || line[i] == ';' ||
                (line[i] == '/' && i != line.length()-1 && line[i+1] == '/'))
            {
                line.erase(i);
                break;
            }
        }

        line = Trim(line);
        if(!line.length()) continue;

        if(line[0] == '!')
        {
            if(section == "server")
            {
                if(srv) Servers.push_back(srv.release());
                section = "";
            }

            if(line.find("!include ") == 0)
            {
                line.erase(0, 9);
                line = Trim(line);
                if(line[0] == '"')
                {
                    line.erase(0, 1);
                    line.erase(line.length()-1, 1);
                }

                std::string resolved_inc = ResolveHatInclude(filename, line);
                if(std::find(Config::Includes.begin(), Config::Includes.end(), resolved_inc) == Config::Includes.end())
                {
                    Config::Includes.push_back(resolved_inc);
                    ReadConfigInternal(resolved_inc, false);
                }
                else
                {
                    Printf(LOG_Error, "[HC] ReadConfig: recursive inclusion detected in \"%s\":%u.\n", filename.c_str(), lnid);
                }
            }
            continue;
        }

        if(line[0] == '[')
        {
            if(section == "server")
            {
                if(srv) Servers.push_back(srv.release());
            }

            line.erase(0, 1);
            size_t whs = line.find_first_of(']');
            if(whs == string::npos)
            {
                return false;
            }
            line.erase(whs);
            section = ToLower(Trim(line));

            if(section.find("server.") == 0)
            {
                section.erase(0, 7);
                if(CheckInt(section))
                {
                    if(!srv) srv = std::make_unique<HatServer>();
                    srv->Number = static_cast<ServerIDType>(StrToInt(section));
                    srv->Address = "";
                    srv->IAddress = "";
                    srv->Port = 0;
                    srv->IPort = 0;
                    srv->Name = "";
                    srv->Connection = NULL;
                    srv->HatId = -1;
                    srv->ConfigPath = "";
                    section = "server";
                }
                else
                {
                    return false;
                }
            }
        }
        else if (section == "servers")
        {
            std::string cfg_entry = line;
            if (!cfg_entry.empty() && cfg_entry[0] != '"') {
                size_t eq_pos = cfg_entry.find('=');
                if (eq_pos != string::npos) {
                    cfg_entry = Trim(cfg_entry.substr(eq_pos + 1));
                }
            }
            if (cfg_entry.size() >= 2 && cfg_entry.front() == '"' && cfg_entry.back() == '"') {
                cfg_entry = cfg_entry.substr(1, cfg_entry.size() - 2);
            } else if (!cfg_entry.empty() && cfg_entry.front() == '"') {
                return false;
            }
            cfg_entry = Trim(cfg_entry);
            if (!cfg_entry.empty()) {
                std::string resolved_cfg = ResolveHatInclude(filename, cfg_entry);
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
        }
        else
        {
            std::string parameter, value;
            size_t whd = line.find_first_of('=');
            if(whd != string::npos)
            {
                parameter = line;
                parameter.erase(whd);
                value = line;
                value.erase(0, whd+1);
            }
            else
            {
                value = "";
                parameter = line;
            }

            parameter = ToLower(Trim(parameter));
            value = Trim(value);
            if(value[0] == '"')
            {
                if(value[value.length()-1] != '"')
                {
                    return false;
                }

                value.erase(0, 1);
                value.erase(value.length()-1, 1);
            }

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
            else if(section == "server")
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
                    srv->ConfigPath = ResolveHatInclude(filename, value);
                }
            }
        }
        lnid++;
    }

    if(section == "server")
    {
        if(srv)
        {
            Servers.push_back(srv.release());
        }
    }

    f_cfg.close();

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
