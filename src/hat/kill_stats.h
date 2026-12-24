#pragma once

#include <array>
#include <cstdint>
#include "core/byte_stream.h"

struct KillStats {
    std::array<uint8_t, 2560> by_server_id;

    bool Unmarshal(ByteStream& section55555555);
    bool Marshal(ByteStream& section55555555);
};
