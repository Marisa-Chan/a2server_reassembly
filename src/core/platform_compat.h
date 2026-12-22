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
