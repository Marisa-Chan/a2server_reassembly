#include "UnitTest++.h"

#include <cstdint>
#include <string>
#include <vector>
#include "core/socket_compat.h"

#include "../config.h"
#include "../listener.h"
#include "../socket.h"
#include "../utils.h"

namespace {

struct ScopedHatLogCapture {
    unsigned long prev_level;
    std::string prev_log_file;
    std::vector<std::string> lines;

    ScopedHatLogCapture()
        : prev_level(Config::LogLevel), prev_log_file(Config::LogFile) {
        Config::LogFile.clear();
        Config::LogLevel = LOG_Trivial;
        SetHatLogCallback(
            [this](unsigned long /*level*/, const std::string& line) {
                this->lines.push_back(line);
            },
            false);
    }

    ~ScopedHatLogCapture() {
        SetHatLogCallback(nullptr, true);
        Config::LogLevel = this->prev_level;
        Config::LogFile = this->prev_log_file;
    }

    bool Contains(const std::string& needle) const {
        for (const std::string& line : this->lines) {
            if (line.find(needle) != std::string::npos) {
                return true;
            }
        }
        return false;
    }
};

struct ScopedWinsock {
    bool ok = false;

    ScopedWinsock() {
        this->ok = (A2SocketStartup() == 0);
    }

    ~ScopedWinsock() {
        if (this->ok) {
            A2SocketCleanup();
        }
    }
};

TEST(SocketListenConnectAcceptAndBindErrorLog) {
    ScopedWinsock wsa;
    REQUIRE CHECK(wsa.ok);

    ScopedHatLogCapture capture;

    int32_t wsa_err = -1;
    SOCKET listener = SOCK_Listen("127.0.0.1", 0, "hat:test", &wsa_err);
    REQUIRE CHECK(listener != SERR_NOTCREATED);
    CHECK_EQUAL(0, wsa_err);
    CHECK(capture.Contains("[tcp:hat:test] SOCK_Listen: listening on 127.0.0.1:"));

    sockaddr_in bound = {};
    socklen_t bound_len = sizeof(bound);
    REQUIRE CHECK_EQUAL(0, getsockname(listener, reinterpret_cast<sockaddr*>(&bound), &bound_len));
    uint16_t port = ntohs(bound.sin_port);
    REQUIRE CHECK(port != 0);

    // Binding the same port again should fail and log bind failure with EADDRINUSE / WSAEADDRINUSE.
    int32_t dup_err = 0;
    SOCKET dup_listener = SOCK_Listen("127.0.0.1", port, "hat:dup", &dup_err);
    CHECK_EQUAL(static_cast<SOCKET>(SERR_NOTCREATED), dup_listener);
#ifdef _WIN32
    const int32_t expected_in_use = WSAEADDRINUSE;
#else
    const int32_t expected_in_use = EADDRINUSE;
#endif
    CHECK_EQUAL(expected_in_use, dup_err);
    CHECK(capture.Contains("[tcp:hat:dup] SOCK_Listen: bind(127.0.0.1:"));
    CHECK(capture.Contains(std::to_string(expected_in_use)));

    // Connect and accept should log both sides.
    int32_t conn_err = -1;
    SOCKET client = SOCK_Connect("127.0.0.1", port, 0, "hat:client-test", &conn_err);
    REQUIRE CHECK(client != SERR_NOTCREATED);
    CHECK_EQUAL(0, conn_err);
    CHECK(capture.Contains("[tcp:hat:client-test] SOCK_Connect: connected "));

    sockaddr_in peer = {};
    SOCKET accepted = SOCK_Accept(listener, peer, "hat:test");
    REQUIRE CHECK(accepted != SERR_NOTCREATED);
    CHECK(capture.Contains("[tcp:hat:test] SOCK_Accept: accepted 127.0.0.1:"));

    SOCK_Destroy(accepted);
    SOCK_Destroy(client);
    SOCK_Destroy(listener);
}

TEST(NetInitExLogsListenLifecycleAndFailureDetails) {
    ScopedWinsock wsa;
    REQUIRE CHECK(wsa.ok);

    const std::string prev_iaddr = Config::IHatAddress;
    const unsigned short prev_iport = Config::IHatPort;
    const std::string prev_addr = Config::HatAddress;
    const unsigned short prev_port = Config::HatPort;

    {
        ScopedHatLogCapture capture;
        Config::IHatAddress = "127.0.0.1";
        Config::IHatPort = 0;
        Config::HatAddress = "127.0.0.1";
        Config::HatPort = 0;

        std::string err;
        REQUIRE CHECK(Net_InitEx(false, &err));
        CHECK(err.empty());
        CHECK(capture.Contains("[tcp:hat] Net_InitEx (pid="));
        CHECK(capture.Contains("[tcp:hat:server] SOCK_Listen: listening on 127.0.0.1:"));
        CHECK(capture.Contains("[tcp:hat:client] SOCK_Listen: listening on 127.0.0.1:"));

        Net_Quit();
        CHECK(capture.Contains("[tcp:hat:client] Net_Quit: closing listener"));
        CHECK(capture.Contains("[tcp:hat:server] Net_Quit: closing listener"));
    }

    // Occupy a port and verify Net_InitEx reports the WinSock error in error_out and logs.
    {
        SOCKET blocker = SOCK_Listen("127.0.0.1", 0, "hat:blocker");
        REQUIRE CHECK(blocker != SERR_NOTCREATED);
        sockaddr_in bound = {};
        socklen_t bound_len = sizeof(bound);
        REQUIRE CHECK_EQUAL(0, getsockname(blocker, reinterpret_cast<sockaddr*>(&bound), &bound_len));
        uint16_t busy_port = ntohs(bound.sin_port);

        ScopedHatLogCapture capture;
        Config::IHatAddress = "127.0.0.1";
        Config::IHatPort = busy_port;
        Config::HatAddress = "127.0.0.1";
        Config::HatPort = 0;

        std::string err;
        CHECK(!Net_InitEx(false, &err));
#ifdef _WIN32
        const std::string expected_code = std::to_string(WSAEADDRINUSE);
#else
        const std::string expected_code = std::to_string(EADDRINUSE);
#endif
        CHECK(err.find(expected_code) != std::string::npos);
        CHECK(capture.Contains("[tcp:hat:server] SOCK_Listen: bind(127.0.0.1:"));

        SOCK_Destroy(blocker);
    }

    Config::IHatAddress = prev_iaddr;
    Config::IHatPort = prev_iport;
    Config::HatAddress = prev_addr;
    Config::HatPort = prev_port;
}

} // namespace
