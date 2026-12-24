#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sha1 {

struct Context {
    uint32_t total[2];
    uint32_t state[5];
    uint8_t buffer[64];
};

void Init(Context* ctx);
void Update(Context* ctx, const void* input, size_t len);
void Finish(Context* ctx, uint8_t output[20]);

void Calc(const void* src, size_t len, uint8_t output[20]);
bool CalcFile(const char* path, uint8_t output[20]);

void ToHexString(const uint8_t hash[20], char hexstring[41]);
std::string ToHexString(const uint8_t hash[20]);

} // namespace sha1
