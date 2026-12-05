#ifndef CORE_APP_EVENTS_H
#define CORE_APP_EVENTS_H

#include <cstdint>
#include <deque>
#include <mutex>

struct AppMessage {
    uint32_t message = 0;
    uintptr_t wparam = 0;
    intptr_t lparam = 0;
};

class AppMessageQueue {
public:
    void Push(uint32_t message, uintptr_t wparam = 0, intptr_t lparam = 0) {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->queue_.push_back(AppMessage{ message, wparam, lparam });
    }

    bool Pop(AppMessage& out) {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->queue_.empty()) {
            return false;
        }
        out = this->queue_.front();
        this->queue_.pop_front();
        return true;
    }

    bool Peek(AppMessage& out) const {
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->queue_.empty()) {
            return false;
        }
        out = this->queue_.front();
        return true;
    }

    bool Empty() const {
        std::lock_guard<std::mutex> lock(this->mutex_);
        return this->queue_.empty();
    }

    void RemoveMatching(uint32_t message, uintptr_t wparam) {
        std::lock_guard<std::mutex> lock(this->mutex_);
        for (auto it = this->queue_.begin(); it != this->queue_.end();) {
            if (it->message == message && it->wparam == wparam) {
                it = this->queue_.erase(it);
            } else {
                ++it;
            }
        }
    }

    void Clear() {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->queue_.clear();
    }

private:
    mutable std::mutex mutex_;
    std::deque<AppMessage> queue_;
};

#endif
