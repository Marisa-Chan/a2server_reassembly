#include "file.h"

#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <string>

#include "util.h"
#include "resource.h"


// 4f1d0d (client: 4f49fe) - File checksum (simple sum of int32-s).
int __cdecl CalcFileChecksum(std::string filename) {
    DiskFile file;
    int checksum = 0;

#if !defined(A2CLIENT) && !defined(A2EDITOR)
    // loading_map_bug hook (4F1D4A): resolve relative map paths against the server executable directory.
    std::string open_path = filename;
    const char* raw_name = filename.c_str();
    const bool is_abs = (raw_name[0] != '\0' && raw_name[1] == ':') ||
                        raw_name[0] == '\\' || raw_name[0] == '/';
    if (!is_abs) {
        char module_fn[MAX_PATH] = {};
        if (GetModuleFileNameA(nullptr, module_fn, MAX_PATH - 1) > 0) {
            std::string dir(module_fn);
            size_t slash_fwd = dir.rfind('/');
            size_t slash_bwd = dir.rfind('\\');
            size_t k = slash_fwd;
            if (k == std::string::npos || (slash_bwd != std::string::npos && k < slash_bwd)) {
                k = slash_bwd;
            }
            if (k != std::string::npos) {
                dir.erase(k + 1);
                dir += raw_name;
                open_path = dir.c_str();
            }
        }
    }
    if (!file.Open(open_path.c_str(), BinaryFile::kRead) &&
        (open_path == filename || !file.Open(filename.c_str(), BinaryFile::kRead))) {
        return checksum;
    }
#else
    if (!file.Open(filename.c_str(), BinaryFile::kRead)) {
        return checksum;
    }
#endif

    const uint32_t file_length = static_cast<uint32_t>(file.GetLength());
    const uint32_t padded_length = (file_length & 0xfffffffc) + 4;
    int32_t* buffer = static_cast<int32_t*>(malloc(padded_length));
    if (buffer == nullptr) {
        file.Close();
        return checksum;
    }

    memset(buffer, 0, padded_length);
    file.Read(buffer, file_length);
    file.Close();

    const uint32_t word_count = padded_length / sizeof(int32_t);
    for (uint32_t index = 0; index < word_count; index++) {
        checksum += buffer[index];
    }

    free(buffer);
    return checksum;
}

// 4e67ea (client: 4ebd1a)
ResArchiveFile::ResArchiveFile() {
    this->file = nullptr;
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
    char fname[1024];
    pathStrCpy(filename, fname);

    if (open_flags & BinaryFile::kWrite) {
        return false;
    }

    char fbuf[1024];
    strcpy(fbuf, fname);

    FatInfo* inf = Resources::ResFiles.GetFatInfo(fbuf);
    if (inf == nullptr) {
        if (out_cause != nullptr) {
            *out_cause = FileException::kFileNotFound;
        }
        return false;
    }

    this->file = inf->file;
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

    if (toRead == 0) {
        Resources::ResFiles.ReadAt(this->file, read_offset, nullptr, 0);
        return 0;
    }

    this->position += static_cast<int32_t>(toRead);

    if (this->size < this->position) {
        throw FileException(FileException::kEndOfFile);
    }

    return Resources::ResFiles.ReadAt(this->file, read_offset, lpBuf, toRead);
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
    Resources::ResFiles.CloseFile(this->file);
    this->file = nullptr;
}

// 4e6a97 (client: 4ebfc7)
void ResArchiveFile::Rewind() {
    this->Seek(0, BinaryFile::kBegin);
}
