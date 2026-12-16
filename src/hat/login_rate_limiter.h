#ifndef LOGIN_RATE_LIMITER_H_INCLUDED
#define LOGIN_RATE_LIMITER_H_INCLUDED

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class LoginRateLimiter {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    struct Config {
        uint32_t max_failed_attempts = 3;
        std::chrono::seconds ban_duration{60};
        std::chrono::seconds failure_window{300};
    };

    struct FailureResult {
        uint32_t recent_failures = 0;
        bool banned_now = false;
        std::chrono::seconds ban_remaining{0};
    };

    // Returns true if `ip` is currently banned at `now`.
    // If banned and `remaining_out` is non-null, stores the remaining ban duration
    // rounded up to whole seconds (at least 1s). Expired bans are cleaned up.
    bool IsBanned(const std::string& ip, TimePoint now, std::chrono::seconds* remaining_out = nullptr);

    // Records a failed login attempt for `ip` at `now`.
    // When `cfg.max_failed_attempts == 0` or `cfg.ban_duration <= 0`, rate-limiting is disabled.
    FailureResult RecordFailure(const std::string& ip, TimePoint now, const Config& cfg);

    // Clears failure history for `ip` after a successful login.
    void RecordSuccess(const std::string& ip);

    // Removes all expired bans and failure histories older than `failure_window`.
    void PruneExpired(TimePoint now, std::chrono::seconds failure_window);

    // Clears all tracked entries.
    void Clear();

    // Returns the number of currently tracked IP entries.
    size_t TrackedCount() const;

private:
    struct Entry {
        std::vector<TimePoint> failures;
        bool has_ban = false;
        TimePoint banned_until{};
    };

    static void PruneEntryFailures(Entry& entry, TimePoint now, std::chrono::seconds failure_window);
    static std::chrono::seconds ComputeRemainingSeconds(TimePoint now, TimePoint until);
    void MaybePrune(TimePoint now, std::chrono::seconds failure_window);

    std::unordered_map<std::string, Entry> entries_;
    bool has_last_prune_ = false;
    TimePoint last_prune_{};
};

LoginRateLimiter& GetGlobalLoginRateLimiter();

#endif // LOGIN_RATE_LIMITER_H_INCLUDED
