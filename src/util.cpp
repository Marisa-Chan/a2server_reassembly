#include "util.h"
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include "patch/hat_packet.h"

int g_PathLower = 1;

int32_t g_isDosCP = 0; //660f64


// dos -> 1251
// 45e181 (client: 461da1)
uint8_t __cdecl DecodeChar(uint8_t ch) {
    if (g_isDosCP == 0) {
        return ch;
    }

#ifdef A2CLIENT
    // CHAT_convDosToIdx hook (461DB6): map DOS jo-tyo back to the
    // font-table indices before the standard decode
    if (ch == 0xF0) {
        return 192 + 32;
    } else if (ch == 0xF1) {
        return 105 + 32;
    }
#endif
    uint8_t t = ch;
    if (t >= 0x80 && t < 0xb0) {
        return t + 0x30;
    } else if (t >= 0xe0 && t < 0xf0) {
        return t + 0x10;
    }
    return t;
}

// 1251 -> dos
// 4763a9 (client: 47a0f5)
uint8_t __cdecl EncodeChar(uint8_t c) {
#ifdef A2CLIENT
    // CHAT_convWinToDos hook (47A11E): map Win-1251 jo-tyo to the
    // DOS codepage equivalents before the standard conversion
    if (g_isDosCP == 1) {
        if (c == 0xA8) {
            return 0xF0;
        } else if (c == 0xB8) {
            return 0xF1;
        }
    }
#endif
    if (g_isDosCP == 1 && c >= 0x80) {
        if (c >= 0xc0 && c < 0xf0) {
            c -= 0x40;
        } else if (c >= 0xf0) {
            c -= 0x10;
        }
    }
    return c;
}

// 47641d (client: 47a169)
uint8_t __cdecl ToLowerChar(uint8_t c) {
    if (g_isDosCP == 0) {
        return tolower((char)c);
    }

    if (c >= 0x80 && c < 0x90) {
        return c + 0x20;
    } else if (c >= 0x90 && c < 0xa0) {
        return c + 0x50;
    }

    return tolower((char)c);
}


// 43d1a9 (client: 43f5b9)
std::string XorRegString(const std::string& str) {
#ifdef A2CLIENT
    const int32_t key = 0x9c; // client Allods2.exe
#else
    const int32_t key = 0x1c;
#endif
    std::string tmp = str;
    for (int i = 0; i < static_cast<int32_t>(str.size()); i++) {
        tmp[i] = tmp[i] ^ (i + key);
    }
    return tmp;
}

// 4e5fd9 (client: 4eb509)
void pathStrCpy(const char* src, char* dst) {
    if (g_PathLower) {
        for (const char* a = src; *a != 0; a++, dst++) {
            *dst = tolower(*a);
        }
        *dst = 0;
    } else {
        strcpy(dst, src);
    }
}


// 527de3 (client: 516dbd)
void __cdecl ReportWarning(const char* warn) {
    std::string str;
    str = StrFormat("WARNING!\n%s", warn);

    // The original formats the message and discards it without ever printing it (likely debug-only). But we're gonna print it.
    puts(str.c_str());
}

// 51fd7d (client: 50feed)
void __cdecl XorData(void* data, uint32_t size) {
    tangar_hat::PACKET_XorByKey(static_cast<uint8_t*>(data), size, 20);
}
