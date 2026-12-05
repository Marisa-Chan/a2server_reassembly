#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

class TextFile {
public:
    enum OpenMode : uint32_t {
        kRead = 0x1,
        kWrite = 0x2,
        kAppend = 0x4,
    };

    TextFile() = default;

    TextFile(const char* path, uint32_t mode) {
        this->Open(path, mode);
    }

    ~TextFile() {
        this->Close();
    }

    TextFile(const TextFile&) = delete;
    TextFile& operator=(const TextFile&) = delete;

    bool Open(const char* path, uint32_t mode) {
        this->Close();
        const char* fmode = "rb";
        if (mode & kAppend) {
            fmode = "a";
        } else if (mode & kWrite) {
            fmode = "w";
        }
        this->fp = std::fopen(path, fmode);
        return this->fp != nullptr;
    }

    void Close() {
        if (this->fp != nullptr) {
            std::fclose(this->fp);
            this->fp = nullptr;
        }
    }

    bool IsOpen() const {
        return this->fp != nullptr;
    }

    void SeekToEnd() {
        if (this->fp != nullptr) {
#ifdef _WIN32
            _fseeki64(this->fp, 0, SEEK_END);
#else
            fseeko(this->fp, 0, SEEK_END);
#endif
        }
    }

    int64_t GetPosition() const {
        if (this->fp == nullptr) {
            return 0;
        }
#ifdef _WIN32
        return _ftelli64(this->fp);
#else
        return ftello(this->fp);
#endif
    }

    int64_t GetLength() const {
        if (this->fp == nullptr) {
            return 0;
        }
        const int64_t cur = this->GetPosition();
#ifdef _WIN32
        _fseeki64(this->fp, 0, SEEK_END);
        const int64_t end = _ftelli64(this->fp);
        _fseeki64(this->fp, cur, SEEK_SET);
#else
        fseeko(this->fp, 0, SEEK_END);
        const int64_t end = ftello(this->fp);
        fseeko(this->fp, cur, SEEK_SET);
#endif
        return end;
    }

    bool ReadLine(std::string& out) {
        out.clear();
        if (this->fp == nullptr) {
            return false;
        }

        char buf[512];
        bool got_any = false;
        while (std::fgets(buf, sizeof(buf), this->fp) != nullptr) {
            got_any = true;
            out.append(buf);
            if (!out.empty() && out.back() == '\n') {
                out.pop_back();
                if (!out.empty() && out.back() == '\r') {
                    out.pop_back();
                }
                break;
            }
        }
        if (got_any && !out.empty() && out.back() == '\r') {
            out.pop_back();
        }
        return got_any;
    }

    template <typename StrT>
    bool ReadString(StrT& out) {
        std::string line;
        if (!this->ReadLine(line)) {
            out = "";
            return false;
        }
        out = line.c_str();
        return true;
    }

    void WriteString(const char* s) {
        if (this->fp != nullptr && s != nullptr) {
            std::fputs(s, this->fp);
        }
    }

    void WriteString(const std::string& s) {
        if (this->fp != nullptr && !s.empty()) {
            std::fwrite(s.data(), 1, s.size(), this->fp);
        }
    }

private:
    FILE* fp = nullptr;
};
