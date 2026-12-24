#include "UnitTest++.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "core/alloc_tracker.h"
#include "core/byte_stream.h"
#include "../CCharacter.h"
#include "../client.h"
#include "../config.h"
#include "../server.h"
#include "../session.h"
#include "../version.h"

using BinaryStream = ByteStream;
using Archive = ByteStream;

SUITE(HatLeakRegressionTest) {

TEST(VersionSessionsAreBoundedAndCleared) {
    V_ClearSessions();
    alloc_tracker::Checkpoint before = alloc_tracker::CaptureCheckpoint();

    uint32_t last_id = 0;
    for (uint32_t i = 0; i < 6000; ++i) {
        last_id = V_AddSession(0x10000u + i);
    }

    CHECK(V_SessionCount() <= 4096u);
    CHECK_EQUAL(0x10000u + 5999u, V_GetSession(last_id));
    CHECK_EQUAL(0u, V_GetSession(0));

    V_ClearSessions();
    CHECK_EQUAL(0u, V_SessionCount());

#ifdef A2_LEAK_TRACKER
    alloc_tracker::Stats after = alloc_tracker::GetStats();
    CHECK_EQUAL(before.stats.live_count, after.live_count);
    CHECK_EQUAL(before.stats.live_bytes, after.live_bytes);
#endif
}

TEST(SessionDeleteFromBeginningAndClear) {
    SESSION_Clear();

    SESSION_AddLogin(1, 2);
    SESSION_AddLogin(3, 4);
    SESSION_SetLogin(1, 2, 99);
    CHECK_EQUAL(2u, SESSION_Count());
    CHECK_EQUAL(99u, SESSION_GetLogin(1, 2));

    // Previously decremented iterator before begin() when erasing first element.
    SESSION_DelLogin(1, 2);
    CHECK_EQUAL(1u, SESSION_Count());
    CHECK_EQUAL(0xFFFFFFFFu, SESSION_GetLogin(1, 2));

    SESSION_DelLogin(3, 4);
    CHECK_EQUAL(0u, SESSION_Count());

    SESSION_Clear();
}

TEST(ArchiveStreamRoundTripHasNoArrayDeleteMismatch) {
    alloc_tracker::Checkpoint before = alloc_tracker::CaptureCheckpoint();

    {
        Archive out_ar;
        uint32_t v1 = 0x12345678u;
        uint32_t v2 = 0xCAFEBABEu;
        out_ar << v1 << v2;

        std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
        out_ar.SaveToStream(ss);

        Archive in_ar;
        in_ar.LoadFromStream(ss);
        uint32_t r1 = 0;
        uint32_t r2 = 0;
        in_ar >> r1 >> r2;
        CHECK_EQUAL(v1, r1);
        CHECK_EQUAL(v2, r2);
    }

#ifdef A2_LEAK_TRACKER
    alloc_tracker::Stats after = alloc_tracker::GetStats();
    CHECK_EQUAL(before.stats.mismatch_count, after.mismatch_count);
    CHECK_EQUAL(before.stats.unknown_free_count, after.unknown_free_count);
#endif
}

TEST(ReadConfigFailureAndIncludeDoNotLeakHatServers) {
    std::vector<HatServer*> saved_servers = Servers;
    Servers.clear();
    std::string saved_base = Config::BaseDir;

    auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("a2_hat_leak_cfg_" + std::to_string(static_cast<uint64_t>(tick)));
    std::filesystem::create_directories(dir);

    std::filesystem::path bad_cfg = dir / "bad.cfg";
    {
        std::ofstream out(bad_cfg, std::ios::out | std::ios::trunc);
        out << "[server.1]\n"
            << "Name = \"One\"\n"
            << "!include \"missing.cfg\"\n"
            << "[server.2]\n"
            << "Name = \"unterminated\n";
    }

    // Warm up string/vector globals before checkpoint.
    CHECK(!ReadConfig(bad_cfg.string()));
    CHECK_EQUAL(0u, Servers.size());

    alloc_tracker::Checkpoint before = alloc_tracker::CaptureCheckpoint();
    for (int32_t i = 0; i < 5; ++i) {
        CHECK(!ReadConfig(bad_cfg.string()));
        CHECK_EQUAL(0u, Servers.size());
    }

#ifdef A2_LEAK_TRACKER
    alloc_tracker::Stats after = alloc_tracker::GetStats();
    CHECK_EQUAL(before.stats.live_count, after.live_count);
    CHECK_EQUAL(before.stats.live_bytes, after.live_bytes);
#endif

    Servers = saved_servers;
    Config::BaseDir = saved_base;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

TEST(BinaryStreamRejects32BitSizeWraparound) {
    BinaryStream src;
    src.WriteUInt32(0x11223344u);
    src.WriteUInt32(0xFFFFFFFFu);
    src.Seek(4);

    BinaryStream dst;
    CHECK(!dst.LoadFromStream(src, 0xFFFFFFFFu));
    CHECK_EQUAL(std::string(""), src.ReadFixedString(0xFFFFFFFFu));

    src.Seek(4);
    CHECK_EQUAL(std::string(""), src.ReadBigString());
}

TEST(CharacterLoadFromBufferRejectsTruncatedBlobs) {
    CCharacter chr;
    char tiny[2] = { 0x01, 0x02 };
    CHECK(!chr.LoadFromBuffer(tiny, sizeof(tiny)));

    // Valid signature + 0xAAAAAAAA header claiming ssiz=52, but truncated payload.
    char trunc[24] = {};
    uint32_t sig = 0x04507989u;
    uint32_t ssig = 0xAAAAAAAAu;
    uint32_t ssiz = 52u;
    memcpy(trunc + 0, &sig, 4);
    memcpy(trunc + 4, &ssig, 4);
    memcpy(trunc + 8, &ssiz, 4);
    CHECK(!chr.LoadFromBuffer(trunc, sizeof(trunc)));
}

TEST(CheckNicknameRejectsEmptyStringWithoutUnderflow) {
    CHECK(CheckNickname("", 1, false) != 0);
    CHECK(CheckNickname_creation("", 1, false) != 0);
}

} // SUITE(HatLeakRegressionTest)
