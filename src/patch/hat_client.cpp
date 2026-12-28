// Tangar client-side v20 HAT authorization & extended-packet wire framing,
// ported from a2mgr/network_protocol.cpp, a2mgr/CRC_32.cpp,
// a2mgr/lib/sha1.cpp, and a2mgr/a2mgr.cpp.

#include "hat_client.h"
#include "../director.h"

#include "netlog.h"

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <direct.h>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <windows.h>
#ifdef A2TANGAR_HAT
#include <wininet.h>
#endif

#include "../core/sync_event.h"

#include "client_config.h"
#include "config_new.h"
#include "tangar_log.h"
#include "../cli.h"
#include "../game_app.h"
#include "../gfx.h"
#include "../gfx_render_pipeline.h"
#include "../lib/happyhttp.h"
#include "../lib/lodepng.h"
#include "../main_window.h"
#include "../mouse.h"
#include "../net.h"
#include "../packet.h"
#include "../vis_core.h"
#include "core/time_util.h"

namespace tangar_client {

namespace {

// ------------------------------------------------------------------- SHA-1
// FIPS-180-1 SHA-1 (ported from a2mgr/lib/sha1.cpp)

struct Sha1Context {
    uint32_t total[2];
    uint32_t state[5];
    uint8_t buffer[64];
};

uint32_t ReadBe32(const uint8_t* b, size_t i) {
    return (static_cast<uint32_t>(b[i]) << 24)
         | (static_cast<uint32_t>(b[i + 1]) << 16)
         | (static_cast<uint32_t>(b[i + 2]) << 8)
         | (static_cast<uint32_t>(b[i + 3]));
}

void WriteBe32(uint32_t n, uint8_t* b, size_t i) {
    b[i]     = static_cast<uint8_t>(n >> 24);
    b[i + 1] = static_cast<uint8_t>(n >> 16);
    b[i + 2] = static_cast<uint8_t>(n >> 8);
    b[i + 3] = static_cast<uint8_t>(n);
}

uint32_t Rol32(uint32_t x, int n) {
    return (x << n) | (x >> (32 - n));
}

void Sha1Starts(Sha1Context* ctx) {
    ctx->total[0] = 0;
    ctx->total[1] = 0;
    ctx->state[0] = 0x67452301u;
    ctx->state[1] = 0xEFCDAB89u;
    ctx->state[2] = 0x98BADCFEu;
    ctx->state[3] = 0x10325476u;
    ctx->state[4] = 0xC3D2E1F0u;
}

void Sha1Process(Sha1Context* ctx, const uint8_t data[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = ReadBe32(data, static_cast<size_t>(i) * 4);
    }
    for (int i = 16; i < 80; i++) {
        w[i] = Rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }

    uint32_t a = ctx->state[0];
    uint32_t b = ctx->state[1];
    uint32_t c = ctx->state[2];
    uint32_t d = ctx->state[3];
    uint32_t e = ctx->state[4];

    for (int i = 0; i < 80; i++) {
        uint32_t f = 0;
        uint32_t k = 0;
        if (i < 20) {
            f = d ^ (b & (c ^ d));
            k = 0x5A827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (b & c) | (d & (b | c));
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        uint32_t temp = Rol32(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = Rol32(b, 30);
        b = a;
        a = temp;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
}

void Sha1Update(Sha1Context* ctx, const uint8_t* input, size_t ilen) {
    if (ilen == 0) {
        return;
    }

    uint32_t left = ctx->total[0] & 0x3Fu;
    size_t fill = 64 - left;

    ctx->total[0] += static_cast<uint32_t>(ilen);
    if (ctx->total[0] < static_cast<uint32_t>(ilen)) {
        ctx->total[1]++;
    }

    if (left != 0 && ilen >= fill) {
        memcpy(ctx->buffer + left, input, fill);
        Sha1Process(ctx, ctx->buffer);
        input += fill;
        ilen -= fill;
        left = 0;
    }

    while (ilen >= 64) {
        Sha1Process(ctx, input);
        input += 64;
        ilen -= 64;
    }

    if (ilen > 0) {
        memcpy(ctx->buffer + left, input, ilen);
    }
}

void Sha1Finish(Sha1Context* ctx, uint8_t output[20]) {
    static const uint8_t padding[64] = { 0x80 };
    uint32_t high = (ctx->total[0] >> 29) | (ctx->total[1] << 3);
    uint32_t low = (ctx->total[0] << 3);

    uint8_t msglen[8];
    WriteBe32(high, msglen, 0);
    WriteBe32(low, msglen, 4);

    uint32_t last = ctx->total[0] & 0x3Fu;
    uint32_t padn = (last < 56) ? (56 - last) : (120 - last);

    Sha1Update(ctx, padding, padn);
    Sha1Update(ctx, msglen, 8);

    for (int i = 0; i < 5; i++) {
        WriteBe32(ctx->state[i], output, static_cast<size_t>(i) * 4);
    }
}

void ComputeSha1(const uint8_t* input, size_t ilen, uint8_t output[20]) {
    Sha1Context ctx;
    Sha1Starts(&ctx);
    Sha1Update(&ctx, input, ilen);
    Sha1Finish(&ctx, output);
    memset(&ctx, 0, sizeof(ctx));
}

bool ComputeSha1File(const char* path, uint8_t output[20]) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") != 0 || f == nullptr) {
        memset(output, 0, 20);
        return false;
    }

    Sha1Context ctx;
    Sha1Starts(&ctx);

    uint8_t buf[4096];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        Sha1Update(&ctx, buf, n);
    }

    bool ok = (ferror(f) == 0);
    fclose(f);

    if (!ok) {
        memset(output, 0, 20);
        return false;
    }

    Sha1Finish(&ctx, output);
    memset(&ctx, 0, sizeof(ctx));
    return true;
}

// ------------------------------------------------------------------ CRC-32
// IEEE 802.3 CRC-32 (ported from a2mgr/CRC_32.cpp)

uint32_t CalcCrc32(const void* data, size_t size) {
    if (data == nullptr || size == 0) {
        return 0;
    }

    static uint32_t table[256];
    static bool table_ready = false;
    if (!table_ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int j = 0; j < 8; j++) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        table_ready = true;
    }

    uint32_t crc = 0xFFFFFFFFu;
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; i++) {
        crc = (crc >> 8) ^ table[(crc & 0xFFu) ^ p[i]];
    }
    return crc ^ 0xFFFFFFFFu;
}

// --------------------------------------------------------- File fingerprints state

bool g_hashes_initialized = false;
uint8_t g_sha1_exe[20] = {};
uint8_t g_sha1_dll[20] = {};
uint8_t g_sha1_patch_res[20] = {};
uint8_t g_sha1_world_res[20] = {};
uint8_t g_sha1_uuid[20] = {};

// Ported from a2mgr/network_protocol.cpp:21 (crcmain).
// `data` points to `reinterpret_cast<uint8_t*>(pkt) + 0x0A`, so `data + 0x40`
// aliases `pkt + 0x4A` (the login-len / gamemode / PROTO_VER dword).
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

bool RecvExact(SOCKET s, uint8_t* dst, int32_t total) {
    int32_t got = 0;
    while (got < total) {
        int r = recv(s, reinterpret_cast<char*>(dst + got), total - got, 0);
        if (r > 0) {
            got += r;
            continue;
        }
        if (r == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
            if (!tangar_hat::SOCK_WaitEvent(s, 1000)) {
                return false;
            }
            continue;
        }
        return false;
    }
    return true;
}

} // namespace

void EnsureFileHashes() {
    if (g_hashes_initialized) {
        return;
    }
    g_hashes_initialized = true;

    char exe_path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe_path, MAX_PATH - 1);

    ComputeSha1File(exe_path, g_sha1_exe);

    // We don't have `a2mgr.dll`.
    for (int i = 0; i < sizeof(g_sha1_dll); i++) {
        g_sha1_dll[i] = 0;
    }
    ComputeSha1File("patch.res", g_sha1_patch_res);
    ComputeSha1File("world.res", g_sha1_world_res);

    char tmp_uid[64] = {};
    HANDLE vol_handle = FindFirstVolumeA(tmp_uid, sizeof(tmp_uid));
    if (vol_handle != INVALID_HANDLE_VALUE && vol_handle != nullptr) {
        ComputeSha1(reinterpret_cast<const uint8_t*>(tmp_uid), strlen(tmp_uid), g_sha1_uuid);
        FindVolumeClose(vol_handle);
    } else {
        memset(g_sha1_uuid, 0, sizeof(g_sha1_uuid));
    }
}

// client: 50e48b (NETPROTO_createAuthorizationPacket)
void BuildAuthorizationPacket(PacketJoin* pkt, const std::string& login, const std::string& password, uint32_t flags) {
    EnsureFileHashes();

    uint8_t* raw = reinterpret_cast<uint8_t*>(pkt);
    memset(raw + 0x0A, 0, 0x46);

    std::string namepwd = login + password;
    strncpy(reinterpret_cast<char*>(raw + 0x50), (namepwd).c_str(), sizeof(pkt->name) - 0x41);
    raw[0x50 + sizeof(pkt->name) - 0x41] = '\0';

    pkt->id = HAT_AUTH;
    pkt->to_player_id = 0;

    uint32_t packed_meta = (static_cast<uint32_t>(IntSize(login)) & 0xFFFFu)
                         | ((flags & 0xFFu) << 16)
                         | (PROTO_VER << 24);
    *reinterpret_cast<uint32_t*>(raw + 0x4A) = packed_meta;

    FillCrcMain(raw + 0x0A);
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
    tangar_hat::Packet p;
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
    } catch (const happyhttp::Wobbly&) {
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

// Ported from a2mgr/network_protocol_ext.cpp:825 (Cl_ProcessServerPacket).
bool ProcessServerPacket(tangar_hat::Packet& pack) {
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
        if (main_wnd != nullptr && main_wnd->GetSafeHwnd() != nullptr && IsIconic(main_wnd->GetSafeHwnd())) {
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

    if (!RecvExact(s, reinterpret_cast<uint8_t*>(buf + 4), 4)) {
        return -1;
    }

    int32_t pkt_size = *reinterpret_cast<int32_t*>(buf);
    uint32_t pkt_flags = *reinterpret_cast<uint32_t*>(buf + 4);

    if ((pkt_flags & 0x80100000u) == 0x80100000u) {
        if (pkt_size < 0 || pkt_size > 0x100000) {
            return -1;
        }

        std::vector<uint8_t> rd(static_cast<size_t>(pkt_size));
        if (pkt_size > 0 && !RecvExact(s, rd.data(), pkt_size)) {
            return -1;
        }

        tangar_hat::Packet pack;
        pack.Reset();
        for (int32_t i = 0; i < pkt_size; i++) {
            pack.WriteUInt8(rd[static_cast<size_t>(i)]);
        }
        pack.Seek(0);

        netlog::hex("SRV->C", &rd[0], (size_t)pkt_size, "EXT id=0x%02X",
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
    if (r == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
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

#ifdef A2TANGAR_HAT

// ------------------------------------------------------------------- GitHub Auto-Updater
// Syncs allods2.exe and data/* against https://github.com/igroglaz/a2 over HTTPS (WinINet).
// Downloads are staged into data/.update_stage/ across a parallel connection pool; in-use
// files (allods2.exe, streaming music opened with FILE_SHARE_DELETE) are displaced into
// data/.update_old/ and cleaned up on startup.

#ifndef INTERNET_OPTION_HTTP_DECODING
#define INTERNET_OPTION_HTTP_DECODING 65
#endif

namespace {

constexpr const char* kGitHubApiHost = "api.github.com";
constexpr const char* kGitHubRawHost = "raw.githubusercontent.com";
constexpr const char* kGitHubOwnerRepo = "igroglaz/a2";
constexpr const char* kGitHubBranch = "main";
constexpr const char* kUpdaterCachePath = "data/.autoupdate";
constexpr const char* kUpdaterStageDir = "data/.update_stage";
constexpr const char* kUpdaterOldDir = "data/.update_old";
constexpr const char* kUpdaterUserAgent = "Allods2-Tangar-Updater/1.0";
constexpr size_t kDownloadPoolSize = 8;

struct UpdaterProgress {
    double dltotal = 0.0;
    double dlnow = 0.0;
    uint32_t last_ticks = 0;
    uint32_t speed = 0;
    uint64_t window_bytes = 0;
    std::string speed_string = "N/A";
    std::string filename;
    int32_t ftotal = 0;
    int32_t fnow = 0;
};

struct RemoteTreeEntry {
    std::string path;
    std::string sha;
    int64_t size = -1;
};

struct CachedFileEntry {
    uint64_t size = 0;
    uint64_t mtime = 0;
    std::string sha;
};

struct UpdateCache {
    std::string commit_sha;
    std::unordered_map<std::string, CachedFileEntry> files;
};

std::mutex g_updater_mutex;
UpdaterProgress g_updater_progress;
std::vector<std::string> g_updater_completed_files;
std::atomic<bool> g_updater_abort{false};
std::atomic<uint32_t> g_displaced_seq{0};

const char* GetUpdaterPatchLine(int32_t idx, const char* fallback) {
    if (txt_patch.GetCount() > idx) {
        const char* line = txt_patch.GetLine(idx);
        if (line != nullptr && line[0] != '\0') {
            return line;
        }
    }
    return fallback;
}

std::string FormatSpeed(uint64_t bytes_per_sec) {
    if (bytes_per_sec == 0) {
        return "N/A";
    }
    char buf[64];
    if (bytes_per_sec > 1048576ull) {
        snprintf(buf, sizeof(buf), "%.2f MB/s", static_cast<double>(bytes_per_sec) / 1048576.0);
    } else if (bytes_per_sec > 1024ull) {
        snprintf(buf, sizeof(buf), "%.2f KB/s", static_cast<double>(bytes_per_sec) / 1024.0);
    } else {
        snprintf(buf, sizeof(buf), "%llu B/s", static_cast<unsigned long long>(bytes_per_sec));
    }
    return buf;
}

bool NormalizeSha40(const std::string& in, std::string* out) {
    if (in.size() != 40) {
        return false;
    }
    std::string res;
    res.resize(40);
    for (size_t i = 0; i < 40; i++) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        if (c >= '0' && c <= '9') {
            res[i] = static_cast<char>(c);
        } else if (c >= 'a' && c <= 'f') {
            res[i] = static_cast<char>(c);
        } else if (c >= 'A' && c <= 'F') {
            res[i] = static_cast<char>(c - 'A' + 'a');
        } else {
            return false;
        }
    }
    *out = std::move(res);
    return true;
}

std::string DigestToHex(const uint8_t digest[20]) {
    static const char kHex[] = "0123456789abcdef";
    std::string out(40, '0');
    for (size_t i = 0; i < 20; i++) {
        out[i * 2] = kHex[(digest[i] >> 4) & 0x0Fu];
        out[i * 2 + 1] = kHex[digest[i] & 0x0Fu];
    }
    return out;
}

// Computes Git's blob object SHA-1: SHA1("blob <filesize>\0" + raw_bytes).
bool ComputeGitBlobSha1File(const char* path, std::string* out_hex) {
    HANDLE hf = CreateFileA(
        path,
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER file_size_li = {};
    if (!GetFileSizeEx(hf, &file_size_li) || file_size_li.QuadPart < 0) {
        CloseHandle(hf);
        return false;
    }
    uint64_t file_size = static_cast<uint64_t>(file_size_li.QuadPart);

    Sha1Context ctx;
    Sha1Starts(&ctx);

    char hdr[64];
    int hdr_len = snprintf(hdr, sizeof(hdr), "blob %llu", static_cast<unsigned long long>(file_size));
    if (hdr_len <= 0 || static_cast<size_t>(hdr_len) >= sizeof(hdr)) {
        CloseHandle(hf);
        return false;
    }
    Sha1Update(&ctx, reinterpret_cast<const uint8_t*>(hdr), static_cast<size_t>(hdr_len) + 1);

    std::vector<uint8_t> buf(65536);
    uint64_t total_read = 0;
    bool ok = true;
    while (total_read < file_size) {
        DWORD to_read = static_cast<DWORD>(
            (file_size - total_read) < buf.size() ? (file_size - total_read) : buf.size());
        DWORD got = 0;
        if (!ReadFile(hf, buf.data(), to_read, &got, nullptr) || got == 0) {
            ok = false;
            break;
        }
        Sha1Update(&ctx, buf.data(), got);
        total_read += got;
    }
    CloseHandle(hf);

    if (!ok || total_read != file_size) {
        return false;
    }

    uint8_t digest[20] = {};
    Sha1Finish(&ctx, digest);
    *out_hex = DigestToHex(digest);
    return true;
}

bool GetFileStat(const char* path, uint64_t* size_out, uint64_t* mtime_out) {
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
        return false;
    }
    if ((fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return false;
    }
    *size_out = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
    *mtime_out = (static_cast<uint64_t>(fad.ftLastWriteTime.dwHighDateTime) << 32)
               | fad.ftLastWriteTime.dwLowDateTime;
    return true;
}

bool IsExistingDirectory(const std::string& path) {
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool EnsureDirectoryRecursive(const std::string& raw_dir) {
    if (raw_dir.empty() || IsExistingDirectory(raw_dir)) {
        return true;
    }
    std::string norm = raw_dir;
    for (size_t i = 0; i < norm.size(); i++) {
        if (norm[i] == '\\') {
            norm[i] = '/';
        }
    }

    std::string cur;
    size_t pos = 0;
    while (pos < norm.size()) {
        size_t slash = norm.find('/', pos);
        std::string seg = (slash == std::string::npos) ? norm.substr(pos) : norm.substr(pos, slash - pos);
        pos = (slash == std::string::npos) ? norm.size() : slash + 1;
        if (seg.empty()) {
            continue;
        }
        if (!cur.empty()) {
            cur += "/";
        }
        cur += seg;
        if (!IsExistingDirectory(cur)) {
            if (!CreateDirectoryA(cur.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
                return false;
            }
        }
    }
    return true;
}

std::string ParentDirOf(const std::string& path) {
    size_t sep = path.find_last_of("/\\");
    if (sep == std::string::npos) {
        return "";
    }
    return path.substr(0, sep);
}

void ClearReadOnlyAttribute(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY) != 0) {
        SetFileAttributesA(path, attr & ~FILE_ATTRIBUTE_READONLY);
    }
}

bool ForceDeleteFile(const char* path) {
    ClearReadOnlyAttribute(path);
    if (DeleteFileA(path)) {
        return true;
    }
    DWORD err = GetLastError();
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND;
}

void RemoveDirectoryRecursive(const std::string& dir_path) {
    if (!IsExistingDirectory(dir_path)) {
        return;
    }
    std::string pattern = dir_path + "/*";
    WIN32_FIND_DATAA ffd = {};
    HANDLE hfind = FindFirstFileA(pattern.c_str(), &ffd);
    if (hfind != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(ffd.cFileName, ".") == 0 || strcmp(ffd.cFileName, "..") == 0) {
                continue;
            }
            std::string child = dir_path + "/" + ffd.cFileName;
            if ((ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                RemoveDirectoryRecursive(child);
            } else {
                ForceDeleteFile(child.c_str());
            }
        } while (FindNextFileA(hfind, &ffd));
        FindClose(hfind);
    }
    RemoveDirectoryA(dir_path.c_str());
}

void PruneEmptyDataDirs(const std::string& file_path) {
    std::string dir = ParentDirOf(file_path);
    while (dir.size() > 4 && dir.compare(0, 5, "data/") == 0) {
        if (!RemoveDirectoryA(dir.c_str())) {
            break;
        }
        dir = ParentDirOf(dir);
    }
}

bool IsSafeRepoPath(const std::string& path) {
    if (path.empty() || path.size() >= 220) {
        return false;
    }
    if (path.front() == '/' || path.back() == '/') {
        return false;
    }
    for (char ch : path) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c < 0x20u || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            return false;
        }
    }

    size_t pos = 0;
    while (pos < path.size()) {
        size_t slash = path.find('/', pos);
        std::string seg = (slash == std::string::npos) ? path.substr(pos) : path.substr(pos, slash - pos);
        if (seg.empty() || seg == "." || seg == ".." || seg.back() == '.' || seg.back() == ' ') {
            return false;
        }
        pos = (slash == std::string::npos) ? path.size() : slash + 1;
    }
    return true;
}

bool IsInternalUpdaterPath(const std::string& path) {
    return _strnicmp(path.c_str(), "data/.autoupdate", 16) == 0
        || _strnicmp(path.c_str(), "data/.update_stage", 18) == 0
        || _strnicmp(path.c_str(), "data/.update_old", 16) == 0;
}

bool IsManagedRepoPath(const std::string& path) {
    if (!IsSafeRepoPath(path)) {
        return false;
    }
    if (_stricmp(path.c_str(), "allods2.cfg") == 0) {
        return true;
    }
    if (path == "allods2.exe") {
        return true;
    }
    if (path.compare(0, 5, "data/") == 0 && !IsInternalUpdaterPath(path)) {
        return true;
    }
    return false;
}

bool HasExistingUserConfig() {
    return GetFileAttributesA("allods2.cfg") != INVALID_FILE_ATTRIBUTES;
}

std::string PercentEncodeRepoPath(const std::string& path) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(path.size() + 16);
    for (char ch : path) {
        unsigned char c = static_cast<unsigned char>(ch);
        bool unreserved = (c >= 'A' && c <= 'Z')
                       || (c >= 'a' && c <= 'z')
                       || (c >= '0' && c <= '9')
                       || ch == '-' || ch == '.' || ch == '_' || ch == '~' || ch == '/';
        if (unreserved) {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0Fu]);
            out.push_back(kHex[c & 0x0Fu]);
        }
    }
    return out;
}

bool ReadWholeFileBinary(const char* path, std::string* out) {
    FILE* fp = nullptr;
    if (fopen_s(&fp, path, "rb") != 0 || fp == nullptr) {
        return false;
    }
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len < 0 || len > 32 * 1024 * 1024) {
        fclose(fp);
        return false;
    }
    out->resize(static_cast<size_t>(len));
    size_t got = len > 0 ? fread(&(*out)[0], 1, static_cast<size_t>(len), fp) : 0;
    fclose(fp);
    out->resize(got);
    return true;
}

bool WriteAtomicStateFile(const char* dst_path, const std::string& content) {
    std::string dir = ParentDirOf(dst_path);
    if (!dir.empty() && !EnsureDirectoryRecursive(dir)) {
        return false;
    }
    std::string tmp_path = std::string(dst_path) + ".tmp";
    FILE* fp = nullptr;
    if (fopen_s(&fp, tmp_path.c_str(), "wb") != 0 || fp == nullptr) {
        return false;
    }
    bool ok = content.empty() || (fwrite(content.data(), 1, content.size(), fp) == content.size());
    fflush(fp);
    fclose(fp);
    if (!ok) {
        DeleteFileA(tmp_path.c_str());
        return false;
    }
    ClearReadOnlyAttribute(dst_path);
    if (!MoveFileExA(tmp_path.c_str(), dst_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileA(tmp_path.c_str());
        return false;
    }
    return true;
}

void LoadUpdateCache(UpdateCache* cache) {
    cache->commit_sha.clear();
    cache->files.clear();

    std::string text;
    if (!ReadWholeFileBinary(kUpdaterCachePath, &text)) {
        return;
    }

    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::string::npos) ? text.size() : nl + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (line.compare(0, 7, "commit ") == 0) {
            std::string sha;
            if (NormalizeSha40(line.substr(7), &sha)) {
                cache->commit_sha = sha;
            }
            continue;
        }

        const char* p = line.c_str();
        char* end1 = nullptr;
        unsigned long long sz = _strtoui64(p, &end1, 10);
        if (end1 == p || *end1 != ' ') {
            continue;
        }
        const char* p2 = end1 + 1;
        char* end2 = nullptr;
        unsigned long long mt = _strtoui64(p2, &end2, 10);
        if (end2 == p2 || *end2 != ' ') {
            continue;
        }
        size_t sha_off = static_cast<size_t>(end2 - p) + 1;
        if (sha_off + 41 > line.size() || line[sha_off + 40] != ' ') {
            continue;
        }
        std::string sha;
        if (!NormalizeSha40(line.substr(sha_off, 40), &sha)) {
            continue;
        }
        std::string fpath = line.substr(sha_off + 41);
        if (!IsManagedRepoPath(fpath) || _stricmp(fpath.c_str(), "allods2.cfg") == 0) {
            continue;
        }

        CachedFileEntry entry;
        entry.size = static_cast<uint64_t>(sz);
        entry.mtime = static_cast<uint64_t>(mt);
        entry.sha = std::move(sha);
        cache->files[std::move(fpath)] = std::move(entry);
    }
}

void SaveUpdateCache(const UpdateCache& cache) {
    std::string out;
    out.reserve(cache.files.size() * 96 + 64);
    if (!cache.commit_sha.empty()) {
        out += "commit ";
        out += cache.commit_sha;
        out += "\n";
    }
    for (const auto& kv : cache.files) {
        char num_buf[64];
        snprintf(
            num_buf,
            sizeof(num_buf),
            "%llu %llu ",
            static_cast<unsigned long long>(kv.second.size),
            static_cast<unsigned long long>(kv.second.mtime));
        out += num_buf;
        out += kv.second.sha;
        out += ' ';
        out += kv.first;
        out += '\n';
    }
    WriteAtomicStateFile(kUpdaterCachePath, out);
}

// ------------------------------------------------------------ Generic In-Use File Installer

// Installs a verified staged file at `stage_path` onto `dst_path`, handling any
// in-use target file generically:
//   1. Direct atomic MoveFileExA replacement (normal unlocked files).
//   2. Displace `dst_path` into data/.update_old/ (or <dst>.old) then move `stage_path`
//      into place — works automatically for both the running .exe/.dll and open data/*
//      files (opened with FILE_SHARE_DELETE in Resources::GetFatInfo).
bool InstallStagedFile(const std::string& stage_path, const std::string& dst_path) {
    std::string dst_dir = ParentDirOf(dst_path);
    if (!dst_dir.empty() && !EnsureDirectoryRecursive(dst_dir)) {
        return false;
    }

    ClearReadOnlyAttribute(dst_path.c_str());
    if (MoveFileExA(stage_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        return true;
    }

    EnsureDirectoryRecursive(kUpdaterOldDir);
    char old_name[64];
    snprintf(
        old_name,
        sizeof(old_name),
        "%s/displaced_%lu_%u.old",
        kUpdaterOldDir,
        static_cast<unsigned long>(GetCurrentProcessId()),
        static_cast<unsigned int>(++g_displaced_seq));
    std::string displaced_path = old_name;

    ForceDeleteFile(displaced_path.c_str());
    bool displaced = (MoveFileExA(dst_path.c_str(), displaced_path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE);
    if (!displaced && GetLastError() == ERROR_NOT_SAME_DEVICE) {
        displaced_path = dst_path + ".old";
        ForceDeleteFile(displaced_path.c_str());
        displaced = (MoveFileExA(dst_path.c_str(), displaced_path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE);
    }

    if (displaced) {
        if (MoveFileExA(stage_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            // Try immediate cleanup; if still held open, CleanupOldUpdateFiles() removes it on startup.
            ForceDeleteFile(displaced_path.c_str());
            return true;
        }
        // Roll back displacement so the live file never goes missing.
        MoveFileExA(displaced_path.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }

    return false;
}

void SpawnRestartAndExit(const char* exe_path) {
    std::string newcmd = GetCommandLineA();
    if (!g_Cli.has_delay) {
        newcmd += " -delay 4000";
    }
    std::vector<char> cmd_buf(newcmd.begin(), newcmd.end());
    cmd_buf.push_back('\0');

    STARTUPINFOA si = {};
    PROCESS_INFORMATION pi = {};
    si.cb = sizeof(si);

    if (CreateProcessA(
            exe_path,
            cmd_buf.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_DEFAULT_ERROR_MODE,
            nullptr,
            nullptr,
            &si,
            &pi)) {
        if (pi.hThread != nullptr) {
            CloseHandle(pi.hThread);
        }
        if (pi.hProcess != nullptr) {
            CloseHandle(pi.hProcess);
        }
        g_Director->config.ExitingCleanly = true;
        TerminateProcess(GetCurrentProcess(), 0);
        ExitProcess(0);
    }
}

bool IsDataBootstrapped() {
    if (!IsExistingDirectory("data")) {
        return false;
    }
    return IsExistingDirectory("data/main")
        || IsExistingDirectory("data/world")
        || IsExistingDirectory("data/graphics");
}

// ------------------------------------------------------------ Minimal RFC 8259 JSON Cursor

struct JsonCursor {
    const char* s = nullptr;
    size_t len = 0;
    size_t pos = 0;

    void SkipWs() {
        while (pos < len) {
            char c = s[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                pos++;
            } else {
                break;
            }
        }
    }

    bool Consume(char expected) {
        SkipWs();
        if (pos < len && s[pos] == expected) {
            pos++;
            return true;
        }
        return false;
    }

    static bool ParseHex4(const char* p, uint32_t* out) {
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) {
            unsigned char c = static_cast<unsigned char>(p[i]);
            v <<= 4;
            if (c >= '0' && c <= '9') {
                v |= (c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= (c - 'a' + 10u);
            } else if (c >= 'A' && c <= 'F') {
                v |= (c - 'A' + 10u);
            } else {
                return false;
            }
        }
        *out = v;
        return true;
    }

    static void AppendUtf8(uint32_t cp, std::string* out) {
        if (cp <= 0x7Fu) {
            out->push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out->push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out->push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out->push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out->push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out->push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0x10FFFFu) {
            out->push_back(static_cast<char>(0xF0u | (cp >> 18)));
            out->push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out->push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out->push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    bool ParseString(std::string* out) {
        SkipWs();
        if (pos >= len || s[pos] != '"') {
            return false;
        }
        pos++;
        out->clear();
        while (pos < len) {
            char c = s[pos++];
            if (c == '"') {
                return true;
            }
            if (c == '\\') {
                if (pos >= len) {
                    return false;
                }
                char esc = s[pos++];
                switch (esc) {
                case '"': out->push_back('"'); break;
                case '\\': out->push_back('\\'); break;
                case '/': out->push_back('/'); break;
                case 'b': out->push_back('\b'); break;
                case 'f': out->push_back('\f'); break;
                case 'n': out->push_back('\n'); break;
                case 'r': out->push_back('\r'); break;
                case 't': out->push_back('\t'); break;
                case 'u': {
                    if (pos + 4 > len) {
                        return false;
                    }
                    uint32_t cp = 0;
                    if (!ParseHex4(s + pos, &cp)) {
                        return false;
                    }
                    pos += 4;
                    if (cp >= 0xD800u && cp <= 0xDBFFu && pos + 6 <= len && s[pos] == '\\' && s[pos + 1] == 'u') {
                        uint32_t low = 0;
                        if (ParseHex4(s + pos + 2, &low) && low >= 0xDC00u && low <= 0xDFFFu) {
                            pos += 6;
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        }
                    }
                    AppendUtf8(cp, out);
                    break;
                }
                default:
                    return false;
                }
            } else {
                out->push_back(c);
            }
        }
        return false;
    }

    bool ParseInt64(int64_t* out) {
        SkipWs();
        if (pos >= len) {
            return false;
        }
        const char* start = s + pos;
        char* end = nullptr;
        long long val = _strtoi64(start, &end, 10);
        if (end == start) {
            return false;
        }
        pos = static_cast<size_t>(end - s);
        *out = static_cast<int64_t>(val);
        return true;
    }

    bool ParseBool(bool* out) {
        SkipWs();
        if (pos + 4 <= len && memcmp(s + pos, "true", 4) == 0) {
            pos += 4;
            *out = true;
            return true;
        }
        if (pos + 5 <= len && memcmp(s + pos, "false", 5) == 0) {
            pos += 5;
            *out = false;
            return true;
        }
        return false;
    }

    bool SkipValue(int depth = 0) {
        if (depth > 64) {
            return false;
        }
        SkipWs();
        if (pos >= len) {
            return false;
        }
        char c = s[pos];
        if (c == '"') {
            std::string dummy;
            return ParseString(&dummy);
        }
        if (c == '{') {
            pos++;
            if (Consume('}')) {
                return true;
            }
            while (true) {
                std::string k;
                if (!ParseString(&k) || !Consume(':') || !SkipValue(depth + 1)) {
                    return false;
                }
                if (Consume('}')) {
                    return true;
                }
                if (!Consume(',')) {
                    return false;
                }
            }
        }
        if (c == '[') {
            pos++;
            if (Consume(']')) {
                return true;
            }
            while (true) {
                if (!SkipValue(depth + 1)) {
                    return false;
                }
                if (Consume(']')) {
                    return true;
                }
                if (!Consume(',')) {
                    return false;
                }
            }
        }
        if (pos + 4 <= len && (memcmp(s + pos, "true", 4) == 0 || memcmp(s + pos, "null", 4) == 0)) {
            pos += 4;
            return true;
        }
        if (pos + 5 <= len && memcmp(s + pos, "false", 5) == 0) {
            pos += 5;
            return true;
        }
        size_t start = pos;
        if (s[pos] == '-') {
            pos++;
        }
        while (pos < len) {
            char nc = s[pos];
            if ((nc >= '0' && nc <= '9') || nc == '.' || nc == 'e' || nc == 'E' || nc == '+' || nc == '-') {
                pos++;
            } else {
                break;
            }
        }
        return pos > start;
    }
};

bool ParseCommitShaResponse(const std::string& body, std::string* sha_out) {
    size_t first = body.find_first_not_of(" \t\r\n");
    if (first != std::string::npos) {
        size_t last = body.find_last_not_of(" \t\r\n");
        std::string trimmed = body.substr(first, last - first + 1);
        if (NormalizeSha40(trimmed, sha_out)) {
            return true;
        }
    }

    JsonCursor cur{body.data(), body.size(), 0};
    if (!cur.Consume('{')) {
        return false;
    }
    if (cur.Consume('}')) {
        return false;
    }
    bool found = false;
    while (true) {
        std::string key;
        if (!cur.ParseString(&key) || !cur.Consume(':')) {
            return false;
        }
        if (key == "sha") {
            std::string raw_sha;
            if (!cur.ParseString(&raw_sha) || !NormalizeSha40(raw_sha, sha_out)) {
                return false;
            }
            found = true;
        } else {
            if (!cur.SkipValue()) {
                return false;
            }
        }
        if (cur.Consume('}')) {
            break;
        }
        if (!cur.Consume(',')) {
            return false;
        }
    }
    return found;
}

bool ParseGitTreeResponse(const std::string& body, std::vector<RemoteTreeEntry>* entries_out, bool* truncated_out) {
    entries_out->clear();
    *truncated_out = false;

    JsonCursor cur{body.data(), body.size(), 0};
    if (!cur.Consume('{')) {
        return false;
    }
    if (cur.Consume('}')) {
        return false;
    }

    bool saw_tree = false;
    while (true) {
        std::string key;
        if (!cur.ParseString(&key) || !cur.Consume(':')) {
            return false;
        }
        if (key == "truncated") {
            bool trunc = false;
            if (!cur.ParseBool(&trunc)) {
                return false;
            }
            *truncated_out = trunc;
        } else if (key == "tree") {
            saw_tree = true;
            if (!cur.Consume('[')) {
                return false;
            }
            if (!cur.Consume(']')) {
                while (true) {
                    if (!cur.Consume('{')) {
                        return false;
                    }
                    std::string item_path;
                    std::string item_sha;
                    std::string item_type = "blob";
                    int64_t item_size = -1;
                    if (!cur.Consume('}')) {
                        while (true) {
                            std::string ikey;
                            if (!cur.ParseString(&ikey) || !cur.Consume(':')) {
                                return false;
                            }
                            if (ikey == "path") {
                                if (!cur.ParseString(&item_path)) {
                                    return false;
                                }
                            } else if (ikey == "sha") {
                                if (!cur.ParseString(&item_sha)) {
                                    return false;
                                }
                            } else if (ikey == "type") {
                                if (!cur.ParseString(&item_type)) {
                                    return false;
                                }
                            } else if (ikey == "size") {
                                cur.SkipWs();
                                if (cur.pos + 4 <= cur.len && memcmp(cur.s + cur.pos, "null", 4) == 0) {
                                    cur.pos += 4;
                                } else if (!cur.ParseInt64(&item_size)) {
                                    return false;
                                }
                            } else {
                                if (!cur.SkipValue()) {
                                    return false;
                                }
                            }
                            if (cur.Consume('}')) {
                                break;
                            }
                            if (!cur.Consume(',')) {
                                return false;
                            }
                        }
                    }

                    std::string norm_sha;
                    if (item_type == "blob" && !item_path.empty() && NormalizeSha40(item_sha, &norm_sha)) {
                        if (IsManagedRepoPath(item_path)) {
                            RemoteTreeEntry entry;
                            entry.path = std::move(item_path);
                            entry.sha = std::move(norm_sha);
                            entry.size = item_size;
                            entries_out->push_back(std::move(entry));
                        }
                    }

                    if (cur.Consume(']')) {
                        break;
                    }
                    if (!cur.Consume(',')) {
                        return false;
                    }
                }
            }
        } else {
            if (!cur.SkipValue()) {
                return false;
            }
        }

        if (cur.Consume('}')) {
            break;
        }
        if (!cur.Consume(',')) {
            return false;
        }
    }
    return saw_tree;
}

// ------------------------------------------------------------ WinINet HTTPS & Parallel Pool

struct WinInetSession {
    HINTERNET session = nullptr;
    HINTERNET api_conn = nullptr;
    bool gzip_supported = false;

    bool Init() {
        DWORD max_conns = static_cast<DWORD>(kDownloadPoolSize);
        InternetSetOptionA(nullptr, INTERNET_OPTION_MAX_CONNS_PER_SERVER, &max_conns, sizeof(max_conns));
        InternetSetOptionA(nullptr, INTERNET_OPTION_MAX_CONNS_PER_1_0_SERVER, &max_conns, sizeof(max_conns));

        session = InternetOpenA(kUpdaterUserAgent, INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
        if (session == nullptr) {
            return false;
        }

        InternetSetOptionA(session, INTERNET_OPTION_MAX_CONNS_PER_SERVER, &max_conns, sizeof(max_conns));
        InternetSetOptionA(session, INTERNET_OPTION_MAX_CONNS_PER_1_0_SERVER, &max_conns, sizeof(max_conns));

        DWORD connect_timeout = 10000;
        DWORD send_timeout = 10000;
        DWORD recv_timeout = 20000;
        InternetSetOptionA(session, INTERNET_OPTION_CONNECT_TIMEOUT, &connect_timeout, sizeof(connect_timeout));
        InternetSetOptionA(session, INTERNET_OPTION_SEND_TIMEOUT, &send_timeout, sizeof(send_timeout));
        InternetSetOptionA(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &recv_timeout, sizeof(recv_timeout));

        BOOL http_decoding = TRUE;
        gzip_supported = (InternetSetOptionA(
            session,
            INTERNET_OPTION_HTTP_DECODING,
            &http_decoding,
            sizeof(http_decoding)) != FALSE);
        return true;
    }

    HINTERNET GetApiConn() {
        if (api_conn == nullptr) {
            api_conn = InternetConnectA(
                session,
                kGitHubApiHost,
                INTERNET_DEFAULT_HTTPS_PORT,
                nullptr,
                nullptr,
                INTERNET_SERVICE_HTTP,
                0,
                0);
        }
        return api_conn;
    }

    HINTERNET OpenRawConn() const {
        return InternetConnectA(
            session,
            kGitHubRawHost,
            INTERNET_DEFAULT_HTTPS_PORT,
            nullptr,
            nullptr,
            INTERNET_SERVICE_HTTP,
            0,
            0);
    }

    ~WinInetSession() {
        if (api_conn != nullptr) {
            InternetCloseHandle(api_conn);
        }
        if (session != nullptr) {
            InternetCloseHandle(session);
        }
    }
};

struct HttpTextResult {
    bool net_ok = false;
    DWORD status = 0;
    DWORD win32_err = 0;
    std::string body;
};

HttpTextResult FetchGitHubApi(WinInetSession* net, const char* path, const char* if_none_match_sha) {
    HttpTextResult res;
    HINTERNET conn = net->GetApiConn();
    if (conn == nullptr) {
        res.win32_err = GetLastError();
        return res;
    }

    DWORD flags = INTERNET_FLAG_SECURE
                | INTERNET_FLAG_RELOAD
                | INTERNET_FLAG_NO_CACHE_WRITE
                | INTERNET_FLAG_PRAGMA_NOCACHE
                | INTERNET_FLAG_KEEP_CONNECTION
                | INTERNET_FLAG_NO_UI;

    HINTERNET req = HttpOpenRequestA(conn, "GET", path, nullptr, nullptr, nullptr, flags, 0);
    if (req == nullptr) {
        res.win32_err = GetLastError();
        return res;
    }

    std::string headers = "Accept: application/vnd.github+json\r\n";
    if (net->gzip_supported) {
        headers += "Accept-Encoding: gzip, deflate\r\n";
    }
    if (if_none_match_sha != nullptr && if_none_match_sha[0] != '\0') {
        headers += "If-None-Match: \"";
        headers += if_none_match_sha;
        headers += "\"\r\n";
    }

    if (!HttpSendRequestA(req, headers.c_str(), static_cast<DWORD>(headers.size()), nullptr, 0)) {
        res.win32_err = GetLastError();
        InternetCloseHandle(req);
        return res;
    }

    DWORD status = 0;
    DWORD status_len = sizeof(status);
    if (!HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &status_len, nullptr)) {
        res.win32_err = GetLastError();
        InternetCloseHandle(req);
        return res;
    }
    res.status = status;

    char buf[32768];
    while (!g_updater_abort.load()) {
        DWORD got = 0;
        if (!InternetReadFile(req, buf, sizeof(buf), &got)) {
            res.win32_err = GetLastError();
            InternetCloseHandle(req);
            res.body.clear();
            return res;
        }
        if (got == 0) {
            break;
        }
        res.body.append(buf, got);
    }

    InternetCloseHandle(req);
    if (!g_updater_abort.load()) {
        res.net_ok = true;
    }
    return res;
}

enum class StageOutcome {
    Ok,
    UnreachableOrHttpErr,
    IntegrityOrDiskErr,
    Aborted,
};

struct DownloadPoolContext {
    WinInetSession* net = nullptr;
    std::string commit_sha;
    const std::vector<RemoteTreeEntry>* files = nullptr;
    double total_batch_bytes = 0.0;

    std::atomic<size_t> next_index{0};
    std::atomic<int32_t> files_completed{0};
    std::atomic<size_t> net_downloaded_files{0};
    std::atomic<bool> stop_pool{false};

    std::mutex err_mutex;
    StageOutcome failure_outcome = StageOutcome::Ok;
};

void AddProgressBytes(DownloadPoolContext* ctx, double delta_bytes, uint64_t net_bytes, const std::string* active_name) {
    std::lock_guard<std::mutex> lock(g_updater_mutex);
    g_updater_progress.dlnow += delta_bytes;
    if (g_updater_progress.dlnow < 0.0) {
        g_updater_progress.dlnow = 0.0;
    }
    if (net_bytes > 0) {
        g_updater_progress.window_bytes += net_bytes;
        uint32_t now = GetTicksMs();
        uint32_t elapsed = now - g_updater_progress.last_ticks;
        if (elapsed >= 500u || g_updater_progress.speed == 0) {
            uint64_t bps = elapsed > 0
                ? (g_updater_progress.window_bytes * 1000ull / elapsed)
                : g_updater_progress.window_bytes;
            if (elapsed >= 500u) {
                g_updater_progress.speed = static_cast<uint32_t>(bps > 0xFFFFFFFFull ? 0xFFFFFFFFull : bps);
                g_updater_progress.window_bytes = 0;
                g_updater_progress.last_ticks = now;
            }
            uint64_t eff_bps = (g_updater_progress.speed != 0) ? g_updater_progress.speed : bps;
            g_updater_progress.speed_string = FormatSpeed(eff_bps);
        }
    }
    if (active_name != nullptr && !active_name->empty()) {
        g_updater_progress.filename = *active_name;
    }
    if (ctx->total_batch_bytes <= 0.0) {
        g_updater_progress.dltotal = static_cast<double>(ctx->files->size());
        g_updater_progress.dlnow = static_cast<double>(ctx->files_completed.load());
    }
}

void RecordCompletedFile(DownloadPoolContext* ctx, const std::string& path) {
    int32_t done = ++ctx->files_completed;
    std::lock_guard<std::mutex> lock(g_updater_mutex);
    g_updater_progress.fnow = done;
    g_updater_completed_files.push_back(path);
    if (g_updater_progress.filename.empty()) {
        g_updater_progress.filename = path;
    }
    if (ctx->total_batch_bytes <= 0.0) {
        g_updater_progress.dlnow = static_cast<double>(done);
    }
}

StageOutcome StageSingleFile(DownloadPoolContext* ctx, HINTERNET* raw_conn_slot, const RemoteTreeEntry& entry) {
    std::string stage_path = std::string(kUpdaterStageDir) + "/" + entry.path;

    // Reuse an already-staged file from a prior interrupted update if its Git blob SHA-1 matches.
    uint64_t existing_size = 0;
    uint64_t existing_mtime = 0;
    if (GetFileStat(stage_path.c_str(), &existing_size, &existing_mtime)
        && (entry.size < 0 || existing_size == static_cast<uint64_t>(entry.size))) {
        std::string existing_sha;
        if (ComputeGitBlobSha1File(stage_path.c_str(), &existing_sha) && existing_sha == entry.sha) {
            if (ctx->total_batch_bytes > 0.0) {
                AddProgressBytes(ctx, static_cast<double>(existing_size), 0, &entry.path);
            }
            RecordCompletedFile(ctx, entry.path);
            return StageOutcome::Ok;
        }
    }

    std::string url_path = std::string("/") + kGitHubOwnerRepo + "/" + ctx->commit_sha + "/"
                         + PercentEncodeRepoPath(entry.path);
    std::string part_path = stage_path + ".part";

    StageOutcome last_err = StageOutcome::UnreachableOrHttpErr;

    for (int attempt = 0; attempt < 3; attempt++) {
        if (g_updater_abort.load()) {
            return StageOutcome::Aborted;
        }
        if (ctx->stop_pool.load()) {
            return last_err;
        }
        if (attempt > 0) {
            if (*raw_conn_slot != nullptr) {
                InternetCloseHandle(*raw_conn_slot);
                *raw_conn_slot = nullptr;
            }
            SleepMs(static_cast<uint32_t>(150 * attempt));
        }

        if (*raw_conn_slot == nullptr) {
            *raw_conn_slot = ctx->net->OpenRawConn();
            if (*raw_conn_slot == nullptr) {
                last_err = StageOutcome::UnreachableOrHttpErr;
                continue;
            }
        }

        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            if (g_updater_progress.filename.empty()) {
                g_updater_progress.filename = entry.path;
            }
        }

        DWORD flags = INTERNET_FLAG_SECURE
                    | INTERNET_FLAG_RELOAD
                    | INTERNET_FLAG_NO_CACHE_WRITE
                    | INTERNET_FLAG_PRAGMA_NOCACHE
                    | INTERNET_FLAG_KEEP_CONNECTION
                    | INTERNET_FLAG_NO_UI;

        HINTERNET req = HttpOpenRequestA(*raw_conn_slot, "GET", url_path.c_str(), nullptr, nullptr, nullptr, flags, 0);
        if (req == nullptr) {
            last_err = StageOutcome::UnreachableOrHttpErr;
            continue;
        }

        if (!HttpSendRequestA(req, nullptr, 0, nullptr, 0)) {
            InternetCloseHandle(req);
            if (g_updater_abort.load()) {
                return StageOutcome::Aborted;
            }
            last_err = StageOutcome::UnreachableOrHttpErr;
            continue;
        }

        DWORD status = 0;
        DWORD status_len = sizeof(status);
        if (!HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &status_len, nullptr)
            || status != 200) {
            InternetCloseHandle(req);
            last_err = StageOutcome::UnreachableOrHttpErr;
            if (status == 404 || status == 403 || status == 429) {
                break;
            }
            continue;
        }

        ClearReadOnlyAttribute(part_path.c_str());
        HANDLE out_file = CreateFileA(
            part_path.c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (out_file == INVALID_HANDLE_VALUE) {
            InternetCloseHandle(req);
            return StageOutcome::IntegrityOrDiskErr;
        }

        uint8_t buf[32768];
        double attempt_bytes = 0.0;
        bool net_read_ok = true;
        bool disk_write_ok = true;

        while (!g_updater_abort.load() && !ctx->stop_pool.load()) {
            DWORD got = 0;
            if (!InternetReadFile(req, buf, sizeof(buf), &got)) {
                net_read_ok = false;
                break;
            }
            if (got == 0) {
                break;
            }
            DWORD written = 0;
            if (!WriteFile(out_file, buf, got, &written, nullptr) || written != got) {
                disk_write_ok = false;
                break;
            }
            attempt_bytes += static_cast<double>(got);
            if (ctx->total_batch_bytes > 0.0) {
                AddProgressBytes(ctx, static_cast<double>(got), got, &entry.path);
            } else {
                AddProgressBytes(ctx, 0.0, got, &entry.path);
            }
        }

        CloseHandle(out_file);
        InternetCloseHandle(req);

        if (g_updater_abort.load()) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::Aborted;
        }
        if (ctx->stop_pool.load()) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::Aborted;
        }
        if (!disk_write_ok) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::IntegrityOrDiskErr;
        }
        if (!net_read_ok) {
            ForceDeleteFile(part_path.c_str());
            if (ctx->total_batch_bytes > 0.0 && attempt_bytes > 0.0) {
                AddProgressBytes(ctx, -attempt_bytes, 0, nullptr);
            }
            last_err = StageOutcome::UnreachableOrHttpErr;
            continue;
        }

        std::string actual_sha;
        if (!ComputeGitBlobSha1File(part_path.c_str(), &actual_sha) || actual_sha != entry.sha) {
            log_format(
                "Auto-update: SHA-1 mismatch for %s (expected %s, got %s)\n",
                entry.path.c_str(),
                entry.sha.c_str(),
                actual_sha.c_str());
            ForceDeleteFile(part_path.c_str());
            if (ctx->total_batch_bytes > 0.0 && attempt_bytes > 0.0) {
                AddProgressBytes(ctx, -attempt_bytes, 0, nullptr);
            }
            last_err = StageOutcome::IntegrityOrDiskErr;
            continue;
        }

        ClearReadOnlyAttribute(stage_path.c_str());
        if (!MoveFileExA(part_path.c_str(), stage_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            ForceDeleteFile(part_path.c_str());
            return StageOutcome::IntegrityOrDiskErr;
        }

        ++ctx->net_downloaded_files;
        RecordCompletedFile(ctx, entry.path);
        return StageOutcome::Ok;
    }

    return last_err;
}

void DownloadWorkerProc(DownloadPoolContext* ctx) {
    HINTERNET raw_conn = nullptr;

    const size_t total = ctx->files->size();
    while (!g_updater_abort.load() && !ctx->stop_pool.load()) {
        size_t idx = ctx->next_index.fetch_add(1);
        if (idx >= total) {
            break;
        }

        StageOutcome outcome = StageSingleFile(ctx, &raw_conn, (*ctx->files)[idx]);
        if (outcome != StageOutcome::Ok) {
            bool expected = false;
            if (ctx->stop_pool.compare_exchange_strong(expected, true)) {
                std::lock_guard<std::mutex> lock(ctx->err_mutex);
                ctx->failure_outcome = outcome;
            }
            break;
        }
    }

    if (raw_conn != nullptr) {
        InternetCloseHandle(raw_conn);
    }
}

struct UpdaterThreadParams {
    bool bootstrap_mode = false;
    int32_t result = 0;
};

void UpdaterThreadProc(UpdaterThreadParams* params) {
    const bool bootstrap_mode = params->bootstrap_mode;
    const int32_t pass_through_rc = bootstrap_mode ? 0 : 1;

    char exe_path[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, exe_path, MAX_PATH - 1) == 0 || exe_path[0] == '\0') {
        params->result = pass_through_rc;
        return;
    }

    uint32_t check_start_ms = GetTicksMs();

    UpdateCache cache;
    LoadUpdateCache(&cache);

    bool can_short_circuit = !bootstrap_mode
        && !cache.commit_sha.empty()
        && IsDataBootstrapped()
        && HasExistingUserConfig();
    if (can_short_circuit) {
        auto exe_it = cache.files.find("allods2.exe");
        uint64_t cur_exe_size = 0;
        uint64_t cur_exe_mtime = 0;
        if (exe_it == cache.files.end()
            || !GetFileStat(exe_path, &cur_exe_size, &cur_exe_mtime)
            || cur_exe_size != exe_it->second.size
            || cur_exe_mtime != exe_it->second.mtime) {
            log_format("[autoupdate] Local executable differs from cached stat, disabling short-circuit\n");
            can_short_circuit = false;
        }
    }

    log_format(
        "[autoupdate] Checking for version (mode=%s, local_version=%s, cached_files=%zu, short_circuit=%d)\n",
        bootstrap_mode ? "bootstrap" : "hat",
        cache.commit_sha.empty() ? "<none>" : cache.commit_sha.c_str(),
        cache.files.size(),
        can_short_circuit ? 1 : 0);

    WinInetSession net;
    if (!net.Init()) {
        log_format("[autoupdate] WinINet init failed (err=%lu), skipping\n", static_cast<unsigned long>(GetLastError()));
        params->result = pass_through_rc;
        return;
    }

    std::string commits_url = std::string("/repos/") + kGitHubOwnerRepo + "/commits/" + kGitHubBranch;
    HttpTextResult commit_res = FetchGitHubApi(
        &net,
        commits_url.c_str(),
        can_short_circuit ? cache.commit_sha.c_str() : nullptr);

    if (g_updater_abort.load()) {
        log_format("[autoupdate] Aborted during version check\n");
        params->result = 0;
        return;
    }

    if (!commit_res.net_ok) {
        log_format(
            "[autoupdate] GitHub unreachable on version check (err=%lu), skipping\n",
            static_cast<unsigned long>(commit_res.win32_err));
        params->result = pass_through_rc;
        return;
    }

    if (commit_res.status == 304 && can_short_circuit) {
        if (IsExistingDirectory(kUpdaterStageDir)) {
            RemoveDirectoryRecursive(kUpdaterStageDir);
        }
        uint32_t elapsed_ms = GetTicksMs() - check_start_ms;
        log_format(
            "[autoupdate] Got 304 Not Modified, local version %s is up to date (%u ms)\n",
            cache.commit_sha.c_str(),
            elapsed_ms);
        params->result = 1;
        return;
    }

    if (commit_res.status != 200) {
        log_format(
            "[autoupdate] Version check returned HTTP %lu, skipping\n",
            static_cast<unsigned long>(commit_res.status));
        params->result = pass_through_rc;
        return;
    }

    std::string remote_commit_sha;
    if (!ParseCommitShaResponse(commit_res.body, &remote_commit_sha)) {
        log_format("[autoupdate] Failed to parse commit SHA JSON (%zu bytes), skipping\n", commit_res.body.size());
        params->result = pass_through_rc;
        return;
    }

    log_format(
        "[autoupdate] Got version %s, local version %s\n",
        remote_commit_sha.c_str(),
        cache.commit_sha.empty() ? "<none>" : cache.commit_sha.c_str());

    if (can_short_circuit && remote_commit_sha == cache.commit_sha) {
        if (IsExistingDirectory(kUpdaterStageDir)) {
            RemoveDirectoryRecursive(kUpdaterStageDir);
        }
        uint32_t elapsed_ms = GetTicksMs() - check_start_ms;
        log_format("[autoupdate] Up to date at %s (%u ms)\n", remote_commit_sha.c_str(), elapsed_ms);
        params->result = 1;
        return;
    }

    log_format("[autoupdate] Fetching file tree for %s\n", remote_commit_sha.c_str());
    std::string tree_url = std::string("/repos/") + kGitHubOwnerRepo + "/git/trees/"
                         + remote_commit_sha + "?recursive=1";
    HttpTextResult tree_res = FetchGitHubApi(&net, tree_url.c_str(), nullptr);
    if (g_updater_abort.load()) {
        log_format("[autoupdate] Aborted during tree fetch\n");
        params->result = 0;
        return;
    }
    if (!tree_res.net_ok || tree_res.status != 200) {
        log_format(
            "[autoupdate] Tree fetch failed (net_ok=%d, status=%lu, err=%lu), skipping\n",
            tree_res.net_ok ? 1 : 0,
            static_cast<unsigned long>(tree_res.status),
            static_cast<unsigned long>(tree_res.win32_err));
        params->result = pass_through_rc;
        return;
    }

    std::vector<RemoteTreeEntry> remote_entries;
    bool tree_truncated = false;
    if (!ParseGitTreeResponse(tree_res.body, &remote_entries, &tree_truncated) || remote_entries.empty()) {
        log_format("[autoupdate] Failed to parse tree JSON (%zu bytes), skipping\n", tree_res.body.size());
        params->result = pass_through_rc;
        return;
    }
    if (tree_truncated) {
        log_format("[autoupdate] Warning: GitHub tree response reported truncated=true\n");
    }

    UpdateCache next_cache;
    std::unordered_set<std::string> remote_paths;
    remote_paths.reserve(remote_entries.size());

    std::vector<RemoteTreeEntry> files_to_download;
    uint64_t total_known_bytes = 0;
    bool all_sizes_known = true;

    for (size_t i = 0; i < remote_entries.size(); i++) {
        if (g_updater_abort.load()) {
            params->result = 0;
            return;
        }

        const RemoteTreeEntry& item = remote_entries[i];
        if (_stricmp(item.path.c_str(), "allods2.cfg") == 0) {
            if (!HasExistingUserConfig()) {
                if (item.size >= 0) {
                    total_known_bytes += static_cast<uint64_t>(item.size);
                } else {
                    all_sizes_known = false;
                }
                files_to_download.push_back(item);
            }
            continue;
        }
        remote_paths.insert(item.path);

        const char* disk_path = (item.path == "allods2.exe") ? exe_path : item.path.c_str();

        uint64_t disk_size = 0;
        uint64_t disk_mtime = 0;
        bool exists = GetFileStat(disk_path, &disk_size, &disk_mtime);

        bool matches = false;
        if (exists && (item.size < 0 || disk_size == static_cast<uint64_t>(item.size))) {
            auto cit = cache.files.find(item.path);
            if (cit != cache.files.end() && cit->second.size == disk_size && cit->second.mtime == disk_mtime) {
                if (cit->second.sha == item.sha) {
                    next_cache.files[item.path] = cit->second;
                    matches = true;
                }
            } else {
                std::string local_sha;
                if (ComputeGitBlobSha1File(disk_path, &local_sha) && local_sha == item.sha) {
                    CachedFileEntry cfe;
                    cfe.size = disk_size;
                    cfe.mtime = disk_mtime;
                    cfe.sha = std::move(local_sha);
                    next_cache.files[item.path] = std::move(cfe);
                    matches = true;
                }
            }
        }

        if (!matches) {
            if (item.size >= 0) {
                total_known_bytes += static_cast<uint64_t>(item.size);
            } else {
                all_sizes_known = false;
            }
            files_to_download.push_back(item);
        }
    }

    std::vector<std::string> files_to_delete;
    for (const auto& kv : cache.files) {
        if (kv.first.compare(0, 5, "data/") == 0
            && !IsInternalUpdaterPath(kv.first)
            && remote_paths.find(kv.first) == remote_paths.end()) {
            if (GetFileAttributesA(kv.first.c_str()) != INVALID_FILE_ATTRIBUTES) {
                files_to_delete.push_back(kv.first);
            }
        }
    }

    if (files_to_download.empty() && files_to_delete.empty()) {
        next_cache.commit_sha = remote_commit_sha;
        SaveUpdateCache(next_cache);
        if (IsExistingDirectory(kUpdaterStageDir)) {
            RemoveDirectoryRecursive(kUpdaterStageDir);
        }
        uint32_t elapsed_ms = GetTicksMs() - check_start_ms;
        log_format(
            "[autoupdate] Verified %zu managed files: all match %s (%u ms)\n",
            remote_entries.size(),
            remote_commit_sha.c_str(),
            elapsed_ms);
        params->result = 1;
        return;
    }

    log_format(
        "[autoupdate] Diff against %s: %zu to download, %zu to delete (out of %zu managed files)\n",
        remote_commit_sha.c_str(),
        files_to_download.size(),
        files_to_delete.size(),
        remote_entries.size());
    size_t preview_count = files_to_download.size() < 15 ? files_to_download.size() : 15;
    for (size_t i = 0; i < preview_count; i++) {
        log_format("[autoupdate]   queued download: %s\n", files_to_download[i].path.c_str());
    }
    if (files_to_download.size() > preview_count) {
        log_format("[autoupdate]   ... and %zu more file(s)\n", files_to_download.size() - preview_count);
    }
    for (size_t i = 0; i < files_to_delete.size() && i < 15; i++) {
        log_format("[autoupdate]   queued delete: %s\n", files_to_delete[i].c_str());
    }

    // Stage all downloads into data/.update_stage/ before touching any live game files.
    if (!files_to_download.empty()) {
        if (!EnsureDirectoryRecursive(kUpdaterStageDir)) {
            params->result = 0;
            return;
        }

        std::unordered_set<std::string> stage_dirs;
        for (size_t i = 0; i < files_to_download.size(); i++) {
            std::string sdir = ParentDirOf(std::string(kUpdaterStageDir) + "/" + files_to_download[i].path);
            if (!sdir.empty()) {
                stage_dirs.insert(std::move(sdir));
            }
        }
        for (const std::string& sdir : stage_dirs) {
            if (!EnsureDirectoryRecursive(sdir)) {
                params->result = 0;
                return;
            }
        }

        double batch_bytes = (all_sizes_known && total_known_bytes > 0)
            ? static_cast<double>(total_known_bytes)
            : 0.0;
        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            g_updater_progress = UpdaterProgress();
            g_updater_progress.last_ticks = GetTicksMs();
            g_updater_progress.ftotal = IntSize(files_to_download);
            g_updater_progress.fnow = 0;
            g_updater_progress.dltotal = batch_bytes > 0.0
                ? batch_bytes
                : static_cast<double>(files_to_download.size());
            g_updater_progress.filename = files_to_download[0].path;
        }

        DownloadPoolContext pool_ctx;
        pool_ctx.net = &net;
        pool_ctx.commit_sha = remote_commit_sha;
        pool_ctx.files = &files_to_download;
        pool_ctx.total_batch_bytes = batch_bytes;

        size_t worker_count = files_to_download.size() < kDownloadPoolSize
            ? files_to_download.size()
            : kDownloadPoolSize;

        std::vector<std::thread> workers;
        workers.reserve(worker_count);
        for (size_t w = 0; w < worker_count; w++) {
            try {
                workers.emplace_back(DownloadWorkerProc, &pool_ctx);
            } catch (const std::system_error&) {
            }
        }

        if (workers.empty()) {
            DownloadWorkerProc(&pool_ctx);
        } else {
            for (std::thread& th : workers) {
                th.join();
            }
        }

        if (g_updater_abort.load()) {
            params->result = 0;
            return;
        }

        if (pool_ctx.failure_outcome != StageOutcome::Ok) {
            {
                std::lock_guard<std::mutex> lock(g_updater_mutex);
                g_updater_progress.filename.clear();
            }
            if (!bootstrap_mode
                && pool_ctx.failure_outcome == StageOutcome::UnreachableOrHttpErr
                && pool_ctx.net_downloaded_files.load() == 0) {
                log_format("[autoupdate] raw.githubusercontent.com unreachable, skipping update\n");
                params->result = 1;
                return;
            }
            log_format(
                "[autoupdate] Staging failed (outcome=%d, downloaded=%zu/%zu; staged progress kept in %s)\n",
                static_cast<int>(pool_ctx.failure_outcome),
                pool_ctx.net_downloaded_files.load(),
                files_to_download.size(),
                kUpdaterStageDir);
            params->result = 0;
            return;
        }
    }

    // Commit phase: every download is verified in data/.update_stage/. Install all staged
    // files into place (displacing any FILE_SHARE_DELETE in-use targets automatically).
    bool any_file_modified = false;
    bool exe_updated = false;

    for (size_t i = 0; i < files_to_download.size(); i++) {
        const RemoteTreeEntry& item = files_to_download[i];
        std::string stage_path = std::string(kUpdaterStageDir) + "/" + item.path;
        if (_stricmp(item.path.c_str(), "allods2.cfg") == 0) {
            // Never overwrite an existing allods2.cfg (flags = 0 refuses replacement at OS level).
            if (!HasExistingUserConfig() && MoveFileExA(stage_path.c_str(), "allods2.cfg", 0)) {
                any_file_modified = true;
            } else {
                ForceDeleteFile(stage_path.c_str());
            }
            continue;
        }
        std::string dst_path = (item.path == "allods2.exe") ? std::string(exe_path) : item.path;

        if (!InstallStagedFile(stage_path, dst_path)) {
            log_format("[autoupdate] Failed to install staged file %s\n", dst_path.c_str());
            for (const auto& old_kv : cache.files) {
                if (next_cache.files.find(old_kv.first) == next_cache.files.end()) {
                    next_cache.files[old_kv.first] = old_kv.second;
                }
            }
            SaveUpdateCache(next_cache);
            params->result = 0;
            return;
        }

        any_file_modified = true;
        if (item.path == "allods2.exe") {
            exe_updated = true;
        }
        uint64_t new_size = 0;
        uint64_t new_mtime = 0;
        if (GetFileStat(dst_path.c_str(), &new_size, &new_mtime)) {
            CachedFileEntry cfe;
            cfe.size = new_size;
            cfe.mtime = new_mtime;
            cfe.sha = item.sha;
            next_cache.files[item.path] = std::move(cfe);
        }
    }

    for (size_t i = 0; i < files_to_delete.size(); i++) {
        const std::string& del_path = files_to_delete[i];
        if (ForceDeleteFile(del_path.c_str())) {
            any_file_modified = true;
            PruneEmptyDataDirs(del_path);
        }
    }

    next_cache.commit_sha = remote_commit_sha;
    SaveUpdateCache(next_cache);
    RemoveDirectoryRecursive(kUpdaterStageDir);

    // During startup bootstrap, data/ hasn't been opened yet, so we only need a self-restart
    // if allods2.exe itself was updated.
    bool need_restart = bootstrap_mode ? exe_updated : any_file_modified;

    if (need_restart) {
        log_format("[autoupdate] Applied version %s, restarting client\n", remote_commit_sha.c_str());
        SpawnRestartAndExit(exe_path);
    }

    log_format("[autoupdate] Applied version %s, continuing startup\n", remote_commit_sha.c_str());
    params->result = 1;
}

// ------------------------------------------------------------ Startup Bootstrap Window (GDI)

struct BootstrapWindowState {
    int dpi = 96;
    bool user_cancelled = false;
};

LRESULT CALLBACK BootstrapUpdaterWndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    BootstrapWindowState* st = reinterpret_cast<BootstrapWindowState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE: {
        CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lparam);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcA(hwnd, msg, wparam, lparam);
    }
    case WM_CLOSE:
        if (st != nullptr) {
            st->user_cancelled = true;
        }
        g_updater_abort.store(true);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rc;
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        HDC mem_dc = CreateCompatibleDC(hdc);
        HBITMAP mem_bmp = CreateCompatibleBitmap(hdc, w, h);
        HGDIOBJ old_bmp = SelectObject(mem_dc, mem_bmp);

        HBRUSH bg_brush = CreateSolidBrush(RGB(0x29, 0x12, 0x29));
        FillRect(mem_dc, &rc, bg_brush);
        DeleteObject(bg_brush);

        UpdaterProgress snap;
        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            snap = g_updater_progress;
        }

        int dpi = (st != nullptr) ? st->dpi : 96;
        auto sc = [dpi](int px) { return MulDiv(px, dpi, 96); };

        SetBkMode(mem_dc, TRANSPARENT);
        int pad_x = sc(20);

        SetTextColor(mem_dc, RGB(0xb9, 0x9f, 0x49));
        RECT title_rc = { pad_x, sc(16), w - pad_x, sc(42) };
        const char* title_str = snap.ftotal > 0
            ? "Downloading game files from GitHub..."
            : "Checking GitHub for game files...";
        DrawTextA(mem_dc, title_str, -1, &title_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SetTextColor(mem_dc, RGB(200, 200, 200));
        RECT file_rc = { pad_x, sc(46), w - pad_x, sc(68) };
        std::string file_text = snap.filename.empty() ? "Connecting to github.com/igroglaz/a2..." : snap.filename;
        DrawTextA(mem_dc, file_text.c_str(), -1, &file_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);

        RECT bar_rc = { pad_x, sc(74), w - pad_x, sc(96) };
        HBRUSH track_brush = CreateSolidBrush(RGB(0x14, 0x06, 0x14));
        FillRect(mem_dc, &bar_rc, track_brush);
        DeleteObject(track_brush);

        uint32_t pct = 0;
        if (snap.ftotal > 0) {
            pct = snap.dltotal > 0.0
                ? static_cast<uint32_t>(snap.dlnow * 100.0 / snap.dltotal)
                : 0u;
            if (pct > 100u) {
                pct = 100u;
            }
        }

        int inner_w = (bar_rc.right - bar_rc.left - 2);
        int fill_w = static_cast<int>(static_cast<int64_t>(inner_w) * pct / 100);
        if (fill_w > 0) {
            RECT fill_rc = { bar_rc.left + 1, bar_rc.top + 1, bar_rc.left + 1 + fill_w, bar_rc.bottom - 1 };
            HBRUSH fill_brush = CreateSolidBrush(RGB(0xb9, 0x9f, 0x49));
            FillRect(mem_dc, &fill_rc, fill_brush);
            DeleteObject(fill_brush);
        }

        HBRUSH border_brush = CreateSolidBrush(RGB(75, 80, 94));
        FrameRect(mem_dc, &bar_rc, border_brush);
        DeleteObject(border_brush);

        if (snap.ftotal > 0) {
            char status_buf[128];
            snprintf(
                status_buf,
                sizeof(status_buf),
                "%u%% (%s)  -  %d / %d files",
                pct,
                snap.speed_string.c_str(),
                snap.fnow,
                snap.ftotal);
            SetTextColor(mem_dc, RGB(200, 200, 200));
            RECT stat_rc = { pad_x, sc(102), w - pad_x, sc(124) };
            DrawTextA(mem_dc, status_buf, -1, &stat_rc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        BitBlt(hdc, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
        SelectObject(mem_dc, old_bmp);
        DeleteObject(mem_bmp);
        DeleteDC(mem_dc);

        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        return DefWindowProcA(hwnd, msg, wparam, lparam);
    }
}

} // namespace

void CleanupOldUpdateFiles() {
    char exe_path[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, exe_path, MAX_PATH - 1) > 0 && exe_path[0] != '\0') {
        ForceDeleteFile((std::string(exe_path) + ".old").c_str());
        ForceDeleteFile((std::string(exe_path) + ".tmp").c_str());
    }
    if (IsExistingDirectory(kUpdaterOldDir)) {
        RemoveDirectoryRecursive(kUpdaterOldDir);
    }
}

bool EnsureDataBootstrapped() {
    if (IsDataBootstrapped()) {
        log_format("[autoupdate] Startup check: data/ directory present, skipping bootstrap\n");
        return true;
    }

    log_format("[autoupdate] Startup check: data/ directory missing, running initial bootstrap download\n");

    {
        std::lock_guard<std::mutex> lock(g_updater_mutex);
        g_updater_progress = UpdaterProgress();
        g_updater_completed_files.clear();
    }
    g_updater_abort.store(false);

    HINSTANCE hinst = GetModuleHandleA(nullptr);
    static bool class_registered = false;
    if (!class_registered) {
        WNDCLASSEXA wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = BootstrapUpdaterWndProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconA(hinst, MAKEINTRESOURCEA(109));
        if (wc.hIcon == nullptr) {
            wc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
        }
        wc.hIconSm = wc.hIcon;
        wc.lpszClassName = "Allods2BootstrapUpdaterWnd";
        RegisterClassExA(&wc);
        class_registered = true;
    }

    BootstrapWindowState win_state;
    HDC screen_dc = GetDC(nullptr);
    if (screen_dc != nullptr) {
        int dpi = GetDeviceCaps(screen_dc, LOGPIXELSX);
        if (dpi > 0) {
            win_state.dpi = dpi;
        }
        ReleaseDC(nullptr, screen_dc);
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT win_rc = {
        0,
        0,
        MulDiv(460, win_state.dpi, 96),
        MulDiv(140, win_state.dpi, 96),
    };
    AdjustWindowRect(&win_rc, style, FALSE);
    int win_w = win_rc.right - win_rc.left;
    int win_h = win_rc.bottom - win_rc.top;
    int pos_x = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    int pos_y = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;

    HWND hwnd = CreateWindowExA(
        0,
        "Allods2BootstrapUpdaterWnd",
        "Rage of Mages II - Auto-Updater",
        style | WS_VISIBLE,
        pos_x,
        pos_y,
        win_w,
        win_h,
        nullptr,
        nullptr,
        hinst,
        &win_state);

    if (hwnd != nullptr) {
        UpdateWindow(hwnd);
    }

    UpdaterThreadParams params;
    params.bootstrap_mode = true;
    params.result = 0;

    SyncEvent updater_done(true, false);
    std::thread thread;
    try {
        thread = std::thread([&]() {
            UpdaterThreadProc(&params);
            updater_done.Set();
        });
    } catch (const std::system_error&) {
        if (hwnd != nullptr) {
            DestroyWindow(hwnd);
        }
        return false;
    }

    bool quit_posted = false;
    while (!updater_done.WaitFor(16)) {
        if (hwnd != nullptr) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }

        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE) != 0) {
            if (msg.message == WM_QUIT) {
                quit_posted = true;
                win_state.user_cancelled = true;
                g_updater_abort.store(true);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (win_state.user_cancelled) {
            break;
        }
    }

    thread.join();

    bool ok = !win_state.user_cancelled && !quit_posted && params.result == 1 && IsDataBootstrapped();
    if (!ok && !win_state.user_cancelled && !quit_posted) {
        MessageBoxA(
            hwnd,
            "Failed to download game files from GitHub.\nPlease check your internet connection and try again.",
            "Rage of Mages II - Auto-Updater",
            MB_OK | MB_ICONERROR);
    }

    if (hwnd != nullptr) {
        DestroyWindow(hwnd);
    }

    return ok;
}

// client: 4949cd (NETPROTO_loginToHat updater stage)
bool RunAutoUpdater(MainWindow* wnd) {
    {
        std::lock_guard<std::mutex> lock(g_updater_mutex);
        g_updater_progress = UpdaterProgress();
        g_updater_completed_files.clear();
    }
    g_updater_abort.store(false);

    if (g_font1 != nullptr) {
        // GPU/CPU-паритет: экран "checking for updates" через render-пайплайн
        // (RenderScope(Gui)) — на GPU попадает в GUI-FBO, на CPU — в back surface.
        {
            Rect saved_clip;
            GetClipRect(&saved_clip);
            Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
            SetClipRect(full_clip);
            {
                RenderScope scope(RenderLayer::Gui);
                FillRectColorSimple(0, 0, g_ScreenSize.right, g_ScreenSize.bottom, 0);
                g_font1->DrawTextWithShadow(
                    g_ScreenSize.right / 2,
                    g_ScreenSize.bottom / 2,
                    GetUpdaterPatchLine(227, "Checking for updates..."),
                    CGameFont::ALIGN_HCENTER,
                    clrsh_ShockingBlack,
                    0);
            }
            SetClipRect(saved_clip);
        }
        FlushScreen();
    }

    UpdaterThreadParams params;
    params.bootstrap_mode = false;
    params.result = 0;
    SyncEvent updater_done(true, false);
    std::thread thread;
    try {
        thread = std::thread([&]() {
            UpdaterThreadProc(&params);
            updater_done.Set();
        });
    } catch (const std::system_error&) {
        return true;
    }

    bool quit_requested = false;

    while (!updater_done.WaitFor(1)) {
        UpdaterProgress snapshot;
        std::vector<std::string> completed_snapshot;
        {
            std::lock_guard<std::mutex> lock(g_updater_mutex);
            snapshot = g_updater_progress;
            int32_t max_tail = (g_ScreenSize.bottom / 2 / 16) + 2;
            if (max_tail < 4) {
                max_tail = 4;
            }
            size_t total_comp = g_updater_completed_files.size();
            size_t start_idx = total_comp > static_cast<size_t>(max_tail)
                ? (total_comp - static_cast<size_t>(max_tail))
                : 0;
            completed_snapshot.assign(
                g_updater_completed_files.begin() + static_cast<ptrdiff_t>(start_idx),
                g_updater_completed_files.end());
        }

        if (!snapshot.filename.empty() && g_font1 != nullptr) {
            int32_t wd = g_ScreenSize.right;
            int32_t ht = g_ScreenSize.bottom;
            int32_t lines = ht / 2 / 16 + 1;
            int32_t lines_px = lines * 16;
            int32_t startx = wd / 2 - wd / 4;
            int32_t y = ht / 2 - lines_px / 2 - 16;

            const char* header_str = GetUpdaterPatchLine(234, "Updating game files...");
            const char* file_label = GetUpdaterPatchLine(235, "file");
            std::string file_prefix = std::string(file_label) + ":";

            // GPU/CPU-паритет: список обновления файлов через render-пайплайн
            // (RenderScope(Gui)) — на GPU попадает в GUI-FBO, на CPU — в back surface.
            {
                Rect saved_clip;
                GetClipRect(&saved_clip);
                Rect full_clip(0, 0, g_ScreenSize.right, g_ScreenSize.bottom);
                SetClipRect(full_clip);
                {
                    RenderScope scope(RenderLayer::Gui);
                    FillRectColorSimple(0, 0, wd, ht, 0);
                    g_font1->DrawTextWithShadow(wd / 2, y, header_str, CGameFont::ALIGN_HCENTER, clrsh_ShockingBlack, 0);
                    y += 16;

                    int32_t total_old = IntSize(completed_snapshot);
                    int32_t first_old = total_old - (lines - 2);
                    for (int32_t i = first_old; i < total_old; i++) {
                        if (i < 0) {
                            continue;
                        }
                        std::string full_line = file_prefix + " " + completed_snapshot[static_cast<size_t>(i)];
                        if (g_font1->GetStrWidth(full_line.c_str()) >= wd / 2) {
                            g_font1->DrawTextWithShadow(wd / 2, y, full_line.c_str(), CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 0);
                        } else {
                            g_font1->DrawTextWithShadow(startx, y, file_prefix.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_TechBlack, 0);
                            g_font1->DrawTextWithShadow(wd - startx, y, completed_snapshot[static_cast<size_t>(i)].c_str(), CGameFont::ALIGN_RIGHT, clrsh_TechBlack, 0);
                        }
                        y += 16;
                    }

                    std::string cur_line = file_prefix + " " + snapshot.filename;
                    if (g_font1->GetStrWidth(cur_line.c_str()) >= wd / 2) {
                        g_font1->DrawTextWithShadow(wd / 2, y, cur_line.c_str(), CGameFont::ALIGN_HCENTER, clrsh_TechBlack, 0);
                    } else {
                        g_font1->DrawTextWithShadow(startx, y, file_prefix.c_str(), CGameFont::ALIGN_LEFT_TOP, clrsh_ShockingBlack, 0);
                        g_font1->DrawTextWithShadow(wd - startx, y, snapshot.filename.c_str(), CGameFont::ALIGN_RIGHT, clrsh_ShockingBlack, 0);
                    }
                    y += 16;

                    uint32_t complete = snapshot.dltotal > 0.0
                        ? static_cast<uint32_t>(snapshot.dlnow * 100.0 / snapshot.dltotal)
                        : 100u;
                    if (complete > 100u) {
                        complete = 100u;
                    }
                    char status_line[128];
                    snprintf(
                        status_line,
                        sizeof(status_line),
                        "%u%% (%s), %d/%d",
                        complete,
                        snapshot.speed_string.c_str(),
                        snapshot.fnow,
                        snapshot.ftotal);
                    g_font1->DrawTextWithShadow(wd - startx, y, status_line, CGameFont::ALIGN_RIGHT, clrsh_ShockingBlack, 0);
                }
                SetClipRect(saved_clip);
            }
            FlushScreen();
        }

        g_mousept.Update();

        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE) != 0) {
            if (msg.message == WM_QUIT) {
                quit_requested = true;
                g_updater_abort.store(true);
                PostQuitMessage(static_cast<int>(msg.wParam));
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
            if (wnd != nullptr && wnd->IsDestroyed()) {
                quit_requested = true;
                g_updater_abort.store(true);
                break;
            }
        }
        if (quit_requested) {
            break;
        }
        SleepMs(1);
    }

    thread.join();

    if (quit_requested) {
        return false;
    }

    if (params.result != 1) {
        if (wnd != nullptr) {
            wnd->ModalScreen(new VisMessageBoxWithList(
                1,
                64,
                100,
                380,
                594,
                GetUpdaterPatchLine(216, "Failed to download updates."),
                nullptr,
                0));
        }
        return false;
    }

    return true;
}

#endif // A2TANGAR_HAT

} // namespace tangar_client
