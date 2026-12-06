#pragma once

#include <SDL3/SDL_timer.h>
#include <cstdint>

// Monotonic millisecond clock matching Win32 timeGetTime() / GetTickCount().
// Offset by 10 minutes so timestamps at startup are never 0 and initial
// `now - 0 > timeout` checks behave like Windows boot-uptime ticks.
inline uint32_t GetTicksMs() {
    return static_cast<uint32_t>(SDL_GetTicks()) + 600000u;
}

inline void SleepMs(uint32_t ms) {
    SDL_Delay(ms);
}
