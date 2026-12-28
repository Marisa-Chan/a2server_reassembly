// Tangar client-side v20 HAT authorization & extended-packet wire framing,
// ported from a2mgr/network_protocol.cpp, a2mgr/CRC_32.cpp,
// a2mgr/lib/sha1.cpp, and a2mgr/a2mgr.cpp.

#include "hat_client.h"
#include "../director.h"

#include "netlog.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "core/win_ui_compat.h"

#include "core/crc32.h"
#include "core/fs_util.h"
#include "core/hat_wire.h"
#include "core/sha1.h"
#include "core/time_util.h"

#include "client_config.h"
#include "config_new.h"
#include "tangar_log.h"
#include "../game_app.h"
#include "../gfx.h"
#include "happyhttp.h"
#include "lodepng.h"
#include "../main_window.h"
#include "../net.h"
#include "../packet.h"

namespace tangar_client {

namespace {

// --------------------------------------------------------- File fingerprints state

bool g_hashes_initialized = false;
uint8_t g_sha1_exe[20] = {};
uint8_t g_sha1_dll[20] = {};
uint8_t g_sha1_patch_res[20] = {};
uint8_t g_sha1_world_res[20] = {};
uint8_t g_sha1_uuid[20] = {};

// Ported from a2mgr/network_protocol.cpp:21 (crcmain).
// `data` points to `&pkt->player_id` (first payload byte after Packet header),
// so `data + 0x40` aliases `pkt->name + 0x3A` (the login-len / gamemode / PROTO_VER dword).
void FillCrcMain(uint8_t* data) {
    constexpr uint32_t net_key = 0x6CDB248Du;
    constexpr uint32_t session_id = 0u;

    uint32_t crc32_exe = CalcCrc32(g_sha1_exe, 20);
    uint32_t crc32_dll = CalcCrc32(g_sha1_dll, 20);
    uint32_t crc32_patch = CalcCrc32(g_sha1_patch_res, 20);
    uint32_t crc32_world = CalcCrc32(g_sha1_world_res, 20);

    uint32_t lrc_exe = crc32_exe ^ net_key;
    uint32_t lrc_dll = (crc32_dll ^ net_key) + crc32_exe;
    uint32_t lrc_patch = crc32_patch ^ crc32_dll;
    uint32_t lrc_world = (crc32_world ^ net_key) - crc32_patch;

    memset(data, 0, 0x18);
    *reinterpret_cast<uint32_t*>(data + 0x00) = lrc_exe;
    *reinterpret_cast<uint32_t*>(data + 0x04) = lrc_dll;
    *reinterpret_cast<uint32_t*>(data + 0x08) = lrc_patch;
    *reinterpret_cast<uint32_t*>(data + 0x0C) = lrc_world;
    *reinterpret_cast<uint32_t*>(data + 0x10) = net_key;
    *reinterpret_cast<uint32_t*>(data + 0x14) = session_id ^ 0xDEADBEEFu;
    memcpy(data + 0x18, g_sha1_uuid, 20);

    // UUID CRC32 is computed BEFORE XORing the 5 UUID dwords with net_key.
    *reinterpret_cast<uint32_t*>(data + 0x2C) = CalcCrc32(data + 0x18, 20) ^ net_key;
    for (int i = 0; i < 5; i++) {
        *reinterpret_cast<uint32_t*>(data + 0x18 + i * 4) ^= net_key;
    }

    uint32_t uoth = *reinterpret_cast<uint32_t*>(data + 0x40);
    uint32_t gamemode = (uoth & 0x00FF0000u) >> 16;

    if (gamemode == 4) { // GAMEMODE_SANDBOX
        MainWindow* wnd = GetMainWindow();
        if (wnd != nullptr) {
            wnd->hat_settings.deathmatch = 0;
        }
        tangar_cfg::z_softcore = 2;
    } else if (gamemode == 2) { // GAMEMODE_SOFTCORE
        MainWindow* wnd = GetMainWindow();
        if (wnd != nullptr) {
            wnd->hat_settings.deathmatch = 0;
        }
        tangar_cfg::z_softcore = 1;
    } else {
        tangar_cfg::z_softcore = 0;
    }
}

} // namespace

void EnsureFileHashes() {
    if (g_hashes_initialized) {
        return;
    }
    g_hashes_initialized = true;

    std::string exe_path = FsGetExePath();
    if (!exe_path.empty()) {
        sha1::CalcFile(exe_path.c_str(), g_sha1_exe);
    } else {
        memset(g_sha1_exe, 0, sizeof(g_sha1_exe));
    }

    // We don't have `a2mgr.dll`.
    for (size_t i = 0; i < sizeof(g_sha1_dll); i++) {
        g_sha1_dll[i] = 0;
    }
    sha1::CalcFile("patch.res", g_sha1_patch_res);
    sha1::CalcFile("world.res", g_sha1_world_res);

#ifdef _WIN32
    char tmp_uid[64] = {};
    HANDLE vol_handle = FindFirstVolumeA(tmp_uid, sizeof(tmp_uid));
    if (vol_handle != INVALID_HANDLE_VALUE && vol_handle != nullptr) {
        sha1::Calc(tmp_uid, strlen(tmp_uid), g_sha1_uuid);
        FindVolumeClose(vol_handle);
    } else {
        memset(g_sha1_uuid, 0, sizeof(g_sha1_uuid));
    }
#else
    std::string machine_id;
    const char* id_paths[] = { "/etc/machine-id", "/var/lib/dbus/machine-id" };
    for (const char* path : id_paths) {
        FILE* f = fopen(path, "rb");
        if (f != nullptr) {
            char buf[128] = {};
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) {
                buf[--n] = '\0';
            }
            if (n > 0) {
                machine_id.assign(buf, n);
                break;
            }
        }
    }
    if (!machine_id.empty()) {
        sha1::Calc(machine_id.data(), machine_id.size(), g_sha1_uuid);
    } else {
        memset(g_sha1_uuid, 0, sizeof(g_sha1_uuid));
    }
#endif
}

// client: 50e48b (NETPROTO_createAuthorizationPacket)
void BuildAuthorizationPacket(PacketJoin* pkt, const std::string& login, const std::string& password, uint32_t flags) {
    EnsureFileHashes();

    uint8_t* payload = reinterpret_cast<uint8_t*>(&pkt->player_id);
    memset(payload, 0, 0x46);

    std::string namepwd = login + password;
    strncpy(pkt->name + 0x40, namepwd.c_str(), sizeof(pkt->name) - 0x41);
    pkt->name[sizeof(pkt->name) - 1] = '\0';

    pkt->id = HAT_AUTH;
    pkt->to_player_id = 0;

    uint32_t packed_meta = (static_cast<uint32_t>(IntSize(login)) & 0xFFFFu)
                         | ((flags & 0xFFu) << 16)
                         | (PROTO_VER << 24);
    *reinterpret_cast<uint32_t*>(payload + 0x40) = packed_meta;

    FillCrcMain(payload);
}

namespace {

struct ScreenshotInfo {
    std::string login;
    uint32_t uid;
    int32_t width;
    int32_t height;
    uint16_t* data;
    bool flip;
};

std::atomic<ScreenshotInfo*> g_last_screenshot{nullptr};

void HttpReplyDataCb(const happyhttp::Response* r, void* userdata, const unsigned char* data, int n) {
    (void)r;
    std::string* out = static_cast<std::string*>(userdata);
    if (out != nullptr && n > 0) {
        out->append(reinterpret_cast<const char*>(data), static_cast<size_t>(n));
    }
}

std::string ExtractHatHost() {
    std::string host = tangar_cfg::HatAddress();
    size_t colon = host.find(':');
    if (colon != std::string::npos) {
        host.erase(colon);
    }
    if (host.empty()) {
        host = "hat.rom2.ru";
    }
    return host;
}

void SendScreenshotStatus(SOCKET s, const ScreenshotInfo* si, uint8_t done, const std::string& reply) {
    if (s == tangar_hat::SERR_NOTCREATED) {
        return;
    }
    ByteStream p;
    p.WriteUInt32(0x5C0EE250u);
    p.WriteString(si->login);
    p.WriteUInt32(si->uid);
    p.WriteUInt8(done);
    if (done != 0) {
        p.WriteString(reply);
    }
    tangar_hat::SOCK_SendPacket(s, p, 24);
}

// Ported from a2mgr/network_protocol_ext.cpp:707 (Cl_ScreenshotThread).
void ScreenshotUploadThread(ScreenshotInfo* si) {
    SOCKET s = tangar_hat::SOCK_Connect(ExtractHatHost(), 8000, "0.0.0.0", 0);

    SendScreenshotStatus(s, si, 0, "");

    size_t pixel_count = static_cast<size_t>(si->width) * static_cast<size_t>(si->height);
    uint32_t* ndata = new uint32_t[pixel_count];
    const uint16_t* orp = si->data;

    for (int32_t row = 0; row < si->height; row++) {
        int32_t dst_y = si->flip ? (si->height - 1 - row) : row;
        uint32_t* rowp = ndata + static_cast<size_t>(dst_y) * static_cast<size_t>(si->width);
        for (int32_t x = 0; x < si->width; x++) {
            uint16_t a = *orp++;
            uint32_t r = (a & 0xF800u) >> 11;
            uint32_t g = (a & 0x07E0u) >> 5;
            uint32_t b = (a & 0x001Fu);
            r = r * 255u / 31u;
            g = g * 255u / 63u;
            b = b * 255u / 31u;
            *rowp++ = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
    }

    delete[] si->data;
    si->data = nullptr;

    std::string post_reply;
    unsigned char* png_buf = nullptr;
    size_t png_size = 0;
    unsigned int encode_err = lodepng_encode32(
        &png_buf, &png_size,
        reinterpret_cast<const unsigned char*>(ndata),
        static_cast<unsigned int>(si->width),
        static_cast<unsigned int>(si->height));
    delete[] ndata;

    if (encode_err != 0) {
        SendScreenshotStatus(s, si, 1, post_reply);
        if (s != tangar_hat::SERR_NOTCREATED) {
            tangar_hat::SOCK_Destroy(s);
        }
        if (png_buf != nullptr) {
            free(png_buf);
        }
        delete si;
        return;
    }

    static const char kBoundaryPre[] =
        "------WebKitFormBoundaryePkpFF7tjBAqx29L\r\n"
        "Content-Disposition: form-data; name=\"p\"; filename=\"ps.png\"\r\n"
        "Content-Type: image/png\r\n\r\n";
    static const char kBoundaryPost[] =
        "\r\n------WebKitFormBoundaryePkpFF7tjBAqx29L--\r\n";

    size_t pre_len = sizeof(kBoundaryPre) - 1;
    size_t post_len = sizeof(kBoundaryPost) - 1;
    int post_size = static_cast<int>(pre_len + png_size + post_len);

    char path_buf[512];
    snprintf(path_buf, sizeof(path_buf), "/posts.php?login=%s&uid=%u", si->login.c_str(), si->uid);

    happyhttp::Connection hh_conn("api.allods2.eu", 8080);
    hh_conn.setcallbacks(nullptr, HttpReplyDataCb, nullptr, &post_reply);

    try {
        hh_conn.putrequest("POST", path_buf);
        hh_conn.putheader("Connection", "close");
        hh_conn.putheader("Content-Length", post_size);
        hh_conn.putheader("Content-Type", "multipart/form-data; boundary=----WebKitFormBoundaryePkpFF7tjBAqx29L");
        hh_conn.putheader("Accept", "text/plain");
        hh_conn.endheaders();

        hh_conn.send(reinterpret_cast<const unsigned char*>(kBoundaryPre), static_cast<int>(pre_len));
        hh_conn.send(png_buf, static_cast<int>(png_size));
        hh_conn.send(reinterpret_cast<const unsigned char*>(kBoundaryPost), static_cast<int>(post_len));

        while (hh_conn.outstanding()) {
            hh_conn.pump();
        }
    } catch (...) {
        post_reply.clear();
    }

    if (png_buf != nullptr) {
        free(png_buf);
    }

    SendScreenshotStatus(s, si, 1, post_reply);
    if (s != tangar_hat::SERR_NOTCREATED) {
        tangar_hat::SOCK_Destroy(s);
    }
    delete si;
}

} // namespace

// Ported from a2mgr/network_protocol_ext.cpp:853 (ProcLastSI / imp_MakeScreenshotNet @ 457ff4).
void ProcLastScreenshot() {
    ScreenshotInfo* si = g_last_screenshot.exchange(nullptr);
    if (si == nullptr) {
        return;
    }

    std::vector<uint8_t> gpu_rgba;
    if (GfxCaptureFrameRGBA(si->width, si->height, gpu_rgba)) {
        // GPU frame is top-down RGBA8; convert to RGB565 for the upload thread.
        uint16_t* dst = si->data;
        const uint8_t* px = gpu_rgba.data();
        const size_t count = static_cast<size_t>(si->width) * static_cast<size_t>(si->height);
        for (size_t i = 0; i < count; i++, px += 4) {
            dst[i] = static_cast<uint16_t>(((px[0] & 0xF8u) << 8) |
                                           ((px[1] & 0xFCu) << 3) |
                                           ((px[2] & 0xF8u) >> 3));
        }
    } else if (g_selDrawBitmap.lpSurface != nullptr) {
        uint8_t* dst = reinterpret_cast<uint8_t*>(si->data);
        const uint8_t* src_base = static_cast<const uint8_t*>(g_selDrawBitmap.lpSurface);
        int32_t src_pitch = g_selDrawBitmap.lPitch;
        size_t row_bytes = static_cast<size_t>(si->width) * 2;

        for (int32_t y = 0; y < si->height; y++) {
            memcpy(dst + static_cast<size_t>(y) * row_bytes, src_base + y * src_pitch, row_bytes);
        }
    }

    try {
        std::thread(ScreenshotUploadThread, si).detach();
    } catch (const std::system_error&) {
        delete[] si->data;
        delete si;
    }
}

void FreePendingScreenshot() {
    ScreenshotInfo* si = g_last_screenshot.exchange(nullptr);
    if (si != nullptr) {
        delete[] si->data;
        delete si;
    }
}

// Ported from a2mgr/network_protocol_ext.cpp:825 (Cl_ProcessServerPacket).
bool ProcessServerPacket(ByteStream& pack) {
    uint8_t type = pack.ReadUInt8();
    if (type == 0x01) { // screenshot
        std::string login = pack.ReadString();
        uint32_t uid = pack.ReadUInt32();

        int32_t width = g_ScreenSize.right - g_ScreenSize.left;
        int32_t height = g_ScreenSize.bottom - g_ScreenSize.top;
        if (width <= 0 || height <= 0) {
            return true;
        }

        ScreenshotInfo* si = new ScreenshotInfo();
        si->login = login;
        si->uid = uid;
        si->width = width;
        si->height = height;
        si->data = new uint16_t[static_cast<size_t>(width) * static_cast<size_t>(height)];
        si->flip = false;

        ScreenshotInfo* prev = g_last_screenshot.exchange(si);
        if (prev != nullptr) {
            delete[] prev->data;
            delete prev;
        }

        MainWindow* main_wnd = GetMainWindow();
        if (main_wnd != nullptr && main_wnd->IsIconic()) {
            ProcLastScreenshot();
        }
        return true;
    }
    return false;
}

// Ported from a2mgr/network_protocol.cpp:225 (recv_).
int RecvClientFramed(SOCKET s, char* buf, int len, int flags) {
    (void)flags;

    static SOCKET recv_last_socket = INVALID_SOCKET;
    static bool recv_last_incomplete = false;
    static int32_t recv_last_remaining = -1;

    if (s != recv_last_socket) {
        recv_last_socket = s;
        recv_last_incomplete = false;
        recv_last_remaining = -1;
    }

    if (recv_last_incomplete) {
        int32_t to_read = recv_last_remaining < len ? recv_last_remaining : len;
        int r_ = recv(s, buf, to_read, 0);
        if (r_ > 0) {
            if (r_ == recv_last_remaining) {
                recv_last_incomplete = false;
                recv_last_remaining = -1;
            } else {
                recv_last_remaining -= r_;
            }
        }
        return r_;
    }

    int r = recv(s, buf, 4, 0);
    if (r != 4) {
        return -1;
    }
    if (*reinterpret_cast<int32_t*>(buf) == 0) {
        return 0;
    }

    if (!hat_wire::RecvExact(s, reinterpret_cast<uint8_t*>(buf + 4), 4)) {
        return -1;
    }

    int32_t pkt_size = *reinterpret_cast<int32_t*>(buf);
    uint32_t pkt_flags = *reinterpret_cast<uint32_t*>(buf + 4);

    if ((pkt_flags & 0x80100000u) == 0x80100000u) {
        if (pkt_size < 0 || pkt_size > 0x100000) {
            return -1;
        }

        std::vector<uint8_t> rd(static_cast<size_t>(pkt_size));
        if (pkt_size > 0 && !hat_wire::RecvExact(s, rd.data(), pkt_size)) {
            return -1;
        }

        ByteStream pack;
        pack.Reset();
        for (int32_t i = 0; i < pkt_size; i++) {
            pack.WriteUInt8(rd[static_cast<size_t>(i)]);
        }
        pack.Seek(0);

        netlog::hex("SRV->C", rd.empty() ? nullptr : rd.data(), (size_t)pkt_size, "EXT id=0x%02X",
                    pkt_size > 0 ? rd[0] : 0);

        if (!ProcessServerPacket(pack)) {
            return -1;
        }

        // Synthesize an encrypted 5-byte SERVER_TICK (0x64) frame so
        // CLlDriver::RecvThreadTcp sees a valid non-empty game packet.
        *reinterpret_cast<uint32_t*>(buf) = 5;
        *reinterpret_cast<uint32_t*>(buf + 4) = 0x01000000u;
        *reinterpret_cast<uint8_t*>(buf + 8) = SERVER_TICK;
        *reinterpret_cast<uint32_t*>(buf + 9) = 1;
        tangar_hat::PACKET_XorByKey(reinterpret_cast<uint8_t*>(buf + 8), 5, PROTO_VER);
        return 8 + 5;
    }

    if (pkt_size < 0 || pkt_size + 8 > len) {
        return -1;
    }

    r = recv(s, buf + 8, pkt_size, 0);
    if (r == SOCKET_ERROR && A2LastSocketError() == kA2ErrWouldBlock) {
        recv_last_incomplete = true;
        recv_last_remaining = pkt_size;
        return 8;
    }
    if (r <= 0) {
        return -1;
    }
    if (r != pkt_size) {
        recv_last_incomplete = true;
        recv_last_remaining = pkt_size - r;
    }
    return r + 8;
}

} // namespace tangar_client
