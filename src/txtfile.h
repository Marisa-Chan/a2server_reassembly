#ifndef TXTFILE_H
#define TXTFILE_H

#include "core/vec_util.h"



class TxtFile {
public:
    char* buffer = nullptr;
    uint32_t line_count = 0;
    uint32_t start_index = 0;

public:
    TxtFile(); // 475c6c (client: 4799b8)
    ~TxtFile(); // 43ccd0 (client: 43f070)

    void LoadChunkFile(const char* fname); // 475ca9 (client: 4799f5)
    void Free(); // 475de9 (client: 479b35)

    char* GetLine(int index); // 475e57 (client: 479ba3)
    const char* GetLineOrDefault(int32_t index, const char* fallback);
    int GetCount(); // 43cd30 (client: 43f130)

public:
    static std::vector<char*> AllLines;
};






#endif // TXTFILE_H
