#ifndef CORE_VEC_UTIL_H
#define CORE_VEC_UTIL_H

#include <cstdint>
#include <vector>

template <typename T>
struct VecTypeIdentity {
    using type = T;
};

template <typename T>
inline int32_t VecAdd(std::vector<T>& vec, const typename VecTypeIdentity<T>::type& val) {
    const int32_t idx = static_cast<int32_t>(vec.size());
    vec.push_back(val);
    return idx;
}

template <typename T>
inline void VecSetAtGrow(std::vector<T>& vec, int32_t index, const typename VecTypeIdentity<T>::type& val) {
    if (index < 0) {
        return;
    }
    const size_t idx = static_cast<size_t>(index);
    if (idx >= vec.size()) {
        vec.resize(idx + 1);
    }
    vec[idx] = val;
}

template <typename T>
inline void VecRemoveAt(std::vector<T>& vec, int32_t index, int32_t count = 1) {
    if (index < 0 || count <= 0 || static_cast<size_t>(index) >= vec.size()) {
        return;
    }
    const size_t start = static_cast<size_t>(index);
    const size_t end = (start + static_cast<size_t>(count) < vec.size()) ? (start + static_cast<size_t>(count)) : vec.size();
    vec.erase(vec.begin() + start, vec.begin() + end);
}

template <typename T>
inline void VecInsertAt(std::vector<T>& vec, int32_t index, const typename VecTypeIdentity<T>::type& val, int32_t count = 1) {
    if (index < 0 || count <= 0) {
        return;
    }
    const size_t idx = static_cast<size_t>(index);
    if (idx >= vec.size()) {
        vec.resize(idx + static_cast<size_t>(count));
        for (int32_t i = 0; i < count; ++i) {
            vec[idx + static_cast<size_t>(i)] = val;
        }
    } else {
        vec.insert(vec.begin() + idx, static_cast<size_t>(count), val);
    }
}

template <typename T>
inline void VecInsertAt(std::vector<T>& vec, int32_t index, const std::vector<T>* other) {
    if (other == nullptr || other->empty() || index < 0) {
        return;
    }
    const size_t idx = static_cast<size_t>(index);
    if (idx > vec.size()) {
        vec.resize(idx);
    }
    vec.insert(vec.begin() + idx, other->begin(), other->end());
}

template <typename T>
inline int32_t VecAppend(std::vector<T>& dst, const std::vector<T>& src) {
    const int32_t old_size = static_cast<int32_t>(dst.size());
    dst.insert(dst.end(), src.begin(), src.end());
    return old_size;
}

#endif
