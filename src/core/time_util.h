#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>
#include <thread>

// Monotonic millisecond clock matching Win32 timeGetTime() / GetTickCount().
// Offset by 10 minutes so timestamps at startup are never 0 and initial
// `now - 0 > timeout` checks behave like Windows boot-uptime ticks.
inline uint32_t GetTicksMs() {
    static const auto kStart = std::chrono::steady_clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - kStart);
    return static_cast<uint32_t>(elapsed.count()) + 600000u;
}

inline void SleepMs(uint32_t ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

inline bool A2LocalTime(std::time_t t, struct tm* out) {
    if (out == nullptr) {
        return false;
    }
#ifdef _WIN32
    return localtime_s(out, &t) == 0;
#else
    return localtime_r(&t, out) != nullptr;
#endif
}
