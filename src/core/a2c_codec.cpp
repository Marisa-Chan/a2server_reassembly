#include "core/a2c_codec.h"

#include <cstring>

namespace a2c_codec {

namespace {

constexpr uint16_t kStatsPadMasks[16] = {
    0x0001u, 0x0002u, 0x0004u, 0x0008u, 0x0010u,
    0x0020u, 0x0040u, 0x0080u, 0x0100u,
    0x4000u, 0x2000u,
    0x0200u, 0x0400u, 0x0800u, 0x1000u, 0x2000u,
};

inline void MaybeWritePad(ByteStream* out, uint16_t key, uint16_t mask, uint8_t (*pad_fn)()) {
    if ((key & mask) != 0) {
        out->WriteUInt8(pad_fn != nullptr ? pad_fn() : 0u);
    }
}

inline void MaybeSkipPad(ByteStream& stream, uint16_t key, uint16_t mask) {
    if ((key & mask) != 0) {
        (void)stream.ReadUInt8();
    }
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
    ByteStream stream;
    stream.WriteUInt32(stats.monster_kills);
    stream.WriteUInt32(stats.player_kills);
    stream.WriteUInt32(stats.frags);
    stream.WriteUInt32(stats.deaths);
    stream.WriteUInt32(stats.money);
    stream.WriteUInt8(stats.body);
    stream.WriteUInt8(stats.reaction);
    stream.WriteUInt8(stats.mind);
    stream.WriteUInt8(stats.spirit);
    stream.WriteUInt32(stats.spells);
    stream.WriteUInt32(stats.active_spell);
    for (int32_t i = 0; i < 5; ++i) {
        stream.WriteUInt32(stats.experience[i]);
    }
    return CalcChecksum(stream.GetBuffer().data(), stream.GetLength());
}

size_t EncodedStatsSize(uint16_t key) {
    size_t size = sizeof(StatsRecord);
    for (uint16_t mask : kStatsPadMasks) {
        if ((key & mask) != 0) {
            ++size;
        }
    }
    return size;
}

void EncodeStatsSection(const StatsRecord& stats,
                        uint16_t key,
                        uint8_t (*pad_byte_fn)(),
                        ByteStream* out) {
    MaybeWritePad(out, key, kStatsPadMasks[0], pad_byte_fn);
    out->WriteUInt32(stats.monster_kills ^ 0x01529251u);

    MaybeWritePad(out, key, kStatsPadMasks[1], pad_byte_fn);
    out->WriteUInt32(stats.player_kills - stats.monster_kills * 5u - 0x13141516u);

    MaybeWritePad(out, key, kStatsPadMasks[2], pad_byte_fn);
    out->WriteUInt32(stats.frags - stats.player_kills * 7u - 0x00ABCDEFu);

    MaybeWritePad(out, key, kStatsPadMasks[3], pad_byte_fn);
    out->WriteUInt32(stats.deaths ^ 0x17FF12AAu);

    MaybeWritePad(out, key, kStatsPadMasks[4], pad_byte_fn);
    out->WriteUInt32(stats.money - stats.monster_kills * 3u + 0x21524542u);

    MaybeWritePad(out, key, kStatsPadMasks[5], pad_byte_fn);
    out->WriteUInt8(static_cast<uint8_t>(stats.body - stats.money * 0x11u - stats.monster_kills * 0x13u));

    MaybeWritePad(out, key, kStatsPadMasks[6], pad_byte_fn);
    out->WriteUInt8(static_cast<uint8_t>(stats.reaction - stats.body * 3u));

    MaybeWritePad(out, key, kStatsPadMasks[7], pad_byte_fn);
    out->WriteUInt8(static_cast<uint8_t>(stats.mind - stats.body - stats.reaction * 5u));

    MaybeWritePad(out, key, kStatsPadMasks[8], pad_byte_fn);
    out->WriteUInt8(static_cast<uint8_t>(stats.spirit - stats.body * 7u - stats.mind * 9u));

    MaybeWritePad(out, key, kStatsPadMasks[9], pad_byte_fn);
    out->WriteUInt32(stats.spells + 0x10121974u);

    MaybeWritePad(out, key, kStatsPadMasks[10], pad_byte_fn);
    out->WriteUInt32(stats.active_spell);

    for (int32_t i = 0; i < 5; ++i) {
        MaybeWritePad(out, key, kStatsPadMasks[11 + i], pad_byte_fn);
        uint32_t encoded_exp = (i == 0)
            ? (stats.experience[0] ^ 0xDADEDADEu)
            : (stats.experience[i] + stats.experience[i - 1] * 0x771u);
        out->WriteUInt32(encoded_exp);
    }
}

bool DecodeStatsSection(ByteStream& stream, uint16_t key, StatsRecord* out) {
    const size_t needed = EncodedStatsSize(key);
    const uint32_t pos = stream.GetPosition();
    const uint32_t len = stream.GetLength();
    if (pos > len || static_cast<size_t>(len - pos) < needed) {
        return false;
    }

    MaybeSkipPad(stream, key, kStatsPadMasks[0]);
    out->monster_kills = stream.ReadUInt32() ^ 0x01529251u;

    MaybeSkipPad(stream, key, kStatsPadMasks[1]);
    out->player_kills = stream.ReadUInt32() + out->monster_kills * 5u + 0x13141516u;

    MaybeSkipPad(stream, key, kStatsPadMasks[2]);
    out->frags = stream.ReadUInt32() + out->player_kills * 7u + 0x00ABCDEFu;

    MaybeSkipPad(stream, key, kStatsPadMasks[3]);
    out->deaths = stream.ReadUInt32() ^ 0x17FF12AAu;

    MaybeSkipPad(stream, key, kStatsPadMasks[4]);
    out->money = stream.ReadUInt32() + out->monster_kills * 3u - 0x21524542u;

    MaybeSkipPad(stream, key, kStatsPadMasks[5]);
    out->body = static_cast<uint8_t>(stream.ReadUInt8() + out->money * 0x11u + out->monster_kills * 0x13u);

    MaybeSkipPad(stream, key, kStatsPadMasks[6]);
    out->reaction = static_cast<uint8_t>(stream.ReadUInt8() + out->body * 3u);

    MaybeSkipPad(stream, key, kStatsPadMasks[7]);
    out->mind = static_cast<uint8_t>(stream.ReadUInt8() + out->body + out->reaction * 5u);

    MaybeSkipPad(stream, key, kStatsPadMasks[8]);
    out->spirit = static_cast<uint8_t>(stream.ReadUInt8() + out->body * 7u + out->mind * 9u);

    MaybeSkipPad(stream, key, kStatsPadMasks[9]);
    out->spells = stream.ReadUInt32() - 0x10121974u;

    MaybeSkipPad(stream, key, kStatsPadMasks[10]);
    out->active_spell = stream.ReadUInt32();

    for (int32_t i = 0; i < 5; ++i) {
        MaybeSkipPad(stream, key, kStatsPadMasks[11 + i]);
        uint32_t v32 = stream.ReadUInt32();
        if (i == 0) {
            out->experience[0] = v32 ^ 0xDADEDADEu;
        } else {
            out->experience[i] = v32 - out->experience[i - 1] * 0x771u;
        }
    }

    return true;
}

void CompressKillStats(const uint8_t* raw, size_t raw_size, ByteStream* out) {
    out->WriteUInt32(static_cast<uint32_t>(raw_size));

    size_t pos = 0;
    while (pos < raw_size) {
        if (pos + 1 < raw_size && raw[pos] == raw[pos + 1]) {
            uint8_t run_length = 2;
            while (run_length < 0x7Fu && pos + run_length < raw_size && raw[pos] == raw[pos + run_length]) {
                ++run_length;
            }
            out->WriteUInt8(static_cast<uint8_t>(run_length | 0x80u));
            out->WriteUInt8(raw[pos]);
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
            out->WriteUInt8(run_length);
            out->WriteBytes(raw + pos, run_length);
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
