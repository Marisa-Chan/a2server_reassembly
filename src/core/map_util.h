#pragma once

#include <unordered_map>

#include "core/int_size.h"

template <typename T>
struct MapTypeIdentity {
    using type = T;
};

template <typename K, typename V>
inline bool MapLookup(const std::unordered_map<K, V>& map, const typename MapTypeIdentity<K>::type& key, V& out_value) {
    auto it = map.find(key);
    if (it == map.end()) {
        return false;
    }
    out_value = it->second;
    return true;
}
