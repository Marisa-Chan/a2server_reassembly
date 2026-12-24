#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

class ByteStream {
public:
    ByteStream();
    ~ByteStream();

    void Reset();
    void ResetPosition();

    // File and stream I/O
    bool LoadFromFile(const std::string& filename);
    bool SaveToFile(const std::string& filename) const;

    bool LoadFromStream(ByteStream& stream, uint32_t size);
    void SaveToStream(ByteStream& stream) const;

    void LoadFromStream(std::istream& stream);
    void SaveToStream(std::ostream& stream) const;

    // Position and status
    uint32_t Seek(uint32_t position);
    uint32_t GetPosition() const { return this->read_pos_; }
    bool EndOfStream();
    bool EndOfStream() const { return this->read_pos_ >= this->buffer_.size(); }
    uint32_t GetLength() const { return static_cast<uint32_t>(this->buffer_.size()); }
    explicit operator bool() const { return !this->fail_; }

    // Raw byte access
    void WriteBytes(const void* data, size_t count);
    void AppendData(const uint8_t* data, uint32_t count);
    void GetData(uint8_t* data, uint32_t count);

    void GetAllData(uint8_t*& buf, uint32_t& count) const;
    void SetAllData(const uint8_t* buf, uint32_t count);

    std::vector<uint8_t>& GetBuffer() { return this->buffer_; }
    const std::vector<uint8_t>& GetBuffer() const { return this->buffer_; }

    // Typed reads (little-endian)
    uint8_t ReadUInt8();
    int8_t ReadInt8() { return static_cast<int8_t>(this->ReadUInt8()); }
    uint16_t ReadUInt16();
    int16_t ReadInt16() { return static_cast<int16_t>(this->ReadUInt16()); }
    uint32_t ReadUInt32();
    int32_t ReadInt32() { return static_cast<int32_t>(this->ReadUInt32()); }

    std::string ReadString();                   // 16-bit length + trailing NUL
    std::string ReadBigString();                // 32-bit length + trailing NUL
    std::string ReadSmallString();              // 8-bit length + trailing NUL
    std::string ReadFixedString(uint32_t size); // fixed-size NUL-padded field

    // Typed writes (little-endian)
    void WriteUInt8(uint8_t what);
    void WriteInt8(int8_t what) { this->WriteUInt8(static_cast<uint8_t>(what)); }
    void WriteUInt16(uint16_t what);
    void WriteInt16(int16_t what) { this->WriteUInt16(static_cast<uint16_t>(what)); }
    void WriteUInt32(uint32_t what);
    void WriteInt32(int32_t what) { this->WriteUInt32(static_cast<uint32_t>(what)); }

    void WriteString(const std::string& what);
    void WriteBigString(const std::string& what);
    void WriteSmallString(const std::string& what);
    void WriteFixedString(const std::string& what, uint32_t size);

    // Stream operators (Archive compatibility)
    ByteStream& operator<<(uint8_t second);
    ByteStream& operator<<(uint16_t second);
    ByteStream& operator<<(uint32_t second);
    ByteStream& operator<<(uint64_t second);
    ByteStream& operator<<(int8_t second);
    ByteStream& operator<<(int16_t second);
    ByteStream& operator<<(int32_t second);
    ByteStream& operator<<(int64_t second);
    ByteStream& operator<<(const std::string& second);
    ByteStream& operator<<(const char* second);
    ByteStream& operator<<(bool second);
    ByteStream& operator<<(double second);

    ByteStream& operator>>(uint8_t& second);
    ByteStream& operator>>(uint16_t& second);
    ByteStream& operator>>(uint32_t& second);
    ByteStream& operator>>(uint64_t& second);
    ByteStream& operator>>(int8_t& second);
    ByteStream& operator>>(int16_t& second);
    ByteStream& operator>>(int32_t& second);
    ByteStream& operator>>(int64_t& second);
    ByteStream& operator>>(std::string& second);
    ByteStream& operator>>(char*& second);
    ByteStream& operator>>(bool& second);
    ByteStream& operator>>(double& second);

private:
    std::string ReadNulTerminatedBody(uint32_t size, bool consume_nul);

    std::vector<uint8_t> buffer_;
    uint32_t read_pos_ = 0;
    uint32_t write_pos_ = 0;
    bool fail_ = false;
};
