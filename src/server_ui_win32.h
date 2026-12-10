#pragma once

#include <winsock2.h>
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "server_ui.h"

// Thin Win32 modeless dialog view (resource 0x6b / 107) backed by ServerControls.
class Win32ServerControlDialog {
public:
    Win32ServerControlDialog(ServerControls* controls, const IServerUI* owner_ui); // 4951bd (client: 499ca2)
    ~Win32ServerControlDialog(); // 496900 (client: 49ae70)

    HWND GetHwnd() const { return this->hwnd_; }
    bool IsShown() const { return this->shown_ && this->hwnd_ != nullptr; }

    void Show(HWND parent_window = nullptr); // 4950c0 (client: 499be9)
    void Close();
    void DestroyWindow();
    void UpdateControlStates(); // 49585b (client: none)

private:
    static INT_PTR CALLBACK StaticDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool Create(HWND parent_window = nullptr);
    void SetActiveWindow();
    int32_t ReadShutdownDelayMinutes() const;

    void OnDestroy(); // 495439 (client: 499cf2)
    void OnSpeedDown(); // 49544c (client: 499d05)
    void OnSpeedUp(); // 49549b (client: 499d2f)
    void OnKickPlayer(); // 4954ea (client: 499d59)
    void OnClose(); // 4956d5 (client: 499ec7)
    void OnDisconnectHat(); // 495774 (client: none)
    void OnShutdownNow(); // 4957ad (client: none)
    void OnStartShutdownTimer(); // 4957e2 (client: none)
    void OnCancelShutdownTimer(); // 49583e (client: none)

    ServerControls* controls_ = nullptr;
    const IServerUI* owner_ui_ = nullptr;
    HWND hwnd_ = nullptr;
    bool shown_ = false;
};

// Win32 server console window + controls dialog implementation of IServerUI.
class Win32ServerUI : public IServerUI {
public:
    explicit Win32ServerUI(ServerControls& controls);
    ~Win32ServerUI() override;

    bool Create(MainWindow* owner, int32_t width, int32_t height) override;
    void Destroy() override;
    void Show(int32_t cmd_show) override;
    void Update() override;
    bool IsWindowMinimized() const override;
    bool GetClientSize(int32_t* out_width, int32_t* out_height) const override;
    void* GetNativeHandle() const override;
    void SetTitle(const char* text) override;

    void RefreshStatus(const ServerStatusSnapshot& status) override;
    void RefreshPlayers(const std::vector<ServerPlayerEntry>& players) override;
    void RefreshSelectedPlayerDetails(const ServerPlayerDetails& details) override;
    void AppendLogLine(const char* line_cp866, ServerLogCategory category = ServerLogCategory::kGeneric) override;
    void PostLogLine(const char* line_cp866, ServerLogCategory category = ServerLogCategory::kGeneric) override;
    void SetLogCategory(ServerLogCategory category) override;
    ServerLogCategory GetLogCategory() const override;

    int32_t GetSelectedPlayerIndex() const override;

    void ShowControlsDialog() override;
    void CloseControlsDialog() override;
    void RefreshControlStates() override;
    void OnShutdownComplete() override;

    void WakeEventLoop() override;
    bool HasPendingEvent() const override;
    bool NextEventIsMouseMove() const override;
    PumpEventResult PumpOneEvent(uint32_t* out_message, bool wait, bool dispatch_interrupt, bool* out_interrupted) override;

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK CommandEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

    void CreateChildControls(); // 484022 (client: 487cbe)
    void LayoutControls(); // 484127 (client: 487dc3)
    void HandleSizing(uint32_t side, LPRECT rect); // 495ab2 (client: none)
    void HandleNcCursor(uint32_t hit_test); // 495b9c / 495c6e (client: none)

    ServerControls* controls_ = nullptr;
    MainWindow* owner_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND status_bar_hwnd_ = nullptr;
    HWND log_list_box_hwnd_ = nullptr;
    HWND chat_list_box_hwnd_ = nullptr;
    HWND log_tab_generic_hwnd_ = nullptr;
    HWND log_tab_chat_hwnd_ = nullptr;
    HWND players_list_box_hwnd_ = nullptr;
    HWND server_info_label_hwnd_ = nullptr;
    HWND map_status_label_hwnd_ = nullptr;
    HWND command_edit_hwnd_ = nullptr;
    ServerLogCategory active_log_category_ = ServerLogCategory::kGeneric;

    HCURSOR cursor_sizewe_ = nullptr;
    HCURSOR cursor_sizens_ = nullptr;
    HCURSOR cursor_sizenwse_ = nullptr;
    HCURSOR cursor_sizenesw_ = nullptr;
    HCURSOR cursor_arrow_ = nullptr;

    Win32ServerControlDialog control_dlg_;
};
