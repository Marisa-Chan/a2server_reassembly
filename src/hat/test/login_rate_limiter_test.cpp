#include "UnitTest++.h"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include "core/socket_compat.h"

#include "../client.h"
#include "../config.h"
#include "../db_sqlite.h"
#include "../login.h"
#include "../login_rate_limiter.h"
#include "../packet.h"
#include "../socket.h"
#include "../sql.h"

namespace {

using Clock = LoginRateLimiter::Clock;
using TimePoint = LoginRateLimiter::TimePoint;

TimePoint MakeTime(int64_t seconds, int64_t millis = 0) {
    return TimePoint{std::chrono::seconds{seconds} + std::chrono::milliseconds{millis}};
}

TEST(LoginRateLimiter_BansIpAfterThreeFailedAttemptsForOneMinute) {
    LoginRateLimiter limiter;
    LoginRateLimiter::Config cfg;
    cfg.max_failed_attempts = 3;
    cfg.ban_duration = std::chrono::seconds{60};
    cfg.failure_window = std::chrono::seconds{300};

    const std::string ip = "192.168.1.10";
    std::chrono::seconds remaining{0};

    CHECK(!limiter.IsBanned(ip, MakeTime(0), &remaining));
    CHECK_EQUAL(0, remaining.count());

    auto r1 = limiter.RecordFailure(ip, MakeTime(0), cfg);
    CHECK_EQUAL(1u, r1.recent_failures);
    CHECK(!r1.banned_now);
    CHECK(!limiter.IsBanned(ip, MakeTime(1), &remaining));

    auto r2 = limiter.RecordFailure(ip, MakeTime(10), cfg);
    CHECK_EQUAL(2u, r2.recent_failures);
    CHECK(!r2.banned_now);
    CHECK(!limiter.IsBanned(ip, MakeTime(11), &remaining));

    auto r3 = limiter.RecordFailure(ip, MakeTime(20), cfg);
    CHECK_EQUAL(3u, r3.recent_failures);
    CHECK(r3.banned_now);
    CHECK_EQUAL(60, r3.ban_remaining.count());

    CHECK(limiter.IsBanned(ip, MakeTime(20), &remaining));
    CHECK_EQUAL(60, remaining.count());

    CHECK(limiter.IsBanned(ip, MakeTime(50), &remaining));
    CHECK_EQUAL(30, remaining.count());

    // Fractional second rounds up to 1s.
    CHECK(limiter.IsBanned(ip, MakeTime(79, 500), &remaining));
    CHECK_EQUAL(1, remaining.count());

    // Ban expires cleanly at t = 80s and removes entry.
    CHECK(!limiter.IsBanned(ip, MakeTime(80), &remaining));
    CHECK_EQUAL(0, remaining.count());
    CHECK_EQUAL(static_cast<size_t>(0), limiter.TrackedCount());

    // After ban expires, a single failure starts a fresh count rather than re-banning immediately.
    auto r_after = limiter.RecordFailure(ip, MakeTime(81), cfg);
    CHECK_EQUAL(1u, r_after.recent_failures);
    CHECK(!r_after.banned_now);
    CHECK(!limiter.IsBanned(ip, MakeTime(81)));
}

TEST(LoginRateLimiter_SuccessResetsFailureCount) {
    LoginRateLimiter limiter;
    LoginRateLimiter::Config cfg;

    const std::string ip = "10.0.0.5";
    CHECK(!limiter.RecordFailure(ip, MakeTime(0), cfg).banned_now);
    CHECK(!limiter.RecordFailure(ip, MakeTime(5), cfg).banned_now);

    limiter.RecordSuccess(ip);
    CHECK_EQUAL(static_cast<size_t>(0), limiter.TrackedCount());

    // Two more failures should not trigger a ban because the count was reset.
    auto r1 = limiter.RecordFailure(ip, MakeTime(10), cfg);
    CHECK_EQUAL(1u, r1.recent_failures);
    CHECK(!r1.banned_now);

    auto r2 = limiter.RecordFailure(ip, MakeTime(15), cfg);
    CHECK_EQUAL(2u, r2.recent_failures);
    CHECK(!r2.banned_now);

    auto r3 = limiter.RecordFailure(ip, MakeTime(20), cfg);
    CHECK_EQUAL(3u, r3.recent_failures);
    CHECK(r3.banned_now);
    CHECK(limiter.IsBanned(ip, MakeTime(20)));
}

TEST(LoginRateLimiter_IndependentTrackingPerIp) {
    LoginRateLimiter limiter;
    LoginRateLimiter::Config cfg;

    const std::string ip_a = "203.0.113.1";
    const std::string ip_b = "203.0.113.2";

    CHECK(!limiter.RecordFailure(ip_a, MakeTime(0), cfg).banned_now);
    CHECK(!limiter.RecordFailure(ip_a, MakeTime(1), cfg).banned_now);
    CHECK(limiter.RecordFailure(ip_a, MakeTime(2), cfg).banned_now);

    CHECK(limiter.IsBanned(ip_a, MakeTime(2)));
    CHECK(!limiter.IsBanned(ip_b, MakeTime(2)));

    auto rb = limiter.RecordFailure(ip_b, MakeTime(2), cfg);
    CHECK_EQUAL(1u, rb.recent_failures);
    CHECK(!rb.banned_now);
}

TEST(LoginRateLimiter_SlidingFailureWindowExpiresOldAttempts) {
    LoginRateLimiter limiter;
    LoginRateLimiter::Config cfg;
    cfg.max_failed_attempts = 3;
    cfg.ban_duration = std::chrono::seconds{60};
    cfg.failure_window = std::chrono::seconds{300};

    const std::string ip = "198.51.100.7";
    CHECK(!limiter.RecordFailure(ip, MakeTime(0), cfg).banned_now);
    CHECK(!limiter.RecordFailure(ip, MakeTime(100), cfg).banned_now);

    // At t = 300s, the attempt from t = 0s has expired; only 2 attempts remain in window.
    auto r3 = limiter.RecordFailure(ip, MakeTime(300), cfg);
    CHECK_EQUAL(2u, r3.recent_failures);
    CHECK(!r3.banned_now);
    CHECK(!limiter.IsBanned(ip, MakeTime(300)));

    // At t = 350s, attempts at 100, 300, 350 are all within 300s -> triggers ban.
    auto r4 = limiter.RecordFailure(ip, MakeTime(350), cfg);
    CHECK_EQUAL(3u, r4.recent_failures);
    CHECK(r4.banned_now);
    CHECK(limiter.IsBanned(ip, MakeTime(350)));
}

TEST(LoginRateLimiter_DisabledWhenThresholdOrDurationZero) {
    LoginRateLimiter limiter;
    const std::string ip = "192.0.2.42";

    LoginRateLimiter::Config zero_attempts;
    zero_attempts.max_failed_attempts = 0;
    zero_attempts.ban_duration = std::chrono::seconds{60};

    for (int32_t i = 0; i < 5; ++i) {
        auto res = limiter.RecordFailure(ip, MakeTime(i), zero_attempts);
        CHECK(!res.banned_now);
    }
    CHECK(!limiter.IsBanned(ip, MakeTime(5)));
    CHECK_EQUAL(static_cast<size_t>(0), limiter.TrackedCount());

    LoginRateLimiter::Config zero_duration;
    zero_duration.max_failed_attempts = 3;
    zero_duration.ban_duration = std::chrono::seconds{0};

    for (int32_t i = 0; i < 5; ++i) {
        auto res = limiter.RecordFailure(ip, MakeTime(10 + i), zero_duration);
        CHECK(!res.banned_now);
    }
    CHECK(!limiter.IsBanned(ip, MakeTime(15)));
    CHECK_EQUAL(static_cast<size_t>(0), limiter.TrackedCount());
}

TEST(LoginRateLimiter_PruneExpiredRemovesStaleEntries) {
    LoginRateLimiter limiter;
    LoginRateLimiter::Config cfg;
    cfg.max_failed_attempts = 3;
    cfg.ban_duration = std::chrono::seconds{60};
    cfg.failure_window = std::chrono::seconds{300};

    limiter.RecordFailure("10.0.0.1", MakeTime(0), cfg);
    limiter.RecordFailure("10.0.0.2", MakeTime(10), cfg);
    limiter.RecordFailure("10.0.0.3", MakeTime(20), cfg);
    limiter.RecordFailure("10.0.0.3", MakeTime(21), cfg);
    limiter.RecordFailure("10.0.0.3", MakeTime(22), cfg);
    CHECK_EQUAL(static_cast<size_t>(3), limiter.TrackedCount());

    // At t = 100s: 10.0.0.3's ban expired (22+60=82), while 10.0.0.1 and 10.0.0.2 are still inside 300s window.
    limiter.PruneExpired(MakeTime(100), cfg.failure_window);
    CHECK_EQUAL(static_cast<size_t>(2), limiter.TrackedCount());

    // At t = 400s: all remaining failure histories have expired.
    limiter.PruneExpired(MakeTime(400), cfg.failure_window);
    CHECK_EQUAL(static_cast<size_t>(0), limiter.TrackedCount());
}

class ClLoginRateLimitFixture {
public:
    bool saved_auto_register = false;
    uint32_t saved_proto_ver = 15;
    uint32_t saved_max_attempts = 3;
    uint32_t saved_ban_seconds = 60;
    uint32_t saved_window_seconds = 300;
    std::string saved_ip_filter_file;
    bool wsa_ok = false;

    ClLoginRateLimitFixture() {
        this->saved_auto_register = Config::AutoRegister;
        this->saved_proto_ver = Config::ProtocolVersion;
        this->saved_max_attempts = Config::LoginMaxFailedAttempts;
        this->saved_ban_seconds = Config::LoginBanSeconds;
        this->saved_window_seconds = Config::LoginFailureWindowSeconds;
        this->saved_ip_filter_file = Config::IpFilterFile;

        Config::AutoRegister = false;
        Config::ProtocolVersion = 15;
        Config::LoginMaxFailedAttempts = 3;
        Config::LoginBanSeconds = 60;
        Config::LoginFailureWindowSeconds = 300;
        Config::IpFilterFile = "";

        GetGlobalLoginRateLimiter().Clear();

        this->wsa_ok = (A2SocketStartup() == 0);

        auto database = std::make_unique<db::SqliteDatabase>(":memory:");
        CHECK(database->Open());
        CHECK(database->CreateTables());
        SQL_SetDatabase(std::move(database));
    }

    ~ClLoginRateLimitFixture() {
        SQL_Close();
        GetGlobalLoginRateLimiter().Clear();

        Config::AutoRegister = this->saved_auto_register;
        Config::ProtocolVersion = this->saved_proto_ver;
        Config::LoginMaxFailedAttempts = this->saved_max_attempts;
        Config::LoginBanSeconds = this->saved_ban_seconds;
        Config::LoginFailureWindowSeconds = this->saved_window_seconds;
        Config::IpFilterFile = this->saved_ip_filter_file;

        if (this->wsa_ok) {
            A2SocketCleanup();
        }
    }

    static bool CreateLoopbackPair(SOCKET* server_sock_out, SOCKET* client_sock_out) {
        SOCKET listener = socket(AF_INET, SOCK_STREAM, 0);
        if (listener == INVALID_SOCKET) {
            return false;
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = inet_addr("127.0.0.1");
        addr.sin_port = 0;

        if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
            listen(listener, 1) != 0) {
            A2CloseSocket(listener);
            return false;
        }

        socklen_t addr_len = sizeof(addr);
        if (getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &addr_len) != 0) {
            A2CloseSocket(listener);
            return false;
        }

        SOCKET client_sock = socket(AF_INET, SOCK_STREAM, 0);
        if (client_sock == INVALID_SOCKET) {
            A2CloseSocket(listener);
            return false;
        }

        if (connect(client_sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            A2CloseSocket(client_sock);
            A2CloseSocket(listener);
            return false;
        }

        sockaddr_in peer{};
        socklen_t peer_len = sizeof(peer);
        SOCKET server_sock = accept(listener, reinterpret_cast<sockaddr*>(&peer), &peer_len);
        A2CloseSocket(listener);
        if (server_sock == INVALID_SOCKET) {
            A2CloseSocket(client_sock);
            return false;
        }

        *server_sock_out = server_sock;
        *client_sock_out = client_sock;
        return true;
    }

    static ByteStream BuildLoginPacketV15(const std::string& login, const std::string& password) {
        ByteStream pack;
        pack << static_cast<uint8_t>(0x00);
        uint8_t header[0x40]{};
        pack.AppendData(header, sizeof(header));
        uint32_t meta = (15u << 24)
            | (static_cast<uint32_t>(GAMEMODE_Cooperative) << 16)
            | static_cast<uint32_t>(login.size() & 0xFFFFu);
        pack << meta;
        pack << (login + password);
        PACKET_Crypt(pack, 15);
        return pack;
    }

    static bool RecvPacket(SOCKET sock, ByteStream* out_pack) {
        if (!SOCK_WaitEvent(sock, 2000)) {
            return false;
        }
        return SOCK_ReceivePacket(sock, *out_pack, 15) == 0;
    }

    static bool RunLoginAttempt(
        const std::string& ip,
        const std::string& login,
        const std::string& password,
        uint8_t* out_packet_id,
        uint8_t* out_kick_reason) {
        SOCKET srv_sock = INVALID_SOCKET;
        SOCKET cli_sock = INVALID_SOCKET;
        if (!CreateLoopbackPair(&srv_sock, &cli_sock)) {
            return false;
        }

        Client conn{};
        conn.Flags = CLIENT_CONNECTED;
        conn.Socket = srv_sock;
        conn.Version = 0;
        conn.HisIP = ip;
        conn.HisPort = 12345;
        conn.HisAddr = ip + ":12345";

        ByteStream login_pack = BuildLoginPacketV15(login, password);
        bool login_ok = CL_Login(&conn, login_pack);

        ByteStream reply;
        if (RecvPacket(cli_sock, &reply)) {
            uint8_t pkt_id = 0;
            reply >> pkt_id;
            if (out_packet_id != nullptr) {
                *out_packet_id = pkt_id;
            }
            if (pkt_id == 0x0B && out_kick_reason != nullptr) {
                uint8_t reason = 0;
                reply >> reason;
                *out_kick_reason = reason;
            }
        }

        A2CloseSocket(srv_sock);
        A2CloseSocket(cli_sock);
        return login_ok;
    }
};

TEST_FIXTURE(ClLoginRateLimitFixture, ClLoginBansIpAfterThreeFailuresAndBlocksValidCredentials) {
    CHECK(Login_Create("alice", "secret"));

    const std::string attacker_ip = "10.20.30.40";
    const std::string other_ip = "10.20.30.41";

    uint8_t pkt_id = 0;
    uint8_t kick_reason = 0;

    // 1st failure: wrong password.
    CHECK(!RunLoginAttempt(attacker_ip, "alice", "wrong1", &pkt_id, &kick_reason));
    CHECK_EQUAL(0x0Bu, static_cast<uint32_t>(pkt_id));
    CHECK_EQUAL(static_cast<uint32_t>(P_WRONG_CREDENTIALS), static_cast<uint32_t>(kick_reason));
    CHECK(!GetGlobalLoginRateLimiter().IsBanned(attacker_ip, Clock::now()));

    // 2nd failure: non-existent login.
    pkt_id = 0;
    kick_reason = 0;
    CHECK(!RunLoginAttempt(attacker_ip, "unknown_user", "whatever", &pkt_id, &kick_reason));
    CHECK_EQUAL(0x0Bu, static_cast<uint32_t>(pkt_id));
    CHECK_EQUAL(static_cast<uint32_t>(P_WRONG_CREDENTIALS), static_cast<uint32_t>(kick_reason));
    CHECK(!GetGlobalLoginRateLimiter().IsBanned(attacker_ip, Clock::now()));

    // 3rd failure: wrong password -> triggers 60s IP ban.
    pkt_id = 0;
    kick_reason = 0;
    CHECK(!RunLoginAttempt(attacker_ip, "alice", "wrong3", &pkt_id, &kick_reason));
    CHECK_EQUAL(0x0Bu, static_cast<uint32_t>(pkt_id));
    CHECK_EQUAL(static_cast<uint32_t>(P_WRONG_CREDENTIALS), static_cast<uint32_t>(kick_reason));
    CHECK(GetGlobalLoginRateLimiter().IsBanned(attacker_ip, Clock::now()));

    // 4th attempt from banned IP fails with P_IP_BLOCKED even with the right password.
    pkt_id = 0;
    kick_reason = 0;
    CHECK(!RunLoginAttempt(attacker_ip, "alice", "secret", &pkt_id, &kick_reason));
    CHECK_EQUAL(0x0Bu, static_cast<uint32_t>(pkt_id));
    CHECK_EQUAL(static_cast<uint32_t>(P_IP_BLOCKED), static_cast<uint32_t>(kick_reason));

    // Another IP can still log in normally with valid credentials (receives 0xCE character list).
    pkt_id = 0;
    kick_reason = 0;
    CHECK(RunLoginAttempt(other_ip, "alice", "secret", &pkt_id, &kick_reason));
    CHECK_EQUAL(0xCEu, static_cast<uint32_t>(pkt_id));
}

} // namespace
