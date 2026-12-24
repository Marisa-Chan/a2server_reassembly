#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace IPFilter {

struct IPAddress {
    std::string Address;
    uint32_t Addr = 0;
    uint32_t Masked = 0;
    uint32_t Mask = 0;

    void FromString(const std::string& str);
};

struct IPFEntry {
    int32_t Action = 0;
    std::string Access;
    std::string UUID;
    IPAddress Address;
};

struct IPFFile {
    std::vector<IPFEntry> Entries;

    // +1 = explicitly allowed, -1 = explicitly blocked, 0 = not set in this IPF
    // (>1 = admin access entries with Access string, <-1 = special ban codes)
    int32_t CheckAddress(const std::string& addr, std::string& access) const;
    int32_t CheckAddress(const std::string& addr) const;
    int32_t CheckUUID(const std::string& uuid) const;
    void ReadIPF(const std::string& input, bool filename = false);
};

} // namespace IPFilter
