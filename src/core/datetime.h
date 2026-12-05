#pragma once

#include <cstdint>
#include <ctime>
#include <string>

struct DateTime {
    std::time_t timestamp = 0;

    DateTime() = default;
    explicit DateTime(std::time_t t) : timestamp(t) {}

    static DateTime Now() {
        return DateTime(std::time(nullptr));
    }

    static DateTime FromFileTimeParts(uint32_t low, uint32_t high) {
        const uint64_t ticks = (static_cast<uint64_t>(high) << 32) | low;
        constexpr uint64_t kWindowsToUnixEpochSec = 11644473600ULL;
        constexpr uint64_t kTicksPerSecond = 10000000ULL;
        if (ticks < kWindowsToUnixEpochSec * kTicksPerSecond) {
            return DateTime(0);
        }
        return DateTime(static_cast<std::time_t>(ticks / kTicksPerSecond - kWindowsToUnixEpochSec));
    }

    template <typename FileTimeT>
    static DateTime FromFileTime(const FileTimeT& ft) {
        return FromFileTimeParts(ft.dwLowDateTime, ft.dwHighDateTime);
    }

    std::tm ToLocalTm() const {
        std::tm out{};
#ifdef _WIN32
        localtime_s(&out, &this->timestamp);
#else
        localtime_r(&this->timestamp, &out);
#endif
        return out;
    }

    int32_t Year() const { return this->ToLocalTm().tm_year + 1900; }
    int32_t Month() const { return this->ToLocalTm().tm_mon + 1; }
    int32_t Day() const { return this->ToLocalTm().tm_mday; }
    int32_t Hour() const { return this->ToLocalTm().tm_hour; }
    int32_t Minute() const { return this->ToLocalTm().tm_min; }
    int32_t Second() const { return this->ToLocalTm().tm_sec; }

    std::string Format(const char* fmt) const {
        std::tm local = this->ToLocalTm();
        char buf[128];
        const size_t n = std::strftime(buf, sizeof(buf), fmt, &local);
        return std::string(buf, n);
    }
};
