#include "core/sha1.h"

#include <cstdio>
#include <cstring>

namespace sha1 {

namespace {

inline uint32_t ReadBe32(const uint8_t* b, size_t i) {
    return (static_cast<uint32_t>(b[i]) << 24)
         | (static_cast<uint32_t>(b[i + 1]) << 16)
         | (static_cast<uint32_t>(b[i + 2]) << 8)
         | (static_cast<uint32_t>(b[i + 3]));
}

inline void WriteBe32(uint32_t n, uint8_t* b, size_t i) {
    b[i]     = static_cast<uint8_t>(n >> 24);
    b[i + 1] = static_cast<uint8_t>(n >> 16);
    b[i + 2] = static_cast<uint8_t>(n >> 8);
    b[i + 3] = static_cast<uint8_t>(n);
}

inline uint32_t Rol32(uint32_t x, int32_t n) {
    return (x << n) | (x >> (32 - n));
}

void ProcessBlock(Context* ctx, const uint8_t data[64]) {
    uint32_t w[80];
    for (int32_t i = 0; i < 16; ++i) {
        w[i] = ReadBe32(data, static_cast<size_t>(i) * 4);
    }
    for (int32_t i = 16; i < 80; ++i) {
        w[i] = Rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }

    uint32_t a = ctx->state[0];
    uint32_t b = ctx->state[1];
    uint32_t c = ctx->state[2];
    uint32_t d = ctx->state[3];
    uint32_t e = ctx->state[4];

    for (int32_t i = 0; i < 80; ++i) {
        uint32_t f = 0;
        uint32_t k = 0;
        if (i < 20) {
            f = d ^ (b & (c ^ d));
            k = 0x5A827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (b & c) | (d & (b | c));
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        uint32_t temp = Rol32(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = Rol32(b, 30);
        b = a;
        a = temp;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
}

} // namespace

void Init(Context* ctx) {
    ctx->total[0] = 0;
    ctx->total[1] = 0;
    ctx->state[0] = 0x67452301u;
    ctx->state[1] = 0xEFCDAB89u;
    ctx->state[2] = 0x98BADCFEu;
    ctx->state[3] = 0x10325476u;
    ctx->state[4] = 0xC3D2E1F0u;
}

void Update(Context* ctx, const void* input_raw, size_t ilen) {
    if (ilen == 0 || input_raw == nullptr) {
        return;
    }

    const uint8_t* input = static_cast<const uint8_t*>(input_raw);
    uint32_t left = ctx->total[0] & 0x3Fu;
    size_t fill = 64 - left;

    uint32_t prev_total = ctx->total[0];
    ctx->total[0] += static_cast<uint32_t>(ilen);
    if (ctx->total[0] < prev_total) {
        ctx->total[1]++;
    }
    ctx->total[1] += static_cast<uint32_t>(static_cast<uint64_t>(ilen) >> 32);

    if (left != 0 && ilen >= fill) {
        std::memcpy(ctx->buffer + left, input, fill);
        ProcessBlock(ctx, ctx->buffer);
        input += fill;
        ilen -= fill;
        left = 0;
    }

    while (ilen >= 64) {
        ProcessBlock(ctx, input);
        input += 64;
        ilen -= 64;
    }

    if (ilen > 0) {
        std::memcpy(ctx->buffer + left, input, ilen);
    }
}

void Finish(Context* ctx, uint8_t output[20]) {
    static const uint8_t kPadding[64] = { 0x80 };
    uint32_t high = (ctx->total[0] >> 29) | (ctx->total[1] << 3);
    uint32_t low = (ctx->total[0] << 3);

    uint8_t msglen[8];
    WriteBe32(high, msglen, 0);
    WriteBe32(low, msglen, 4);

    uint32_t last = ctx->total[0] & 0x3Fu;
    uint32_t padn = (last < 56) ? (56 - last) : (120 - last);

    Update(ctx, kPadding, padn);
    Update(ctx, msglen, 8);

    for (int32_t i = 0; i < 5; ++i) {
        WriteBe32(ctx->state[i], output, static_cast<size_t>(i) * 4);
    }
}

void Calc(const void* src, size_t len, uint8_t output[20]) {
    Context ctx;
    Init(&ctx);
    Update(&ctx, src, len);
    Finish(&ctx, output);
    std::memset(&ctx, 0, sizeof(ctx));
}

bool CalcFile(const char* path, uint8_t output[20]) {
    FILE* f = std::fopen(path, "rb");
    if (f == nullptr) {
        std::memset(output, 0, 20);
        return false;
    }

    Context ctx;
    Init(&ctx);

    uint8_t buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        Update(&ctx, buf, n);
    }

    bool ok = (std::ferror(f) == 0);
    std::fclose(f);

    if (!ok) {
        std::memset(output, 0, 20);
        return false;
    }

    Finish(&ctx, output);
    std::memset(&ctx, 0, sizeof(ctx));
    return true;
}

void ToHexString(const uint8_t hash[20], char hexstring[41]) {
    static const char kHex[] = "0123456789abcdef";
    for (int32_t i = 0; i < 20; ++i) {
        hexstring[i * 2] = kHex[(hash[i] >> 4) & 0x0Fu];
        hexstring[i * 2 + 1] = kHex[hash[i] & 0x0Fu];
    }
    hexstring[40] = '\0';
}

std::string ToHexString(const uint8_t hash[20]) {
    char buf[41];
    ToHexString(hash, buf);
    return std::string(buf, 40);
}

} // namespace sha1
