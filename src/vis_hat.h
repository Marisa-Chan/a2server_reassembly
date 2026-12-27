#ifndef A2_VIS_HAT_H
#define A2_VIS_HAT_H

#pragma once
#include "core/str_util.h"
#include "core/vec_util.h"
#include "vis_core.h"
#include <mutex>
#include <thread>
#include "core/sync_event.h"
#include <vector>

//60a8a0
class VisHatServerListDlg : public VisMessageBox {
public:
    virtual ~VisHatServerListDlg(); // 44fd90 (client: 453c90)

    VisHatServerListDlg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, HatSettings* hat); // 44a0e2 (client: 44c7b7)

    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 44a8a8 (client: 44cfd5)
    virtual CVisualObject* CreateContent(const void* data, const RECT& r) override; // 44a34d (client: 44ca33)
    virtual void OnResult(int32_t code) override; // 44a140 (client: 44c815)
public:
    HatSettings* hat_settings;
};

//60aa40
class VisHatBrowserList : public VisListBox {
public:
    virtual ~VisHatBrowserList(); // 44ffb0 (client: 453ff0)

    virtual void DrawItem(int32_t idx, Point pos, uint16_t* clr) override; // 44b60c (client: 44dd68)

    VisHatBrowserList(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, CGameFont* _font, uint16_t* _clr1, uint16_t* _clr2, int32_t _scrollid, const char* hint); // 44ff20 (client: 453f60)

    int32_t IsItemEnabled(int32_t idx); // 44b460 (client: 44db8d)

public:
    int32_t state; //0x94. -1 = refreshing, 0 = empty/failed, 1 = loaded
};

//60a9b8
class VisHatBrowserDlg : public VisWindow {
public:
    virtual ~VisHatBrowserDlg(); // 44ff00 (client: 44e6a3)

    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // 44c1a9 (client: 44f11d)
    virtual void OnCreate() override; // 44bc6c (client: 44e774)

    VisHatBrowserDlg(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // 44bc35 (client: 44e568)

    static uint32_t ThreadProc(void*); // server: none (client: 44e391)

    // client-only web-browser glue. The retail client's browser object is installed by the
    // a2mgr.dll mod layer; every use is gated on browser != 0, so an un-hooked client (and
    // this port, which leaves it null) no-ops through all of them.
    HatBrowserProgress* browser = nullptr; // 0x68 — 0x21c-byte browser object (client ctor 4b18c0)
    std::thread worker_thread; // 0x6c — worker thread driving browser_step (client 44e391)
    SyncEvent exit_event{true, false}; // 0x70 — manual-reset; signaled from MsgProc 0x445/0x446
    SyncEvent ack_event{false, true};  // 0x74 — auto-reset, initially signaled
    std::recursive_mutex connect_cs;   // 0x78 — guards connect_addr
    std::string connect_addr; // 0x90 — address handed to the worker
};

// client vtable 5d7238 — hat-DM score dialog popped by VisPlayingArea packet cases 0x5c/0xc3.
// (The client label "MusicPlayer" on this class is a mislabel; the real MusicPlayer is in sound.h.)
class HatPlayerListWindow : public VisMessageBox {
public:
    ~HatPlayerListWindow(); // server: none (client: 452837) - (deleting dtor 454940)
    int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override; // server: none (client: 452a02)
    CVisualObject* CreateContent(const void* payload, const RECT& r) override; // server: none (client: 452897)

    HatPlayerListWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, const void* _payload, int32_t _mode); // server: none (client: 4527dd)

public:
    int32_t mode; // 0x78 — 0 = plain dialog, !=0 = GM ack line on OK
};

// client vtable 5d72c8 — the score list created by HatPlayerListWindow::CreateContent.
// (The client label "CSpriteFont16" on this class is a mislabel; the real font class has vtable 5d74f0.)
class HatPlayerScoreList : public VisListBox {
public:
    ~HatPlayerScoreList(); // server: none (client: 454a20) - (deleting dtor 4549f0)
    void DrawItem(int32_t idx, Point pos, uint16_t* clr) override; // server: none (client: 45265b)

    HatPlayerScoreList(int32_t _id, const RECT& r, CGameFont* _font, uint16_t* _clr1, uint16_t* _clr2, int32_t _scrollid, const char* hint); // server: none (client: 454970)

public:
    std::vector<int32_t> scores; // 0x94 — parallel to entries, one signed score per player
};

// client 5da840
class VisHatSession : public VisScreen {
public:
    VisHatSession(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b); // server: none (client: 4e850e)

    virtual void Draw() override; // server: none (client: 4e8545)
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override { return 0; }; // server: none (client: 4e9ce0)
};


struct HatBrowserProgress {
    SOCKET sock;
    sockaddr_in send_addr;
    sockaddr_in recv_addr;
    addrinfo* host_ent;
    int32_t err;
    int32_t send_len;
    int32_t recv_addr_len;
    int32_t timeout;
    char* addr_str;
    std::vector<uint8_t> send_buf;
    std::vector<uint8_t> recv_buf;
    in_addr addr;
    int32_t send_serial;
    int32_t min_rtt;
    int32_t max_rtt;
    int32_t last_rtt;
    int32_t recv_serial;
    int32_t total_rtt;
    int32_t timeouts;
    int32_t error;
    int32_t active;
    int32_t wsa_started;
    uint32_t timestamp;
    std::recursive_mutex cs;

    static void InitBuf(uint8_t* buf, int32_t ln) { // server: none (client: 4b2187)
        buf[0] = 8;
        buf[1] = 0;
        *(uint16_t*)(buf + 2) = 0;
        *(uint16_t*)(buf + 4) = static_cast<uint16_t>(A2GetCurrentPid());
        *(uint16_t*)(buf + 6) = 0;
        memset(buf + 0xc, 'E', ln - 0xc);
    }

    static uint32_t CalcCrc(void* ibuf, int32_t ln) { // server: none (client: 4b2113)
        uint16_t* buf = (uint16_t*)ibuf;
        uint32_t crc = 0;
        for (; ln > 1; ln -= 2) {
            crc += *buf;
            buf++;
        }

        if (ln != 0)
            crc += *(uint8_t*)buf;

        crc = (crc >> 16) + (crc & 0xffff);
        return ~(crc + (crc >> 0x10));
    }
    HatBrowserProgress(); // server: none (client: 4b18c0)
    ~HatBrowserProgress(); // server: none (client: 4b1a22)
    void Init(const char* hst); // server: none (client: 4b1a9b) - resolve host, open the ICMP socket, arm the session
    void PingServer(); // server: none (client: 4b1dbb) - send one ICMP echo and read the reply
    int32_t GetPingError(); // server: none (client: 453df0) - returns error
};
#endif


