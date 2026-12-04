#pragma once

#ifdef A2EDITOR_PATCH

#include <afxtempl.h>
#include <cstdint>

class HumanTemplate;
class MonsterTemplate;

// Embedded INI fallback identifiers
enum class EditorEmbeddedIni {
    Checks,
    Instants,
    Music,
};

// Lightweight INI reader that loads from disk if the file exists,
// otherwise falls back to the copy embedded in rea2mep.exe.
class EditorIniReader {
public:
    bool LoadWithFallback(const char* file_path, EditorEmbeddedIni fallback);

    int32_t GetInt(const char* section, const char* key, int32_t default_val) const;
    void GetString(const char* section, const char* key, const char* default_val,
                   char* out_buf, size_t out_size) const;

private:
    void ParseBuffer(const char* data, size_t len);

    struct Entry {
        CString section;
        CString key;
        CString value;
    };
    CArray<Entry, const Entry&> entries;
};

// Loads human & monster unit templates directly from world\data\data.bin
// (via ResArchiveFile, supporting unpacked data\ and world.res).
bool LoadUnitTemplatesFromDataBin(CArray<HumanTemplate*>& out_humans,
                                  CArray<MonsterTemplate*>& out_monsters);

#endif
