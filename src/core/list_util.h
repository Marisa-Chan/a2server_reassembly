#ifndef CORE_LIST_UTIL_H
#define CORE_LIST_UTIL_H

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <list>
#include <utility>

#include "core/int_size.h"

template <typename T>
struct ListTypeIdentity {
    using type = T;
};

template <typename T>
inline T ListPopFront(std::list<T>& list) {
    T val = std::move(list.front());
    list.pop_front();
    return val;
}

template <typename T>
inline T ListPopBack(std::list<T>& list) {
    T val = std::move(list.back());
    list.pop_back();
    return val;
}

template <typename T>
inline typename std::list<T>::iterator ListFind(std::list<T>& list, const typename ListTypeIdentity<T>::type& val) {
    return std::find(list.begin(), list.end(), val);
}

template <typename T>
inline typename std::list<T>::const_iterator ListFind(const std::list<T>& list, const typename ListTypeIdentity<T>::type& val) {
    return std::find(list.begin(), list.end(), val);
}

template <typename T>
inline bool ListContains(const std::list<T>& list, const typename ListTypeIdentity<T>::type& val) {
    return std::find(list.begin(), list.end(), val) != list.end();
}

template <typename T>
inline bool ListRemoveFirst(std::list<T>& list, const typename ListTypeIdentity<T>::type& val) {
    auto it = std::find(list.begin(), list.end(), val);
    if (it != list.end()) {
        list.erase(it);
        return true;
    }
    return false;
}

template <typename T>
inline typename std::list<T>::iterator ListNth(std::list<T>& list, int32_t index) {
    if (index < 0 || static_cast<size_t>(index) >= list.size()) {
        return list.end();
    }
    auto it = list.begin();
    std::advance(it, index);
    return it;
}

template <typename T>
inline typename std::list<T>::const_iterator ListNth(const std::list<T>& list, int32_t index) {
    if (index < 0 || static_cast<size_t>(index) >= list.size()) {
        return list.end();
    }
    auto it = list.begin();
    std::advance(it, index);
    return it;
}

#endif
