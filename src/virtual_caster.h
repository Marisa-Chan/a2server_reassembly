#pragma once

#include <cstdint>

#include "token.h"


class VirtualCaster : public Token {
public:
    DECLARE_SERIALIZABLE(VirtualCaster); // Runtime class definition at 6363d0.

public: // VTable at 0060ef88.
    virtual ~VirtualCaster(); // 528993 (client: 5176dc)
    virtual void Serialize(BinaryArchive& ar) override; // 55d009 (client: 537860)

public:
    VirtualCaster(); // 528900 (client: 517649)

public:
    uint8_t range;
    uint8_t gap_0x3d[3];
    uint8_t* properties; // Initialized with a 6-byte array.
};
