#include "core/byte_stream.h"

#include "core/fs_util.h"

#include <cstring>
#include <fstream>
#include <istream>
#include <ostream>

ByteStream::ByteStream() {
    this->Reset();
}

ByteStream::~ByteStream() {
    this->Reset();
}

void ByteStream::Reset() {
    this->buffer_.clear();
    this->read_pos_ = 0;
    this->write_pos_ = 0;
    this->fail_ = false;
}

void ByteStream::ResetPosition() {
    this->read_pos_ = 0;
    this->write_pos_ = 0;
    this->fail_ = false;
}

bool ByteStream::LoadFromFile(const std::string& filename) {
    this->Reset();
    std::ifstream strm(FsResolvePath(filename).c_str(), std::ios::in | std::ios::binary);
    if (!strm.is_open()) {
        this->fail_ = true;
        return false;
    }

    strm.seekg(0, std::ios::end);
    std::streamoff file_size = strm.tellg();
    if (file_size < 0) {
        this->fail_ = true;
        return false;
    }
    strm.seekg(0, std::ios::beg);

    size_t size = static_cast<size_t>(file_size);
    this->buffer_.resize(size);
    if (size > 0) {
        strm.read(reinterpret_cast<char*>(this->buffer_.data()), static_cast<std::streamsize>(size));
        if (!strm) {
            this->buffer_.clear();
            this->fail_ = true;
            return false;
        }
    }
    return true;
}

bool ByteStream::SaveToFile(const std::string& filename) const {
    std::ofstream strm(FsResolvePath(filename).c_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    if (!strm.is_open()) {
        return false;
    }

    if (!this->buffer_.empty()) {
        strm.write(reinterpret_cast<const char*>(this->buffer_.data()),
                   static_cast<std::streamsize>(this->buffer_.size()));
    }
    return static_cast<bool>(strm);
}

bool ByteStream::LoadFromStream(ByteStream& stream, uint32_t size) {
    this->Reset();
    if (stream.read_pos_ > stream.buffer_.size() || size > stream.buffer_.size() - stream.read_pos_) {
        this->fail_ = true;
        return false;
    }
    if (size > 0) {
        this->buffer_.assign(stream.buffer_.begin() + stream.read_pos_,
                             stream.buffer_.begin() + stream.read_pos_ + size);
    }
    stream.read_pos_ += size;
    return true;
}

void ByteStream::SaveToStream(ByteStream& stream) const {
    if (!this->buffer_.empty()) {
        stream.WriteBytes(this->buffer_.data(), this->buffer_.size());
    }
}

void ByteStream::LoadFromStream(std::istream& stream) {
    this->Reset();
    stream.seekg(0, std::ios::end);
    std::streamoff file_size = stream.tellg();
    if (file_size < 0) {
        this->fail_ = true;
        return;
    }
    stream.seekg(0, std::ios::beg);
    size_t size = static_cast<size_t>(file_size);
    this->buffer_.resize(size);
    if (size > 0) {
        stream.read(reinterpret_cast<char*>(this->buffer_.data()), static_cast<std::streamsize>(size));
    }
}

void ByteStream::SaveToStream(std::ostream& stream) const {
    if (!this->buffer_.empty()) {
        stream.write(reinterpret_cast<const char*>(this->buffer_.data()),
                     static_cast<std::streamsize>(this->buffer_.size()));
    }
}

uint32_t ByteStream::Seek(uint32_t pos) {
    if (pos > this->buffer_.size()) {
        pos = static_cast<uint32_t>(this->buffer_.size());
    }
    this->read_pos_ = pos;
    this->write_pos_ = pos;
    return pos;
}

bool ByteStream::EndOfStream() {
    if (this->write_pos_ > this->buffer_.size()) {
        this->write_pos_ = static_cast<uint32_t>(this->buffer_.size());
    }
    if (this->read_pos_ >= this->buffer_.size()) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return true;
    }
    return false;
}

void ByteStream::WriteBytes(const void* data, size_t count) {
    if (data == nullptr || count == 0) {
        return;
    }
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    if (this->write_pos_ >= this->buffer_.size()) {
        this->write_pos_ = static_cast<uint32_t>(this->buffer_.size());
        this->buffer_.insert(this->buffer_.end(), bytes, bytes + count);
    } else {
        this->buffer_.insert(this->buffer_.begin() + this->write_pos_, bytes, bytes + count);
    }
    this->write_pos_ += static_cast<uint32_t>(count);
}

void ByteStream::AppendData(const uint8_t* data, uint32_t count) {
    if (data == nullptr || count == 0) {
        return;
    }
    this->buffer_.insert(this->buffer_.end(), data, data + count);
    this->write_pos_ = static_cast<uint32_t>(this->buffer_.size());
}

void ByteStream::GetData(uint8_t* data, uint32_t count) {
    if (count == 0) {
        return;
    }
    if (this->read_pos_ > this->buffer_.size() || count > this->buffer_.size() - this->read_pos_) {
        std::memset(data, 0, count);
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        this->fail_ = true;
        return;
    }
    std::memcpy(data, this->buffer_.data() + this->read_pos_, count);
    this->read_pos_ += count;
}

void ByteStream::GetAllData(uint8_t*& buf, uint32_t& count) const {
    count = static_cast<uint32_t>(this->buffer_.size());
    if (buf == nullptr) {
        buf = new uint8_t[count];
    }
    if (count > 0) {
        std::memcpy(buf, this->buffer_.data(), count);
    }
}

void ByteStream::SetAllData(const uint8_t* buf, uint32_t count) {
    this->buffer_.clear();
    if (buf != nullptr && count > 0) {
        this->buffer_.assign(buf, buf + count);
    }
}

uint8_t ByteStream::ReadUInt8() {
    if (this->read_pos_ >= this->buffer_.size()) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return 0;
    }
    return this->buffer_[this->read_pos_++];
}

uint16_t ByteStream::ReadUInt16() {
    if (this->read_pos_ > this->buffer_.size() || 2 > this->buffer_.size() - this->read_pos_) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return 0;
    }
    uint16_t d = static_cast<uint16_t>(this->buffer_[this->read_pos_])
               | static_cast<uint16_t>(static_cast<uint16_t>(this->buffer_[this->read_pos_ + 1]) << 8);
    this->read_pos_ += 2;
    return d;
}

uint32_t ByteStream::ReadUInt32() {
    if (this->read_pos_ > this->buffer_.size() || 4 > this->buffer_.size() - this->read_pos_) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return 0;
    }
    uint32_t d = static_cast<uint32_t>(this->buffer_[this->read_pos_])
               | (static_cast<uint32_t>(this->buffer_[this->read_pos_ + 1]) << 8)
               | (static_cast<uint32_t>(this->buffer_[this->read_pos_ + 2]) << 16)
               | (static_cast<uint32_t>(this->buffer_[this->read_pos_ + 3]) << 24);
    this->read_pos_ += 4;
    return d;
}

void ByteStream::WriteUInt8(uint8_t what) {
    this->WriteBytes(&what, 1);
}

void ByteStream::WriteUInt16(uint16_t what) {
    uint8_t bytes[2] = {
        static_cast<uint8_t>(what & 0xFFu),
        static_cast<uint8_t>((what >> 8) & 0xFFu),
    };
    this->WriteBytes(bytes, 2);
}

void ByteStream::WriteUInt32(uint32_t what) {
    uint8_t bytes[4] = {
        static_cast<uint8_t>(what & 0xFFu),
        static_cast<uint8_t>((what >> 8) & 0xFFu),
        static_cast<uint8_t>((what >> 16) & 0xFFu),
        static_cast<uint8_t>((what >> 24) & 0xFFu),
    };
    this->WriteBytes(bytes, 4);
}

std::string ByteStream::ReadNulTerminatedBody(uint32_t size, bool consume_nul) {
    uint64_t needed = static_cast<uint64_t>(size) + (consume_nul ? 1u : 0u);
    if (this->read_pos_ > this->buffer_.size() || needed > this->buffer_.size() - this->read_pos_) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return "";
    }

    const uint8_t* start = this->buffer_.data() + this->read_pos_;
    size_t actual_len = 0;
    while (actual_len < size && start[actual_len] != 0) {
        ++actual_len;
    }
    this->read_pos_ += static_cast<uint32_t>(needed);
    return std::string(reinterpret_cast<const char*>(start), actual_len);
}

std::string ByteStream::ReadString() {
    if (this->read_pos_ > this->buffer_.size() || 2 > this->buffer_.size() - this->read_pos_) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return "";
    }
    uint16_t size = this->ReadUInt16();
    return this->ReadNulTerminatedBody(size, true);
}

std::string ByteStream::ReadBigString() {
    if (this->read_pos_ > this->buffer_.size() || 4 > this->buffer_.size() - this->read_pos_) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return "";
    }
    uint32_t size = this->ReadUInt32();
    return this->ReadNulTerminatedBody(size, true);
}

std::string ByteStream::ReadSmallString() {
    if (this->read_pos_ > this->buffer_.size() || 1 > this->buffer_.size() - this->read_pos_) {
        this->read_pos_ = static_cast<uint32_t>(this->buffer_.size());
        return "";
    }
    uint8_t size = this->ReadUInt8();
    return this->ReadNulTerminatedBody(size, true);
}

std::string ByteStream::ReadFixedString(uint32_t size) {
    return this->ReadNulTerminatedBody(size, false);
}

void ByteStream::WriteString(const std::string& what) {
    uint16_t len = static_cast<uint16_t>(what.size());
    this->WriteUInt16(len);
    this->WriteBytes(what.data(), len);
    this->WriteUInt8(0);
}

void ByteStream::WriteBigString(const std::string& what) {
    uint32_t len = static_cast<uint32_t>(what.size());
    this->WriteUInt32(len);
    this->WriteBytes(what.data(), len);
    this->WriteUInt8(0);
}

void ByteStream::WriteSmallString(const std::string& what) {
    uint8_t len = static_cast<uint8_t>(what.size());
    this->WriteUInt8(len);
    this->WriteBytes(what.data(), len);
    this->WriteUInt8(0);
}

void ByteStream::WriteFixedString(const std::string& what, uint32_t size) {
    if (size == 0) {
        return;
    }
    std::vector<uint8_t> padded(size, 0);
    size_t copy_len = what.size() < size ? what.size() : size;
    if (copy_len > 0) {
        std::memcpy(padded.data(), what.data(), copy_len);
    }
    this->WriteBytes(padded.data(), size);
}

ByteStream& ByteStream::operator<<(uint8_t data) {
    this->AppendData(&data, 1);
    return *this;
}

ByteStream& ByteStream::operator<<(uint16_t data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 2);
    return *this;
}

ByteStream& ByteStream::operator<<(uint32_t data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 4);
    return *this;
}

ByteStream& ByteStream::operator<<(uint64_t data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 8);
    return *this;
}

ByteStream& ByteStream::operator<<(int8_t data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 1);
    return *this;
}

ByteStream& ByteStream::operator<<(int16_t data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 2);
    return *this;
}

ByteStream& ByteStream::operator<<(int32_t data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 4);
    return *this;
}

ByteStream& ByteStream::operator<<(int64_t data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 8);
    return *this;
}

ByteStream& ByteStream::operator<<(const std::string& data) {
    uint16_t strsiz = static_cast<uint16_t>(data.length());
    this->AppendData(reinterpret_cast<const uint8_t*>(&strsiz), 2);
    this->AppendData(reinterpret_cast<const uint8_t*>(data.c_str()),
                     static_cast<uint32_t>(data.length()) + 1);
    return *this;
}

ByteStream& ByteStream::operator<<(const char* data) {
    if (data != nullptr) {
        uint32_t strsiz = static_cast<uint32_t>(std::strlen(data));
        this->AppendData(reinterpret_cast<const uint8_t*>(data), strsiz);
    }
    return *this;
}

ByteStream& ByteStream::operator<<(bool data) {
    uint8_t what = static_cast<uint8_t>(data ? 1 : 0);
    this->AppendData(&what, 1);
    return *this;
}

ByteStream& ByteStream::operator<<(double data) {
    this->AppendData(reinterpret_cast<const uint8_t*>(&data), 8);
    return *this;
}

ByteStream& ByteStream::operator>>(uint8_t& data) {
    this->GetData(&data, 1);
    return *this;
}

ByteStream& ByteStream::operator>>(uint16_t& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 2);
    return *this;
}

ByteStream& ByteStream::operator>>(uint32_t& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 4);
    return *this;
}

ByteStream& ByteStream::operator>>(uint64_t& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 8);
    return *this;
}

ByteStream& ByteStream::operator>>(int8_t& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 1);
    return *this;
}

ByteStream& ByteStream::operator>>(int16_t& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 2);
    return *this;
}

ByteStream& ByteStream::operator>>(int32_t& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 4);
    return *this;
}

ByteStream& ByteStream::operator>>(int64_t& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 8);
    return *this;
}

ByteStream& ByteStream::operator>>(std::string& data) {
    uint16_t strsiz = 0;
    this->GetData(reinterpret_cast<uint8_t*>(&strsiz), 2);
    if (this->fail_) {
        data.clear();
        return *this;
    }
    data.resize(strsiz);
    if (strsiz > 0) {
        this->GetData(reinterpret_cast<uint8_t*>(&data[0]), strsiz);
    }
    uint8_t nul = 0;
    this->GetData(&nul, 1);
    return *this;
}

ByteStream& ByteStream::operator>>(char*& data) {
    uint32_t rp = this->read_pos_;
    for (uint32_t i = 0; i + rp < this->buffer_.size(); ++i) {
        this->GetData(reinterpret_cast<uint8_t*>(&data[i]), 1);
        if (!data[i]) {
            break;
        }
        if (i + rp == this->buffer_.size() - 1) {
            data[i] = 0;
        }
    }
    return *this;
}

ByteStream& ByteStream::operator>>(bool& data) {
    uint8_t wh = 0;
    this->GetData(&wh, 1);
    data = (wh != 0);
    return *this;
}

ByteStream& ByteStream::operator>>(double& data) {
    this->GetData(reinterpret_cast<uint8_t*>(&data), 8);
    return *this;
}
