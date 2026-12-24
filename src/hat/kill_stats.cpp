#include "kill_stats.h"
#include "core/a2c_codec.h"
#include "utils.h"

bool KillStats::Unmarshal(BinaryStream& section) {
    const std::vector<uint8_t>& buf = section.GetBuffer();
    const uint32_t pos = section.GetPosition();
    if (pos > buf.size()) {
        return false;
    }

    uint32_t declared_size = 0;
    bool ok = a2c_codec::DecompressKillStats(
        buf.data() + pos,
        buf.size() - pos,
        this->by_server_id.data(),
        this->by_server_id.size(),
        &declared_size);
    if (!ok || declared_size != this->by_server_id.size()) {
        Printf(LOG_Warning, "[kill_stats] Failed to unmarshal section (declared_size=%u)\n", declared_size);
        return false;
    }
    return true;
}

bool KillStats::Marshal(BinaryStream& section) {
    std::vector<uint8_t> compressed;
    a2c_codec::CompressKillStats(this->by_server_id.data(), this->by_server_id.size(), &compressed);
    section.WriteBytes(compressed.data(), compressed.size());
    return true;
}
