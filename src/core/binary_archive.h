#pragma once

#include <cstdint>
#include <cstring>
#include <list>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/binary_file.h"
#include "core/rtti.h"

class ArchiveException : public std::runtime_error {
public:
    enum Cause : int32_t {
        kNone = 0,
        kGeneric = 1,
        kReadOnly = 2,
        kEndOfFile = 3,
        kWriteOnly = 4,
        kBadIndex = 5,
        kBadClass = 6,
        kBadSchema = 7,
    };

    Cause cause;

    explicit ArchiveException(Cause c = kGeneric, const char* msg = "Archive error")
        : std::runtime_error(msg), cause(c) {}
};

// Binary stream compatible with MFC CArchive (32-bit ANSI format), used for
// retail World\Data\Data.bin and .sav savegames.
class BinaryArchive {
public:
    enum Mode : uint32_t {
        kStore = 0,
        kLoad = 1,
    };

    BinaryArchive(BinaryFile* target_file, Mode archive_mode)
        : file(target_file), mode(archive_mode) {
        this->load_entries.push_back({ nullptr, false });
    }

    ~BinaryArchive() {
        try {
            this->Close();
        } catch (...) {
        }
    }

    BinaryArchive(const BinaryArchive&) = delete;
    BinaryArchive& operator=(const BinaryArchive&) = delete;

    bool IsLoading() const { return this->mode == kLoad; }
    bool IsStoring() const { return this->mode == kStore; }

    void Flush() {
        if (this->file == nullptr || this->closed) {
            return;
        }
        if (this->mode == kStore) {
            if (this->buf_pos > 0) {
                this->file->Write(this->buf, this->buf_pos);
                this->buf_pos = 0;
            }
        } else {
            if (this->buf_pos < this->buf_len) {
                const int64_t unread = static_cast<int64_t>(this->buf_len - this->buf_pos);
                this->file->Seek(-unread, BinaryFile::kCurrent);
                this->buf_pos = 0;
                this->buf_len = 0;
            }
        }
    }

    void Close() {
        if (!this->closed) {
            this->Flush();
            this->closed = true;
        }
    }

    uint32_t Read(void* dst, uint32_t count) {
        if (!this->IsLoading()) {
            throw ArchiveException(ArchiveException::kWriteOnly);
        }
        if (count == 0) {
            return 0;
        }

        uint8_t* out = static_cast<uint8_t*>(dst);
        uint32_t total = 0;

        while (total < count) {
            if (this->buf_pos < this->buf_len) {
                const uint32_t avail = this->buf_len - this->buf_pos;
                const uint32_t take = (count - total < avail) ? (count - total) : avail;
                std::memcpy(out + total, this->buf + this->buf_pos, take);
                this->buf_pos += take;
                total += take;
            } else {
                const uint32_t remaining = count - total;
                if (remaining >= kBufSize) {
                    const uint32_t n = this->file->Read(out + total, remaining);
                    total += n;
                    if (n < remaining) {
                        break;
                    }
                } else {
                    this->buf_pos = 0;
                    this->buf_len = this->file->Read(this->buf, kBufSize);
                    if (this->buf_len == 0) {
                        break;
                    }
                }
            }
        }

        return total;
    }

    void ReadExact(void* dst, uint32_t count) {
        if (this->Read(dst, count) != count) {
            throw ArchiveException(ArchiveException::kEndOfFile, "Unexpected EOF in BinaryArchive");
        }
    }

    void Write(const void* src, uint32_t count) {
        if (!this->IsStoring()) {
            throw ArchiveException(ArchiveException::kReadOnly);
        }
        if (count == 0) {
            return;
        }

        const uint8_t* in = static_cast<const uint8_t*>(src);
        uint32_t written = 0;

        while (written < count) {
            const uint32_t space = kBufSize - this->buf_pos;
            const uint32_t remaining = count - written;
            if (this->buf_pos == 0 && remaining >= kBufSize) {
                this->file->Write(in + written, remaining);
                written += remaining;
            } else {
                const uint32_t take = (remaining < space) ? remaining : space;
                std::memcpy(this->buf + this->buf_pos, in + written, take);
                this->buf_pos += take;
                written += take;
                if (this->buf_pos == kBufSize) {
                    this->file->Write(this->buf, kBufSize);
                    this->buf_pos = 0;
                }
            }
        }
    }

    // Primitive streaming (little-endian).
    BinaryArchive& operator<<(char v)               { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(signed char v)        { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(unsigned char v)      { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(short v)              { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(unsigned short v)     { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(int v)                { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(unsigned int v)       { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(long v)               { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(unsigned long v)      { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(long long v)          { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(unsigned long long v) { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(float v)              { this->Write(&v, sizeof(v)); return *this; }
    BinaryArchive& operator<<(double v)             { this->Write(&v, sizeof(v)); return *this; }

    BinaryArchive& operator>>(char& v)               { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(signed char& v)        { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(unsigned char& v)      { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(short& v)              { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(unsigned short& v)     { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(int& v)                { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(unsigned int& v)       { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(long& v)               { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(unsigned long& v)      { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(long long& v)          { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(unsigned long long& v) { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(float& v)              { this->ReadExact(&v, sizeof(v)); return *this; }
    BinaryArchive& operator>>(double& v)             { this->ReadExact(&v, sizeof(v)); return *this; }

    // MFC WriteCount / ReadCount (32-bit CArchive wire format).
    void WriteCount(uint32_t count) {
        if (count < 0xFFFFu) {
            *this << static_cast<uint16_t>(count);
        } else {
            *this << static_cast<uint16_t>(0xFFFFu);
            *this << count;
        }
    }

    uint32_t ReadCount() {
        uint16_t w = 0;
        *this >> w;
        if (w != 0xFFFFu) {
            return w;
        }
        uint32_t dw = 0;
        *this >> dw;
        return dw;
    }

    // MFC ANSI CString wire format.
    void WriteStringBytes(const char* data, uint32_t len) {
        if (len < 0xFFu) {
            *this << static_cast<uint8_t>(len);
        } else if (len < 0xFFFEu) {
            *this << static_cast<uint8_t>(0xFFu);
            *this << static_cast<uint16_t>(len);
        } else {
            *this << static_cast<uint8_t>(0xFFu);
            *this << static_cast<uint16_t>(0xFFFFu);
            *this << len;
        }
        if (len > 0) {
            this->Write(data, len);
        }
    }

    void ReadStringBytes(std::string& out) {
        uint8_t b = 0;
        *this >> b;
        uint32_t len = 0;
        if (b < 0xFFu) {
            len = b;
        } else {
            uint16_t w = 0;
            *this >> w;
            if (w == 0xFFFEu) {
                throw ArchiveException(ArchiveException::kBadIndex, "Unexpected Unicode string in ANSI archive");
            }
            if (w == 0xFFFFu) {
                *this >> len;
            } else {
                len = w;
            }
        }
        out.resize(len);
        if (len > 0) {
            this->ReadExact(&out[0], len);
        }
    }

    BinaryArchive& operator<<(const std::string& s) {
        this->WriteStringBytes(s.data(), static_cast<uint32_t>(s.size()));
        return *this;
    }

    BinaryArchive& operator>>(std::string& s) {
        this->ReadStringBytes(s);
        return *this;
    }

#ifdef _AFX
    BinaryArchive& operator<<(const CString& s) {
        this->WriteStringBytes(static_cast<const char*>(s), static_cast<uint32_t>(s.GetLength()));
        return *this;
    }

    BinaryArchive& operator>>(CString& s) {
        std::string tmp;
        this->ReadStringBytes(tmp);
        s = CString(tmp.data(), static_cast<int>(tmp.size()));
        return *this;
    }
#endif

    // MFC WriteObject / ReadObject (exact class/object PID encoding).
    void WriteObject(const Serializable* obj) {
        if (!this->IsStoring()) {
            throw ArchiveException(ArchiveException::kReadOnly);
        }

        if (obj == nullptr) {
            *this << kNullTag;
            return;
        }

        auto it = this->store_map.find(obj);
        if (it != this->store_map.end()) {
            const uint32_t pid = it->second;
            if (pid < kBigObjectTag) {
                *this << static_cast<uint16_t>(pid);
            } else {
                *this << kBigObjectTag;
                *this << pid;
            }
            return;
        }

        const RuntimeClass* cls = obj->GetRuntimeClass();
        this->WriteClass(cls);

        const uint32_t obj_pid = this->next_store_pid++;
        this->store_map[obj] = obj_pid;
        const_cast<Serializable*>(obj)->Serialize(*this);
    }

    Serializable* ReadObject(const RuntimeClass* expected_class = nullptr) {
        if (!this->IsLoading()) {
            throw ArchiveException(ArchiveException::kWriteOnly);
        }

        uint16_t wtag = 0;
        *this >> wtag;

        if (wtag == kNullTag) {
            return nullptr;
        }

        if (wtag == kNewClassTag) {
            uint16_t schema = 0;
            uint16_t name_len = 0;
            *this >> schema >> name_len;
            if (name_len == 0 || name_len > 256) {
                throw ArchiveException(ArchiveException::kBadClass, "Invalid class name length");
            }

            char name_buf[257];
            this->ReadExact(name_buf, name_len);
            name_buf[name_len] = '\0';

            const RuntimeClass* cls = RuntimeClass::FindByName(name_buf);
            if (cls == nullptr) {
                throw ArchiveException(ArchiveException::kBadClass, "Unknown serialized class");
            }
            if (schema != cls->schema) {
                throw ArchiveException(ArchiveException::kBadSchema, "Serialized class schema mismatch");
            }
            if (expected_class != nullptr && !cls->IsDerivedFrom(expected_class)) {
                throw ArchiveException(ArchiveException::kBadClass, "Unexpected serialized class");
            }

            this->load_entries.push_back({ cls, true });
            return this->CreateAndLoadObject(cls);
        }

        bool is_class = false;
        uint32_t pid = 0;
        if (wtag == kBigObjectTag) {
            uint32_t dw = 0;
            *this >> dw;
            is_class = (dw & kBigClassTag) != 0;
            pid = dw & ~kBigClassTag;
        } else {
            is_class = (wtag & kClassTag) != 0;
            pid = wtag & ~kClassTag;
        }

        if (pid == 0 || pid >= this->load_entries.size()) {
            throw ArchiveException(ArchiveException::kBadIndex, "Archive PID out of range");
        }

        const LoadEntry& entry = this->load_entries[pid];
        if (is_class) {
            if (!entry.is_class) {
                throw ArchiveException(ArchiveException::kBadIndex, "Expected class PID");
            }
            const RuntimeClass* cls = static_cast<const RuntimeClass*>(entry.ptr);
            if (expected_class != nullptr && !cls->IsDerivedFrom(expected_class)) {
                throw ArchiveException(ArchiveException::kBadClass, "Unexpected serialized class");
            }
            return this->CreateAndLoadObject(cls);
        }

        if (entry.is_class) {
            throw ArchiveException(ArchiveException::kBadIndex, "Expected object PID");
        }
        Serializable* obj = const_cast<Serializable*>(static_cast<const Serializable*>(entry.ptr));
        if (expected_class != nullptr && obj != nullptr && !obj->GetRuntimeClass()->IsDerivedFrom(expected_class)) {
            throw ArchiveException(ArchiveException::kBadClass, "Unexpected back-referenced class");
        }
        return obj;
    }

    BinaryArchive& operator<<(const Serializable* obj) {
        this->WriteObject(obj);
        return *this;
    }

private:
    static constexpr uint32_t kBufSize = 4096;
    static constexpr uint16_t kNullTag = 0x0000;
    static constexpr uint16_t kNewClassTag = 0xFFFF;
    static constexpr uint16_t kClassTag = 0x8000;
    static constexpr uint16_t kBigObjectTag = 0x7FFF;
    static constexpr uint32_t kBigClassTag = 0x80000000u;

    struct LoadEntry {
        const void* ptr;
        bool is_class;
    };

    void WriteClass(const RuntimeClass* cls) {
        if (cls == nullptr || cls->schema == 0xFFFF) {
            throw ArchiveException(ArchiveException::kBadClass, "Class is not serializable");
        }
        auto it = this->store_map.find(cls);
        if (it != this->store_map.end()) {
            const uint32_t pid = it->second;
            if (pid < kBigObjectTag) {
                *this << static_cast<uint16_t>(kClassTag | pid);
            } else {
                *this << kBigObjectTag;
                *this << static_cast<uint32_t>(kBigClassTag | pid);
            }
            return;
        }

        *this << kNewClassTag;
        *this << cls->schema;
        const uint16_t name_len = static_cast<uint16_t>(std::strlen(cls->class_name));
        *this << name_len;
        this->Write(cls->class_name, name_len);

        this->store_map[cls] = this->next_store_pid++;
    }

    Serializable* CreateAndLoadObject(const RuntimeClass* cls) {
        Serializable* obj = cls->CreateObject();
        if (obj == nullptr) {
            throw std::bad_alloc();
        }
        this->load_entries.push_back({ obj, false });
        try {
            obj->Serialize(*this);
        } catch (...) {
            delete obj;
            throw;
        }
        return obj;
    }

    BinaryFile* file = nullptr;
    Mode mode = kLoad;
    bool closed = false;
    uint8_t buf[kBufSize] = {};
    uint32_t buf_pos = 0;
    uint32_t buf_len = 0;
    std::unordered_map<const void*, uint32_t> store_map;
    uint32_t next_store_pid = 1;
    std::vector<LoadEntry> load_entries;
};

// Container serialization helpers preserving exact MFC CArray/CList/CMap/CStringArray wire format.

template <typename T>
inline void SerializePodVector(BinaryArchive& ar, std::vector<T>& vec) {
    if (ar.IsStoring()) {
        ar.WriteCount(static_cast<uint32_t>(vec.size()));
        if (!vec.empty()) {
            ar.Write(vec.data(), static_cast<uint32_t>(vec.size() * sizeof(T)));
        }
    } else {
        const uint32_t count = ar.ReadCount();
        vec.resize(count);
        if (count > 0) {
            ar.ReadExact(vec.data(), static_cast<uint32_t>(count * sizeof(T)));
        }
    }
}

inline void SerializeStringVector(BinaryArchive& ar, std::vector<std::string>& vec) {
    if (ar.IsStoring()) {
        ar.WriteCount(static_cast<uint32_t>(vec.size()));
        for (const std::string& s : vec) {
            ar << s;
        }
    } else {
        const uint32_t count = ar.ReadCount();
        vec.resize(count);
        for (uint32_t i = 0; i < count; ++i) {
            ar >> vec[i];
        }
    }
}

template <typename T>
inline void SerializePodList(BinaryArchive& ar, std::list<T>& list) {
    if (ar.IsStoring()) {
        ar.WriteCount(static_cast<uint32_t>(list.size()));
        for (const T& item : list) {
            ar.Write(&item, static_cast<uint32_t>(sizeof(T)));
        }
    } else {
        list.clear();
        const uint32_t count = ar.ReadCount();
        for (uint32_t i = 0; i < count; ++i) {
            T item{};
            ar.ReadExact(&item, static_cast<uint32_t>(sizeof(T)));
            list.push_back(item);
        }
    }
}

template <typename K, typename V>
inline void SerializePodMap(BinaryArchive& ar, std::unordered_map<K, V>& map) {
    if (ar.IsStoring()) {
        ar.WriteCount(static_cast<uint32_t>(map.size()));
        for (const auto& kv : map) {
            ar.Write(&kv.first, static_cast<uint32_t>(sizeof(K)));
            ar.Write(&kv.second, static_cast<uint32_t>(sizeof(V)));
        }
    } else {
        map.clear();
        const uint32_t count = ar.ReadCount();
        for (uint32_t i = 0; i < count; ++i) {
            K key{};
            V val{};
            ar.ReadExact(&key, static_cast<uint32_t>(sizeof(K)));
            ar.ReadExact(&val, static_cast<uint32_t>(sizeof(V)));
            map[key] = val;
        }
    }
}

#ifdef _AFX
inline void SerializeStringArray(BinaryArchive& ar, CStringArray& arr) {
    if (ar.IsStoring()) {
        const uint32_t count = static_cast<uint32_t>(arr.GetSize());
        ar.WriteCount(count);
        for (uint32_t i = 0; i < count; ++i) {
            ar << arr[i];
        }
    } else {
        const uint32_t count = ar.ReadCount();
        arr.SetSize(static_cast<INT_PTR>(count));
        for (uint32_t i = 0; i < count; ++i) {
            ar >> arr[i];
        }
    }
}
#endif

#ifdef __AFXTEMPL_H__
// Transition helpers for MFC template containers until Phases 5-6 replace them with STL.
template <typename T, typename ArgT>
inline void SerializePodArray(BinaryArchive& ar, CArray<T, ArgT>& arr) {
    if (ar.IsStoring()) {
        const uint32_t count = static_cast<uint32_t>(arr.GetSize());
        ar.WriteCount(count);
        if (count > 0) {
            ar.Write(arr.GetData(), static_cast<uint32_t>(count * sizeof(T)));
        }
    } else {
        const uint32_t count = ar.ReadCount();
        arr.SetSize(static_cast<INT_PTR>(count));
        if (count > 0) {
            ar.ReadExact(arr.GetData(), static_cast<uint32_t>(count * sizeof(T)));
        }
    }
}

template <typename T, typename ArgT>
inline void SerializePodList(BinaryArchive& ar, CList<T, ArgT>& list) {
    if (ar.IsStoring()) {
        ar.WriteCount(static_cast<uint32_t>(list.GetCount()));
        POSITION it = list.GetHeadPosition();
        while (it != nullptr) {
            const T& item = list.GetNext(it);
            ar.Write(&item, static_cast<uint32_t>(sizeof(T)));
        }
    } else {
        list.RemoveAll();
        const uint32_t count = ar.ReadCount();
        for (uint32_t i = 0; i < count; ++i) {
            T item{};
            ar.ReadExact(&item, static_cast<uint32_t>(sizeof(T)));
            list.AddTail(item);
        }
    }
}

template <typename K, typename ArgK, typename V, typename ArgV>
inline void SerializePodMap(BinaryArchive& ar, CMap<K, ArgK, V, ArgV>& map) {
    if (ar.IsStoring()) {
        ar.WriteCount(static_cast<uint32_t>(map.GetCount()));
        POSITION it = map.GetStartPosition();
        while (it != nullptr) {
            K key{};
            V val{};
            map.GetNextAssoc(it, key, val);
            ar.Write(&key, static_cast<uint32_t>(sizeof(K)));
            ar.Write(&val, static_cast<uint32_t>(sizeof(V)));
        }
    } else {
        map.RemoveAll();
        const uint32_t count = ar.ReadCount();
        for (uint32_t i = 0; i < count; ++i) {
            K key{};
            V val{};
            ar.ReadExact(&key, static_cast<uint32_t>(sizeof(K)));
            ar.ReadExact(&val, static_cast<uint32_t>(sizeof(V)));
            map.SetAt(key, val);
        }
    }
}
#endif
