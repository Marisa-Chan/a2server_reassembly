#include "editor/editor_doc.h"

#include <cstdio>
#include <cstdlib>

#include "editor/editor_dialogs_util.h"
#include "editor/editor_state.h"

IMPLEMENT_DYNCREATE(CMapEditorDoc, CDocument)

BEGIN_MESSAGE_MAP(CMapEditorDoc, CDocument)
    ON_COMMAND(0x8064, OnSaveSimpleMap)
END_MESSAGE_MAP()

// editor: 419880
CMapEditorDoc::CMapEditorDoc()
    : field_44(0)
    , map_data(nullptr)
    , undo_map_data(nullptr) {
}

// editor: 419940
CMapEditorDoc::~CMapEditorDoc() {
    if (this->map_data != nullptr) {
        delete this->map_data;
        this->map_data = nullptr;
        if (this->undo_map_data != nullptr) {
            delete this->undo_map_data;
            this->undo_map_data = nullptr;
        }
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

    this->map_data->RecalcLighting(0, 0, 0, 0);
    this->map_data->CopyLightToDyn();
    this->undo_map_data = new MapData(*this->map_data);
    return TRUE;
}

// editor: 419cf0
BOOL CMapEditorDoc::OnOpenDocument(LPCTSTR lpszPathName) {
    if (!CDocument::OnOpenDocument(lpszPathName)) {
        return FALSE;
    }

    this->undo_map_data = nullptr;
    this->map_data = new MapData(lpszPathName);
    if (this->map_data->tiles == nullptr) {
        return FALSE;
    }

    this->map_data->RecalcLighting(0, 0, 0, 0);
    this->map_data->CopyLightToDyn();
    this->undo_map_data = new MapData(*this->map_data);
    return TRUE;
}

// editor: 419de0
BOOL CMapEditorDoc::OnSaveDocument(LPCTSTR lpszPathName) {
    if (g_SaveSimpleMode == 0) {
        this->map_data->SaveMap(lpszPathName);
    } else {
        this->map_data->SaveMapSimple(lpszPathName);
    }
    this->SetModifiedFlag(FALSE);
    return TRUE;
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

// editor: 419ed0
int32_t CMapEditorDoc::GetExtraField44() const {
    return this->field_44;
}

// editor: 419ee0
void CMapEditorDoc::SetExtraField44(int32_t val) {
    this->field_44 = val;
}
