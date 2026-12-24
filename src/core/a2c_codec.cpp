#include "core/a2c_codec.h"

#include <cstring>

namespace a2c_codec {

namespace {

inline void AppendU8(std::vector<uint8_t>* out, uint8_t v) {
    out->push_back(v);
}

inline void AppendU32(std::vector<uint8_t>* out, uint32_t v) {
    out->push_back(static_cast<uint8_t>(v & 0xFFu));
    out->push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out->push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out->push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

inline void MaybeWritePad(std::vector<uint8_t>* out, uint16_t key, uint16_t mask, uint8_t (*pad_fn)()) {
    if ((key & mask) != 0) {
        out->push_back(pad_fn != nullptr ? pad_fn() : 0u);
    }
}

inline bool MaybeSkipPad(bool (*read_fn)(void*, void*, size_t), void* ctx, uint16_t key, uint16_t mask) {
    if ((key & mask) != 0) {
        uint8_t dummy = 0;
        return read_fn(ctx, &dummy, 1);
    }
    return true;
}

inline bool ReadU8(bool (*read_fn)(void*, void*, size_t), void* ctx, uint8_t* out) {
    return read_fn(ctx, out, 1);
}

inline bool ReadU32(bool (*read_fn)(void*, void*, size_t), void* ctx, uint32_t* out) {
    uint8_t b[4] = {};
    if (!read_fn(ctx, b, 4)) {
        return false;
    }
    *out = static_cast<uint32_t>(b[0])
         | (static_cast<uint32_t>(b[1]) << 8)
         | (static_cast<uint32_t>(b[2]) << 16)
         | (static_cast<uint32_t>(b[3]) << 24);
    return true;
}

} // namespace

void CryptSection(uint8_t* data, size_t size, uint16_t key) {
    for (size_t i = 0; i < size; ++i) {
        data[i] ^= static_cast<uint8_t>(key);
        key = static_cast<uint16_t>((key << 1) | (key >> 15));
    }
}

uint32_t CalcChecksum(const uint8_t* data, size_t size) {
    uint32_t sum = 0;
    for (size_t i = 0; i < size; ++i) {
        sum = (sum << 1) + data[i];
    }
    return sum;
}

uint32_t CalcStatsChecksum(const StatsRecord& stats) {
    uint8_t buf[52];
    size_t pos = 0;
    auto put_u32 = [&](uint32_t v) {
        buf[pos++] = static_cast<uint8_t>(v & 0xFFu);
        buf[pos++] = static_cast<uint8_t>((v >> 8) & 0xFFu);
        buf[pos++] = static_cast<uint8_t>((v >> 16) & 0xFFu);
        buf[pos++] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    };
    put_u32(stats.monster_kills);
    put_u32(stats.player_kills);
    put_u32(stats.frags);
    put_u32(stats.deaths);
    put_u32(stats.money);
    buf[pos++] = stats.body;
    buf[pos++] = stats.reaction;
    buf[pos++] = stats.mind;
    buf[pos++] = stats.spirit;
    put_u32(stats.spells);
    put_u32(stats.active_spell);
    for (int32_t i = 0; i < 5; ++i) {
        put_u32(stats.experience[i]);
    }
    return CalcChecksum(buf, sizeof(buf));
}

void EncodeStatsSection(const StatsRecord& stats,
                        uint16_t key,
                        uint8_t (*pad_byte_fn)(),
                        std::vector<uint8_t>* out) {
    out->clear();
    out->reserve(68);

    MaybeWritePad(out, key, 0x0001u, pad_byte_fn);
    AppendU32(out, stats.monster_kills ^ 0x01529251u);

    MaybeWritePad(out, key, 0x0002u, pad_byte_fn);
    AppendU32(out, stats.player_kills - stats.monster_kills * 5u - 0x13141516u);

    MaybeWritePad(out, key, 0x0004u, pad_byte_fn);
    AppendU32(out, stats.frags - stats.player_kills * 7u - 0x00ABCDEFu);

    MaybeWritePad(out, key, 0x0008u, pad_byte_fn);
    AppendU32(out, stats.deaths ^ 0x17FF12AAu);

    MaybeWritePad(out, key, 0x0010u, pad_byte_fn);
    AppendU32(out, stats.money - stats.monster_kills * 3u + 0x21524542u);

    MaybeWritePad(out, key, 0x0020u, pad_byte_fn);
    AppendU8(out, static_cast<uint8_t>(stats.body - stats.money * 0x11u - stats.monster_kills * 0x13u));

    MaybeWritePad(out, key, 0x0040u, pad_byte_fn);
    AppendU8(out, static_cast<uint8_t>(stats.reaction - stats.body * 3u));

    MaybeWritePad(out, key, 0x0080u, pad_byte_fn);
    AppendU8(out, static_cast<uint8_t>(stats.mind - stats.body - stats.reaction * 5u));

    MaybeWritePad(out, key, 0x0100u, pad_byte_fn);
    AppendU8(out, static_cast<uint8_t>(stats.spirit - stats.body * 7u - stats.mind * 9u));

    MaybeWritePad(out, key, 0x4000u, pad_byte_fn);
    AppendU32(out, stats.spells + 0x10121974u);

    MaybeWritePad(out, key, 0x2000u, pad_byte_fn);
    AppendU32(out, stats.active_spell);

    for (int32_t i = 0; i < 5; ++i) {
        MaybeWritePad(out, key, static_cast<uint16_t>(0x0200u << i), pad_byte_fn);
        uint32_t encoded_exp = (i == 0)
            ? (stats.experience[0] ^ 0xDADEDADEu)
            : (stats.experience[i] + stats.experience[i - 1] * 0x771u);
        AppendU32(out, encoded_exp);
    }
}

bool DecodeStatsSection(bool (*read_fn)(void* ctx, void* dst, size_t n),
                        void* ctx,
                        uint16_t key,
                        StatsRecord* out) {
    uint32_t v32 = 0;
    uint8_t v8 = 0;

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0001u) || !ReadU32(read_fn, ctx, &v32)) {
        return false;
    }
    out->monster_kills = v32 ^ 0x01529251u;

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0002u) || !ReadU32(read_fn, ctx, &v32)) {
        return false;
    }
    out->player_kills = v32 + out->monster_kills * 5u + 0x13141516u;

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0004u) || !ReadU32(read_fn, ctx, &v32)) {
        return false;
    }
    out->frags = v32 + out->player_kills * 7u + 0x00ABCDEFu;

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0008u) || !ReadU32(read_fn, ctx, &v32)) {
        return false;
    }
    out->deaths = v32 ^ 0x17FF12AAu;

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0010u) || !ReadU32(read_fn, ctx, &v32)) {
        return false;
    }
    out->money = v32 + out->monster_kills * 3u - 0x21524542u;

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0020u) || !ReadU8(read_fn, ctx, &v8)) {
        return false;
    }
    out->body = static_cast<uint8_t>(v8 + out->money * 0x11u + out->monster_kills * 0x13u);

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0040u) || !ReadU8(read_fn, ctx, &v8)) {
        return false;
    }
    out->reaction = static_cast<uint8_t>(v8 + out->body * 3u);

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0080u) || !ReadU8(read_fn, ctx, &v8)) {
        return false;
    }
    out->mind = static_cast<uint8_t>(v8 + out->body + out->reaction * 5u);

    if (!MaybeSkipPad(read_fn, ctx, key, 0x0100u) || !ReadU8(read_fn, ctx, &v8)) {
        return false;
    }
    out->spirit = static_cast<uint8_t>(v8 + out->body * 7u + out->mind * 9u);

    if (!MaybeSkipPad(read_fn, ctx, key, 0x4000u) || !ReadU32(read_fn, ctx, &v32)) {
        return false;
    }
    out->spells = v32 - 0x10121974u;

    if (!MaybeSkipPad(read_fn, ctx, key, 0x2000u) || !ReadU32(read_fn, ctx, &v32)) {
        return false;
    }
    out->active_spell = v32;

    for (int32_t i = 0; i < 5; ++i) {
        if (!MaybeSkipPad(read_fn, ctx, key, static_cast<uint16_t>(0x0200u << i)) || !ReadU32(read_fn, ctx, &v32)) {
            return false;
        }
        if (i == 0) {
            out->experience[0] = v32 ^ 0xDADEDADEu;
        } else {
            out->experience[i] = v32 - out->experience[i - 1] * 0x771u;
        }
    }

    return true;
}

void CompressKillStats(const uint8_t* raw, size_t raw_size, std::vector<uint8_t>* out) {
    out->clear();
    out->reserve(raw_size / 2 + 16);
    AppendU32(out, static_cast<uint32_t>(raw_size));

    size_t pos = 0;
    while (pos < raw_size) {
        if (pos + 1 < raw_size && raw[pos] == raw[pos + 1]) {
            uint8_t run_length = 2;
            while (run_length < 0x7Fu && pos + run_length < raw_size && raw[pos] == raw[pos + run_length]) {
                ++run_length;
            }
            out->push_back(static_cast<uint8_t>(run_length | 0x80u));
            out->push_back(raw[pos]);
            pos += run_length;
        } else {
            uint8_t run_length = 1;
            while (run_length < 0x7Fu && pos + run_length + 1 < raw_size &&
                   raw[pos + run_length] != raw[pos + run_length + 1]) {
                ++run_length;
            }
            if (run_length < 0x7Fu && pos + run_length + 1 == raw_size) {
                ++run_length;
            }
            out->push_back(run_length);
            out->insert(out->end(), raw + pos, raw + pos + run_length);
            pos += run_length;
        }
    }
}

bool DecompressKillStats(const uint8_t* compressed,
                         size_t compressed_size,
                         uint8_t* out,
                         size_t out_capacity,
                         uint32_t* out_uncompressed_size) {
    if (compressed == nullptr || compressed_size < 4) {
        return false;
    }

    uint32_t uncompressed_size = static_cast<uint32_t>(compressed[0])
                               | (static_cast<uint32_t>(compressed[1]) << 8)
                               | (static_cast<uint32_t>(compressed[2]) << 16)
                               | (static_cast<uint32_t>(compressed[3]) << 24);
    if (uncompressed_size > out_capacity) {
        return false;
    }
    if (out_uncompressed_size != nullptr) {
        *out_uncompressed_size = uncompressed_size;
    }

    std::memset(out, 0, out_capacity);

    size_t read_offset = 4;
    size_t write_offset = 0;
    while (read_offset < compressed_size && write_offset < uncompressed_size) {
        uint8_t tag = compressed[read_offset++];
        uint8_t count = static_cast<uint8_t>(tag & 0x7Fu);
        if (count == 0) {
            break;
        }
        if ((tag & 0x80u) != 0) {
            if (read_offset >= compressed_size) {
                return false;
            }
            uint8_t value = compressed[read_offset++];
            if (write_offset + count > uncompressed_size) {
                return false;
            }
            std::memset(out + write_offset, value, count);
            write_offset += count;
        } else {
            if (read_offset + count > compressed_size) {
                return false;
            }
            if (write_offset + count > uncompressed_size) {
                return false;
            }
            std::memcpy(out + write_offset, compressed + read_offset, count);
            read_offset += count;
            write_offset += count;
        }
    }

    return true;
}

} // namespace a2c_codec
