#include "UnitTest++.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../config.h"
#include "../server.h"

namespace {

class ConfigTestFixture {
public:
    std::filesystem::path root_dir;
    std::vector<HatServer*> saved_servers;
    std::string saved_base_dir;
    unsigned long saved_login_max_failed = 3;
    unsigned long saved_login_ban_seconds = 60;
    unsigned long saved_login_window_seconds = 300;

    ConfigTestFixture() {
        this->saved_servers = Servers;
        Servers.clear();
        this->saved_base_dir = Config::BaseDir;
        this->saved_login_max_failed = Config::LoginMaxFailedAttempts;
        this->saved_login_ban_seconds = Config::LoginBanSeconds;
        this->saved_login_window_seconds = Config::LoginFailureWindowSeconds;

        auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        this->root_dir = std::filesystem::temp_directory_path() /
            ("a2_hat_cfg_test_" + std::to_string(static_cast<uint64_t>(tick)));
        std::filesystem::create_directories(this->root_dir);
    }

    ~ConfigTestFixture() {
        for (HatServer* srv : Servers) {
            delete srv;
        }
        Servers = this->saved_servers;
        Config::BaseDir = this->saved_base_dir;
        Config::LoginMaxFailedAttempts = this->saved_login_max_failed;
        Config::LoginBanSeconds = this->saved_login_ban_seconds;
        Config::LoginFailureWindowSeconds = this->saved_login_window_seconds;

        std::error_code ec;
        std::filesystem::remove_all(this->root_dir, ec);
    }

    std::filesystem::path WriteFile(const std::string& rel_path, const std::string& content) {
        std::filesystem::path full = this->root_dir / rel_path;
        std::filesystem::create_directories(full.parent_path());
        std::ofstream out(full, std::ios::out | std::ios::trunc);
        out << content;
        out.close();
        return full;
    }
};

TEST_FIXTURE(ConfigTestFixture, ServerSectionAutoFillsFromConfigAndRespectsOverrides) {
    this->WriteFile("Server1/common_net.cfg",
        "[Network]\n"
        "IPAddress = \"127.0.0.1:8001\"\n"
        "IPAddress2 = \"127.0.0.1:8002\"\n");

    this->WriteFile("Server1/server.cfg",
        "[Settings]\n"
        "Description = \"Alpha #1\"\n"
        "ServerID = 1\n"
        "!include \"common_net.cfg\"\n");

    this->WriteFile("Server2/server.cfg",
        "[Settings]\n"
        "Description = Retail Two\n"
        "ServerID = 2\n"
        "IPAddress = 127.0.0.1:8003\n"
        "IPAddress2 = 127.0.0.1:8004\n");

    std::filesystem::path hat_cfg = this->WriteFile("redhat.cfg",
        "[Server.1]\n"
        "Config = \"Server1\\server.cfg\"\n"
        "\n"
        "[Server.2]\n"
        "Name = \"Custom #2\"\n"
        "ServerAddr = \"10.0.0.5:9003\"\n"
        "Config = \"Server2\\server.cfg\"\n");

    CHECK(ReadConfig(hat_cfg.string()));
    REQUIRE CHECK_EQUAL(static_cast<size_t>(2), Servers.size());

    HatServer* s1 = Servers[0];
    CHECK_EQUAL(1, static_cast<int32_t>(s1->Number));
    CHECK_EQUAL("Alpha #1", s1->Name);
    CHECK_EQUAL("127.0.0.1", s1->Address);
    CHECK_EQUAL(8001, static_cast<int32_t>(s1->Port));
    CHECK_EQUAL("127.0.0.1", s1->IAddress);
    CHECK_EQUAL(8002, static_cast<int32_t>(s1->IPort));
    CHECK_EQUAL((this->root_dir / "Server1" / "server.cfg").lexically_normal().string(), s1->ConfigPath);

    HatServer* s2 = Servers[1];
    CHECK_EQUAL(2, static_cast<int32_t>(s2->Number));
    CHECK_EQUAL("Custom #2", s2->Name);
    CHECK_EQUAL("10.0.0.5", s2->Address);
    CHECK_EQUAL(9003, static_cast<int32_t>(s2->Port));
    CHECK_EQUAL("127.0.0.1", s2->IAddress);
    CHECK_EQUAL(8004, static_cast<int32_t>(s2->IPort));
    CHECK_EQUAL((this->root_dir / "Server2" / "server.cfg").lexically_normal().string(), s2->ConfigPath);
}

TEST_FIXTURE(ConfigTestFixture, ServersListSectionAutoPopulatesFromServerConfigs) {
    this->WriteFile("Server1/server.cfg",
        "[Settings]\n"
        "Description = \"#1\"\n"
        "ServerID = 1\n"
        "[Network]\n"
        "IPAddress = \"127.0.0.1:8001\"\n"
        "IPAddress2 = \"127.0.0.1:8002\"\n");

    this->WriteFile("Server2/server.cfg",
        "[Settings]\n"
        "ServerID = 7\n"
        "[Network]\n"
        "IPAddress = \"127.0.0.1:8013\"\n"
        "IPAddress2 = \"127.0.0.1:8014\"\n");

    this->WriteFile("ServerNoId/server.cfg",
        "[Settings]\n"
        "Description = \"Missing ID\"\n");

    std::filesystem::path hat_cfg = this->WriteFile("redhat.cfg",
        "[Servers]\n"
        "Server1\\server.cfg\n"
        "\"Server2\\server.cfg\" # inline comment\n"
        "ServerNoId\\server.cfg\n"
        "DoesNotExist\\server.cfg\n");

    CHECK(ReadConfig(hat_cfg.string()));
    REQUIRE CHECK_EQUAL(static_cast<size_t>(2), Servers.size());

    HatServer* s1 = Servers[0];
    CHECK_EQUAL(1, static_cast<int32_t>(s1->Number));
    CHECK_EQUAL("#1", s1->Name);
    CHECK_EQUAL("127.0.0.1", s1->Address);
    CHECK_EQUAL(8001, static_cast<int32_t>(s1->Port));
    CHECK_EQUAL("127.0.0.1", s1->IAddress);
    CHECK_EQUAL(8002, static_cast<int32_t>(s1->IPort));

    HatServer* s2 = Servers[1];
    CHECK_EQUAL(7, static_cast<int32_t>(s2->Number));
    CHECK_EQUAL("Server 7", s2->Name);
    CHECK_EQUAL("127.0.0.1", s2->Address);
    CHECK_EQUAL(8013, static_cast<int32_t>(s2->Port));
    CHECK_EQUAL("127.0.0.1", s2->IAddress);
    CHECK_EQUAL(8014, static_cast<int32_t>(s2->IPort));
}

TEST_FIXTURE(ConfigTestFixture, ParsesLoginRateLimitSettings) {
    std::filesystem::path hat_cfg = this->WriteFile("redhat.cfg",
        "[Settings.Network]\n"
        "LoginMaxFailedAttempts = 5\n"
        "LoginBanSeconds = 120\n"
        "LoginFailureWindowSeconds = 600\n");

    CHECK(ReadConfig(hat_cfg.string()));
    CHECK_EQUAL(5ul, Config::LoginMaxFailedAttempts);
    CHECK_EQUAL(120ul, Config::LoginBanSeconds);
    CHECK_EQUAL(600ul, Config::LoginFailureWindowSeconds);
}

} // namespace
