#include "file.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/fs_util.h"
#ifndef A2EDITOR
#include "director.h"
#endif
#include "resource.h"


int32_t CalcBufferChecksum(const uint8_t* data, size_t size) {
    uint32_t checksum = 0;
    if (data == nullptr || size == 0) {
        return 0;
    }

    const size_t full_words = size / sizeof(uint32_t);
    for (size_t i = 0; i < full_words; i++) {
        uint32_t word = 0;
        std::memcpy(&word, data + i * sizeof(uint32_t), sizeof(uint32_t));
        checksum += word;
    }

    const size_t rem = size % sizeof(uint32_t);
    if (rem > 0) {
        uint32_t tail = 0;
        std::memcpy(&tail, data + full_words * sizeof(uint32_t), rem);
        checksum += tail;
    }

    return static_cast<int32_t>(checksum);
}

// 4f1d0d (client: 4f49fe) - File checksum (simple sum of int32-s).
int __cdecl CalcFileChecksum(std::string filename) {
    DiskFile file;
    ResArchiveFile res_file;
    BinaryFile* active_file = nullptr;

#if !defined(A2CLIENT) && !defined(A2EDITOR)
    // loading_map_bug hook (4F1D4A): resolve relative map paths against the tenant
    // directory first, falling back to the server executable directory, then .res archives.
    std::string open_path = ResolveTenantPath(filename, true);
    if (file.Open(open_path.c_str(), BinaryFile::kRead) || (open_path != filename && file.Open(filename.c_str(), BinaryFile::kRead))) {
        active_file = &file;
    } else if (res_file.Open(filename.c_str(), BinaryFile::kRead)) {
        active_file = &res_file;
    } else {
        return 0;
    }
#else
    if (file.Open(filename.c_str(), BinaryFile::kRead)) {
        active_file = &file;
    } else if (res_file.Open(filename.c_str(), BinaryFile::kRead)) {
        active_file = &res_file;
    } else {
        return 0;
    }
#endif

    const uint32_t file_length = static_cast<uint32_t>(active_file->GetLength());
    std::vector<uint8_t> buffer(file_length);
    if (file_length > 0) {
        const uint32_t bytes_read = active_file->Read(buffer.data(), file_length);
        if (bytes_read < file_length) {
            buffer.resize(bytes_read);
        }
    }
    active_file->Close();

    return CalcBufferChecksum(buffer.data(), buffer.size());
}

// 4e67ea (client: 4ebd1a)
ResArchiveFile::ResArchiveFile() {
    this->file = nullptr;
    this->owner = nullptr;
}


// 4e6813 (client: 4ebd43)
ResArchiveFile::ResArchiveFile(const char* filename, uint32_t open_flags) {
    if (!this->Open(filename, open_flags)) {
        throw FileException(FileException::kAccessDenied, -1, filename);
    }
}

// 4e6882 (client: 4ebdb2)
ResArchiveFile::~ResArchiveFile() {
    this->Close();
}

bool ResArchiveFile::IsOpen() const {
    return this->file != nullptr;
}

// 4e6d04 (client: 4ec234)
uint64_t ResArchiveFile::GetPosition() const {
    return static_cast<uint64_t>(this->position);
}

// 4e68d3 (client: 4ebe03)
bool ResArchiveFile::Open(const char* filename, uint32_t open_flags, FileException::Cause* out_cause) {
    if (this->file != nullptr) {
        this->Close();
    }
    char fname[1024];
    pathStrCpy(filename, fname);

    if (open_flags & BinaryFile::kWrite) {
        return false;
    }

    char fbuf[1024];
    strcpy(fbuf, fname);

    FatInfo* inf = Resources::Active().GetFatInfo(fbuf);
    if (inf == nullptr) {
        if (out_cause != nullptr) {
            *out_cause = FileException::kFileNotFound;
        }
        return false;
    }

    this->file = inf->file;
    this->owner = inf->owner;
    this->offset = static_cast<int32_t>(inf->offset);
    this->size = static_cast<int32_t>(inf->size);

    delete inf;

    this->position = 0;

    if (out_cause != nullptr) {
        *out_cause = FileException::kNone;
    }

    return true;
}

// 4e6acb (client: 4ebffb)
uint64_t ResArchiveFile::Seek(int64_t lOff, uint32_t nFrom) {
    if (this->file == nullptr) {
        throw FileException(FileException::kInvalidFile);
    }

    if (nFrom == BinaryFile::kBegin) {
        if (this->size < lOff || lOff < 0) {
            throw FileException(FileException::kBadSeek);
        }
        this->position = static_cast<int32_t>(lOff);
    } else if (nFrom == BinaryFile::kCurrent) {
        if (this->size < lOff + this->position || lOff + this->position < 0) {
            throw FileException(FileException::kBadSeek);
        }
        this->position = static_cast<int32_t>(this->position + lOff);
    } else if (nFrom == BinaryFile::kEnd) {
        if (-this->size != lOff && this->size <= -lOff) {
            throw FileException(FileException::kBadSeek);
        }
        this->position = static_cast<int32_t>(this->size + lOff);
    }
    return static_cast<uint64_t>(this->position);
}

// 4e6b9b (client: 4ec0cb)
uint64_t ResArchiveFile::GetLength() const {
    return static_cast<uint64_t>(this->size);
}

// 4e6bac (client: 4ec0dc)
uint32_t ResArchiveFile::Read(void* lpBuf, uint32_t nCount) {
    if (this->file == nullptr) {
        throw FileException(FileException::kInvalidFile);
    }

    uint32_t toRead = 0;
    if (nCount < static_cast<uint32_t>(this->size - this->position)) {
        toRead = nCount;
    } else {
        toRead = static_cast<uint32_t>(this->size - this->position);
    }

    int64_t read_offset = static_cast<int64_t>(this->offset) + this->position;

    Resources* owner_res = (this->owner != nullptr) ? this->owner : &Resources::ResFiles;

    if (toRead == 0) {
        owner_res->ReadAt(this->file, read_offset, nullptr, 0);
        return 0;
    }

    this->position += static_cast<int32_t>(toRead);

    if (this->size < this->position) {
        throw FileException(FileException::kEndOfFile);
    }

    return owner_res->ReadAt(this->file, read_offset, lpBuf, toRead);
}

// 4e6c68 (client: 4ec198)
void ResArchiveFile::Write(const void* lpBuf, uint32_t nCount) {
    (void)lpBuf;
    (void)nCount;
    throw FileException(FileException::kAccessDenied);
}

// 4e6cbb (client: 4ec1eb)
void ResArchiveFile::Flush() {
}

// 4e6cc6 (client: 4ec1f6)
void ResArchiveFile::Close() {
    Resources* owner_res = (this->owner != nullptr) ? this->owner : &Resources::ResFiles;
    owner_res->CloseFile(this->file);
    this->file = nullptr;
    this->owner = nullptr;
}

// 4e6a97 (client: 4ebfc7)
void ResArchiveFile::Rewind() {
    this->Seek(0, BinaryFile::kBegin);
}
