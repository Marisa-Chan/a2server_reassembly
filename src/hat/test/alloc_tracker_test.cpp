#include "UnitTest++.h"

#include "core/alloc_tracker.h"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

#ifdef A2_LEAK_TRACKER
__declspec(noinline) uint8_t* AllocateMarkerBlock() {
    return new uint8_t[4096];
}
#endif

} // namespace

SUITE(AllocTrackerTest) {

TEST(CheckpointTracksLiveAndFreedAllocations) {
#ifdef A2_LEAK_TRACKER
    alloc_tracker::Checkpoint before = alloc_tracker::CaptureCheckpoint();

    uint8_t* block = AllocateMarkerBlock();
    alloc_tracker::Stats during = alloc_tracker::GetStats();
    CHECK(during.live_count > before.stats.live_count);
    CHECK(during.live_bytes >= before.stats.live_bytes + 4096);

    delete[] block;
    alloc_tracker::Stats after = alloc_tracker::GetStats();
    CHECK_EQUAL(before.stats.live_count, after.live_count);
    CHECK_EQUAL(before.stats.live_bytes, after.live_bytes);
#else
    alloc_tracker::Checkpoint cp = alloc_tracker::CaptureCheckpoint();
    CHECK_EQUAL(0u, cp.seq);
#endif
}

TEST(DumpLeaksSinceSymbolizesStack) {
#ifdef A2_LEAK_TRACKER
    alloc_tracker::Checkpoint before = alloc_tracker::CaptureCheckpoint();
    uint8_t* block = AllocateMarkerBlock();

    const char* tmp_path = "alloc_tracker_test_dump.tmp";
    std::remove(tmp_path);
    alloc_tracker::SetReportPath(tmp_path);
    uint64_t live_since = alloc_tracker::DumpLeaksSince(before, "unit-test-live", 10);
    alloc_tracker::SetReportPath(nullptr);

    delete[] block;

    CHECK(live_since >= 1u);

    {
        std::ifstream ifs(tmp_path);
        std::ostringstream oss;
        oss << ifs.rdbuf();
        std::string report = oss.str();
        CHECK(report.find("4096 bytes") != std::string::npos);
        CHECK(report.find("AllocateMarkerBlock") != std::string::npos);
        CHECK(report.find("alloc_tracker_test.cpp") != std::string::npos);
    }
    std::remove(tmp_path);
#endif
}

TEST(VectorAllocAndFreeIsBalanced) {
#ifdef A2_LEAK_TRACKER
    alloc_tracker::Checkpoint before = alloc_tracker::CaptureCheckpoint();
    {
        std::vector<int32_t> values(1024, 42);
        CHECK_EQUAL(1024u, values.size());
    }
    alloc_tracker::Stats after = alloc_tracker::GetStats();
    CHECK_EQUAL(before.stats.live_count, after.live_count);
    CHECK_EQUAL(before.stats.live_bytes, after.live_bytes);
#endif
}

} // SUITE(AllocTrackerTest)
