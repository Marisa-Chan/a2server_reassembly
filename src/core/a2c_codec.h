#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/byte_stream.h"

namespace a2c_codec {

constexpr uint32_t kMagic               = 0x04507989u;
constexpr uint32_t kSecBasicInfo        = 0xAAAAAAAAu;
constexpr uint32_t kSecKillStats        = 0x55555555u;
constexpr uint32_t kSecUnknown40A       = 0x40A40A40u;
constexpr uint32_t kSecEquipment        = 0xDE0DE0DEu;
constexpr uint32_t kSecStats            = 0x41392521u;
constexpr uint32_t kSecInventory        = 0x3A5A3A5Au;
constexpr size_t   kKillStatsSize       = 0x0A00u;
constexpr size_t   kMaxEncodedStatsSize = 68u;

struct StatsRecord {
    uint32_t monster_kills = 0;
    uint32_t player_kills = 0;
    uint32_t frags = 0;
    uint32_t deaths = 0;
    uint32_t money = 0;
    uint8_t body = 0;
    uint8_t reaction = 0;
    uint8_t mind = 0;
    uint8_t spirit = 0;
    uint32_t spells = 0;
    uint32_t active_spell = 0;
    std::array<uint32_t, 5> experience = {};
};

static_assert(sizeof(StatsRecord) == 52, "StatsRecord must match 52-byte on-disk checksum layout");

// Rotating 16-bit XOR cipher used by all encrypted .a2c sections.
void CryptSection(uint8_t* data, size_t size, uint16_t key);

// Rolling checksum: sum = (sum << 1) + byte.
uint32_t CalcChecksum(const uint8_t* data, size_t size);

// Checksum over the 52-byte canonical StatsRecord fields.
uint32_t CalcStatsChecksum(const StatsRecord& stats);

// Exact encoded byte length of the 0x41392521 stats payload for `key` (52..68 bytes).
size_t EncodedStatsSize(uint16_t key);

// Appends the obfuscated 0x41392521 stats payload to `out`.
// If `pad_byte_fn` is non-null, it is called to generate each random padding byte;
// otherwise padding bytes are written as 0.
void EncodeStatsSection(const StatsRecord& stats,
                        uint16_t key,
                        uint8_t (*pad_byte_fn)(),
                        ByteStream* out);

// Decodes the obfuscated 0x41392521 stats payload from `stream` at its current position.
// Returns false if `stream` does not contain enough remaining bytes.
bool DecodeStatsSection(ByteStream& stream, uint16_t key, StatsRecord* out);

// Appends the 4-byte length prefix + RLE stream for `raw` (`raw_size` bytes,
// typically kKillStatsSize) into `out`.
void CompressKillStats(const uint8_t* raw, size_t raw_size, ByteStream* out);

// Decompresses the 4-byte length prefix + RLE stream into `out` (`out_capacity` bytes).
// Sets `*out_uncompressed_size` (if non-null) to the header's declared length.
// Returns false on invalid header size or RLE overflow.
bool DecompressKillStats(const uint8_t* compressed,
                         size_t compressed_size,
                         uint8_t* out,
                         size_t out_capacity,
                         uint32_t* out_uncompressed_size = nullptr);

} // namespace a2c_codec
