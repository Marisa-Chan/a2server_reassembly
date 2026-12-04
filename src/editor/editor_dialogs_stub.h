#pragma once

#include <afxwin.h>
#include <afxext.h>
#include <cstdint>

#include "editor/editor_mapdata.h"
#include "editor/res/resource.h"

// Temporary Phase 1 stubs for Phase 2 dialog bars and modal property dialogs.
// Each will be replaced with its 1:1 implementation in Phase 2.

class CObjectBar : public CDialogBar {
public:
    CObjectBar() = default;
    virtual ~CObjectBar() = default;
};

class CStructBar : public CDialogBar {
public:
    CStructBar() = default;
    virtual ~CStructBar() = default;

    CArray<CPlayer*, CPlayer*>* players_ptr = nullptr;
    CList<LogicItem*, LogicItem*>* checks_ptr = nullptr;
    uint16_t selected_flags_102 = 0;
};

class CUnitBar : public CDialogBar {
public:
    CUnitBar() = default;
    virtual ~CUnitBar() = default;

    CArray<CPlayer*, CPlayer*>* players_ptr = nullptr;
    CList<LogicItem*, LogicItem*>* checks_ptr = nullptr;
    CArray<GroupData*, GroupData*>* groups_ptr = nullptr;
};

class CNewMapDlg : public CDialog {
public:
    explicit CNewMapDlg(CWnd* parent = nullptr);
    virtual ~CNewMapDlg() = default;

    int32_t map_width = 64;
    int32_t map_height = 64;
    int8_t default_height = 0;
    uint16_t default_tile = 0x11;
    int32_t random_heights = 0;
    int32_t random_tiles = 0;
};

class CMapPropsDlg : public CDialog {
public:
    explicit CMapPropsDlg(CWnd* parent = nullptr);
    void LoadFromMap(MapData* map);
};

class CMapInfoDlg : public CDialog {
public:
    explicit CMapInfoDlg(CWnd* parent = nullptr);

    CString map_name;
    CString author;
    int32_t level = 1;
    int32_t rec_players = 1;
};

class CFindIdDlg : public CDialog {
public:
    explicit CFindIdDlg(CWnd* parent = nullptr);
    uint32_t target_id = 0;
};

class CMusicDlg : public CDialog {
public:
    explicit CMusicDlg(CWnd* parent = nullptr);
    int32_t music_data[7] = {};
};

class CPlayersDlg : public CDialog {
public:
    explicit CPlayersDlg(CWnd* parent = nullptr);

    CArray<CPlayer*, CPlayer*>* players_ptr = nullptr;
    int32_t active_player_idx = 0;
};

class CTriggersDlg : public CDialog {
public:
    explicit CTriggersDlg(CWnd* parent = nullptr);

    CList<LogicItem*, LogicItem*>* instances_ptr = nullptr;
    CList<LogicItem*, LogicItem*>* checks_ptr = nullptr;
    CArray<TriggerEntry, TriggerEntry>* triggers_ptr = nullptr;
    MapData* map_ptr = nullptr;
    uint32_t tile_x = 0;
    int32_t tile_y = 0;
    uint32_t obj_id = 0;
    int32_t group_id = 0;
};

class CSackPropsDlg : public CDialog {
public:
    explicit CSackPropsDlg(CWnd* parent = nullptr);

    SackData* sack_ptr = nullptr;
    CArray<EffectData*, EffectData*>* effects_ptr = nullptr;
};

class CUnitEffectDlg : public CDialog {
public:
    explicit CUnitEffectDlg(CWnd* parent = nullptr);

    CArray<EffectData*, EffectData*>* effects_ptr = nullptr;
    uint32_t tile_x = 0;
    int32_t tile_y = 0;
    uint32_t owner_id = 0;
};

class CStructEffectDlg : public CDialog {
public:
    explicit CStructEffectDlg(CWnd* parent = nullptr);

    CArray<EffectData*, EffectData*>* effects_ptr = nullptr;
    uint32_t tile_x = 0;
    int32_t tile_y = 0;
    uint32_t owner_id = 0;
};

class CTileEffectDlg : public CDialog {
public:
    explicit CTileEffectDlg(CWnd* parent = nullptr);

    CArray<EffectData*, EffectData*>* effects_ptr = nullptr;
    uint32_t tile_x = 0;
    int32_t tile_y = 0;
    uint32_t owner_id = 0;
};
