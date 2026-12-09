#include "perf.h"

#include <windows.h>
#include <cstring>

#include "director.h"
#include "patch/tangar_log.h"

ScopedPerfSample::ScopedPerfSample(PerfBucket bucket)
    : bucket(bucket), start_qpc(0) {
    if (g_Director != nullptr && g_Director->server_perf.IsEnabled()) {
        this->start_qpc = ServerPerfTrace::NowQpc();
    }
}

ScopedPerfSample::~ScopedPerfSample() {
    if (this->start_qpc != 0 && g_Director != nullptr) {
        g_Director->server_perf.Record(this->bucket, ServerPerfTrace::NowQpc() - this->start_qpc);
    }
}

// 599f90 (client: 569280)
Perf::Perf() {
    QueryPerformanceFrequency((LARGE_INTEGER*)&this->freq64);
    this->freq = (uint32_t)(this->freq64 / 1000);
    this->Begin();
}

// 599fd0 (client: 5692c0)
void Perf::Begin() {
    QueryPerformanceCounter((LARGE_INTEGER*)&this->begin);
}

// 5b6e50 (client: 584f10)
void Perf::End() {
    QueryPerformanceCounter((LARGE_INTEGER*)&this->end);
    this->period = (uint32_t)(this->end - this->begin);
    this->cnt = this->period / this->freq;
    this->period64 = this->period;
    this->period64 *= 1000;
    this->period64 /= this->freq;
}

int64_t ServerPerfTrace::NowQpc() {
    LARGE_INTEGER now = {};
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

void ServerPerfTrace::SetEnabled(bool enable) {
    if (this->freq == 0) {
        LARGE_INTEGER f = {};
        QueryPerformanceFrequency(&f);
        this->freq = (f.QuadPart > 0) ? f.QuadPart : 1;
    }
    this->enabled = enable;
    if (enable) {
        this->ResetWindow(NowQpc());
    }
}

void ServerPerfTrace::ResetWindow(int64_t now_qpc) {
    this->window_start_qpc = now_qpc;
    std::memset(this->buckets, 0, sizeof(this->buckets));
}

void ServerPerfTrace::Record(PerfBucket bucket, int64_t elapsed_qpc) {
    if (elapsed_qpc < 0) {
        elapsed_qpc = 0;
    }
    PerfBucketStats& st = this->buckets[static_cast<uint32_t>(bucket)];
    st.total_qpc += elapsed_qpc;
    if (elapsed_qpc > st.max_qpc) {
        st.max_qpc = elapsed_qpc;
    }
    st.calls++;
}

void ServerPerfTrace::MaybeFlush() {
    if (!this->enabled) {
        return;
    }
    if (this->freq == 0) {
        LARGE_INTEGER f = {};
        QueryPerformanceFrequency(&f);
        this->freq = (f.QuadPart > 0) ? f.QuadPart : 1;
    }
    int64_t now = NowQpc();
    if (this->window_start_qpc == 0) {
        this->ResetWindow(now);
        return;
    }
    int64_t elapsed = now - this->window_start_qpc;
    if (elapsed * 1000 < kWindowMs * this->freq) {
        return;
    }
    this->EmitReport(elapsed);
    this->ResetWindow(now);
}

void ServerPerfTrace::EmitReport(int64_t elapsed_qpc) {
    double inv_ms = 1000.0 / static_cast<double>(this->freq);
    double inv_us = 1000000.0 / static_cast<double>(this->freq);
    double window_s = static_cast<double>(elapsed_qpc) / static_cast<double>(this->freq);
    double window_ms = window_s * 1000.0;

    auto bucket_ms = [&](PerfBucket b) -> double {
        return static_cast<double>(this->buckets[static_cast<uint32_t>(b)].total_qpc) * inv_ms;
    };
    auto bucket_avg_us = [&](PerfBucket b) -> int64_t {
        const PerfBucketStats& st = this->buckets[static_cast<uint32_t>(b)];
        if (st.calls == 0) {
            return 0;
        }
        return static_cast<int64_t>((static_cast<double>(st.total_qpc) * inv_us) / static_cast<double>(st.calls));
    };
    auto bucket_max_us = [&](PerfBucket b) -> int64_t {
        return static_cast<int64_t>(static_cast<double>(this->buckets[static_cast<uint32_t>(b)].max_qpc) * inv_us);
    };
    auto bucket_calls = [&](PerfBucket b) -> uint32_t {
        return this->buckets[static_cast<uint32_t>(b)].calls;
    };

    double step_ms = bucket_ms(PerfBucket::kStep);
    double players_ms = bucket_ms(PerfBucket::kPlayers);
    double cpu_pct = (window_ms > 0.0) ? ((step_ms + players_ms) / window_ms * 100.0) : 0.0;

    Printf(
        "[PERF %.1fs] ticks=%u turns=%u cpu=%.2f%% (step=%.1fms players=%.1fms) | pkts=%.1fms obj=%.1fms units=%.1fms flush=%.1fms world=%.1fms",
        window_s,
        bucket_calls(PerfBucket::kStep),
        bucket_calls(PerfBucket::kWorld),
        cpu_pct,
        step_ms,
        players_ms,
        bucket_ms(PerfBucket::kPackets),
        bucket_ms(PerfBucket::kObjects),
        bucket_ms(PerfBucket::kUnits),
        bucket_ms(PerfBucket::kNetFlush),
        bucket_ms(PerfBucket::kWorld));

    Printf(
        "[PERF world] presence=%.1fms triggers=%.1fms ai=%.1fms (avg %lldus, max %lldus)",
        bucket_ms(PerfBucket::kWorldPresence),
        bucket_ms(PerfBucket::kWorldTriggers),
        bucket_ms(PerfBucket::kWorldAi),
        static_cast<long long>(bucket_avg_us(PerfBucket::kWorldAi)),
        static_cast<long long>(bucket_max_us(PerfBucket::kWorldAi)));

    Printf(
        "[PERF path ] coarse=%u (%.1fms, avg %lldus, max %lldus) | local=%u (%.1fms, avg %lldus, max %lldus) | bld=%u (%.1fms, avg %lldus, max %lldus)",
        bucket_calls(PerfBucket::kPathCoarse),
        bucket_ms(PerfBucket::kPathCoarse),
        static_cast<long long>(bucket_avg_us(PerfBucket::kPathCoarse)),
        static_cast<long long>(bucket_max_us(PerfBucket::kPathCoarse)),
        bucket_calls(PerfBucket::kPathLocal),
        bucket_ms(PerfBucket::kPathLocal),
        static_cast<long long>(bucket_avg_us(PerfBucket::kPathLocal)),
        static_cast<long long>(bucket_max_us(PerfBucket::kPathLocal)),
        bucket_calls(PerfBucket::kPathBuilding),
        bucket_ms(PerfBucket::kPathBuilding),
        static_cast<long long>(bucket_avg_us(PerfBucket::kPathBuilding)),
        static_cast<long long>(bucket_max_us(PerfBucket::kPathBuilding)));
}
