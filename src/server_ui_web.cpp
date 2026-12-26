#include "server_ui_web.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/charset.h"
#include "core/socket_compat.h"
#include "core/str_util.h"
#include "hat/hat_runner.h"
#include "patch/build_version.h"
#include "patch/crash_filter.h"
#include "server_runner.h"
#include "web_ui_assets.h"

namespace {

inline void CloseSocketIfValid(A2Socket s) {
    if (s != kA2InvalidSocket) {
        A2CloseSocket(s);
    }
}

constexpr size_t kMaxHttpHeaderBytes = 16384;
constexpr size_t kMaxHttpBodyBytes = 65536;

// ----------------------------------------------------------------------------
// Minimal JSON serialization & flat-object parsing helpers
// ----------------------------------------------------------------------------

void AppendJsonString(std::string* out, const std::string& utf8) {
    out->push_back('"');
    for (unsigned char c : utf8) {
        switch (c) {
        case '"':  out->append("\\\""); break;
        case '\\': out->append("\\\\"); break;
        case '\b': out->append("\\b"); break;
        case '\f': out->append("\\f"); break;
        case '\n': out->append("\\n"); break;
        case '\r': out->append("\\r"); break;
        case '\t': out->append("\\t"); break;
        default:
            if (c < 0x20u) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                out->append(buf);
            } else {
                out->push_back(static_cast<char>(c));
            }
            break;
        }
    }
    out->push_back('"');
}

void AppendJsonFieldStr(std::string* out, const char* key, const std::string& utf8, bool comma = true) {
    if (comma) {
        out->push_back(',');
    }
    out->push_back('"');
    out->append(key);
    out->append("\":");
    AppendJsonString(out, utf8);
}

void AppendJsonFieldInt(std::string* out, const char* key, int64_t val, bool comma = true) {
    if (comma) {
        out->push_back(',');
    }
    out->push_back('"');
    out->append(key);
    out->append("\":");
    out->append(std::to_string(val));
}

void AppendJsonFieldUInt(std::string* out, const char* key, uint64_t val, bool comma = true) {
    if (comma) {
        out->push_back(',');
    }
    out->push_back('"');
    out->append(key);
    out->append("\":");
    out->append(std::to_string(val));
}

void AppendJsonFieldBool(std::string* out, const char* key, bool val, bool comma = true) {
    if (comma) {
        out->push_back(',');
    }
    out->push_back('"');
    out->append(key);
    out->append("\":");
    out->append(val ? "true" : "false");
}

int32_t HexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

bool SkipJsonValue(const std::string& s, size_t* pos);

void SkipJsonWs(const std::string& s, size_t* pos) {
    while (*pos < s.size() && std::isspace(static_cast<unsigned char>(s[*pos])) != 0) {
        ++(*pos);
    }
}

bool ParseJsonStringAt(const std::string& s, size_t* pos, std::string* out) {
    if (*pos >= s.size() || s[*pos] != '"') {
        return false;
    }
    ++(*pos);
    std::string result;
    while (*pos < s.size()) {
        char c = s[(*pos)++];
        if (c == '"') {
            if (out != nullptr) {
                *out = std::move(result);
            }
            return true;
        }
        if (c == '\\') {
            if (*pos >= s.size()) {
                return false;
            }
            char esc = s[(*pos)++];
            switch (esc) {
            case '"':  result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/':  result.push_back('/'); break;
            case 'b':  result.push_back('\b'); break;
            case 'f':  result.push_back('\f'); break;
            case 'n':  result.push_back('\n'); break;
            case 'r':  result.push_back('\r'); break;
            case 't':  result.push_back('\t'); break;
            case 'u': {
                if (*pos + 4 > s.size()) {
                    return false;
                }
                uint32_t cp = 0;
                for (int32_t i = 0; i < 4; ++i) {
                    int32_t d = HexDigit(s[(*pos)++]);
                    if (d < 0) {
                        return false;
                    }
                    cp = (cp << 4) | static_cast<uint32_t>(d);
                }
                charset_detail::AppendUtf8Codepoint(&result, cp);
                break;
            }
            default:
                result.push_back(esc);
                break;
            }
        } else {
            result.push_back(c);
        }
    }
    return false;
}

bool SkipJsonValue(const std::string& s, size_t* pos) {
    SkipJsonWs(s, pos);
    if (*pos >= s.size()) {
        return false;
    }
    char c = s[*pos];
    if (c == '"') {
        return ParseJsonStringAt(s, pos, nullptr);
    }
    if (c == '{' || c == '[') {
        char open = c;
        char close = (c == '{') ? '}' : ']';
        int32_t depth = 0;
        while (*pos < s.size()) {
            if (s[*pos] == '"') {
                if (!ParseJsonStringAt(s, pos, nullptr)) {
                    return false;
                }
                continue;
            }
            if (s[*pos] == open) {
                ++depth;
            } else if (s[*pos] == close) {
                --depth;
                if (depth == 0) {
                    ++(*pos);
                    return true;
                }
            }
            ++(*pos);
        }
        return false;
    }
    while (*pos < s.size() && s[*pos] != ',' && s[*pos] != '}' && s[*pos] != ']' &&
           std::isspace(static_cast<unsigned char>(s[*pos])) == 0) {
        ++(*pos);
    }
    return true;
}

bool FindJsonField(const std::string& body, const char* target_key, size_t* value_pos_out) {
    size_t pos = 0;
    SkipJsonWs(body, &pos);
    if (pos >= body.size() || body[pos] != '{') {
        return false;
    }
    ++pos;
    while (pos < body.size()) {
        SkipJsonWs(body, &pos);
        if (pos >= body.size() || body[pos] == '}') {
            return false;
        }
        std::string key;
        if (!ParseJsonStringAt(body, &pos, &key)) {
            return false;
        }
        SkipJsonWs(body, &pos);
        if (pos >= body.size() || body[pos] != ':') {
            return false;
        }
        ++pos;
        SkipJsonWs(body, &pos);
        if (key == target_key) {
            *value_pos_out = pos;
            return true;
        }
        if (!SkipJsonValue(body, &pos)) {
            return false;
        }
        SkipJsonWs(body, &pos);
        if (pos < body.size() && body[pos] == ',') {
            ++pos;
        }
    }
    return false;
}

bool JsonGetString(const std::string& body, const char* key, std::string* out) {
    size_t pos = 0;
    if (!FindJsonField(body, key, &pos)) {
        return false;
    }
    return ParseJsonStringAt(body, &pos, out);
}

bool JsonGetInt64(const std::string& body, const char* key, int64_t* out) {
    size_t pos = 0;
    if (!FindJsonField(body, key, &pos) || pos >= body.size()) {
        return false;
    }
    if (body[pos] == '"') {
        std::string s;
        if (!ParseJsonStringAt(body, &pos, &s) || s.empty()) {
            return false;
        }
        char* end = nullptr;
        long long v = std::strtoll(s.c_str(), &end, 10);
        if (end == s.c_str() || *end != '\0') {
            return false;
        }
        *out = static_cast<int64_t>(v);
        return true;
    }
    char* end = nullptr;
    const char* start = body.c_str() + pos;
    long long v = std::strtoll(start, &end, 10);
    if (end == start) {
        return false;
    }
    *out = static_cast<int64_t>(v);
    return true;
}

// ----------------------------------------------------------------------------
// HTTP helpers
// ----------------------------------------------------------------------------

std::string GetQueryParam(const std::string& query, const char* name) {
    size_t name_len = std::strlen(name);
    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        size_t end = (amp == std::string::npos) ? query.size() : amp;
        size_t eq = query.find('=', pos);
        if (eq != std::string::npos && eq < end && (eq - pos) == name_len &&
            query.compare(pos, name_len, name) == 0) {
            return query.substr(eq + 1, end - (eq + 1));
        }
        if (amp == std::string::npos) {
            break;
        }
        pos = amp + 1;
    }
    return "";
}

uint64_t ParseUInt64OrZero(const std::string& s) {
    if (s.empty()) {
        return 0;
    }
    char* end = nullptr;
    unsigned long long v = std::strtoull(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0') {
        return 0;
    }
    return static_cast<uint64_t>(v);
}

bool SendAll(A2Socket sock, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int chunk = static_cast<int>((std::min)(len - sent, static_cast<size_t>(32768)));
        int n = ::send(sock, data + sent, chunk, 0);
        if (n <= 0) {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

const char* StatusPhrase(int32_t code) {
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    default:  return "Internal Server Error";
    }
}

void SendHttpResponse(A2Socket sock, int32_t status_code, const char* content_type, const std::string& body) {
    std::string header = StrFormat(
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n"
        "\r\n",
        status_code,
        StatusPhrase(status_code),
        content_type,
        body.size());
    if (SendAll(sock, header.data(), header.size()) && !body.empty()) {
        SendAll(sock, body.data(), body.size());
    }
}

} // namespace

// ============================================================================
// WebServerUI
// ============================================================================

WebServerUI::WebServerUI(MultiTenantHost& host,
                         HatRunner* hat_runner,
                         std::string bind_addr,
                         uint16_t port)
    : host_(host),
      hat_runner_(hat_runner),
      bind_addr_(bind_addr.empty() ? "127.0.0.1" : std::move(bind_addr)),
      requested_port_(port),
      listen_socket_(static_cast<uintptr_t>(kA2InvalidSocket)) {
}

WebServerUI::~WebServerUI() {
    this->Stop();
}

std::string WebServerUI::GetUrl() const {
    const uint16_t port = (this->bound_port_ != 0) ? this->bound_port_ : this->requested_port_;
    const std::string host_display = (this->bind_addr_ == "0.0.0.0") ? "127.0.0.1" : this->bind_addr_;
    return StrFormat("http://%s:%u/", host_display.c_str(), static_cast<unsigned>(port));
}

bool WebServerUI::Start(std::string* error_out) {
    if (this->running_.load()) {
        return true;
    }

    A2Socket sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == kA2InvalidSocket) {
        if (error_out != nullptr) {
            *error_out = StrFormat("Web UI: socket() failed (err=%d)", A2LastSocketError());
        }
        return false;
    }

    int opt = 1;
    ::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(this->requested_port_);
    if (this->bind_addr_.empty() || this->bind_addr_ == "0.0.0.0" || this->bind_addr_ == "*") {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (::inet_pton(AF_INET, this->bind_addr_.c_str(), &addr.sin_addr) != 1) {
        CloseSocketIfValid(sock);
        if (error_out != nullptr) {
            *error_out = StrFormat("Web UI: invalid bind address \"%s\"", this->bind_addr_.c_str());
        }
        return false;
    }

    if (::bind(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        int32_t err = A2LastSocketError();
        CloseSocketIfValid(sock);
        if (error_out != nullptr) {
            *error_out = StrFormat("Web UI: failed to bind %s:%u (err=%d)",
                                   this->bind_addr_.c_str(), static_cast<unsigned>(this->requested_port_), err);
        }
        return false;
    }

    if (::listen(sock, 16) != 0) {
        int32_t err = A2LastSocketError();
        CloseSocketIfValid(sock);
        if (error_out != nullptr) {
            *error_out = StrFormat("Web UI: listen() failed (err=%d)", err);
        }
        return false;
    }

    sockaddr_in bound {};
    socklen_t bound_len = sizeof(bound);
    if (::getsockname(sock, reinterpret_cast<sockaddr*>(&bound), &bound_len) == 0) {
        this->bound_port_ = ntohs(bound.sin_port);
    } else {
        this->bound_port_ = this->requested_port_;
    }

    this->listen_socket_ = static_cast<uintptr_t>(sock);
    this->stop_requested_.store(false);
    this->running_.store(true);
    this->thread_ = std::thread(&WebServerUI::ThreadMain, this);
    return true;
}

void WebServerUI::Stop() {
    this->stop_requested_.store(true);
    A2Socket sock = static_cast<A2Socket>(this->listen_socket_);
    if (sock != kA2InvalidSocket) {
        this->listen_socket_ = static_cast<uintptr_t>(kA2InvalidSocket);
        CloseSocketIfValid(sock);
    }
    if (this->thread_.joinable()) {
        this->thread_.join();
    }
    this->running_.store(false);
}

void WebServerUI::ThreadMain() {
    try {
        while (!this->stop_requested_.load()) {
            A2Socket listen_sock = static_cast<A2Socket>(this->listen_socket_);
            if (listen_sock == kA2InvalidSocket) {
                break;
            }

            fd_set readfds;
            FD_ZERO(&readfds);
            FD_SET(listen_sock, &readfds);

            timeval tv {};
            tv.tv_sec = 0;
            tv.tv_usec = 100000; // 100 ms

#ifdef _WIN32
            int ready = ::select(0, &readfds, nullptr, nullptr, &tv);
#else
            int ready = ::select(listen_sock + 1, &readfds, nullptr, nullptr, &tv);
#endif
            if (ready <= 0) {
                continue;
            }
            if (!FD_ISSET(listen_sock, &readfds)) {
                continue;
            }

            sockaddr_in client_addr {};
            socklen_t client_len = sizeof(client_addr);
            A2Socket client = ::accept(listen_sock, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
            if (client == kA2InvalidSocket) {
                continue;
            }

            char ip_buf[64] = {};
            const char* ip_str = ::inet_ntop(AF_INET, &client_addr.sin_addr, ip_buf, sizeof(ip_buf));
            std::string peer_addr = StrFormat("%s:%u",
                                              ip_str != nullptr ? ip_str : "unknown",
                                              static_cast<unsigned>(ntohs(client_addr.sin_port)));
            this->HandleClient(static_cast<uintptr_t>(client), peer_addr);
        }
    } catch (const std::exception& ex) {
        std::string reason = StrFormat("Unhandled std::exception in WebServerUI::ThreadMain: %s", ex.what());
        tangar_crash::LogHostEvent("%s", reason.c_str());
        tangar_crash::WriteDiagnostic(reason.c_str());
    } catch (...) {
        tangar_crash::LogHostEvent("Unhandled unknown C++ exception in WebServerUI::ThreadMain");
        tangar_crash::WriteDiagnostic("Unhandled unknown C++ exception in WebServerUI::ThreadMain");
    }
    this->running_.store(false);
}

void WebServerUI::HandleClient(uintptr_t client_socket_raw, const std::string& peer_addr) {
    A2Socket client = static_cast<A2Socket>(client_socket_raw);
    A2SetSocketTimeoutMs(client, 2000);

    std::string raw;
    raw.reserve(2048);
    char buf[2048];
    size_t header_end = std::string::npos;

    while (raw.size() < kMaxHttpHeaderBytes) {
        int n = ::recv(client, buf, sizeof(buf), 0);
        if (n <= 0) {
            break;
        }
        raw.append(buf, static_cast<size_t>(n));
        header_end = raw.find("\r\n\r\n");
        if (header_end != std::string::npos) {
            break;
        }
    }

    if (header_end == std::string::npos) {
        CloseSocketIfValid(client);
        return;
    }

    // Parse request line: METHOD TARGET HTTP/1.x
    size_t first_crlf = raw.find("\r\n");
    if (first_crlf == std::string::npos) {
        SendHttpResponse(client, 400, "text/plain", "Bad Request");
        CloseSocketIfValid(client);
        return;
    }

    std::string req_line = raw.substr(0, first_crlf);
    size_t sp1 = req_line.find(' ');
    size_t sp2 = (sp1 != std::string::npos) ? req_line.find(' ', sp1 + 1) : std::string::npos;
    if (sp1 == std::string::npos || sp2 == std::string::npos) {
        SendHttpResponse(client, 400, "text/plain", "Bad Request");
        CloseSocketIfValid(client);
        return;
    }

    std::string method = req_line.substr(0, sp1);
    std::string target = req_line.substr(sp1 + 1, sp2 - (sp1 + 1));

    // Parse Content-Length header
    size_t content_length = 0;
    size_t line_start = first_crlf + 2;
    while (line_start < header_end) {
        size_t line_end = raw.find("\r\n", line_start);
        if (line_end == std::string::npos || line_end > header_end) {
            line_end = header_end;
        }
        size_t colon = raw.find(':', line_start);
        if (colon != std::string::npos && colon < line_end) {
            std::string hname = raw.substr(line_start, colon - line_start);
            for (char& ch : hname) {
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            }
            if (hname == "content-length") {
                std::string val = raw.substr(colon + 1, line_end - (colon + 1));
                size_t first_non_ws = val.find_first_not_of(" \t");
                if (first_non_ws != std::string::npos) {
                    content_length = static_cast<size_t>(std::strtoull(val.c_str() + first_non_ws, nullptr, 10));
                }
            }
        }
        line_start = line_end + 2;
    }

    if (content_length > kMaxHttpBodyBytes) {
        SendHttpResponse(client, 413, "text/plain", "Payload Too Large");
        CloseSocketIfValid(client);
        return;
    }

    std::string body = raw.substr(header_end + 4);
    while (body.size() < content_length) {
        size_t need = content_length - body.size();
        int chunk = static_cast<int>((std::min)(need, sizeof(buf)));
        int n = ::recv(client, buf, chunk, 0);
        if (n <= 0) {
            break;
        }
        body.append(buf, static_cast<size_t>(n));
    }
    if (body.size() > content_length) {
        body.resize(content_length);
    }

    std::string path = target;
    std::string query;
    size_t qpos = target.find('?');
    if (qpos != std::string::npos) {
        path = target.substr(0, qpos);
        query = target.substr(qpos + 1);
    }

    if (method == "GET" && (path == "/" || path == "/index.html")) {
        SendHttpResponse(client, 200, "text/html; charset=utf-8", web_ui_assets::GetWebUiIndexHtml());
    } else if (method == "GET" && path == "/app.css") {
        SendHttpResponse(client, 200, "text/css; charset=utf-8", web_ui_assets::GetWebUiAppCss());
    } else if (method == "GET" && path == "/app.js") {
        SendHttpResponse(client, 200, "application/javascript; charset=utf-8", web_ui_assets::GetWebUiAppJs());
    } else if (method == "GET" && path == "/api/state") {
        SendHttpResponse(client, 200, "application/json; charset=utf-8", this->HandleGetState());
    } else if (method == "GET" && path == "/api/logs") {
        SendHttpResponse(client, 200, "application/json; charset=utf-8", this->HandleGetLogs(query));
    } else if (method == "POST" && path == "/api/action") {
        int32_t status = 200;
        std::string resp = this->HandlePostAction(body, peer_addr, &status);
        SendHttpResponse(client, status, "application/json; charset=utf-8", resp);
    } else if (method == "GET" && path == "/favicon.ico") {
        SendHttpResponse(client, 404, "text/plain", "");
    } else {
        SendHttpResponse(client, 404, "application/json; charset=utf-8", "{\"error\":\"not_found\"}");
    }

    CloseSocketIfValid(client);
}

std::string WebServerUI::HandleGetState() const {
    std::string out;
    out.reserve(4096);
    out.push_back('{');

    AppendJsonFieldStr(&out, "build_version", g_BuildVersion != nullptr ? g_BuildVersion : "", false);
    AppendJsonFieldBool(&out, "stopping", this->host_.IsStopRequested());
    AppendJsonFieldBool(&out, "has_hat", this->hat_runner_ != nullptr);

    out.append(",\"hat\":");
    if (this->hat_runner_ != nullptr) {
        HatUiSnapshot h = this->hat_runner_->GetSnapshot();
        out.push_back('{');
        AppendJsonFieldBool(&out, "running", h.running, false);
        AppendJsonFieldStr(&out, "listen_address", Cp1251OrUtf8ToUtf8(h.listen_address));
        AppendJsonFieldUInt(&out, "client_port", h.client_port);
        AppendJsonFieldUInt(&out, "server_port", h.server_port);
        AppendJsonFieldStr(&out, "db_type", Cp1251OrUtf8ToUtf8(h.db_type));
        AppendJsonFieldUInt(&out, "total_players", h.total_players);
        out.append(",\"servers\":[");
        for (size_t i = 0; i < h.servers.size(); ++i) {
            const HatServerSummary& srv = h.servers[i];
            if (i > 0) {
                out.push_back(',');
            }
            out.push_back('{');
            AppendJsonFieldUInt(&out, "server_id", srv.server_id, false);
            AppendJsonFieldStr(&out, "name", Cp1251OrUtf8ToUtf8(srv.name));
            AppendJsonFieldStr(&out, "address", Cp1251OrUtf8ToUtf8(srv.address));
            AppendJsonFieldBool(&out, "connected", srv.connected);
            AppendJsonFieldBool(&out, "active", srv.active);
            AppendJsonFieldStr(&out, "map_name", Cp1251OrUtf8ToUtf8(srv.map_name));
            AppendJsonFieldUInt(&out, "player_count", srv.player_count);
            out.append(",\"player_names\":[");
            for (size_t j = 0; j < srv.player_names.size(); ++j) {
                if (j > 0) {
                    out.push_back(',');
                }
                AppendJsonString(&out, Cp1251OrUtf8ToUtf8(srv.player_names[j]));
            }
            out.append("]}");
        }
        out.append("]}");
    } else {
        out.append("null");
    }

    out.append(",\"tenants\":[");
    const size_t tenant_count = this->host_.TenantCount();
    for (size_t i = 0; i < tenant_count; ++i) {
        ServerRunner* runner = this->host_.GetTenant(i);
        if (runner == nullptr) {
            continue;
        }
        if (i > 0) {
            out.push_back(',');
        }
        TenantUiSnapshot snap = runner->GetSnapshot();
        out.push_back('{');
        AppendJsonFieldUInt(&out, "index", i, false);
        AppendJsonFieldUInt(&out, "server_id", snap.server_id);
        AppendJsonFieldStr(&out, "cfg_path", Cp1251OrUtf8ToUtf8(snap.cfg_path));
        AppendJsonFieldStr(&out, "title", Cp1251OrUtf8ToUtf8(snap.title));
        AppendJsonFieldBool(&out, "running", runner->IsRunning());
        AppendJsonFieldInt(&out, "default_shutdown_delay", snap.default_shutdown_delay);

        out.append(",\"status\":{");
        AppendJsonFieldBool(&out, "has_world", snap.status.has_world, false);
        AppendJsonFieldInt(&out, "human_players", snap.status.human_players);
        AppendJsonFieldInt(&out, "total_units", snap.status.total_units);
        AppendJsonFieldInt(&out, "buildings", snap.status.buildings);
        AppendJsonFieldInt(&out, "map_units", snap.status.map_units);
        AppendJsonFieldInt(&out, "sacks", snap.status.sacks);
        AppendJsonFieldInt(&out, "last_window_load", snap.status.last_window_load);
        AppendJsonFieldInt(&out, "avg_load", snap.status.avg_load);
        AppendJsonFieldStr(&out, "map_name", Cp866ToUtf8(snap.status.map_name));
        AppendJsonFieldInt(&out, "game_speed", snap.status.game_speed);
        AppendJsonFieldStr(&out, "speed_name", Cp866ToUtf8(snap.status.speed_name));
        AppendJsonFieldStr(&out, "formatted_text", Cp866ToUtf8(snap.status.formatted_text));
        out.push_back('}');

        out.append(",\"players\":[");
        for (size_t p_idx = 0; p_idx < snap.players.size(); ++p_idx) {
            const ServerPlayerEntry& pe = snap.players[p_idx];
            if (p_idx > 0) {
                out.push_back(',');
            }
            out.push_back('{');
            AppendJsonFieldUInt(&out, "player_id", pe.player_id, false);
            AppendJsonFieldStr(&out, "name", Cp866ToUtf8(pe.name));
            AppendJsonFieldStr(&out, "display_name", Cp866ToUtf8(pe.display_name));
            AppendJsonFieldBool(&out, "is_logged_in", pe.is_logged_in);

            out.append(",\"details\":{");
            auto it = snap.player_details.find(pe.player_id);
            if (it != snap.player_details.end() && it->second.valid) {
                const ServerPlayerDetails& d = it->second;
                AppendJsonFieldBool(&out, "valid", true, false);
                AppendJsonFieldStr(&out, "hat_login", Cp866ToUtf8(d.hat_login));
                AppendJsonFieldStr(&out, "address", Cp866ToUtf8(d.address));
                AppendJsonFieldUInt(&out, "hat_player_id", d.hat_player_id);
                AppendJsonFieldUInt(&out, "flags", d.flags);
                AppendJsonFieldUInt(&out, "monster_kills", d.monster_kills);
                AppendJsonFieldUInt(&out, "player_kills", d.player_kills);
                AppendJsonFieldInt(&out, "frags", d.frags);
                AppendJsonFieldUInt(&out, "deaths", d.deaths);
                AppendJsonFieldInt(&out, "money", d.money);
                AppendJsonFieldInt(&out, "pos_x", d.pos_x);
                AppendJsonFieldInt(&out, "pos_y", d.pos_y);
                AppendJsonFieldStr(&out, "connected_time", Cp866ToUtf8(d.connected_time));
                AppendJsonFieldStr(&out, "bandwidth", Cp866ToUtf8(d.bandwidth));
                AppendJsonFieldStr(&out, "formatted_text", Cp866ToUtf8(d.formatted_text));
            } else {
                AppendJsonFieldBool(&out, "valid", false, false);
            }
            out.append("}}");
        }
        out.push_back(']');

        const ServerControlState& ctrl = snap.control_state;
        out.append(",\"controls\":{");
        AppendJsonFieldBool(&out, "server_active", ctrl.server_active, false);
        AppendJsonFieldBool(&out, "can_disconnect_hat", ctrl.can_disconnect_hat);
        AppendJsonFieldBool(&out, "can_change_speed", ctrl.can_change_speed);
        AppendJsonFieldBool(&out, "can_shutdown_now", ctrl.can_shutdown_now);
        AppendJsonFieldBool(&out, "can_edit_shutdown_delay", ctrl.can_edit_shutdown_delay);
        AppendJsonFieldBool(&out, "can_cancel_shutdown", ctrl.can_cancel_shutdown);
        AppendJsonFieldBool(&out, "shutdown_scheduled", ctrl.shutdown_scheduled);
        AppendJsonFieldInt(&out, "shutdown_remaining_ms", ctrl.shutdown_remaining_ms);
        AppendJsonFieldInt(&out, "game_speed", ctrl.game_speed);
        AppendJsonFieldStr(&out, "shutdown_countdown_text", Cp866ToUtf8(ctrl.shutdown_countdown_text));
        out.append("}}");
    }

    out.append("]}");
    return out;
}

std::string WebServerUI::HandleGetLogs(const std::string& query) const {
    const std::string tab = GetQueryParam(query, "tab");
    const uint64_t after = ParseUInt64OrZero(GetQueryParam(query, "after"));
    const uint64_t servers_after = ParseUInt64OrZero(GetQueryParam(query, "servers_after"));
    const uint64_t chat_after = ParseUInt64OrZero(GetQueryParam(query, "chat_after"));

    std::string out;
    out.reserve(2048);
    out.push_back('{');

    if (tab == "hat") {
        uint64_t next_after = after;
        uint64_t next_servers_after = servers_after;
        uint64_t next_chat_after = chat_after;

        out.append("\"logs\":[");
        if (this->hat_runner_ != nullptr) {
            std::vector<HatLogEntry> entries = this->hat_runner_->GetLogsSince(after);
            for (size_t i = 0; i < entries.size(); ++i) {
                if (i > 0) {
                    out.push_back(',');
                }
                out.push_back('{');
                AppendJsonFieldUInt(&out, "seq", entries[i].seq, false);
                AppendJsonFieldStr(&out, "text", Cp1251OrUtf8ToUtf8(entries[i].text));
                out.push_back('}');
                if (entries[i].seq > next_after) {
                    next_after = entries[i].seq;
                }
            }
        }
        out.append("],\"servers\":[");
        std::vector<MergedTenantLogEntry> server_entries = this->host_.GetMergedServerLogsSince(servers_after);
        for (size_t i = 0; i < server_entries.size(); ++i) {
            if (i > 0) {
                out.push_back(',');
            }
            out.push_back('{');
            AppendJsonFieldUInt(&out, "seq", server_entries[i].seq, false);
            AppendJsonFieldUInt(&out, "server_id", server_entries[i].server_id);
            AppendJsonFieldStr(&out, "text", Cp866ToUtf8(server_entries[i].text));
            out.push_back('}');
            if (server_entries[i].seq > next_servers_after) {
                next_servers_after = server_entries[i].seq;
            }
        }
        out.append("],\"chat\":[");
        std::vector<MergedTenantLogEntry> chat_entries = this->host_.GetMergedChatLogsSince(chat_after);
        for (size_t i = 0; i < chat_entries.size(); ++i) {
            if (i > 0) {
                out.push_back(',');
            }
            out.push_back('{');
            AppendJsonFieldUInt(&out, "seq", chat_entries[i].seq, false);
            AppendJsonFieldUInt(&out, "server_id", chat_entries[i].server_id);
            AppendJsonFieldStr(&out, "text", Cp866ToUtf8(chat_entries[i].text));
            out.push_back('}');
            if (chat_entries[i].seq > next_chat_after) {
                next_chat_after = chat_entries[i].seq;
            }
        }
        out.push_back(']');
        AppendJsonFieldUInt(&out, "next_after", next_after);
        AppendJsonFieldUInt(&out, "next_servers_after", next_servers_after);
        AppendJsonFieldUInt(&out, "next_chat_after", next_chat_after);
        out.push_back('}');
        return out;
    }

    char* end = nullptr;
    uint64_t idx = std::strtoull(tab.c_str(), &end, 10);
    ServerRunner* tenant = (!tab.empty() && end != tab.c_str() && *end == '\0')
        ? this->host_.GetTenant(static_cast<size_t>(idx))
        : nullptr;

    uint64_t next_after = after;
    uint64_t next_chat_after = chat_after;
    std::string all_arr;
    std::string chat_arr;

    if (tenant != nullptr) {
        std::vector<TenantLogEntry> entries = tenant->GetLogsSince(after);
        for (size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].seq > next_after) {
                next_after = entries[i].seq;
            }
            if (i > 0) {
                all_arr.push_back(',');
            }
            all_arr.push_back('{');
            AppendJsonFieldUInt(&all_arr, "seq", entries[i].seq, false);
            AppendJsonFieldStr(&all_arr, "text", Cp866ToUtf8(entries[i].text));
            all_arr.push_back('}');
        }

        std::vector<TenantLogEntry> chat_entries = tenant->GetChatLogsSince(chat_after);
        for (size_t i = 0; i < chat_entries.size(); ++i) {
            if (chat_entries[i].seq > next_chat_after) {
                next_chat_after = chat_entries[i].seq;
            }
            if (i > 0) {
                chat_arr.push_back(',');
            }
            chat_arr.push_back('{');
            AppendJsonFieldUInt(&chat_arr, "seq", chat_entries[i].seq, false);
            AppendJsonFieldStr(&chat_arr, "text", Cp866ToUtf8(chat_entries[i].text));
            chat_arr.push_back('}');
        }
    }

    out.append("\"logs\":[");
    out.append(all_arr);
    out.append("],\"chat\":[");
    out.append(chat_arr);
    out.push_back(']');
    AppendJsonFieldUInt(&out, "next_after", next_after);
    AppendJsonFieldUInt(&out, "next_chat_after", next_chat_after);
    out.push_back('}');
    return out;
}

std::string WebServerUI::HandlePostAction(const std::string& body, const std::string& peer_addr, int32_t* out_status) {
    std::string action;
    if (!JsonGetString(body, "action", &action)) {
        *out_status = 400;
        return "{\"ok\":false,\"error\":\"missing_action\"}";
    }

    tangar_crash::LogHostEvent("Web UI POST /api/action from %s: action=%s",
                               peer_addr.c_str(), action.c_str());

    if (action == "stop_process") {
        if (this->host_.TenantCount() > 0) {
            this->host_.RequestStopAll("Web UI stop_process");
        } else if (this->hat_runner_ != nullptr) {
            this->hat_runner_->RequestStop();
        }
        return "{\"ok\":true}";
    }

    std::string tab_str;
    int64_t tab_num = -1;
    const bool is_hat = JsonGetString(body, "tab", &tab_str) && tab_str == "hat";
    ServerRunner* tenant = nullptr;
    if (!is_hat && JsonGetInt64(body, "tab", &tab_num) && tab_num >= 0) {
        tenant = this->host_.GetTenant(static_cast<size_t>(tab_num));
    }

    if (action == "command") {
        std::string text_utf8;
        if (!JsonGetString(body, "text", &text_utf8)) {
            *out_status = 400;
            return "{\"ok\":false,\"error\":\"missing_text\"}";
        }
        std::string text_cp866 = Utf8ToCp866(text_utf8);
        if (is_hat) {
            const size_t count = this->host_.TenantCount();
            for (size_t i = 0; i < count; ++i) {
                ServerRunner* t = this->host_.GetTenant(i);
                if (t != nullptr) {
                    t->PostCommand([text_cp866](ServerControls& c) { c.ExecuteConsoleInput(text_cp866.c_str()); });
                }
            }
            return "{\"ok\":true}";
        }
        if (tenant == nullptr) {
            *out_status = 400;
            return "{\"ok\":false,\"error\":\"invalid_tab\"}";
        }
        tenant->PostCommand([text_cp866](ServerControls& c) { c.ExecuteConsoleInput(text_cp866.c_str()); });
        return "{\"ok\":true}";
    }

    if (action == "next_map") {
        if (is_hat) {
            const size_t count = this->host_.TenantCount();
            for (size_t i = 0; i < count; ++i) {
                ServerRunner* t = this->host_.GetTenant(i);
                if (t != nullptr) {
                    t->PostCommand([](ServerControls& c) { c.NextMap(); });
                }
            }
            return "{\"ok\":true}";
        }
        if (tenant == nullptr) {
            *out_status = 400;
            return "{\"ok\":false,\"error\":\"invalid_tab\"}";
        }
        tenant->PostCommand([](ServerControls& c) { c.NextMap(); });
        return "{\"ok\":true}";
    }

    if (action == "restart_warning") {
        if (is_hat) {
            const size_t count = this->host_.TenantCount();
            for (size_t i = 0; i < count; ++i) {
                ServerRunner* t = this->host_.GetTenant(i);
                if (t != nullptr) {
                    t->PostCommand([](ServerControls& c) { c.SendRestartWarning(); });
                }
            }
            return "{\"ok\":true}";
        }
        if (tenant == nullptr) {
            *out_status = 400;
            return "{\"ok\":false,\"error\":\"invalid_tab\"}";
        }
        tenant->PostCommand([](ServerControls& c) { c.SendRestartWarning(); });
        return "{\"ok\":true}";
    }

    if (tenant == nullptr) {
        *out_status = 400;
        return "{\"ok\":false,\"error\":\"invalid_tab\"}";
    }

    if (action == "speed_up") {
        tenant->PostCommand([](ServerControls& c) { c.SpeedUp(); });
    } else if (action == "speed_down") {
        tenant->PostCommand([](ServerControls& c) { c.SpeedDown(); });
    } else if (action == "disconnect_hat") {
        tenant->PostCommand([](ServerControls& c) { c.DisconnectHat(); });
    } else if (action == "kick") {
        int64_t pid = 0;
        if (!JsonGetInt64(body, "player_id", &pid) || pid < 0) {
            *out_status = 400;
            return "{\"ok\":false,\"error\":\"missing_player_id\"}";
        }
        uint32_t player_id = static_cast<uint32_t>(pid);
        tenant->PostCommand([player_id](ServerControls& c) { c.KickPlayerById(player_id); });
    } else if (action == "shutdown_now" && this->hat_runner_ == nullptr) {
        tenant->PostCommand([](ServerControls& c) { c.ShutdownNow(); });
    } else if (action == "shutdown_in" && this->hat_runner_ == nullptr) {
        int64_t mins = 0;
        if (!JsonGetInt64(body, "minutes", &mins) ||
            !ServerControls::IsValidShutdownDelay(static_cast<int32_t>(mins))) {
            *out_status = 400;
            return "{\"ok\":false,\"error\":\"invalid_minutes\"}";
        }
        int32_t delay = static_cast<int32_t>(mins);
        tenant->PostCommand([delay](ServerControls& c) { c.StartShutdownTimer(delay); });
    } else if (action == "shutdown_cancel" && this->hat_runner_ == nullptr) {
        tenant->PostCommand([](ServerControls& c) { c.CancelShutdownTimer(); });
    } else {
        *out_status = 400;
        return "{\"ok\":false,\"error\":\"unknown_action\"}";
    }

    return "{\"ok\":true}";
}
