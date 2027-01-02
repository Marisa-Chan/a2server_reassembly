#ifndef FILE_H
#define FILE_H

#include <cstddef>
#include <cstdint>
#include "core/platform_compat.h"
#include "core/str_util.h"

#include "core/binary_file.h"

struct Resources;

int32_t CalcBufferChecksum(const uint8_t* data, size_t size);
int __cdecl CalcFileChecksum(std::string filename); // 4f1d0d (client: 4f49fe) - File checksum (simple sum of int32-s).


class ResArchiveFile : public BinaryFile {
public:
    ~ResArchiveFile() override; // 4e6882 (client: 4ebdb2)

    bool IsOpen() const override;
    uint64_t GetPosition() const override; // 4e6d04 (client: 4ec234)
    bool Open(const char* filename, uint32_t open_flags = BinaryFile::kRead, FileException::Cause* out_cause = nullptr); // 4e68d3 (client: 4ebe03)
    uint64_t Seek(int64_t offset, uint32_t origin) override; // 4e6acb (client: 4ebffb)
    uint64_t GetLength() const override; // 4e6b9b (client: 4ec0cb)

    uint32_t Read(void* buf, uint32_t count) override; // 4e6bac (client: 4ec0dc)
    void Write(const void* buf, uint32_t count) override; // 4e6c68 (client: 4ec198)

    void Flush() override; // 4e6cbb (client: 4ec1eb)
    void Close() override; // 4e6cc6 (client: 4ec1f6)

    ResArchiveFile(); // 4e67ea (client: 4ebd1a)
    ResArchiveFile(const char* filename, uint32_t open_flags = BinaryFile::kRead); // 4e6813 (client: 4ebd43)

    void Rewind(); // 4e6a97 (client: 4ebfc7)

public:
    BinaryFile* file = nullptr;
    Resources* owner = nullptr;
    int32_t offset = 0;
    int32_t size = 0;
    int32_t position = 0;
};

#endif
