#pragma once

#include <cstdint>


struct Perf {
    int64_t begin; // These are likely `LARGE_INTEGER` in the original code, but I don't want to include Windows headers here.
    int64_t end;
    int64_t freq64;
    uint32_t period;
    uint32_t cnt;
    uint32_t freq;
    uint8_t gap_0x24[4];
    int64_t period64;

public:
    Perf(); // 599f90 (client: 569280)
    void Begin(); // 599fd0 (client: 5692c0)
    void End(); // 5b6e50 (client: 584f10)
};

enum class PerfBucket : uint32_t {
    kStep = 0,
    kPackets,
    kObjects,
    kUnits,
    kNetFlush,
    kWorld,
    kWorldPresence,
    kWorldTriggers,
    kWorldAi,
    kPlayers,
    kPathCoarse,
    kPathLocal,
    kPathBuilding,
    kCount,
};

struct PerfBucketStats {
    int64_t total_qpc = 0;
    int64_t max_qpc = 0;
    uint32_t calls = 0;
};

class ServerPerfTrace {
public:
    static constexpr int64_t kWindowMs = 10000;

    bool IsEnabled() const {
        return this->enabled;
    }
    void SetEnabled(bool enable);
    void Record(PerfBucket bucket, int64_t elapsed_qpc);
    void MaybeFlush();

    static int64_t NowQpc();

private:
    void ResetWindow(int64_t now_qpc);
    void EmitReport(int64_t elapsed_qpc);

    bool enabled = false;
    int64_t freq = 0;
    int64_t window_start_qpc = 0;
    PerfBucketStats buckets[static_cast<uint32_t>(PerfBucket::kCount)] = {};
};

extern ServerPerfTrace g_ServerPerf;

class ScopedPerfSample {
public:
    explicit ScopedPerfSample(PerfBucket bucket)
        : bucket(bucket), start_qpc(0) {
        if (g_ServerPerf.IsEnabled()) {
            this->start_qpc = ServerPerfTrace::NowQpc();
        }
    }

    ~ScopedPerfSample() {
        if (this->start_qpc != 0) {
            g_ServerPerf.Record(this->bucket, ServerPerfTrace::NowQpc() - this->start_qpc);
        }
    }

    ScopedPerfSample(const ScopedPerfSample&) = delete;
    ScopedPerfSample& operator=(const ScopedPerfSample&) = delete;

private:
    PerfBucket bucket;
    int64_t start_qpc;
};
