#pragma once

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/fs_util.h"

class FileException : public std::runtime_error {
public:
    enum Cause : int32_t {
        kNone = 0,
        kGeneric = 1,
        kFileNotFound = 2,
        kBadPath = 3,
        kTooManyOpenFiles = 4,
        kAccessDenied = 5,
        kInvalidFile = 6,
        kRemoveCurrentDir = 7,
        kDirectoryFull = 8,
        kBadSeek = 9,
        kHardIO = 10,
        kSharingViolation = 11,
        kLockViolation = 12,
        kDiskFull = 13,
        kEndOfFile = 14,
    };

    Cause cause;
    int32_t os_error;
    std::string filename;

    explicit FileException(Cause c = kGeneric, int32_t err = -1, const char* fname = nullptr)
        : std::runtime_error(fname ? std::string("File error: ") + fname : "File error"),
          cause(c),
          os_error(err),
          filename(fname ? fname : "") {}

    static Cause FromErrno(int err) {
        switch (err) {
        case 0:      return kNone;
        case ENOENT: return kFileNotFound;
        case ENOTDIR:
        case EINVAL: return kBadPath;
        case EMFILE:
        case ENFILE: return kTooManyOpenFiles;
        case EACCES:
        case EPERM:  return kAccessDenied;
        case EBADF:  return kInvalidFile;
        case ENOSPC: return kDiskFull;
        default:     return kGeneric;
        }
    }

    static Cause FromWin32Error(uint32_t err) {
        switch (err) {
        case 0:   return kNone;
        case 2:   return kFileNotFound;
        case 3:
        case 123: return kBadPath;
        case 4:   return kTooManyOpenFiles;
        case 5:   return kAccessDenied;
        case 6:   return kInvalidFile;
        case 16:  return kRemoveCurrentDir;
        case 32:  return kSharingViolation;
        case 33:  return kLockViolation;
        case 39:
        case 112: return kDiskFull;
        default:  return kGeneric;
        }
    }
};

class BinaryFile {
public:
    enum OpenMode : uint32_t {
        kRead = 0x0000,
        kWrite = 0x0001,
        kReadWrite = 0x0002,
        kShareExclusive = 0x0010,
        kShareDenyWrite = 0x0020,
        kShareDenyNone = 0x0040,
        kCreate = 0x1000,
        kNoTruncate = 0x2000,
    };

    enum SeekOrigin : uint32_t {
        kBegin = 0,
        kCurrent = 1,
        kEnd = 2,
    };

    virtual ~BinaryFile() = default;

    virtual bool IsOpen() const = 0;
    virtual uint64_t GetPosition() const = 0;
    virtual uint64_t GetLength() const = 0;
    virtual uint64_t Seek(int64_t offset, uint32_t origin) = 0;
    virtual uint32_t Read(void* buf, uint32_t count) = 0;
    virtual void Write(const void* buf, uint32_t count) = 0;
    virtual void Flush() {}
    virtual void Close() = 0;

    uint64_t SeekToBegin() { return this->Seek(0, kBegin); }
};

class DiskFile : public BinaryFile {
public:
    DiskFile() = default;

    DiskFile(const char* path, uint32_t mode) {
        FileException::Cause cause = FileException::kNone;
        if (!this->Open(path, mode, &cause)) {
            throw FileException(cause, errno, path);
        }
    }

    ~DiskFile() override {
        this->Close();
    }

    DiskFile(const DiskFile&) = delete;
    DiskFile& operator=(const DiskFile&) = delete;

    bool Open(const char* path, uint32_t mode, FileException::Cause* out_cause = nullptr) {
        this->Close();
        const bool want_write = (mode & kWrite) != 0;
        const bool want_rw = (mode & kReadWrite) != 0;
        const bool want_create = (mode & kCreate) != 0;
        const bool no_trunc = (mode & kNoTruncate) != 0;

        const char* fmode = "rb";
        if (want_rw) {
            if (want_create && !no_trunc) {
                fmode = "w+b";
            } else {
                fmode = "r+b";
            }
        } else if (want_write) {
            if (want_create && !no_trunc) {
                fmode = "wb";
            } else {
                fmode = "r+b";
            }
        }

        const std::string resolved_path = FsResolvePath(path);
        if (FsIsDirectory(resolved_path.c_str())) {
            if (out_cause != nullptr) {
                *out_cause = FileException::kAccessDenied;
            }
            return false;
        }
        this->fp = std::fopen(resolved_path.c_str(), fmode);
        if (this->fp == nullptr && (want_write || want_rw) && want_create && no_trunc) {
            this->fp = std::fopen(resolved_path.c_str(), want_rw ? "w+b" : "wb");
        }

        if (this->fp == nullptr) {
            if (out_cause != nullptr) {
                *out_cause = FileException::FromErrno(errno);
            }
            return false;
        }

        this->path = resolved_path;
        if (out_cause != nullptr) {
            *out_cause = FileException::kNone;
        }
        return true;
    }

    bool IsOpen() const override {
        return this->fp != nullptr;
    }

    uint64_t GetPosition() const override {
        if (this->fp == nullptr) {
            throw FileException(FileException::kInvalidFile);
        }
#ifdef _WIN32
        const int64_t pos = _ftelli64(this->fp);
#else
        const int64_t pos = ftello(this->fp);
#endif
        if (pos < 0) {
            throw FileException(FileException::kBadSeek, errno, this->path.c_str());
        }
        return static_cast<uint64_t>(pos);
    }

    uint64_t GetLength() const override {
        if (this->fp == nullptr) {
            throw FileException(FileException::kInvalidFile);
        }
        const int64_t cur = static_cast<int64_t>(this->GetPosition());
#ifdef _WIN32
        _fseeki64(this->fp, 0, SEEK_END);
        const int64_t end = _ftelli64(this->fp);
        _fseeki64(this->fp, cur, SEEK_SET);
#else
        fseeko(this->fp, 0, SEEK_END);
        const int64_t end = ftello(this->fp);
        fseeko(this->fp, cur, SEEK_SET);
#endif
        return end < 0 ? 0 : static_cast<uint64_t>(end);
    }

    uint64_t Seek(int64_t offset, uint32_t origin) override {
        if (this->fp == nullptr) {
            throw FileException(FileException::kInvalidFile);
        }
        int whence = SEEK_SET;
        if (origin == kCurrent) {
            whence = SEEK_CUR;
        } else if (origin == kEnd) {
            whence = SEEK_END;
        }
#ifdef _WIN32
        const int rc = _fseeki64(this->fp, offset, whence);
#else
        const int rc = fseeko(this->fp, offset, whence);
#endif
        if (rc != 0) {
            throw FileException(FileException::kBadSeek, errno, this->path.c_str());
        }
        return this->GetPosition();
    }

    uint32_t Read(void* buf, uint32_t count) override {
        if (this->fp == nullptr) {
            throw FileException(FileException::kInvalidFile);
        }
        if (count == 0) {
            return 0;
        }
        const size_t n = std::fread(buf, 1, count, this->fp);
        if (n < count && std::ferror(this->fp)) {
            throw FileException(FileException::kHardIO, errno, this->path.c_str());
        }
        return static_cast<uint32_t>(n);
    }

    void Write(const void* buf, uint32_t count) override {
        if (this->fp == nullptr) {
            throw FileException(FileException::kInvalidFile);
        }
        if (count == 0) {
            return;
        }
        const size_t n = std::fwrite(buf, 1, count, this->fp);
        if (n != count) {
            throw FileException(FileException::kDiskFull, errno, this->path.c_str());
        }
    }

    void Flush() override {
        if (this->fp != nullptr) {
            std::fflush(this->fp);
        }
    }

    void Close() override {
        if (this->fp != nullptr) {
            std::fclose(this->fp);
            this->fp = nullptr;
        }
    }

    static DiskFile* AttachFp(FILE* f, const char* fname = nullptr) {
        DiskFile* df = new DiskFile();
        df->fp = f;
        df->path = fname ? fname : "";
        return df;
    }

private:
    FILE* fp = nullptr;
    std::string path;
};

class MemoryFile : public BinaryFile {
public:
    MemoryFile() : owning(true), open(true) {}

    MemoryFile(const uint8_t* external_data, size_t external_size)
        : ext_data(external_data), ext_size(external_size), owning(false), open(true) {}

    bool IsOpen() const override {
        return this->open;
    }

    uint64_t GetPosition() const override {
        return this->pos;
    }

    uint64_t GetLength() const override {
        return this->owning ? this->owned_buf.size() : this->ext_size;
    }

    uint64_t Seek(int64_t offset, uint32_t origin) override {
        const int64_t len = static_cast<int64_t>(this->GetLength());
        int64_t target = 0;
        if (origin == kBegin) {
            target = offset;
        } else if (origin == kCurrent) {
            target = static_cast<int64_t>(this->pos) + offset;
        } else if (origin == kEnd) {
            target = len + offset;
        }
        if (target < 0) {
            throw FileException(FileException::kBadSeek);
        }
        this->pos = static_cast<size_t>(target);
        return this->pos;
    }

    uint32_t Read(void* buf, uint32_t count) override {
        const size_t len = static_cast<size_t>(this->GetLength());
        if (this->pos >= len || count == 0) {
            return 0;
        }
        const size_t avail = len - this->pos;
        const size_t to_read = (count < avail) ? count : avail;
        const uint8_t* src = this->owning ? this->owned_buf.data() : this->ext_data;
        std::memcpy(buf, src + this->pos, to_read);
        this->pos += to_read;
        return static_cast<uint32_t>(to_read);
    }

    void Write(const void* buf, uint32_t count) override {
        if (!this->owning) {
            throw FileException(FileException::kAccessDenied);
        }
        if (count == 0) {
            return;
        }
        if (this->pos + count > this->owned_buf.size()) {
            this->owned_buf.resize(this->pos + count);
        }
        std::memcpy(this->owned_buf.data() + this->pos, buf, count);
        this->pos += count;
    }

    void Close() override {
        this->open = false;
    }

    std::vector<uint8_t>& Buffer() {
        return this->owned_buf;
    }

    const std::vector<uint8_t>& Buffer() const {
        return this->owned_buf;
    }

private:
    std::vector<uint8_t> owned_buf;
    const uint8_t* ext_data = nullptr;
    size_t ext_size = 0;
    size_t pos = 0;
    bool owning = true;
    bool open = false;
};
