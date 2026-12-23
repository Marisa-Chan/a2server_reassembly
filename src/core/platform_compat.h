#pragma once

#include <cstdint>
#include <cstring>

#ifndef _MSC_VER
#ifndef __cdecl
#define __cdecl
#endif
#ifndef __stdcall
#define __stdcall
#endif
#ifndef __fastcall
#define __fastcall
#endif
#ifndef __thiscall
#define __thiscall
#endif
#endif

#ifdef _WIN32
#include <intrin.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>

inline uint32_t A2GetCurrentPid() {
    return static_cast<uint32_t>(::GetCurrentProcessId());
}

inline uint32_t A2Ctz32(uint32_t mask) {
    unsigned long idx = 0;
    _BitScanForward(&idx, mask);
    return static_cast<uint32_t>(idx);
}

inline uint32_t A2Popcnt32(uint32_t mask) {
    return static_cast<uint32_t>(__popcnt(mask));
}
#else
#include <strings.h>
#include <unistd.h>

#ifndef _stricmp
#define _stricmp strcasecmp
#endif
#ifndef stricmp
#define stricmp strcasecmp
#endif
#ifndef _strnicmp
#define _strnicmp strncasecmp
#endif
#ifndef strnicmp
#define strnicmp strncasecmp
#endif
#ifndef _strdup
#define _strdup strdup
#endif

inline uint32_t A2GetCurrentPid() {
    return static_cast<uint32_t>(::getpid());
}

inline uint32_t A2Ctz32(uint32_t mask) {
    return static_cast<uint32_t>(__builtin_ctz(mask));
}

inline uint32_t A2Popcnt32(uint32_t mask) {
    return static_cast<uint32_t>(__builtin_popcount(mask));
}
#endif

// MSVC-compatible 15-bit LCG returning [0, 32767] (0x7FFF).
// Server gameplay, shop/inn rolls, and character encryption hardcode a 15-bit
// RAND_MAX (32767 / 0x8000), whereas glibc's rand() uses 0x7FFFFFFF and shares
// global state across threads. Keeping the state thread_local also prevents
// multi-tenant server threads and the embedded HAT thread from clobbering each
// other's seeds.
inline uint32_t& A2RandState() {
    static thread_local uint32_t state = 1u;
    return state;
}

inline void A2Srand(uint32_t seed) {
    A2RandState() = seed;
}

inline int32_t A2Rand() {
    uint32_t& state = A2RandState();
    state = state * 214013u + 2531011u;
    return static_cast<int32_t>((state >> 16) & 0x7FFFu);
}
