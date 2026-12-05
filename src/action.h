#pragma once

#include <cstdint>

#include "spell.h"
#include "unit.h"

struct Action {
public:
    int32_t action_kind;
    int32_t x;
    int32_t y;
    uint8_t gap_0xc[32];
    union {
        Unit* actor_unit;
        Group* actor_group;
    };
    Serializable* payload; // Can be spell or unit.
    Unit* target;
    uint8_t gap_0x38[28];

public:
    Action(); // 5b6c42 (client: 584db2)
};
