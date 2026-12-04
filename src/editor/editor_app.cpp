#include <afxwin.h>
#include <afxext.h>
#include <cstring>
#include "res/resource.h"
#include "editor/editor_objects.h"

void EditorView_GetContext(CMapEditorView* /*view*/, EditorViewContext* out) {
    memset(out, 0, sizeof(*out));
}

namespace {

class CEditorMainFrame : public CMDIFrameWnd {
    DECLARE_DYNAMIC(CEditorMainFrame)
public:
    CEditorMainFrame() = default;
    ~CEditorMainFrame() override = default;
};
IMPLEMENT_DYNAMIC(CEditorMainFrame, CMDIFrameWnd)

class CEditorChildFrame : public CMDIChildWnd {
    DECLARE_DYNCREATE(CEditorChildFrame)
public:
    CEditorChildFrame() = default;
    ~CEditorChildFrame() override = default;
};
IMPLEMENT_DYNCREATE(CEditorChildFrame, CMDIChildWnd)

class CEditorDoc : public CDocument {
    DECLARE_DYNCREATE(CEditorDoc)
public:
    CEditorDoc() = default;
    ~CEditorDoc() override = default;
};
IMPLEMENT_DYNCREATE(CEditorDoc, CDocument)

class CEditorView : public CView {
    DECLARE_DYNCREATE(CEditorView)
public:
    CEditorView() = default;
    ~CEditorView() override = default;
    void OnDraw(CDC* /*pDC*/) override {}
};
IMPLEMENT_DYNCREATE(CEditorView, CView)

class CEditorApp : public CWinApp {
public:
    CEditorApp() = default;

    BOOL InitInstance() override {
        CMultiDocTemplate* doc_template = new CMultiDocTemplate(
            IDR_ALLODSTYPE,
            RUNTIME_CLASS(CEditorDoc),
            RUNTIME_CLASS(CEditorChildFrame),
            RUNTIME_CLASS(CEditorView));
        this->AddDocTemplate(doc_template);

        CEditorMainFrame* main_frame = new CEditorMainFrame();
        if (!main_frame->LoadFrame(IDR_MAINFRAME)) {
            return FALSE;
        }
        this->m_pMainWnd = main_frame;

        main_frame->ShowWindow(this->m_nCmdShow);
        main_frame->UpdateWindow();
        return TRUE;
    }
};

CEditorApp g_EditorApp;

} // namespace
