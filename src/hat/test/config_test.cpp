#include "UnitTest++.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../config.h"
#include "../server.h"
#include "core/binary_file.h"
#include "core/dir_finder.h"
#include "core/fs_util.h"
#include "core/parse_util.h"
#include "core/platform_compat.h"
#include "core/text_file.h"

namespace {

class ConfigTestFixture {
public:
    std::filesystem::path root_dir;
    std::vector<HatServer*> saved_servers;
    std::string saved_base_dir;
    uint32_t saved_login_max_failed = 3;
    uint32_t saved_login_ban_seconds = 60;
    uint32_t saved_login_window_seconds = 300;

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
    CHECK_EQUAL(5u, Config::LoginMaxFailedAttempts);
    CHECK_EQUAL(120u, Config::LoginBanSeconds);
    CHECK_EQUAL(600u, Config::LoginFailureWindowSeconds);
}

TEST_FIXTURE(ConfigTestFixture, FsResolvePathHandlesCaseMismatchAndBackslashes) {
    this->WriteFile("Maps/SubDir/Quest1.alm", "hello-map");

    const std::string lower_bs = (this->root_dir / "maps").string() + "\\subdir\\quest1.alm";
    const std::string upper_fs = (this->root_dir / "MAPS/SUBDIR/QUEST1.ALM").string();

    CHECK(FsExists(lower_bs.c_str()));
    CHECK(FsIsRegularFile(upper_fs.c_str()));

    DiskFile df;
    CHECK(df.Open(lower_bs.c_str(), BinaryFile::kRead));
    CHECK_EQUAL(static_cast<uint64_t>(9), df.GetLength());
    df.Close();

    TextFile tf;
    CHECK(tf.Open(upper_fs.c_str(), TextFile::kRead));
    std::string line;
    CHECK(tf.ReadString(line));
    CHECK_EQUAL("hello-map", line);
    tf.Close();

    const std::string mask = (this->root_dir / "maps").string() + "\\subdir\\*.ALM";
    const std::vector<DirEntry> matches = FindMatchingFiles(mask);
    REQUIRE CHECK_EQUAL(static_cast<size_t>(1), matches.size());
    CHECK_EQUAL("Quest1.alm", matches[0].filename);
}

TEST_FIXTURE(ConfigTestFixture, FsResolvePathResolvesExistingParentForNewFile) {
    std::filesystem::create_directories(this->root_dir / "Logs");
    const std::string new_log = (this->root_dir / "logs").string() + "\\NewServer.log";

    TextFile tf;
    CHECK(tf.Open(new_log.c_str(), TextFile::kWrite));
    tf.WriteString("ok\n");
    tf.Close();

    CHECK(std::filesystem::exists(this->root_dir / "Logs" / "NewServer.log"));
}

TEST_FIXTURE(ConfigTestFixture, ReadConfigLoadsMixedCaseServersAndIncludes) {
    this->WriteFile("Common/Shared.cfg",
        "[Settings]\n"
        "Description = \"MixedCase\"\n");
    this->WriteFile("Server1/Server.cfg",
        "!include ..\\common\\shared.cfg\n"
        "[Settings]\n"
        "ServerID = 3\n"
        "[Network]\n"
        "IPAddress = \"127.0.0.1:8005\"\n"
        "IPAddress2 = \"127.0.0.1:8006\"\n");

    std::filesystem::path hat_cfg = this->WriteFile("redhat.cfg",
        "[Servers]\n"
        "server1\\server.cfg\n");

    CHECK(ReadConfig(hat_cfg.string()));
    REQUIRE CHECK_EQUAL(static_cast<size_t>(1), Servers.size());
    CHECK_EQUAL(3, static_cast<int32_t>(Servers[0]->Number));
    CHECK_EQUAL("MixedCase", Servers[0]->Name);
    CHECK_EQUAL(8005, static_cast<int32_t>(Servers[0]->Port));
}

TEST(A2RandMatchesMsvc15BitRange) {
    A2Srand(1u);
    CHECK_EQUAL(41, A2Rand());
    CHECK_EQUAL(18467, A2Rand());
    CHECK_EQUAL(6334, A2Rand());
    CHECK_EQUAL(26500, A2Rand());
    CHECK_EQUAL(19169, A2Rand());

    for (int i = 0; i < 10000; ++i) {
        int32_t v = A2Rand();
        CHECK(v >= 0 && v <= 0x7FFF);
    }
}

TEST_FIXTURE(ConfigTestFixture, ReadConfigHandlesEmptyAndLoneQuoteValues) {
    std::filesystem::path empty_cfg = this->WriteFile("empty_val.cfg",
        "[Settings.Base]\n"
        "ControlDirectory =\n");
    CHECK(ReadConfig(empty_cfg.string()));

    std::filesystem::path lone_quote_cfg = this->WriteFile("lone_quote.cfg",
        "[Settings.Base]\n"
        "ControlDirectory = \"\n");
    CHECK(!ReadConfig(lone_quote_cfg.string()));
}

TEST(ParseDurationSecondsSupportsSuffixesAndBareNumbers) {
    uint32_t sec = 0;

    CHECK(ParseDurationSeconds("3m", 3600, &sec));
    CHECK_EQUAL(180u, sec);

    CHECK(ParseDurationSeconds("1h", 3600, &sec));
    CHECK_EQUAL(3600u, sec);

    CHECK(ParseDurationSeconds("45s", 3600, &sec));
    CHECK_EQUAL(45u, sec);

    CHECK(ParseDurationSeconds("2H", 3600, &sec));
    CHECK_EQUAL(7200u, sec);

    CHECK(ParseDurationSeconds("10M", 3600, &sec));
    CHECK_EQUAL(600u, sec);

    CHECK(ParseDurationSeconds("90S", 3600, &sec));
    CHECK_EQUAL(90u, sec);

    CHECK(ParseDurationSeconds("1.5h", 3600, &sec));
    CHECK_EQUAL(5400u, sec);

    CHECK(ParseDurationSeconds("2.5m", 3600, &sec));
    CHECK_EQUAL(150u, sec);

    CHECK(ParseDurationSeconds(".5h", 3600, &sec));
    CHECK_EQUAL(1800u, sec);

    CHECK(ParseDurationSeconds("1.43", 3600, &sec));
    CHECK_EQUAL(5148u, sec);

    CHECK(ParseDurationSeconds("2", 3600, &sec));
    CHECK_EQUAL(7200u, sec);

    CHECK(ParseDurationSeconds("5", 60, &sec));
    CHECK_EQUAL(300u, sec);

    CHECK(ParseDurationSeconds("1h30m", 3600, &sec));
    CHECK_EQUAL(5400u, sec);

    CHECK(ParseDurationSeconds("1h 30m 15s", 3600, &sec));
    CHECK_EQUAL(5415u, sec);

    CHECK(ParseDurationSeconds(" 3 m ", 3600, &sec));
    CHECK_EQUAL(180u, sec);

    CHECK(ParseDurationSeconds("0", 3600, &sec));
    CHECK_EQUAL(0u, sec);

    CHECK(ParseDurationSeconds("0s", 3600, &sec));
    CHECK_EQUAL(0u, sec);

    // Invalid inputs.
    CHECK(!ParseDurationSeconds("", 3600, &sec));
    CHECK(!ParseDurationSeconds("   ", 3600, &sec));
    CHECK(!ParseDurationSeconds("abc", 3600, &sec));
    CHECK(!ParseDurationSeconds("3x", 3600, &sec));
    CHECK(!ParseDurationSeconds("3ms", 3600, &sec));
    CHECK(!ParseDurationSeconds("-5m", 3600, &sec));
    CHECK(!ParseDurationSeconds("h", 3600, &sec));
    CHECK(!ParseDurationSeconds(".", 3600, &sec));
    CHECK(!ParseDurationSeconds(".h", 3600, &sec));
    CHECK(!ParseDurationSeconds("1.2.3", 3600, &sec));
    CHECK(!ParseDurationSeconds("1h30", 3600, &sec));
    CHECK(!ParseDurationSeconds("1 2", 3600, &sec));
    CHECK(!ParseDurationSeconds("999999999h", 3600, &sec));
    CHECK(!ParseDurationSeconds("3m", 3600, nullptr));
}

} // namespace
