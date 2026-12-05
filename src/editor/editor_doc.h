#pragma once

#include <afxwin.h>
#include <cstdint>

#include "editor/editor_mapdata.h"
#include "editor/editor_undo.h"

// Map editor document (CRuntimeClass 46a088, vtable 46a0d8)
class CMapEditorDoc : public CDocument {
protected:
    CMapEditorDoc(); // editor: 419880
    DECLARE_DYNCREATE(CMapEditorDoc)

public:
    virtual ~CMapEditorDoc(); // editor: 419940

    virtual BOOL OnNewDocument() override; // editor: 4199c0
    virtual BOOL OnOpenDocument(LPCTSTR lpszPathName) override; // editor: 419cf0
    virtual BOOL OnSaveDocument(LPCTSTR lpszPathName) override; // editor: 419de0
    virtual BOOL SaveModified() override;
    virtual void SetTitle(LPCTSTR lpszTitle) override; // editor: 419e40

    int32_t GetExtraField44() const; // editor: 419ed0
    void SetExtraField44(int32_t val); // editor: 419ee0

    void InitUndoHistory();
    void BeginUndoTransaction();
    bool CommitUndoTransaction();
    void CancelUndoTransaction();
    bool CanUndo() const;
    bool CanRedo() const;
    bool Undo();
    bool Redo();
    const int8_t* GetPendingHeights() const;
    void SyncModifiedFlag();

protected:
    afx_msg void OnSaveSimpleMap(); // editor: 419eb0 (cmd 0x8064)

    DECLARE_MESSAGE_MAP()

public:
    int32_t field_44;              // +0x44 in original binary
    MapData* map_data;             // +0x50 in original binary
    EditorUndoHistory undo_history;
};
