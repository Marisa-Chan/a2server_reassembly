#pragma once

#include <winsock2.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "server_ui.h"

class HatRunner;
class MultiTenantHost;
class ServerRunner;
class Win32ServerUI;

// Embedded Win32 child dialog panel (resource 0x6b / 107) backed by ServerControls
// (single-tenant) or Win32ServerUI's thread-safe active-tenant bridge (multi-tenant).
class Win32ServerControlDialog {
public:
    Win32ServerControlDialog(ServerControls* controls, Win32ServerUI* owner_ui); // 4951bd (client: 499ca2)
    ~Win32ServerControlDialog(); // 496900 (client: 49ae70)

    HWND GetHwnd() const { return this->hwnd_; }
    bool IsShown() const { return this->shown_ && this->hwnd_ != nullptr; }
    int32_t GetNaturalWidth() const { return this->natural_width_; }
    int32_t GetNaturalHeight() const { return this->natural_height_; }

    bool CreateEmbedded(HWND parent_window, bool hide_shutdown = false);
    void Show(HWND parent_window = nullptr); // 4950c0 (client: 499be9)
    void Close();
    void DestroyWindow();
    void UpdateControlStates(); // 49585b (client: none)
    void RefreshDefaultShutdownDelay();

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
    void OnRestartWarning();
    void OnShutdownNow(); // 4957ad (client: none)
    void OnStartShutdownTimer(); // 4957e2 (client: none)
    void OnCancelShutdownTimer(); // 49583e (client: none)
    void OnShutdownDelayChanged();

    ServerControls* controls_ = nullptr;
    Win32ServerUI* owner_ui_ = nullptr;
    HWND hwnd_ = nullptr;
    bool shown_ = false;
    bool hide_shutdown_ = false;
    bool updating_delay_text_ = false;
    int32_t natural_width_ = 180;
    int32_t natural_height_ = 230;
    std::string last_countdown_text_;
};

// Win32 server console window + controls dialog implementation of IServerUI.
// When constructed with a MultiTenantHost, renders a top tab bar with one tab
// per tenant (labeled after its Server ID) and safely bridges all UI reads and
// operator commands to the selected tenant's worker thread.
class Win32ServerUI : public IServerUI {
public:
    explicit Win32ServerUI(ServerControls& controls);
    explicit Win32ServerUI(MultiTenantHost& multi_host, HatRunner* hat_runner = nullptr);
    ~Win32ServerUI() override;

    // Operator actions & state queries (work in both single-tenant and multi-tenant modes).
    void ActionSpeedDown();
    void ActionSpeedUp();
    void ActionKickSelectedPlayer();
    void ActionDisconnectHat();
    void ActionSendRestartWarning();
    void ActionNextMap();
    void ActionShutdownNow();
    void ActionStartShutdownTimer(int32_t minutes);
    void ActionCancelShutdownTimer();
    void ActionSetDefaultShutdownDelay(int32_t minutes);
    void ActionExecuteConsoleInput(const char* text_cp866);
    ServerControlState QueryControlState(bool has_selected_player) const;
    bool QueryCanSendRestartWarning() const;
    int32_t QueryDefaultShutdownDelay() const;

    // Multi-tenant window helpers.
    void SelectTenant(size_t index);
    void RefreshActiveTenant();
    void DrainActiveTenantLogs();
    void SignalTenantUpdate();
    int32_t RunMultiTenantMessageLoop();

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
    void AppendLogLine(const char* line_cp866, ServerLogCategory category = ServerLogCategory::kAll) override;
    void PostLogLine(const char* line_cp866, ServerLogCategory category = ServerLogCategory::kAll) override;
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
    enum class LogView : uint8_t {
        kAll = 0,
        kServers = 1,
        kChat = 2,
    };

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK CommandEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

    void CreateChildControls(); // 484022 (client: 487cbe)
    void LayoutControls(); // 484127 (client: 487dc3)
    void SetLogView(LogView view);
    void HandleSizing(uint32_t side, LPRECT rect); // 495ab2 (client: none)
    void HandleNcCursor(uint32_t hit_test); // 495b9c / 495c6e (client: none)
    ServerRunner* ActiveTenant() const;
    bool IsHatTabSelected() const;
    size_t TotalTabCount() const;
    void RefreshSelectedPlayerDetailsFromCache();
    void RefreshHatTab();
    void RefreshHatServerDetailsFromCache();
    void DrainHatLogs();
    void UpdateMultiTenantTabLabels();
    void DrawTenantTabItem(const DRAWITEMSTRUCT* dis) const;

    ServerControls* controls_ = nullptr;
    MultiTenantHost* multi_host_ = nullptr;
    HatRunner* hat_runner_ = nullptr;
    MainWindow* owner_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND tenant_tab_hwnd_ = nullptr;
    HWND status_bar_hwnd_ = nullptr;
    HWND log_list_box_hwnd_ = nullptr;
    HWND servers_log_list_box_hwnd_ = nullptr;
    HWND chat_list_box_hwnd_ = nullptr;
    HWND log_tab_all_hwnd_ = nullptr;
    HWND log_tab_servers_hwnd_ = nullptr;
    HWND log_tab_chat_hwnd_ = nullptr;
    HWND next_map_button_hwnd_ = nullptr;
    HWND players_list_box_hwnd_ = nullptr;
    HWND server_info_label_hwnd_ = nullptr;
    HWND map_status_label_hwnd_ = nullptr;
    HWND command_edit_hwnd_ = nullptr;
    LogView active_log_view_ = LogView::kChat;

    size_t active_tenant_index_ = 0;
    uint64_t last_log_seq_ = 0;
    uint64_t last_servers_log_seq_ = 0;
    uint64_t last_chat_log_seq_ = 0;
    std::string last_window_title_;
    std::string last_status_text_;
    std::string last_player_details_text_;
    bool players_list_dirty_ = true;
    std::vector<std::string> cached_tab_labels_;
    std::vector<bool> cached_tab_has_players_;
    std::vector<ServerPlayerEntry> cached_players_;
    std::unordered_map<uint16_t, ServerPlayerDetails> cached_player_details_;
    std::vector<std::string> cached_hat_server_labels_;
    std::vector<std::string> cached_hat_server_details_;
    std::atomic<bool> notify_pending_{false};
    bool closing_multi_tenant_ = false;

    HCURSOR cursor_sizewe_ = nullptr;
    HCURSOR cursor_sizens_ = nullptr;
    HCURSOR cursor_sizenwse_ = nullptr;
    HCURSOR cursor_sizenesw_ = nullptr;
    HCURSOR cursor_arrow_ = nullptr;

    Win32ServerControlDialog control_dlg_;
};

// Create and run a multi-tenant Win32 control window for `host` (with one tab
// per tenant at the top, plus an optional HAT tab when `hat_runner` is non-null).
// Blocks until the window closes and all tenants stop.
int32_t RunMultiTenantWin32Window(MultiTenantHost& host, int32_t cmd_show, HatRunner* hat_runner = nullptr);
