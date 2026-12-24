#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace core_crc32_detail {

inline const std::array<uint32_t, 256>& GetTable() {
    static const std::array<uint32_t, 256> kTable = []() {
        std::array<uint32_t, 256> table = {};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int32_t j = 0; j < 8; ++j) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        return table;
    }();
    return kTable;
}

} // namespace core_crc32_detail

// IEEE 802.3 CRC-32. Returns 0 for null or empty input.
inline uint32_t CalcCrc32(const void* data, size_t size) {
    if (data == nullptr || size == 0) {
        return 0;
    }

    const std::array<uint32_t, 256>& table = core_crc32_detail::GetTable();
    uint32_t crc = 0xFFFFFFFFu;
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        crc = (crc >> 8) ^ table[(crc & 0xFFu) ^ p[i]];
    }
    return crc ^ 0xFFFFFFFFu;
}
