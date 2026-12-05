#include "txtfile.h"
#include "file.h"

#include <windows.h>

namespace {

bool g_AllLinesDestroyed = false;

struct AllLinesLifetimeGuard {
    AllLinesLifetimeGuard() {
        g_AllLinesDestroyed = false;
    }
    ~AllLinesLifetimeGuard() {
        g_AllLinesDestroyed = true;
    }
};

} // namespace

//660d68
std::vector<char*> TxtFile::AllLines;

namespace {

AllLinesLifetimeGuard g_AllLinesLifetimeGuard;

} // namespace

// 475c6c (client: 4799b8)
TxtFile::TxtFile() = default;

// 43ccd0 (client: 43f070)
TxtFile::~TxtFile() {

    this->Free();
}

// 475de9 (client: 479b35)
void TxtFile::Free() {
    
    if (this->buffer) {
        if (!g_AllLinesDestroyed) {
            for (int32_t i = 0; i < static_cast<int32_t>(AllLines.size()); i++) {
                if (AllLines[i] == this->buffer) {
                    int32_t count = this->line_count;
                    if (i + count > static_cast<int32_t>(AllLines.size())) {
                        count = static_cast<int32_t>(AllLines.size()) - i;
                    }
                    if (count > 0) {
                        VecRemoveAt(AllLines, i, count);
                    }
                    break;
                }
            }
        }
        free(this->buffer);
        this->buffer = nullptr;
    }
}

// 475ca9 (client: 4799f5)
void TxtFile::LoadChunkFile(const char* fname) {

    ResArchiveFile fil;
    fil.Open(fname, BinaryFile::kRead);

    uint32_t fsize = fil.GetLength();

    this->buffer = (char*)malloc(fsize + 1);
    this->buffer[fsize] = 0;

    fil.Read(this->buffer, fsize);

    this->line_count = 0;
    this->start_index = static_cast<int32_t>(AllLines.size());

    for (char *pcur = this->buffer; pcur < this->buffer + fsize; ) {
        char* linestart = pcur;
        AllLines.push_back(linestart);

        for (; pcur < this->buffer + fsize && *pcur != '\r'; pcur++)
        {}

        if (pcur >= this->buffer + fsize) {
            this->line_count++;
            CharToOemA(linestart, linestart);
            break;
        }

        *pcur = 0;
        pcur += 2;

        this->line_count++;
        CharToOemA(linestart, linestart);
    }
}

// 475e57 (client: 479ba3)
char* TxtFile::GetLine(int index) {
    return AllLines[this->start_index + index];
}


// 43cd30 (client: 43f130)
int TxtFile::GetCount() {
    return this->line_count;
}