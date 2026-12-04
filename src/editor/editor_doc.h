#pragma once

#include <afxwin.h>
#include <cstdint>

#include "editor/editor_mapdata.h"

// Map editor document (CRuntimeClass 46a088, vtable 46a0d8)
class CMapEditorDoc : public CDocument {
protected:
    CMapEditorDoc(); // 419880
    DECLARE_DYNCREATE(CMapEditorDoc)

public:
    virtual ~CMapEditorDoc(); // 419940

    virtual BOOL OnNewDocument() override; // 4199c0
    virtual BOOL OnOpenDocument(LPCTSTR lpszPathName) override; // 419cf0
    virtual BOOL OnSaveDocument(LPCTSTR lpszPathName) override; // 419de0
    virtual void SetTitle(LPCTSTR lpszTitle) override; // 419e40

    int32_t GetExtraField44() const; // 419ed0
    void SetExtraField44(int32_t val); // 419ee0

protected:
    afx_msg void OnSaveSimpleMap(); // 419eb0 (cmd 0x8064)

    DECLARE_MESSAGE_MAP()

public:
    int32_t field_44;       // +0x44 in original binary
    MapData* map_data;      // +0x50 in original binary
    MapData* undo_map_data; // +0x54 in original binary
};
