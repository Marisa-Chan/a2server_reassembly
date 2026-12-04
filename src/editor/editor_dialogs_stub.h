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
