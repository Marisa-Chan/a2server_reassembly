#include "editor/editor_dialogs_stub.h"

CNewMapDlg::CNewMapDlg(CWnd* parent) : CDialog(130, parent) {
}

CMapPropsDlg::CMapPropsDlg(CWnd* parent) : CDialog(146, parent) {
}

void CMapPropsDlg::LoadFromMap(MapData* /*map*/) {
}

CMapInfoDlg::CMapInfoDlg(CWnd* parent) : CDialog(247, parent) {
}

CFindIdDlg::CFindIdDlg(CWnd* parent) : CDialog(297, parent) {
}

CMusicDlg::CMusicDlg(CWnd* parent) : CDialog(302, parent) {
}

CPlayersDlg::CPlayersDlg(CWnd* parent) : CDialog(214, parent) {
}

CTriggersDlg::CTriggersDlg(CWnd* parent) : CDialog(239, parent) {
}

CSackPropsDlg::CSackPropsDlg(CWnd* parent) : CDialog(236, parent) {
}

CUnitEffectDlg::CUnitEffectDlg(CWnd* parent) : CDialog(280, parent) {
}

CStructEffectDlg::CStructEffectDlg(CWnd* parent) : CDialog(285, parent) {
}

CTileEffectDlg::CTileEffectDlg(CWnd* parent) : CDialog(290, parent) {
}
