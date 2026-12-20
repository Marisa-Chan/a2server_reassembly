#include "editor/editor_doc.h"

#include <cstdio>
#include <cstdlib>

#include "editor/editor_assets.h"
#include "editor/editor_dialogs_util.h"
#include "editor/editor_state.h"

IMPLEMENT_DYNCREATE(CMapEditorDoc, CDocument)

BEGIN_MESSAGE_MAP(CMapEditorDoc, CDocument)
    ON_COMMAND(0x8064, &CMapEditorDoc::OnSaveSimpleMap)
END_MESSAGE_MAP()

// editor: 419880
CMapEditorDoc::CMapEditorDoc()
    : map_data(nullptr) {
}

// editor: 419940
CMapEditorDoc::~CMapEditorDoc() {
    this->undo_history.Clear();
    if (this->map_data != nullptr) {
        delete this->map_data;
        this->map_data = nullptr;
    }
}

// editor: 4199c0
BOOL CMapEditorDoc::OnNewDocument() {
    if (!CDocument::OnNewDocument()) {
        return FALSE;
    }

    CNewMapDlg dlg(nullptr);
    dlg.map_width = 16;
    dlg.map_height = 16;
    if (dlg.DoModal() != IDOK) {
        return FALSE;
    }

    this->map_data = new MapData(dlg.map_width + 16, dlg.map_height + 16,
                                 dlg.default_tile, dlg.default_height);
    this->SetTitle(this->GetTitle());

    if (dlg.random_heights != 0) {
        for (int32_t x = 0; x < this->map_data->width; ++x) {
            for (int32_t y = 0; y < this->map_data->height; ++y) {
                int8_t* h = &this->map_data->heights[this->map_data->height * y + x];
                if (*h < 121 && *h > 6) {
                    *h = static_cast<int8_t>(*h + (rand() / 0xAAA) - 6);
                }
            }
        }
    }

    int32_t saved_random = g_RandomTiles;
    if (dlg.random_tiles != 0) {
        g_RandomTiles = 1;
        for (int32_t x = 0; x < this->map_data->width; ++x) {
            for (int32_t y = 0; y < this->map_data->height; ++y) {
                this->map_data->CycleTileVariant(x, y);
            }
        }
    }
    g_RandomTiles = saved_random;

    if (g_ShowTimeOfDay != 0) {
        UpdateTimeOfDay(this->map_data->time_in_minutes);
        ReloadAllPalettes();
    }
    this->map_data->RecalcLighting(0, 0, 0, 0);
    this->map_data->CopyLightToDyn();
    this->InitUndoHistory();
    return TRUE;
}

// editor: 419cf0
BOOL CMapEditorDoc::OnOpenDocument(LPCTSTR lpszPathName) {
    if (!CDocument::OnOpenDocument(lpszPathName)) {
        return FALSE;
    }

    this->undo_history.Clear();
    this->map_data = new MapData(lpszPathName);
    if (this->map_data->tiles == nullptr) {
        return FALSE;
    }

    if (g_ShowTimeOfDay != 0) {
        UpdateTimeOfDay(this->map_data->time_in_minutes);
        ReloadAllPalettes();
    }
    this->map_data->RecalcLighting(0, 0, 0, 0);
    this->map_data->CopyLightToDyn();
    this->InitUndoHistory();
    return TRUE;
}

// editor: 419de0
BOOL CMapEditorDoc::OnSaveDocument(LPCTSTR lpszPathName) {
    if (this->undo_history.HasActiveTransaction()) {
        this->CommitUndoTransaction();
    }
    if (g_SaveSimpleMode == 0) {
        this->map_data->SaveMap(lpszPathName);
    } else {
        this->map_data->SaveMapSimple(lpszPathName);
    }
    this->map_data->UpdateOccupancyFlags(1);
    this->undo_history.MarkSaved(this->map_data);
    this->SetModifiedFlag(FALSE);
    return TRUE;
}

BOOL CMapEditorDoc::SaveModified() {
    if (this->undo_history.HasActiveTransaction()) {
        this->CommitUndoTransaction();
    } else {
        this->SyncModifiedFlag();
    }
    return CDocument::SaveModified();
}

// editor: 419e40
void CMapEditorDoc::SetTitle(LPCTSTR lpszTitle) {
    if (this->map_data != nullptr) {
        char buf[256];
        sprintf(buf, "%s (%u x %u)", lpszTitle,
                static_cast<uint32_t>(this->map_data->width - 16),
                static_cast<uint32_t>(this->map_data->height - 16));
        CDocument::SetTitle(buf);
        return;
    }
    CDocument::SetTitle(lpszTitle);
}

// editor: 419eb0
void CMapEditorDoc::OnSaveSimpleMap() {
    g_SaveSimpleMode = 1;
    this->OnFileSaveAs();
    g_SaveSimpleMode = 0;
}

void CMapEditorDoc::InitUndoHistory() {
    this->undo_history.Init(this->map_data);
    this->SyncModifiedFlag();
}

void CMapEditorDoc::BeginUndoTransaction() {
    this->undo_history.BeginTransaction(this->map_data);
}

bool CMapEditorDoc::CommitUndoTransaction() {
    bool committed = this->undo_history.CommitTransaction(this->map_data);
    this->SyncModifiedFlag();
    return committed;
}

void CMapEditorDoc::CancelUndoTransaction() {
    this->undo_history.CancelTransaction(this->map_data);
    this->SyncModifiedFlag();
}

bool CMapEditorDoc::CanUndo() const {
    return this->undo_history.CanUndo();
}

bool CMapEditorDoc::CanRedo() const {
    return this->undo_history.CanRedo();
}

bool CMapEditorDoc::Undo() {
    bool ok = this->undo_history.Undo(this->map_data);
    this->SyncModifiedFlag();
    return ok;
}

bool CMapEditorDoc::Redo() {
    bool ok = this->undo_history.Redo(this->map_data);
    this->SyncModifiedFlag();
    return ok;
}

const int8_t* CMapEditorDoc::GetPendingHeights() const {
    return this->undo_history.GetPendingHeights();
}

void CMapEditorDoc::SyncModifiedFlag() {
    this->SetModifiedFlag(this->undo_history.IsModified() ? TRUE : FALSE);
}
