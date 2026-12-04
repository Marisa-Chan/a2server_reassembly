#include <afxwin.h>
#include <afxext.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "editor/editor_assets.h"
#ifdef A2EDITOR_PATCH
#include "editor/editor_crash.h"
#include "editor/editor_embedded_data.h"
#include "patch/build_version.h"
#endif
#include "editor/editor_doc.h"
#include "editor/editor_frames.h"
#include "editor/editor_gfx.h"
#include "editor/editor_minimap.h"
#include "editor/editor_objects.h"
#include "editor/editor_state.h"
#include "editor/editor_templates.h"
#include "editor/editor_view.h"
#include "file.h"
#include "resource.h"

// =========================================================================
// CSplashWnd (432b20..432eb0)
// =========================================================================

class CSplashWnd : public CWnd {
public:
    CSplashWnd() = default;
    // editor: 432aa0
    virtual ~CSplashWnd() {
        if (s_pSplashWnd == this) {
            s_pSplashWnd = nullptr;
        }
    }

    static void EnableSplashScreen(BOOL bEnable); // editor: 432b20
    static void ShowSplashScreen(CWnd* pParentWnd = nullptr); // editor: 432b30
    static BOOL PreTranslateAppMessage(MSG* pMsg); // editor: 432c80

protected:
    virtual void PostNcDestroy() override { // editor: 432d10
        delete this;
    }

    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct); // editor: 432d20
    afx_msg void OnPaint(); // editor: 432d60
    afx_msg void OnTimer(UINT_PTR nIDEvent); // editor: 432e70

    DECLARE_MESSAGE_MAP()

public:
    CBitmap m_bitmap;
    static BOOL s_bShowSplashWnd;     // editor: 4a4ad8
    static CSplashWnd* s_pSplashWnd;  // editor: 4a4ad4
};

BOOL CSplashWnd::s_bShowSplashWnd = FALSE;
CSplashWnd* CSplashWnd::s_pSplashWnd = nullptr;

BEGIN_MESSAGE_MAP(CSplashWnd, CWnd)
    ON_WM_CREATE()
    ON_WM_PAINT()
    ON_WM_TIMER()
END_MESSAGE_MAP()

// editor: 432b20
void CSplashWnd::EnableSplashScreen(BOOL bEnable) {
    s_bShowSplashWnd = bEnable;
}

// editor: 432b30
void CSplashWnd::ShowSplashScreen(CWnd* pParentWnd) {
    if (!s_bShowSplashWnd || s_pSplashWnd != nullptr) {
        return;
    }

    s_pSplashWnd = new CSplashWnd();
    if (s_pSplashWnd->m_bitmap.LoadBitmap(108)) {
        BITMAP bm = {};
        s_pSplashWnd->m_bitmap.GetBitmap(&bm);
        LPCTSTR cls = AfxRegisterWndClass(0, ::LoadCursorA(nullptr, IDC_ARROW), nullptr, nullptr);
        if (s_pSplashWnd->CreateEx(WS_EX_TOPMOST, cls, nullptr, WS_POPUP | WS_VISIBLE,
                                   0, 0, bm.bmWidth, bm.bmHeight,
                                   pParentWnd != nullptr ? pParentWnd->GetSafeHwnd() : nullptr,
                                   nullptr, nullptr)) {
            s_pSplashWnd->UpdateWindow();
            return;
        }
    }
    delete s_pSplashWnd;
    s_pSplashWnd = nullptr;
}

// editor: 432c80
BOOL CSplashWnd::PreTranslateAppMessage(MSG* pMsg) {
    if (s_pSplashWnd == nullptr) {
        return FALSE;
    }
    UINT msg = pMsg->message;
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN ||
        msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN ||
        msg == WM_NCLBUTTONDOWN || msg == WM_NCRBUTTONDOWN || msg == WM_NCMBUTTONDOWN) {
        s_pSplashWnd->DestroyWindow();
        CWnd* main_wnd = AfxGetMainWnd();
        if (main_wnd != nullptr) {
            main_wnd->UpdateWindow();
        }
        return TRUE;
    }
    return FALSE;
}

// editor: 432d20
int CSplashWnd::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    this->CenterWindow();
    this->SetTimer(0x123, 100, nullptr);
    return 0;
}

// editor: 432d60
void CSplashWnd::OnPaint() {
    CPaintDC dc(this);
    CDC dc_image;
    if (dc_image.CreateCompatibleDC(&dc)) {
        BITMAP bm = {};
        this->m_bitmap.GetBitmap(&bm);
        CBitmap* old_bmp = dc_image.SelectObject(&this->m_bitmap);
        dc.BitBlt(0, 0, bm.bmWidth, bm.bmHeight, &dc_image, 0, 0, SRCCOPY);
        dc_image.SelectObject(old_bmp);
    }
}

// editor: 432e70
void CSplashWnd::OnTimer(UINT_PTR /*nIDEvent*/) {
    this->KillTimer(0x123);
    this->DestroyWindow();
    CWnd* main_wnd = AfxGetMainWnd();
    if (main_wnd != nullptr) {
        main_wnd->UpdateWindow();
    }
}

// =========================================================================
// CAboutDlg (419460, IDD = 100)
// =========================================================================

class CAboutDlg : public CDialog {
public:
    CAboutDlg() : CDialog(100) {}

protected:
#ifdef A2EDITOR_PATCH
    virtual BOOL OnInitDialog() override {
        CDialog::OnInitDialog();
        if (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') {
            CString caption;
            this->GetWindowText(caption);
            caption += " [rea2mep ";
            caption += g_BuildVersion;
            caption += "]";
            this->SetWindowText(caption);
        }
        return TRUE;
    }
#endif
    DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CAboutDlg, CDialog)
END_MESSAGE_MAP()

// =========================================================================
// CMapEditorApp (4180e0..4196a0)
// =========================================================================

#ifdef A2EDITOR_PATCH
static void LoadLogicIni(const char* /*ini_upper*/, const char* ini_path,
                         EditorEmbeddedIni fallback, CArray<LogicItem*>& out_list) {
    EditorIniReader ini;
    if (!ini.LoadWithFallback(ini_path, fallback)) {
        return;
    }

    int32_t total = ini.GetInt("Global", "Total_Groups", 0);
    char sec[256];
    char key[256];
    char val[256];

    for (int32_t i = 0; i < total; ++i) {
        LogicItem* item = new LogicItem();
        std::sprintf(sec, "Group%d", i + 1);
        item->type_id = ini.GetInt(sec, "ID", 0);
        ini.GetString(sec, "Name", sec, item->name, 64);

        for (int32_t p = 0; p < 10; ++p) {
            std::sprintf(key, "Par%d_name", p);
            ini.GetString(sec, key, "<None>", item->param_names[p], 64);
            std::sprintf(key, "Par%d_value", p);

            if (std::strcmp(item->param_names[p], "Const") == 0) {
                item->values[p] = ini.GetInt(sec, key, 0);
                item->param_types[p] = 7;
            } else {
                ini.GetString(sec, key, "<none>", val, 255);
                if (std::strcmp(val, "<none>") != 0) {
                    item->param_types[p] = 1;
                }
                if (std::strcmp(val, "Target_Group") == 0) {
                    item->param_types[p] = 2;
                }
                if (std::strcmp(val, "Target_Player") == 0) {
                    item->param_types[p] = 3;
                }
                if (std::strcmp(val, "Target_Unit") == 0) {
                    item->param_types[p] = 4;
                }
                if (std::strcmp(val, "Target_Item") == 0) {
                    item->param_types[p] = 8;
                }
                if (std::strcmp(val, "Target_Structure") == 0) {
                    item->param_types[p] = 9;
                }
                if (std::strcmp(val, "X") == 0) {
                    item->param_types[p] = 5;
                }
                if (std::strcmp(val, "Y") == 0) {
                    item->param_types[p] = 6;
                }
            }
        }
        out_list.Add(item);
    }
}
#else
static void LoadLogicIni(const char* ini_upper, const char* ini_path, CArray<LogicItem*>& out_list) {
    int32_t total = static_cast<int32_t>(::GetPrivateProfileIntA("Global", "Total_Groups", 0, ini_upper));
    char sec[256];
    char key[256];
    char val[256];

    for (int32_t i = 0; i < total; ++i) {
        LogicItem* item = new LogicItem();
        std::sprintf(sec, "Group%d", i + 1);
        item->type_id = static_cast<int32_t>(::GetPrivateProfileIntA(sec, "ID", 0, ini_path));
        ::GetPrivateProfileStringA(sec, "Name", sec, item->name, 64, ini_path);

        for (int32_t p = 0; p < 10; ++p) {
            std::sprintf(key, "Par%d_name", p);
            ::GetPrivateProfileStringA(sec, key, "<None>", item->param_names[p], 64, ini_path);
            std::sprintf(key, "Par%d_value", p);

            if (std::strcmp(item->param_names[p], "Const") == 0) {
                item->values[p] = static_cast<int32_t>(::GetPrivateProfileIntA(sec, key, 0, ini_path));
                item->param_types[p] = 7;
            } else {
                ::GetPrivateProfileStringA(sec, key, "<none>", val, 255, ini_path);
                if (std::strcmp(val, "<none>") != 0) {
                    item->param_types[p] = 1;
                }
                if (std::strcmp(val, "Target_Group") == 0) {
                    item->param_types[p] = 2;
                }
                if (std::strcmp(val, "Target_Player") == 0) {
                    item->param_types[p] = 3;
                }
                if (std::strcmp(val, "Target_Unit") == 0) {
                    item->param_types[p] = 4;
                }
                if (std::strcmp(val, "Target_Item") == 0) {
                    item->param_types[p] = 8;
                }
                if (std::strcmp(val, "Target_Structure") == 0) {
                    item->param_types[p] = 9;
                }
                if (std::strcmp(val, "X") == 0) {
                    item->param_types[p] = 5;
                }
                if (std::strcmp(val, "Y") == 0) {
                    item->param_types[p] = 6;
                }
            }
        }
        out_list.Add(item);
    }
}
#endif

class CMapEditorApp : public CWinApp {
public:
    CMapEditorApp(); // editor: 4180e0
    virtual BOOL InitInstance() override; // editor: 418160
    virtual int ExitInstance() override; // editor: 4194d0
    virtual BOOL PreTranslateMessage(MSG* pMsg) override; // editor: 4196a0

protected:
    afx_msg void OnAppAbout(); // editor: 419470

    DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CMapEditorApp, CWinApp)
    ON_COMMAND(ID_APP_ABOUT, &CMapEditorApp::OnAppAbout)
    ON_COMMAND(ID_FILE_NEW, &CWinApp::OnFileNew)
    ON_COMMAND(ID_FILE_OPEN, &CWinApp::OnFileOpen)
END_MESSAGE_MAP()

// editor: 4180e0
CMapEditorApp::CMapEditorApp() {
}

// editor: 418160
BOOL CMapEditorApp::InitInstance() {
#ifdef A2EDITOR_PATCH
    InstallEditorCrashFilter();
#endif
    {
        CCommandLineInfo splash_cmd;
        this->ParseCommandLine(splash_cmd);
        CSplashWnd::EnableSplashScreen(splash_cmd.m_bShowSplash);
        CSplashWnd::ShowSplashScreen(nullptr);
    }

    this->LoadStdProfileSettings();

    CMultiDocTemplate* doc_template = new CMultiDocTemplate(
        129,
        RUNTIME_CLASS(CMapEditorDoc),
        RUNTIME_CLASS(CChildFrame),
        RUNTIME_CLASS(CMapEditorView));
    this->AddDocTemplate(doc_template);

    ::_fullpath(g_MusicIniPath, ".\\music.ini", sizeof(g_MusicIniPath));
    char status_tmp[256];
    CopyStatusText(255, status_tmp);

    const char* fatal_msg = nullptr;
#ifdef A2EDITOR_PATCH
    const bool has_unpacked_data = (Resources::GetPathType("data") == 2);
    const bool has_gfx_res = Resources::TryStaticAddResFile("graphics.res");
    const bool has_main_res = Resources::TryStaticAddResFile("main.res");
    const bool has_world_res = Resources::TryStaticAddResFile("world.res");
    Resources::TryStaticAddResFile("locale.res");

    if (!has_unpacked_data && !has_gfx_res) {
        fatal_msg = "Map Editor TERMINATED: graphics.res (or unpacked data\\) not found.";
    } else if (!has_unpacked_data && !has_main_res) {
        fatal_msg = "Map Editor TERMINATED: main.res (or unpacked data\\) not found.";
    } else if (!has_unpacked_data && !has_world_res) {
        fatal_msg = "Map Editor TERMINATED: world.res (or unpacked data\\) not found.";
    } else {
        Resources::MarkSubstitutedFiles("update.lst");
        if (InitDirectDrawPixelFormat() == 0) {
            fatal_msg = "Map Editor TERMINATED: DirectDraw can't start.\nMake sure you have DirectDraw installed and\nYour system in Hi-Color video mode.";
        }
    }
#else
    FILE* f = std::fopen(".\\graphics.res", "r");
    if (f == nullptr) {
        fatal_msg = "Map Editor TERMINATED: graphics.res not found.";
    } else {
        std::fclose(f);
        f = std::fopen(".\\main.res", "r");
        if (f == nullptr) {
            fatal_msg = "Map Editor TERMINATED: main.res not found.";
        } else {
            std::fclose(f);
            f = std::fopen(".\\world.res", "r");
            if (f == nullptr) {
                fatal_msg = "Map Editor TERMINATED: world.res not found.";
            } else {
                std::fclose(f);
                Resources::StaticAddResFile("graphics.res");
                Resources::StaticAddResFile("main.res");
                Resources::StaticAddResFile("world.res");
                Resources::MarkSubstitutedFiles("update.lst");
                if (InitDirectDrawPixelFormat() == 0) {
                    fatal_msg = "Map Editor TERMINATED: DirectDraw can't start.\nMake sure you have DirectDraw installed and\nYour system in Hi-Color video mode.";
                }
            }
        }
    }
#endif

    if (fatal_msg != nullptr) {
        ::MessageBoxA(nullptr, fatal_msg, "Fatal Error", MB_OK);
        return FALSE;
    }

    InitBrightnessLookup();
    InitFontColors();
    LoadFonts();
    ClearTerrainTiles();
    LoadTerrainTiles(0x1FFF);
    LoadObjectGfx();
    LoadUnitGfx();
    LoadStructureGfx();
    LoadGraphics();
    UpdateTimeOfDay(720);

#ifdef A2EDITOR_PATCH
    auto load_text_with_locale_fallback = [](auto& table, const char* locale_path, const char* main_path) {
        ResArchiveFile probe;
        if (probe.Open(locale_path, 0, nullptr)) {
            probe.Close();
            table.Load(locale_path);
        } else {
            table.Load(main_path);
        }
    };
    load_text_with_locale_fallback(g_MainText, "locale\\en\\main.txt", "main\\text\\main.txt");
    load_text_with_locale_fallback(g_HeroPictureText, "locale\\en\\heropicture.txt", "main\\text\\heropicture.txt");
    load_text_with_locale_fallback(g_ItemNameText, "locale\\en\\itemserv.txt", "main\\text\\itemserv.txt");
#else
    g_MainText.Load("main\\text\\main.txt");
    g_HeroPictureText.Load("main\\text\\heropicture.txt");
    g_ItemNameText.Load("main\\text\\itemserv.txt");
#endif
    LoadItemNames();

                    HINSTANCE hinst = AfxGetInstanceHandle();
                    g_CursorHeightDown = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xB7));
                    g_CursorHeightUp = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xAD));
                    g_CursorTerrain = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0x88));
                    g_CursorTileVar = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xB8));
                    g_CursorObject = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xB9));
                    g_CursorStruct = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xDD));
                    g_CursorBridge = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xDE));
                    g_CursorUnit = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xDF));
                    g_CursorSack = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xE0));
                    g_CursorSelect = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xE1));
                    g_CursorEffect = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0x125));
                    g_CursorMusic = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0x126));
                    g_CursorMiniMap = ::LoadCursorA(hinst, MAKEINTRESOURCEA(0xDC));

#ifdef A2EDITOR_PATCH
                    LoadLogicIni(".\\DESCRIPTION INSTANTS.INI", ".\\Description Instants.ini",
                                 EditorEmbeddedIni::Instants, g_InstantTemplates);
                    LoadLogicIni(".\\DESCRIPTION CHECKS.INI", ".\\Description Checks.ini",
                                 EditorEmbeddedIni::Checks, g_CheckTemplates);
#else
                    LoadLogicIni(".\\DESCRIPTION INSTANTS.INI", ".\\Description Instants.ini", g_InstantTemplates);
                    LoadLogicIni(".\\DESCRIPTION CHECKS.INI", ".\\Description Checks.ini", g_CheckTemplates);
#endif

                    CFile tmpl_file;
                    if (tmpl_file.Open("templates.bin", CFile::modeRead)) {
                        uint32_t human_cnt = 0;
                        tmpl_file.Read(&human_cnt, 4);
                        for (uint32_t i = 0; i < human_cnt; ++i) {
                            HumanTemplate* ht = new HumanTemplate();
                            ht->Read(&tmpl_file);
                            g_HumanTemplates.Add(ht);
                        }
                        uint32_t monster_cnt = 0;
                        tmpl_file.Read(&monster_cnt, 4);
                        for (uint32_t i = 0; i < monster_cnt; ++i) {
                            MonsterTemplate* mt = new MonsterTemplate();
                            mt->Read(&tmpl_file);
                            g_MonsterTemplates.Add(mt);
                        }
                    }
#ifdef A2EDITOR_PATCH
                    else {
                        LoadUnitTemplatesFromDataBin(g_HumanTemplates, g_MonsterTemplates);
                    }
#endif

                    if (g_CurrentUnitTemplate == nullptr) {
                        g_CurrentUnitTemplate = new CUnit();
                    }
                    if (g_MonsterTemplates.GetSize() > 0) {
                        MonsterTemplate* mt = g_MonsterTemplates[0];
                        g_CurrentUnitTemplate->angle = 0;
                        g_CurrentUnitTemplate->field_170 = mt->server_id;
                        g_CurrentUnitTemplate->type_id = mt->type_id;
                        g_CurrentUnitTemplate->face = mt->face;
                        g_CurrentUnitTemplate->hp = -1;
                        g_CurrentUnitTemplate->max_hp = -1;
                        g_CurrentUnitTemplate->field_192 = mt->vision;
                        g_CurrentUnitTemplate->player = nullptr;
                        g_CurrentUnitTemplate->id = 0xFFFF;
                        g_CurrentUnitTemplate->group_id = 0;
                        g_CurrentUnitTemplate->field_e2 = -1;
                        g_CurrentUnitTemplate->unit_flags = 0;
                    }
                    g_CurrentStructTemplate.Init(0xFFFF, 1, 0, 0, 0, 0, 0, 0, 100);

                    CMainFrame* main_frame = new CMainFrame();
                    if (!main_frame->LoadFrame(128)) {
                        return FALSE;
                    }
#ifdef A2EDITOR_PATCH
                    if (g_BuildVersion != nullptr && g_BuildVersion[0] != '\0') {
                        if (CMenu* menu = main_frame->GetMenu()) {
                            menu->AppendMenuA(MF_STRING | MF_GRAYED | MF_DISABLED, 0, g_BuildVersion);
                        }
                        if (doc_template->m_hMenuShared != nullptr) {
                            ::AppendMenuA(doc_template->m_hMenuShared, MF_STRING | MF_GRAYED | MF_DISABLED, 0, g_BuildVersion);
                        }
                        main_frame->DrawMenuBar();
                    }
#endif
                    this->m_pMainWnd = main_frame;
                    main_frame->DragAcceptFiles(TRUE);
                    this->EnableShellOpen();
                    this->RegisterShellFileTypes(FALSE);

                    CCommandLineInfo cmd_info;
                    this->ParseCommandLine(cmd_info);
                    if (cmd_info.m_nShellCommand != CCommandLineInfo::FileNew &&
                        !this->ProcessShellCommand(cmd_info)) {
                        return FALSE;
                    }

                    main_frame->ShowWindow(this->m_nCmdShow | SW_SHOWMAXIMIZED);

                    CRect calc_rc(0, 0, 128, 128);
                    CRect frame_rc;
                    ::GetClientRect(main_frame->m_hWnd, &frame_rc);
                    frame_rc.left = frame_rc.right - 0x88;
                    frame_rc.bottom = frame_rc.top + 0x9E;

                    g_MiniMapWnd.Create(nullptr, "MiniMap",
                                        WS_CHILD | WS_VISIBLE | WS_CAPTION | WS_SYSMENU | WS_CLIPSIBLINGS,
                                        frame_rc, main_frame, 0, nullptr);
                    g_MiniMapWnd.CalcWindowRect(&calc_rc, CWnd::adjustBorder);
                    g_MiniMapWnd.DestroyWindow();

                    calc_rc.left = calc_rc.left - 48 + (frame_rc.right - calc_rc.right);
                    calc_rc.bottom = calc_rc.bottom + 32 + (frame_rc.top - calc_rc.top);
                    calc_rc.top = frame_rc.top + 32;
                    calc_rc.right = frame_rc.right - 48;

                    g_MiniMapWnd.Create(nullptr, "MiniMap",
                                        WS_CHILD | WS_VISIBLE | WS_CAPTION | WS_SYSMENU | WS_CLIPSIBLINGS,
                                        calc_rc, main_frame, 0, nullptr);
                    g_MiniMapWnd.ShowWindow(SW_SHOWNORMAL);
                    ::UpdateWindow(g_MiniMapWnd.m_hWnd);
                    return TRUE;
}

// editor: 419470
void CMapEditorApp::OnAppAbout() {
    CAboutDlg dlg;
    dlg.DoModal();
}

// editor: 4194d0
int CMapEditorApp::ExitInstance() {
    for (int32_t i = 0; i < g_HumanTemplates.GetSize(); ++i) {
        delete g_HumanTemplates[i];
    }
    g_HumanTemplates.RemoveAll();

    for (int32_t i = 0; i < g_MonsterTemplates.GetSize(); ++i) {
        delete g_MonsterTemplates[i];
    }
    g_MonsterTemplates.RemoveAll();

    delete g_CurrentUnitTemplate;
    g_CurrentUnitTemplate = nullptr;

    for (int32_t i = 0; i < g_InstantTemplates.GetSize(); ++i) {
        delete g_InstantTemplates[i];
    }
    g_InstantTemplates.RemoveAll();

    for (int32_t i = 0; i < g_CheckTemplates.GetSize(); ++i) {
        delete g_CheckTemplates[i];
    }
    g_CheckTemplates.RemoveAll();

    FreeGraphics();
    FreeUnitGfx();
    FreeStructureGfx();
    FreeTerrainTiles();
    FreeObjectGfx();
    FreeBrightnessLookup();
    FreeFonts();

    ::DestroyCursor(g_CursorHeightDown);
    ::DestroyCursor(g_CursorHeightUp);
    ::DestroyCursor(g_CursorTerrain);
    ::DestroyCursor(g_CursorTileVar);
    ::DestroyCursor(g_CursorObject);
    ::DestroyCursor(g_CursorStruct);
    ::DestroyCursor(g_CursorBridge);
    ::DestroyCursor(g_CursorUnit);
    ::DestroyCursor(g_CursorSack);
    ::DestroyCursor(g_CursorSelect);
    ::DestroyCursor(g_CursorEffect);
#ifdef A2EDITOR_PATCH
    ::DestroyCursor(g_CursorMusic);
#endif
    ::DestroyCursor(g_CursorMiniMap);

    g_MainText.Free();
    g_HeroPictureText.Free();
    g_ItemNameText.Free();

    return CWinApp::ExitInstance();
}

// editor: 4196a0
BOOL CMapEditorApp::PreTranslateMessage(MSG* pMsg) {
    if (CSplashWnd::PreTranslateAppMessage(pMsg)) {
        return TRUE;
    }
    return CWinApp::PreTranslateMessage(pMsg);
}

static CMapEditorApp theApp;
