#include "login_rate_limiter.h"

#include <algorithm>

namespace {

constexpr size_t kPruneSizeThreshold = 256;
constexpr std::chrono::seconds kPruneInterval{60};

} // namespace

void LoginRateLimiter::PruneEntryFailures(Entry& entry, TimePoint now, std::chrono::seconds failure_window) {
    if (failure_window.count() <= 0 || entry.failures.empty()) {
        return;
    }

    auto keep_it = std::remove_if(
        entry.failures.begin(),
        entry.failures.end(),
        [now, failure_window](TimePoint ts) {
            return (now - ts) >= failure_window;
        });
    entry.failures.erase(keep_it, entry.failures.end());
}

std::chrono::seconds LoginRateLimiter::ComputeRemainingSeconds(TimePoint now, TimePoint until) {
    if (now >= until) {
        return std::chrono::seconds{0};
    }

    auto remaining_ms = std::chrono::duration_cast<std::chrono::milliseconds>(until - now).count();
    int64_t secs = (remaining_ms + 999) / 1000;
    if (secs < 1) {
        secs = 1;
    }
    return std::chrono::seconds{secs};
}

void LoginRateLimiter::MaybePrune(TimePoint now, std::chrono::seconds failure_window) {
    if (this->entries_.size() < kPruneSizeThreshold) {
        return;
    }
    if (this->has_last_prune_ && (now - this->last_prune_) < kPruneInterval) {
        return;
    }
    this->PruneExpired(now, failure_window);
}

bool LoginRateLimiter::IsBanned(const std::string& ip, TimePoint now, std::chrono::seconds* remaining_out) {
    if (remaining_out != nullptr) {
        *remaining_out = std::chrono::seconds{0};
    }
    if (ip.empty()) {
        return false;
    }

    auto it = this->entries_.find(ip);
    if (it == this->entries_.end()) {
        return false;
    }

    Entry& entry = it->second;
    if (!entry.has_ban) {
        return false;
    }

    if (now < entry.banned_until) {
        if (remaining_out != nullptr) {
            *remaining_out = ComputeRemainingSeconds(now, entry.banned_until);
        }
        return true;
    }

    // Ban expired; clear the ban state and remove entry if empty.
    entry.has_ban = false;
    entry.banned_until = TimePoint{};
    if (entry.failures.empty()) {
        this->entries_.erase(it);
    }
    return false;
}

LoginRateLimiter::FailureResult LoginRateLimiter::RecordFailure(
    const std::string& ip,
    TimePoint now,
    const Config& cfg) {
    FailureResult result;
    if (ip.empty() || cfg.max_failed_attempts == 0 || cfg.ban_duration.count() <= 0) {
        return result;
    }

    this->MaybePrune(now, cfg.failure_window);

    Entry& entry = this->entries_[ip];

    if (entry.has_ban) {
        if (now < entry.banned_until) {
            result.ban_remaining = ComputeRemainingSeconds(now, entry.banned_until);
            return result;
        }
        entry.has_ban = false;
        entry.banned_until = TimePoint{};
    }

    PruneEntryFailures(entry, now, cfg.failure_window);
    entry.failures.push_back(now);
    result.recent_failures = static_cast<uint32_t>(entry.failures.size());

    if (result.recent_failures >= cfg.max_failed_attempts) {
        entry.failures.clear();
        entry.has_ban = true;
        entry.banned_until = now + cfg.ban_duration;
        result.banned_now = true;
        result.ban_remaining = cfg.ban_duration;
    }

    return result;
}

void LoginRateLimiter::RecordSuccess(const std::string& ip) {
    if (ip.empty()) {
        return;
    }
    this->entries_.erase(ip);
}

void LoginRateLimiter::PruneExpired(TimePoint now, std::chrono::seconds failure_window) {
    for (auto it = this->entries_.begin(); it != this->entries_.end(); ) {
        Entry& entry = it->second;
        if (entry.has_ban && now >= entry.banned_until) {
            entry.has_ban = false;
            entry.banned_until = TimePoint{};
        }
        PruneEntryFailures(entry, now, failure_window);
        if (!entry.has_ban && entry.failures.empty()) {
            it = this->entries_.erase(it);
        } else {
            ++it;
        }
    }
    this->has_last_prune_ = true;
    this->last_prune_ = now;
}

void LoginRateLimiter::Clear() {
    this->entries_.clear();
    this->has_last_prune_ = false;
    this->last_prune_ = TimePoint{};
}

size_t LoginRateLimiter::TrackedCount() const {
    return this->entries_.size();
}

LoginRateLimiter& GetGlobalLoginRateLimiter() {
    static LoginRateLimiter limiter;
    return limiter;
}
