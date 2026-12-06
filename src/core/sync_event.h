#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

// Portable replacement for Win32 manual-reset and auto-reset Event objects.
class SyncEvent {
public:
    explicit SyncEvent(bool manual_reset = false, bool initial_state = false)
        : manual_reset_(manual_reset), signaled_(initial_state) {}

    SyncEvent(const SyncEvent&) = delete;
    SyncEvent& operator=(const SyncEvent&) = delete;

    void Set() {
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            this->signaled_ = true;
        }
        if (this->manual_reset_) {
            this->cv_.notify_all();
        } else {
            this->cv_.notify_one();
        }
    }

    void Reset() {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->signaled_ = false;
    }

    void Wait() {
        std::unique_lock<std::mutex> lock(this->mutex_);
        this->cv_.wait(lock, [this]() { return this->signaled_; });
        if (!this->manual_reset_) {
            this->signaled_ = false;
        }
    }

    bool WaitFor(uint32_t timeout_ms) {
        std::unique_lock<std::mutex> lock(this->mutex_);
        if (timeout_ms == 0) {
            if (!this->signaled_) {
                return false;
            }
        } else {
            if (!this->cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                                    [this]() { return this->signaled_; })) {
                return false;
            }
        }
        if (!this->manual_reset_) {
            this->signaled_ = false;
        }
        return true;
    }

private:
    bool manual_reset_ = false;
    bool signaled_ = false;
    std::mutex mutex_;
    std::condition_variable cv_;
};
