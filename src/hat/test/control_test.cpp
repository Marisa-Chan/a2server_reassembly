#include "UnitTest++.h"

#include <cstdint>
#include <string>

#include "../packet.h"
#include "../server.h"

namespace {

ByteStream WrapControl(ByteStream& inner) {
    uint8_t* data = nullptr;
    uint32_t size = 0;
    inner.GetAllData(data, size);

    ByteStream outer;
    outer << static_cast<uint8_t>(0xE3);
    outer << size;
    if (data != nullptr && size > 0) {
        outer.AppendData(data, size);
    }
    delete[] data;
    return outer;
}

TEST(MergedControlEnvelopeHandlesAuthUpdateAndShutdown) {
    HatServer srv = {};
    srv.Number = EASY;
    srv.Name = "Test";
    srv.ShuttingDown = false;

    ServerConnection conn = {};
    conn.ID = EASY;
    conn.Parent = &srv;
    conn.Flags = SERVER_CONNECTED | SERVER_LOGGED_IN;
    conn.Version = 20;
    srv.Connection = &conn;

    // 0x10: capabilities auth
    {
        ByteStream inner;
        inner << static_cast<uint8_t>(0x10);
        inner << static_cast<uint32_t>(SERVER_CAP_DETAILED_INFO | SERVER_CAP_FIXED_MAPLIST);
        ByteStream outer = WrapControl(inner);
        CHECK(SV_Control(&conn, outer));
        CHECK_EQUAL(static_cast<uint32_t>(SERVER_CAP_DETAILED_INFO | SERVER_CAP_FIXED_MAPLIST),
                    srv.Info.ServerCaps);
    }

    // 0x12: detailed server status
    {
        ByteStream inner;
        inner << static_cast<uint8_t>(0x12);
        inner << static_cast<uint32_t>(GAMEMODE_Cooperative);
        inner << std::string("Test Map");
        inner << static_cast<uint8_t>(2);     // map level
        inner << static_cast<uint32_t>(128);  // width
        inner << static_cast<uint32_t>(96);   // height
        inner << static_cast<uint32_t>(42);   // elapsed time
        inner << static_cast<uint32_t>(SVF_PVM);
        inner << static_cast<uint32_t>(1);    // player count
        inner << std::string("Hero");
        inner << std::string("hero_login");
        inner << static_cast<uint32_t>(11);
        inner << static_cast<uint32_t>(22);
        inner << true;
        inner << std::string("127.0.0.1");
        inner << static_cast<uint32_t>(1);    // locked logins
        inner << std::string("hero_login");

        ByteStream outer = WrapControl(inner);
        CHECK(SV_Control(&conn, outer));
        CHECK_EQUAL("Test Map", srv.Info.MapName);
        CHECK_EQUAL(128UL, srv.Info.MapWidth);
        CHECK_EQUAL(96UL, srv.Info.MapHeight);
        CHECK_EQUAL(42UL, srv.Info.Time);
        CHECK_EQUAL(1UL, srv.Info.PlayerCount);
        REQUIRE CHECK_EQUAL(static_cast<size_t>(1), srv.Info.Players.size());
        CHECK_EQUAL("Hero", srv.Info.Players[0].Nickname);
        CHECK_EQUAL("hero_login", srv.Info.Players[0].Login);
        REQUIRE CHECK_EQUAL(static_cast<size_t>(1), srv.Info.Locked.size());
        CHECK_EQUAL("hero_login", srv.Info.Locked[0]);
    }

    // 0x11: shutdown notice
    {
        ByteStream inner;
        inner << static_cast<uint8_t>(0x11);
        ByteStream outer = WrapControl(inner);
        CHECK(SV_Control(&conn, outer));
        CHECK(srv.ShuttingDown);
    }

    // Truncated envelope must fail cleanly
    {
        ByteStream bad;
        bad << static_cast<uint8_t>(0xE3);
        bad << static_cast<uint32_t>(50);
        bad << static_cast<uint8_t>(0x10);
        CHECK(!SV_Control(&conn, bad));
    }
}

TEST(FindServerForLoginMatchesByIdOrAddrWithoutIntPort) {
    std::vector<HatServer*> saved = Servers;
    Servers.clear();

    HatServer s1 = {};
    s1.Number = EASY;
    s1.Address = "127.0.0.1";
    s1.Port = 8001;
    // No IAddress / IPort configured at all (single-port server).

    HatServer s2 = {};
    s2.Number = KIDS;
    s2.Address = "127.0.0.1";
    s2.Port = 8003;
    s2.IAddress = "10.0.0.2";
    s2.IPort = 0;

    Servers.push_back(&s1);
    Servers.push_back(&s2);

    // Match by ServerID with arbitrary peer IP when IAddress is omitted.
    CHECK_EQUAL(&s1, SV_FindServerForLogin("192.168.1.50", 1, "127.0.0.1:8001"));

    // Fallback match by advertised host:port when server_id == 0.
    CHECK_EQUAL(&s1, SV_FindServerForLogin("127.0.0.1", 0, "127.0.0.1:8001"));

    // Respect IAddress as optional peer-IP filter without requiring fixed IPort.
    CHECK_EQUAL(&s2, SV_FindServerForLogin("10.0.0.2", 2, "127.0.0.1:8003"));
    CHECK_EQUAL(static_cast<HatServer*>(nullptr), SV_FindServerForLogin("10.0.0.99", 2, "127.0.0.1:8003"));

    // Unknown server returns nullptr.
    CHECK_EQUAL(static_cast<HatServer*>(nullptr), SV_FindServerForLogin("127.0.0.1", 99, "127.0.0.1:9999"));

    Servers = saved;
}

} // namespace
