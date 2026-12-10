#include "server_ui_win32.h"

#include <algorithm>
#include <commctrl.h>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/charset.h"
#include "core/str_util.h"
#include "game_app.h"
#include "main_window.h"

#ifndef A2CLIENT
#include "patch/build_version.h"
#endif

namespace {

// Custom Win32 message posted by PostLogLine() so background threads can
// safely enqueue log lines onto the Win32 UI thread without MainWindow.
constexpr uint32_t kMsgPostLogLine = WM_APP + 1;

// Resource IDs in res/a2server.rc
constexpr uint16_t kMenuServerMain = 0x65; // 101
constexpr uint16_t kDlgServerOptions = 0x6b; // 107
constexpr uint16_t kIconServerMain = 109;

// Menu command IDs on the server main window
constexpr uint16_t kCmdShutdownNow = 0x9c4e;
constexpr uint16_t kCmdShowOptions = 0x9c4f;
constexpr uint16_t kCmdDisconnectHat = 0x9c50;

// Child control IDs on the server main window
constexpr int32_t kCtrlIdStatusBar = 0xe801;
constexpr int32_t kCtrlIdLogListBox = 0x7dde;
constexpr int32_t kCtrlIdServerInfo = 0x7ddf;
constexpr int32_t kCtrlIdMapStatus = 0x7de0;
constexpr int32_t kCtrlIdCommandEdit = 0x7de1;
constexpr int32_t kCtrlIdPlayersListBox = 0x7de2;
constexpr int32_t kCtrlIdChatListBox = 0x7de3;
constexpr int32_t kCtrlIdLogTabGeneric = 0x7de4;
constexpr int32_t kCtrlIdLogTabChat = 0x7de5;

constexpr int32_t kLogToggleBarHeight = 24;
constexpr int32_t kLogToggleButtonWidth = 110;
constexpr int32_t kMinServerWindowWidth = 0x110;
constexpr int32_t kMinServerWindowHeight = 460;

// Control IDs inside the ServerControlDialog resource (107 / 0x6b)
constexpr int32_t kDlgItemKickPlayer = 0x3f4; // 1012
constexpr int32_t kDlgItemSpeedDown = 0x3f5; // 1013
constexpr int32_t kDlgItemSpeedUp = 0x3f6; // 1014
constexpr int32_t kDlgItemShutdownNow = 0x3f7; // 1015
constexpr int32_t kDlgItemShutdownDelay = 0x3f9; // 1017
constexpr int32_t kDlgItemShutdownIn = 0x3fb; // 1019
constexpr int32_t kDlgItemShutdownCancel = 0x3fe; // 1022
constexpr int32_t kDlgItemDisconnectHat = 0x3ff; // 1023
constexpr int32_t kDlgItemShutdownCountdown = 0x400; // 1024

std::string ConvertCp866ToCp1251(const char* text) {
    if (text == nullptr) {
        return "";
    }
    std::string out(std::strlen(text) + 1, '\0');
    Cp866ToCp1251(text, &out[0]);
    out.resize(std::strlen(out.c_str()));
    return out;
}

bool IsWin32InterruptMessage(uint32_t message) {
    return message == WM_QUIT || message == WM_CLOSE ||
           message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN ||
           message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
}

} // namespace

// ============================================================================
// Win32ServerControlDialog
// ============================================================================

// 4951bd (client: 499ca2)
Win32ServerControlDialog::Win32ServerControlDialog(ServerControls* controls, const IServerUI* owner_ui)
    : controls_(controls), owner_ui_(owner_ui) {
}

// 496900 (client: 49ae70)
Win32ServerControlDialog::~Win32ServerControlDialog() {
    this->DestroyWindow();
}

bool Win32ServerControlDialog::Create(HWND parent_window) {
    HINSTANCE hinst = ::GetModuleHandleA(nullptr);
    HWND hwnd = ::CreateDialogParamA(
        hinst,
        MAKEINTRESOURCEA(kDlgServerOptions),
        parent_window,
        &Win32ServerControlDialog::StaticDlgProc,
        reinterpret_cast<LPARAM>(this));
    this->hwnd_ = hwnd;
    return hwnd != nullptr;
}

void Win32ServerControlDialog::DestroyWindow() {
    if (this->hwnd_ != nullptr) {
        ::DestroyWindow(this->hwnd_);
        this->hwnd_ = nullptr;
    }
    this->shown_ = false;
}

void Win32ServerControlDialog::SetActiveWindow() {
    if (this->hwnd_ != nullptr) {
        ::SetActiveWindow(this->hwnd_);
    }
}

// 4950c0 (client: 499be9)
void Win32ServerControlDialog::Show(HWND parent_window) {
    if (!this->shown_ || this->hwnd_ == nullptr) {
        if (!this->Create(parent_window)) {
            return;
        }
        std::string delay_str = StrFormat("%d", this->controls_->GetDefaultShutdownDelay());
        ::SetDlgItemTextA(this->hwnd_, kDlgItemShutdownDelay, delay_str.c_str());
    } else {
        this->SetActiveWindow();
    }

    this->shown_ = true;
    this->UpdateControlStates();
}

void Win32ServerControlDialog::Close() {
    this->shown_ = false;
    this->DestroyWindow();
}

int32_t Win32ServerControlDialog::ReadShutdownDelayMinutes() const {
    if (this->hwnd_ == nullptr) {
        return 0;
    }
    char buf[64] = {};
    ::GetDlgItemTextA(this->hwnd_, kDlgItemShutdownDelay, buf, sizeof(buf) - 1);
    return std::atoi(buf);
}

INT_PTR CALLBACK Win32ServerControlDialog::StaticDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    Win32ServerControlDialog* self = nullptr;
    if (msg == WM_INITDIALOG) {
        self = reinterpret_cast<Win32ServerControlDialog*>(lParam);
        self->hwnd_ = hwnd;
        ::SetWindowLongPtrA(hwnd, DWLP_USER, reinterpret_cast<LONG_PTR>(self));
        ::SendDlgItemMessageA(hwnd, kDlgItemShutdownDelay, EM_SETLIMITTEXT, 2, 0);
        return TRUE;
    }

    self = reinterpret_cast<Win32ServerControlDialog*>(::GetWindowLongPtrA(hwnd, DWLP_USER));
    if (self == nullptr) {
        return FALSE;
    }

    switch (msg) {
    case WM_DESTROY:
        self->OnDestroy();
        self->hwnd_ = nullptr;
        self->shown_ = false;
        return TRUE;
    case WM_CLOSE:
        self->OnClose();
        return TRUE;
    case WM_COMMAND:
        if (HIWORD(wParam) == BN_CLICKED) {
            switch (LOWORD(wParam)) {
            case kDlgItemSpeedDown:
                self->OnSpeedDown();
                return TRUE;
            case kDlgItemSpeedUp:
                self->OnSpeedUp();
                return TRUE;
            case kDlgItemKickPlayer:
                self->OnKickPlayer();
                return TRUE;
            case kDlgItemDisconnectHat:
                self->OnDisconnectHat();
                return TRUE;
            case kDlgItemShutdownNow:
                self->OnShutdownNow();
                return TRUE;
            case kDlgItemShutdownIn:
                self->OnStartShutdownTimer();
                return TRUE;
            case kDlgItemShutdownCancel:
                self->OnCancelShutdownTimer();
                return TRUE;
            default:
                break;
            }
        }
        break;
    default:
        break;
    }
    return FALSE;
}

// 495439 (client: 499cf2)
void Win32ServerControlDialog::OnDestroy() {
}

// 49544c (client: 499d05)
void Win32ServerControlDialog::OnSpeedDown() {
    this->controls_->SpeedDown();
}

// 49549b (client: 499d2f)
void Win32ServerControlDialog::OnSpeedUp() {
    this->controls_->SpeedUp();
}

// 4954ea (client: 499d59)
void Win32ServerControlDialog::OnKickPlayer() {
    int32_t selected_index = (this->owner_ui_ != nullptr) ? this->owner_ui_->GetSelectedPlayerIndex() : -1;
    this->controls_->KickPlayerByIndex(selected_index);
}

// 4956d5 (client: 499ec7)
void Win32ServerControlDialog::OnClose() {
    this->shown_ = false;
    this->controls_->SetDefaultShutdownDelay(this->ReadShutdownDelayMinutes());
    this->DestroyWindow();
}

// 495774 (client: none)
void Win32ServerControlDialog::OnDisconnectHat() {
    this->controls_->DisconnectHat();
    this->UpdateControlStates();
}

// 4957ad (client: none)
void Win32ServerControlDialog::OnShutdownNow() {
    this->controls_->ShutdownNow();
    this->UpdateControlStates();
}

// 4957e2 (client: none)
void Win32ServerControlDialog::OnStartShutdownTimer() {
    this->controls_->StartShutdownTimer(this->ReadShutdownDelayMinutes());
    this->UpdateControlStates();
}

// 49583e (client: none)
void Win32ServerControlDialog::OnCancelShutdownTimer() {
    this->controls_->CancelShutdownTimer();
    this->UpdateControlStates();
}

// 49585b (client: none)
void Win32ServerControlDialog::UpdateControlStates() {
    if (this->hwnd_ == nullptr || !this->shown_) {
        return;
    }

    auto enable_item = [this](int32_t id, bool en) {
        ::EnableWindow(::GetDlgItem(this->hwnd_, id), en ? TRUE : FALSE);
    };

    bool has_selected_player = (this->owner_ui_ != nullptr && this->owner_ui_->GetSelectedPlayerIndex() >= 0);
    ServerControlState state = this->controls_->GetControlState(has_selected_player);

    if (!state.server_active) {
        enable_item(kDlgItemShutdownNow, false);
        enable_item(kDlgItemShutdownIn, false);
        enable_item(kDlgItemShutdownDelay, false);
        enable_item(kDlgItemShutdownCancel, false);
        enable_item(kDlgItemSpeedDown, false);
        enable_item(kDlgItemSpeedUp, false);
        enable_item(kDlgItemKickPlayer, false);
        enable_item(kDlgItemDisconnectHat, false);
        return;
    }

    enable_item(kDlgItemDisconnectHat, state.can_disconnect_hat);
    enable_item(kDlgItemKickPlayer, state.can_kick_player);
    enable_item(kDlgItemSpeedDown, state.can_change_speed);
    enable_item(kDlgItemSpeedUp, state.can_change_speed);
    enable_item(kDlgItemShutdownNow, state.can_shutdown_now);
    enable_item(kDlgItemShutdownDelay, state.can_edit_shutdown_delay);
    enable_item(kDlgItemShutdownCancel, state.can_cancel_shutdown);

    int32_t minutes = this->ReadShutdownDelayMinutes();
    enable_item(kDlgItemShutdownIn, state.CanStartShutdownTimer(minutes));

    ::SetDlgItemTextA(this->hwnd_, kDlgItemShutdownCountdown, state.shutdown_countdown_text.c_str());
}

// ============================================================================
// Win32ServerUI
// ============================================================================

Win32ServerUI::Win32ServerUI(ServerControls& controls)
    : controls_(&controls), control_dlg_(&controls, this) {
}

Win32ServerUI::~Win32ServerUI() {
    this->Destroy();
}

// 494f0b (client: 499a66)
LRESULT CALLBACK Win32ServerUI::CommandEditSubclassProc(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) {
    if (msg == WM_NCDESTROY) {
        ::RemoveWindowSubclass(hwnd, &Win32ServerUI::CommandEditSubclassProc, uIdSubclass);
        return ::DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    LRESULT res = ::DefSubclassProc(hwnd, msg, wParam, lParam);

    if (msg == WM_KEYDOWN && wParam == VK_RETURN) {
        char raw[1024] = {};
        ::GetWindowTextA(hwnd, raw, sizeof(raw) - 1);

        char buf[1024] = {};
        Cp1251ToCp866(raw, buf);

        Win32ServerUI* self = reinterpret_cast<Win32ServerUI*>(dwRefData);
        if (self != nullptr && self->controls_ != nullptr) {
            self->controls_->ExecuteConsoleInput(buf);
        }

        ::SendMessageA(hwnd, EM_SETSEL, 0, -1);
    }

    return res;
}

bool Win32ServerUI::Create(MainWindow* owner, int32_t width, int32_t height) {
    this->owner_ = owner;
    this->cursor_sizewe_ = ::LoadCursorA(nullptr, IDC_SIZEWE);
    this->cursor_sizens_ = ::LoadCursorA(nullptr, IDC_SIZENS);
    this->cursor_sizenwse_ = ::LoadCursorA(nullptr, IDC_SIZENWSE);
    this->cursor_sizenesw_ = ::LoadCursorA(nullptr, IDC_SIZENESW);
    this->cursor_arrow_ = ::LoadCursorA(nullptr, IDC_ARROW);

    HINSTANCE hinst = ::GetModuleHandleA(nullptr);
    static const char* kMainWndClass = "Allods2MainWnd";
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Win32ServerUI::StaticWndProc;
    wc.hInstance = hinst;
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.hIcon = ::LoadIconA(hinst, MAKEINTRESOURCEA(kIconServerMain));
    wc.lpszClassName = kMainWndClass;
    ::RegisterClassExA(&wc);

    RECT work_area{};
    if (::SystemParametersInfoA(SPI_GETWORKAREA, 0, &work_area, 0) != 0) {
        int32_t max_h = work_area.bottom - work_area.top;
        if (max_h > kMinServerWindowHeight && height > max_h) {
            height = max_h;
        }
    }

    ::InitCommonControls();
    HMENU hmenu = ::LoadMenuA(hinst, MAKEINTRESOURCEA(kMenuServerMain));
    HWND hwnd = ::CreateWindowExA(
        0,
        kMainWndClass,
        "",
        WS_TILEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        width,
        height,
        nullptr,
        hmenu,
        hinst,
        this);
    if (hwnd == nullptr) {
        return false;
    }

#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    if (HMENU menu = ::GetMenu(this->hwnd_)) {
        ::AppendMenuA(menu, MF_STRING | MF_GRAYED | MF_DISABLED, 0, g_BuildVersion);
        ::DrawMenuBar(this->hwnd_);
    }
#endif

    ::SetWindowPos(this->hwnd_, nullptr, 0, 0, width, height, SWP_NOREPOSITION | SWP_NOMOVE);
    this->LayoutControls();
    return true;
}

void Win32ServerUI::Destroy() {
    this->control_dlg_.Close();
    if (this->hwnd_ != nullptr) {
        HWND hwnd = this->hwnd_;
        ::DestroyWindow(hwnd);
        this->hwnd_ = nullptr;
    }
    this->status_bar_hwnd_ = nullptr;
    this->log_list_box_hwnd_ = nullptr;
    this->chat_list_box_hwnd_ = nullptr;
    this->log_tab_generic_hwnd_ = nullptr;
    this->log_tab_chat_hwnd_ = nullptr;
    this->players_list_box_hwnd_ = nullptr;
    this->server_info_label_hwnd_ = nullptr;
    this->map_status_label_hwnd_ = nullptr;
    this->command_edit_hwnd_ = nullptr;
}

void Win32ServerUI::Show(int32_t cmd_show) {
    if (this->hwnd_ != nullptr) {
        ::ShowWindow(this->hwnd_, cmd_show);
    }
}

void Win32ServerUI::Update() {
    if (this->hwnd_ != nullptr) {
        ::UpdateWindow(this->hwnd_);
    }
}

bool Win32ServerUI::IsWindowMinimized() const {
    return this->hwnd_ != nullptr && ::IsIconic(this->hwnd_) != 0;
}

bool Win32ServerUI::GetClientSize(int32_t* out_width, int32_t* out_height) const {
    if (this->hwnd_ == nullptr) {
        return false;
    }
    RECT rc{};
    if (::GetClientRect(this->hwnd_, &rc) == 0) {
        return false;
    }
    if (out_width != nullptr) {
        *out_width = rc.right - rc.left;
    }
    if (out_height != nullptr) {
        *out_height = rc.bottom - rc.top;
    }
    return true;
}

void* Win32ServerUI::GetNativeHandle() const {
    return this->hwnd_;
}

void Win32ServerUI::SetTitle(const char* text) {
    if (this->hwnd_ != nullptr && text != nullptr) {
        ::SetWindowTextA(this->hwnd_, text);
    }
}

void Win32ServerUI::PostLogLine(const char* line_cp866, ServerLogCategory category) {
    if (this->hwnd_ == nullptr || line_cp866 == nullptr) {
        return;
    }
    size_t len = std::strlen(line_cp866) + 1;
    char* copy = static_cast<char*>(std::malloc(len));
    if (copy == nullptr) {
        return;
    }
    std::memcpy(copy, line_cp866, len);
    if (::PostMessageA(this->hwnd_, kMsgPostLogLine, reinterpret_cast<WPARAM>(copy), static_cast<LPARAM>(category)) == 0) {
        std::free(copy);
    }
}

void Win32ServerUI::OnShutdownComplete() {
    if (this->hwnd_ != nullptr) {
        ::PostMessageA(this->hwnd_, WM_CLOSE, 0, 0);
    }
}

// 484022 (client: 487cbe)
void Win32ServerUI::CreateChildControls() {
    HINSTANCE hinst = ::GetModuleHandleA(nullptr);
    this->status_bar_hwnd_ = ::CreateWindowExA(
        0, STATUSCLASSNAMEA, nullptr, 0x50008200, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdStatusBar)), hinst, nullptr);
    this->log_list_box_hwnd_ = ::CreateWindowExA(
        WS_EX_CLIENTEDGE, "LISTBOX", "", 0x50600040, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdLogListBox)), hinst, nullptr);
    this->chat_list_box_hwnd_ = ::CreateWindowExA(
        WS_EX_CLIENTEDGE, "LISTBOX", "", 0x50600040 & ~WS_VISIBLE, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdChatListBox)), hinst, nullptr);
    this->log_tab_generic_hwnd_ = ::CreateWindowExA(
        0, "BUTTON", "Generic log",
        WS_CHILD | WS_VISIBLE | WS_GROUP | WS_TABSTOP | BS_AUTORADIOBUTTON | BS_PUSHLIKE,
        0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdLogTabGeneric)), hinst, nullptr);
    this->log_tab_chat_hwnd_ = ::CreateWindowExA(
        0, "BUTTON", "Player chat",
        WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | BS_PUSHLIKE,
        0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdLogTabChat)), hinst, nullptr);
    HGDIOBJ ui_font = ::GetStockObject(DEFAULT_GUI_FONT);
    if (ui_font != nullptr) {
        if (this->log_tab_generic_hwnd_ != nullptr) {
            ::SendMessageA(this->log_tab_generic_hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font), FALSE);
        }
        if (this->log_tab_chat_hwnd_ != nullptr) {
            ::SendMessageA(this->log_tab_chat_hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font), FALSE);
        }
    }
    this->SetLogCategory(this->active_log_category_);
    this->server_info_label_hwnd_ = ::CreateWindowExA(
        0, "STATIC", "", 0x5040000c, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdServerInfo)), hinst, nullptr);
    this->map_status_label_hwnd_ = ::CreateWindowExA(
        0, "STATIC", "Map not loaded", 0x50400000, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdMapStatus)), hinst, nullptr);
    this->command_edit_hwnd_ = ::CreateWindowExA(
        WS_EX_CLIENTEDGE, "EDIT", "", 0x50400480, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdCommandEdit)), hinst, nullptr);
    if (this->command_edit_hwnd_ != nullptr) {
        ::SetWindowSubclass(
            this->command_edit_hwnd_,
            &Win32ServerUI::CommandEditSubclassProc,
            1,
            reinterpret_cast<DWORD_PTR>(this));
    }
    this->players_list_box_hwnd_ = ::CreateWindowExA(
        WS_EX_CLIENTEDGE, "LISTBOX", "", 0x50700040, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdPlayersListBox)), hinst, nullptr);
}

// 484127 (client: 487dc3)
void Win32ServerUI::LayoutControls() {
    if (this->hwnd_ == nullptr) {
        return;
    }

    RECT r{};
    ::GetClientRect(this->hwnd_, &r);
    ::SetWindowPos(this->map_status_label_hwnd_, nullptr, 0, 0, r.right, 40, SWP_NOREPOSITION);
    ::SetWindowPos(this->players_list_box_hwnd_, nullptr, 0, 40, 200, 240, SWP_NOREPOSITION);

    RECT rl2{};
    ::GetClientRect(this->players_list_box_hwnd_, &rl2);
    rl2.bottom += 6;

    ::SetWindowPos(this->server_info_label_hwnd_, nullptr, 200, 40, r.right - 200, rl2.bottom, SWP_NOREPOSITION);

    int32_t toggle_top = rl2.bottom + 40;
    ::SetWindowPos(this->log_tab_generic_hwnd_, nullptr, 0, toggle_top, kLogToggleButtonWidth, kLogToggleBarHeight, SWP_NOREPOSITION);
    ::SetWindowPos(this->log_tab_chat_hwnd_, nullptr, kLogToggleButtonWidth, toggle_top, kLogToggleButtonWidth, kLogToggleBarHeight, SWP_NOREPOSITION);

    int32_t log_top = toggle_top + kLogToggleBarHeight;
    int32_t log_avail_h = (std::max)(24, static_cast<int32_t>(r.bottom) - log_top - 40);
    ::SetWindowPos(this->log_list_box_hwnd_, nullptr, 0, log_top, r.right, log_avail_h, SWP_NOREPOSITION);
    ::SetWindowPos(this->chat_list_box_hwnd_, nullptr, 0, log_top, r.right, log_avail_h, SWP_NOREPOSITION);

    RECT rl1{};
    ::GetClientRect(this->log_list_box_hwnd_, &rl1);
    rl1.bottom += 6;

    int32_t cmd_top = log_top + rl1.bottom;
    int32_t cmd_h = (std::max)(20, static_cast<int32_t>(r.bottom) - cmd_top - 20);
    ::SetWindowPos(this->command_edit_hwnd_, nullptr, 0, cmd_top, r.right, cmd_h, SWP_NOREPOSITION);
}

// 495ab2 (client: none)
void Win32ServerUI::HandleSizing(uint32_t side, LPRECT rect) {
    switch (side) {
    case 1:
    case 2:
        ::SetCursor(this->cursor_sizewe_);
        break;
    case 3:
    case 6:
        ::SetCursor(this->cursor_sizens_);
        break;
    case 4:
    case 8:
        ::SetCursor(this->cursor_sizenwse_);
        break;
    case 5:
    case 7:
        ::SetCursor(this->cursor_sizenesw_);
        break;
    default:
        break;
    }

    if (rect->right - rect->left < kMinServerWindowWidth) {
        rect->right = rect->left + kMinServerWindowWidth;
    }
    if (rect->bottom - rect->top < kMinServerWindowHeight) {
        rect->bottom = rect->top + kMinServerWindowHeight;
    }
}

// 495b9c / 495c6e (client: none)
void Win32ServerUI::HandleNcCursor(uint32_t hit_test) {
    switch (hit_test) {
    case 4:
    case 0xd:
    case 0x11:
        ::SetCursor(this->cursor_sizenwse_);
        break;
    case 10:
    case 0xb:
        ::SetCursor(this->cursor_sizewe_);
        break;
    case 0xc:
    case 0xf:
        ::SetCursor(this->cursor_sizens_);
        break;
    case 0xe:
    case 0x10:
        ::SetCursor(this->cursor_sizenesw_);
        break;
    default:
        ::SetCursor(this->cursor_arrow_);
        break;
    }
}

void Win32ServerUI::RefreshStatus(const ServerStatusSnapshot& status) {
    if (this->hwnd_ == nullptr || !status.has_world) {
        return;
    }
    std::string text = ConvertCp866ToCp1251(status.formatted_text.c_str());
    ::SetDlgItemTextA(this->hwnd_, kCtrlIdMapStatus, text.c_str());
}

void Win32ServerUI::RefreshPlayers(const std::vector<ServerPlayerEntry>& players) {
    if (this->players_list_box_hwnd_ == nullptr) {
        return;
    }

    int32_t sel = static_cast<int32_t>(::SendMessageA(this->players_list_box_hwnd_, LB_GETCURSEL, 0, 0));
    char sel_buf[256] = {};
    if (sel >= 0) {
        ::SendMessageA(this->players_list_box_hwnd_, LB_GETTEXT, sel, reinterpret_cast<LPARAM>(sel_buf));
    }

    ::SendMessageA(this->players_list_box_hwnd_, LB_RESETCONTENT, 0, 0);

    for (const ServerPlayerEntry& entry : players) {
        std::string text = ConvertCp866ToCp1251(entry.display_name.c_str());
        ::SendMessageA(this->players_list_box_hwnd_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    }

    // Unconditional (484534): with nothing selected before the refill, the empty string selects the first entry.
    ::SendMessageA(this->players_list_box_hwnd_, LB_SELECTSTRING, 0, reinterpret_cast<LPARAM>(sel_buf));
}

void Win32ServerUI::RefreshSelectedPlayerDetails(const ServerPlayerDetails& details) {
    if (this->hwnd_ == nullptr) {
        return;
    }
    if (!details.valid) {
        ::SetDlgItemTextA(this->hwnd_, kCtrlIdServerInfo, "");
        return;
    }
    std::string text = ConvertCp866ToCp1251(details.formatted_text.c_str());
    ::SetDlgItemTextA(this->hwnd_, kCtrlIdServerInfo, text.c_str());
}

void Win32ServerUI::AppendLogLine(const char* line_cp866, ServerLogCategory category) {
    HWND target_hwnd = (category == ServerLogCategory::kChat)
        ? this->chat_list_box_hwnd_
        : this->log_list_box_hwnd_;
    if (target_hwnd == nullptr || line_cp866 == nullptr) {
        return;
    }
    std::string text = ConvertCp866ToCp1251(line_cp866);
    LRESULT idx = ::SendMessageA(target_hwnd, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    ::SendMessageA(target_hwnd, LB_SETCURSEL, static_cast<WPARAM>(idx), 0);
}

void Win32ServerUI::SetLogCategory(ServerLogCategory category) {
    this->active_log_category_ = category;
    const bool show_chat = (category == ServerLogCategory::kChat);

    if (this->log_list_box_hwnd_ != nullptr) {
        ::ShowWindow(this->log_list_box_hwnd_, show_chat ? SW_HIDE : SW_SHOW);
    }
    if (this->chat_list_box_hwnd_ != nullptr) {
        ::ShowWindow(this->chat_list_box_hwnd_, show_chat ? SW_SHOW : SW_HIDE);
    }
    if (this->log_tab_generic_hwnd_ != nullptr) {
        ::SendMessageA(this->log_tab_generic_hwnd_, BM_SETCHECK, show_chat ? BST_UNCHECKED : BST_CHECKED, 0);
    }
    if (this->log_tab_chat_hwnd_ != nullptr) {
        ::SendMessageA(this->log_tab_chat_hwnd_, BM_SETCHECK, show_chat ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

ServerLogCategory Win32ServerUI::GetLogCategory() const {
    return this->active_log_category_;
}

int32_t Win32ServerUI::GetSelectedPlayerIndex() const {
    if (this->players_list_box_hwnd_ == nullptr) {
        return -1;
    }
    LRESULT sel = ::SendMessageA(this->players_list_box_hwnd_, LB_GETCURSEL, 0, 0);
    return (sel != LB_ERR) ? static_cast<int32_t>(sel) : -1;
}

void Win32ServerUI::ShowControlsDialog() {
    this->control_dlg_.Show(nullptr);
}

void Win32ServerUI::CloseControlsDialog() {
    this->control_dlg_.Close();
}

void Win32ServerUI::RefreshControlStates() {
    if (this->control_dlg_.IsShown()) {
        this->control_dlg_.UpdateControlStates();
    }
}

void Win32ServerUI::WakeEventLoop() {
    if (this->hwnd_ != nullptr) {
        ::PostMessageA(this->hwnd_, WM_NULL, 0, 0);
    }
}

bool Win32ServerUI::HasPendingEvent() const {
    MSG peek_msg{};
    return ::PeekMessageA(&peek_msg, nullptr, 0, 0, PM_NOREMOVE) != 0;
}

bool Win32ServerUI::NextEventIsMouseMove() const {
    MSG next_msg{};
    if (::PeekMessageA(&next_msg, nullptr, 0, 0, PM_NOREMOVE) != 0) {
        return next_msg.message == WM_MOUSEMOVE || next_msg.message == WM_NCMOUSEMOVE;
    }
    return false;
}

PumpEventResult Win32ServerUI::PumpOneEvent(uint32_t* out_message, bool wait, bool dispatch_interrupt, bool* out_interrupted) {
    MSG msg{};
    if (wait) {
        int32_t ret = ::GetMessageA(&msg, nullptr, 0, 0);
        if (ret <= 0) {
            if (ret == 0) {
                PostAppQuit(static_cast<int32_t>(msg.wParam));
            }
            if (out_message != nullptr) {
                *out_message = WM_QUIT;
            }
            return PumpEventResult::kQuit;
        }
    } else {
        if (::PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE) == 0) {
            return PumpEventResult::kNone;
        }
        if (msg.message == WM_QUIT) {
            PostAppQuit(static_cast<int32_t>(msg.wParam));
            ::PostQuitMessage(static_cast<int>(msg.wParam));
            if (out_message != nullptr) {
                *out_message = WM_QUIT;
            }
            return PumpEventResult::kQuit;
        }
    }

    if (out_message != nullptr) {
        *out_message = msg.message;
    }

    const bool interrupted = IsWin32InterruptMessage(msg.message);
    if (out_interrupted != nullptr && interrupted) {
        *out_interrupted = true;
    }
    if (interrupted && !dispatch_interrupt && msg.message != WM_CLOSE) {
        return PumpEventResult::kDispatched;
    }

    HWND dlg_hwnd = this->control_dlg_.GetHwnd();
    if (dlg_hwnd != nullptr && ::IsDialogMessageA(dlg_hwnd, &msg)) {
        return PumpEventResult::kDispatched;
    }

    ::TranslateMessage(&msg);
    ::DispatchMessageA(&msg);
    return PumpEventResult::kDispatched;
}

LRESULT CALLBACK Win32ServerUI::StaticWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    Win32ServerUI* self = nullptr;
    if (message == WM_NCCREATE) {
        CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lParam);
        self = static_cast<Win32ServerUI*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        ::SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self->owner_ != nullptr) {
            self->owner_->m_hWnd = hwnd;
        }
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }

    self = reinterpret_cast<Win32ServerUI*>(::GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (self == nullptr) {
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }

    MainWindow* owner = self->owner_;

    switch (message) {
    case WM_CREATE:
        self->CreateChildControls();
        return 0;

    case WM_SIZE:
        if (self->status_bar_hwnd_ != nullptr) {
            ::SendMessageA(self->status_bar_hwnd_, WM_SIZE, 0, 0);
        }
        self->LayoutControls();
        return 0;

    case WM_SETCURSOR:
        ::SetCursor(self->cursor_arrow_);
        return 1;

    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (owner != nullptr) {
            owner->DispatchAppMessage(message, wParam, lParam);
        }
        return ::DefWindowProcA(hwnd, message, wParam, lParam);

    case WM_COMMAND:
        if (HIWORD(wParam) == 0) {
            switch (LOWORD(wParam)) {
            case kCmdShutdownNow:
#ifndef A2CLIENT
                self->controls_->ShutdownNow();
#else
                if (owner != nullptr) {
                    owner->PostMessageA(WM_CLOSE, 0, 0);
                }
#endif
                return 0;
            case kCmdShowOptions:
                self->ShowControlsDialog();
                return 0;
#ifndef A2CLIENT
            case kCmdDisconnectHat:
                self->controls_->DisconnectHat();
                return 0;
#endif
            case kCtrlIdLogTabGeneric:
                self->SetLogCategory(ServerLogCategory::kGeneric);
                return 0;
            case kCtrlIdLogTabChat:
                self->SetLogCategory(ServerLogCategory::kChat);
                return 0;
            default:
                break;
            }
        }
        return ::DefWindowProcA(hwnd, message, wParam, lParam);

#ifndef A2CLIENT
    case WM_SIZING:
        self->HandleSizing(static_cast<uint32_t>(wParam), reinterpret_cast<LPRECT>(lParam));
        return 1;

    case WM_NCMOUSEMOVE:
    case WM_NCLBUTTONDOWN:
        self->HandleNcCursor(static_cast<uint32_t>(wParam));
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
#endif

    case kMsgPostLogLine: {
        char* line = reinterpret_cast<char*>(wParam);
        if (line != nullptr) {
            self->AppendLogLine(line, static_cast<ServerLogCategory>(lParam));
            std::free(line);
        }
        return 0;
    }

    case WM_CLOSE:
        if (owner != nullptr) {
            // Note: DispatchAppMessage(WM_CLOSE) may synchronously delete owner (and thus self).
            owner->DispatchAppMessage(WM_CLOSE, 0, 0);
        }
        return 0;

    case WM_DESTROY:
        self->control_dlg_.Close();
        if (owner != nullptr) {
            owner->OnDestroy();
        }
        ::PostQuitMessage(0);
        return 0;

    case WM_NCDESTROY:
        self->hwnd_ = nullptr;
        self->status_bar_hwnd_ = nullptr;
        self->log_list_box_hwnd_ = nullptr;
        self->chat_list_box_hwnd_ = nullptr;
        self->log_tab_generic_hwnd_ = nullptr;
        self->log_tab_chat_hwnd_ = nullptr;
        self->players_list_box_hwnd_ = nullptr;
        self->server_info_label_hwnd_ = nullptr;
        self->map_status_label_hwnd_ = nullptr;
        self->command_edit_hwnd_ = nullptr;
        ::SetWindowLongPtrA(hwnd, GWLP_USERDATA, 0);
        if (owner != nullptr) {
            owner->m_hWnd = nullptr;
            g_MainWndHWND = nullptr;
            if (GameApp::theApp.main_window == owner) {
                GameApp::theApp.main_window = nullptr;
            }
            owner->pending_delete = true;
            if (owner->wndproc_depth == 0) {
                // Note: deleting owner destroys self; do not access self after this.
                delete owner;
            }
        }
        return 0;

    default:
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }
}

std::unique_ptr<IServerUI> CreateWin32ServerUI(ServerControls& controls) {
    return std::make_unique<Win32ServerUI>(controls);
}
