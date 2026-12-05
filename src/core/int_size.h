#ifndef CORE_INT_SIZE_H
#define CORE_INT_SIZE_H

#include <cstdint>

template <typename C>
constexpr int32_t IntSize(const C& c) {
    return static_cast<int32_t>(c.size());
}

#endif
