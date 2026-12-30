#include "server_ui_win32.h"

#include <algorithm>
#include <commctrl.h>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/charset.h"
#include "core/str_util.h"
#include "game_app.h"
#include "patch/crash_filter.h"
#ifdef A2CLIENT
#include "main_window.h"
#endif
#include "server_runner.h"

#ifndef A2CLIENT
#include "hat/hat_runner.h"
#include "patch/build_version.h"
#ifdef A2TANGAR_HAT
#include "patch/server_icon.h"
#endif
#endif

namespace {

// Custom Win32 messages for cross-thread log delivery & multi-tenant wakeups.
constexpr uint32_t kMsgPostLogLine = WM_APP + 1;
constexpr uint32_t kMsgTenantNotify = WM_APP + 2;
constexpr UINT_PTR kMultiTenantTimerId = 1;
constexpr uint32_t kMultiTenantTimerMs = 200;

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
constexpr int32_t kCtrlIdLogTabAll = 0x7de4;
constexpr int32_t kCtrlIdLogTabChat = 0x7de5;
constexpr int32_t kCtrlIdTenantTabBar = 0x7de6;
constexpr int32_t kCtrlIdNextMapButton = 0x7de7;
constexpr int32_t kCtrlIdServersLogListBox = 0x7de8;
constexpr int32_t kCtrlIdLogTabServers = 0x7de9;

constexpr int32_t kTenantTabBarHeight = 26;
constexpr int32_t kLogToggleBarHeight = 24;
constexpr int32_t kLogToggleButtonWidth = 110;
constexpr int32_t kNextMapButtonWidth = 110;
constexpr int32_t kMinServerWindowWidth = 560;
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
constexpr int32_t kDlgItemShutdownGroup = 1025;
constexpr int32_t kDlgItemShutdownMinutesLabel = 1026;
constexpr int32_t kDlgItemRestartWarning = 1027;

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
           message == WM_MBUTTONDOWN ||
           message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
}

} // namespace

// ============================================================================
// Win32ServerControlDialog
// ============================================================================

// 4951bd (client: 499ca2)
Win32ServerControlDialog::Win32ServerControlDialog(ServerControls* controls, Win32ServerUI* owner_ui)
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
    if (hwnd != nullptr) {
        RECT rc{};
        if (::GetWindowRect(hwnd, &rc) != 0) {
            int32_t w = rc.right - rc.left;
            int32_t h = rc.bottom - rc.top;
            if (w > 0) {
                this->natural_width_ = w;
            }
            if (h > 0) {
                this->natural_height_ = h;
            }
        }
    }
    return hwnd != nullptr;
}

bool Win32ServerControlDialog::CreateEmbedded(HWND parent_window, bool hide_shutdown) {
    if (this->hwnd_ != nullptr) {
        return true;
    }
    this->hide_shutdown_ = hide_shutdown;
    if (!this->Create(parent_window)) {
        return false;
    }
    if (this->hide_shutdown_) {
        HWND group_hwnd = ::GetDlgItem(this->hwnd_, kDlgItemShutdownGroup);
        HWND recon_hwnd = ::GetDlgItem(this->hwnd_, kDlgItemDisconnectHat);
        HWND warn_hwnd = ::GetDlgItem(this->hwnd_, kDlgItemRestartWarning);
        if (group_hwnd != nullptr && recon_hwnd != nullptr) {
            RECT group_rc{};
            RECT recon_rc{};
            ::GetWindowRect(group_hwnd, &group_rc);
            ::GetWindowRect(recon_hwnd, &recon_rc);
            ::MapWindowPoints(nullptr, this->hwnd_, reinterpret_cast<LPPOINT>(&group_rc), 2);
            ::MapWindowPoints(nullptr, this->hwnd_, reinterpret_cast<LPPOINT>(&recon_rc), 2);
            int32_t dy = group_rc.top - recon_rc.top;
            ::SetWindowPos(
                recon_hwnd,
                nullptr,
                recon_rc.left,
                group_rc.top,
                0,
                0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (warn_hwnd != nullptr) {
                RECT warn_rc{};
                ::GetWindowRect(warn_hwnd, &warn_rc);
                ::MapWindowPoints(nullptr, this->hwnd_, reinterpret_cast<LPPOINT>(&warn_rc), 2);
                ::SetWindowPos(
                    warn_hwnd,
                    nullptr,
                    warn_rc.left,
                    warn_rc.top + dy,
                    0,
                    0,
                    SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        const int32_t shutdown_ids[] = {
            kDlgItemShutdownGroup,
            kDlgItemShutdownNow,
            kDlgItemShutdownIn,
            kDlgItemShutdownDelay,
            kDlgItemShutdownMinutesLabel,
            kDlgItemShutdownCancel,
            kDlgItemShutdownCountdown,
        };
        for (int32_t id : shutdown_ids) {
            if (HWND item = ::GetDlgItem(this->hwnd_, id)) {
                ::ShowWindow(item, SW_HIDE);
            }
        }
    }
    this->shown_ = true;
    this->RefreshDefaultShutdownDelay();
    this->UpdateControlStates();
    return true;
}

void Win32ServerControlDialog::DestroyWindow() {
    if (this->hwnd_ != nullptr) {
        ::DestroyWindow(this->hwnd_);
        this->hwnd_ = nullptr;
    }
    this->shown_ = false;
    this->last_countdown_text_.clear();
}

void Win32ServerControlDialog::SetActiveWindow() {
    if (this->hwnd_ != nullptr) {
        ::SetFocus(this->hwnd_);
    }
}

void Win32ServerControlDialog::RefreshDefaultShutdownDelay() {
    if (this->hwnd_ == nullptr) {
        return;
    }
    int32_t default_delay = (this->owner_ui_ != nullptr)
        ? this->owner_ui_->QueryDefaultShutdownDelay()
        : (this->controls_ != nullptr ? this->controls_->GetDefaultShutdownDelay() : 1);
    std::string delay_str = StrFormat("%d", default_delay);
    this->updating_delay_text_ = true;
    ::SetDlgItemTextA(this->hwnd_, kDlgItemShutdownDelay, delay_str.c_str());
    this->updating_delay_text_ = false;
}

// 4950c0 (client: 499be9)
void Win32ServerControlDialog::Show(HWND parent_window) {
    if (!this->shown_ || this->hwnd_ == nullptr) {
        if (!this->CreateEmbedded(parent_window)) {
            return;
        }
    } else {
        ::ShowWindow(this->hwnd_, SW_SHOW);
        this->UpdateControlStates();
    }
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
            case kDlgItemRestartWarning:
                self->OnRestartWarning();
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
        } else if (HIWORD(wParam) == EN_CHANGE && LOWORD(wParam) == kDlgItemShutdownDelay) {
            self->OnShutdownDelayChanged();
            return TRUE;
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
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionSpeedDown();
    } else if (this->controls_ != nullptr) {
        this->controls_->SpeedDown();
    }
}

// 49549b (client: 499d2f)
void Win32ServerControlDialog::OnSpeedUp() {
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionSpeedUp();
    } else if (this->controls_ != nullptr) {
        this->controls_->SpeedUp();
    }
}

// 4954ea (client: 499d59)
void Win32ServerControlDialog::OnKickPlayer() {
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionKickSelectedPlayer();
    } else if (this->controls_ != nullptr) {
        this->controls_->KickPlayerByIndex(-1);
    }
}

// 4956d5 (client: 499ec7)
void Win32ServerControlDialog::OnClose() {
    this->shown_ = false;
    int32_t minutes = this->ReadShutdownDelayMinutes();
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionSetDefaultShutdownDelay(minutes);
    } else if (this->controls_ != nullptr) {
        this->controls_->SetDefaultShutdownDelay(minutes);
    }
    this->DestroyWindow();
}

// 495774 (client: none)
void Win32ServerControlDialog::OnDisconnectHat() {
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionDisconnectHat();
    } else if (this->controls_ != nullptr) {
        this->controls_->DisconnectHat();
    }
    this->UpdateControlStates();
}

void Win32ServerControlDialog::OnRestartWarning() {
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionSendRestartWarning();
    } else if (this->controls_ != nullptr) {
        this->controls_->SendRestartWarning();
    }
}

// 4957ad (client: none)
void Win32ServerControlDialog::OnShutdownNow() {
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionShutdownNow();
    } else if (this->controls_ != nullptr) {
        this->controls_->ShutdownNow();
    }
    this->UpdateControlStates();
}

// 4957e2 (client: none)
void Win32ServerControlDialog::OnStartShutdownTimer() {
    int32_t minutes = this->ReadShutdownDelayMinutes();
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionStartShutdownTimer(minutes);
    } else if (this->controls_ != nullptr) {
        this->controls_->StartShutdownTimer(minutes);
    }
    this->UpdateControlStates();
}

// 49583e (client: none)
void Win32ServerControlDialog::OnCancelShutdownTimer() {
    if (this->owner_ui_ != nullptr) {
        this->owner_ui_->ActionCancelShutdownTimer();
    } else if (this->controls_ != nullptr) {
        this->controls_->CancelShutdownTimer();
    }
    this->UpdateControlStates();
}

void Win32ServerControlDialog::OnShutdownDelayChanged() {
    if (this->updating_delay_text_) {
        return;
    }
    int32_t minutes = this->ReadShutdownDelayMinutes();
    if (ServerControls::IsValidShutdownDelay(minutes)) {
        if (this->owner_ui_ != nullptr) {
            this->owner_ui_->ActionSetDefaultShutdownDelay(minutes);
        } else if (this->controls_ != nullptr) {
            this->controls_->SetDefaultShutdownDelay(minutes);
        }
    }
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
    ServerControlState state = (this->owner_ui_ != nullptr)
        ? this->owner_ui_->QueryControlState(has_selected_player)
        : (this->controls_ != nullptr ? this->controls_->GetControlState(has_selected_player) : ServerControlState{});
    bool can_restart_warning = (this->owner_ui_ != nullptr)
        ? this->owner_ui_->QueryCanSendRestartWarning()
        : state.server_active;

    if (!state.server_active) {
        enable_item(kDlgItemShutdownNow, false);
        enable_item(kDlgItemShutdownIn, false);
        enable_item(kDlgItemShutdownDelay, false);
        enable_item(kDlgItemShutdownCancel, false);
        enable_item(kDlgItemSpeedDown, false);
        enable_item(kDlgItemSpeedUp, false);
        enable_item(kDlgItemKickPlayer, false);
        enable_item(kDlgItemDisconnectHat, false);
        enable_item(kDlgItemRestartWarning, can_restart_warning);
        if (!this->last_countdown_text_.empty()) {
            this->last_countdown_text_.clear();
            ::SetDlgItemTextA(this->hwnd_, kDlgItemShutdownCountdown, "");
        }
        return;
    }

    enable_item(kDlgItemDisconnectHat, state.can_disconnect_hat);
    enable_item(kDlgItemRestartWarning, can_restart_warning);
    enable_item(kDlgItemKickPlayer, state.can_kick_player);
    enable_item(kDlgItemSpeedDown, state.can_change_speed);
    enable_item(kDlgItemSpeedUp, state.can_change_speed);
    enable_item(kDlgItemShutdownNow, state.can_shutdown_now);
    enable_item(kDlgItemShutdownDelay, state.can_edit_shutdown_delay);
    enable_item(kDlgItemShutdownCancel, state.can_cancel_shutdown);

    int32_t minutes = this->ReadShutdownDelayMinutes();
    enable_item(kDlgItemShutdownIn, state.CanStartShutdownTimer(minutes));

    if (state.shutdown_countdown_text != this->last_countdown_text_) {
        this->last_countdown_text_ = state.shutdown_countdown_text;
        ::SetDlgItemTextA(this->hwnd_, kDlgItemShutdownCountdown, this->last_countdown_text_.c_str());
    }
}

// ============================================================================
// Win32ServerUI
// ============================================================================

Win32ServerUI::Win32ServerUI(ServerControls& controls)
    : controls_(&controls), control_dlg_(&controls, this) {
}

Win32ServerUI::Win32ServerUI(MultiTenantHost& multi_host, HatRunner* hat_runner)
    : multi_host_(&multi_host), hat_runner_(hat_runner), control_dlg_(nullptr, this) {
}

Win32ServerUI::~Win32ServerUI() {
    this->Destroy();
}

bool Win32ServerUI::IsHatTabSelected() const {
    return this->hat_runner_ != nullptr && this->active_tenant_index_ == 0;
}

size_t Win32ServerUI::TotalTabCount() const {
    size_t count = (this->multi_host_ != nullptr) ? this->multi_host_->TenantCount() : 0;
    if (this->hat_runner_ != nullptr) {
        count += 1;
    }
    return count;
}

ServerRunner* Win32ServerUI::ActiveTenant() const {
    if (this->multi_host_ == nullptr || this->IsHatTabSelected()) {
        return nullptr;
    }
    size_t tenant_idx = (this->hat_runner_ != nullptr)
        ? (this->active_tenant_index_ - 1)
        : this->active_tenant_index_;
    return this->multi_host_->GetTenant(tenant_idx);
}

void Win32ServerUI::ActionSpeedDown() {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([](ServerControls& c) { c.SpeedDown(); });
    } else if (this->controls_ != nullptr) {
        this->controls_->SpeedDown();
    }
}

void Win32ServerUI::ActionSpeedUp() {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([](ServerControls& c) { c.SpeedUp(); });
    } else if (this->controls_ != nullptr) {
        this->controls_->SpeedUp();
    }
}

void Win32ServerUI::ActionKickSelectedPlayer() {
    int32_t sel = this->GetSelectedPlayerIndex();
    if (sel < 0) {
        return;
    }
    if (ServerRunner* tenant = this->ActiveTenant()) {
        if (static_cast<size_t>(sel) < this->cached_players_.size()) {
            uint16_t pid = this->cached_players_[static_cast<size_t>(sel)].player_id;
            tenant->PostCommand([pid](ServerControls& c) { c.KickPlayerById(pid); });
        }
    } else if (this->controls_ != nullptr) {
        this->controls_->KickPlayerByIndex(sel);
    }
}

void Win32ServerUI::ActionDisconnectHat() {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([](ServerControls& c) { c.DisconnectHat(); });
    } else if (this->controls_ != nullptr) {
        this->controls_->DisconnectHat();
    }
}

void Win32ServerUI::ActionSendRestartWarning() {
    this->ActionExecuteConsoleInput(ServerControls::kRestartWarningMessageCp866);
}

void Win32ServerUI::ActionNextMap() {
    if (this->IsHatTabSelected() && this->multi_host_ != nullptr) {
        const size_t tenant_count = this->multi_host_->TenantCount();
        for (size_t i = 0; i < tenant_count; ++i) {
            ServerRunner* tenant = this->multi_host_->GetTenant(i);
            if (tenant != nullptr) {
                tenant->PostCommand([](ServerControls& c) { c.NextMap(); });
            }
        }
    } else if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([](ServerControls& c) { c.NextMap(); });
    } else if (this->controls_ != nullptr) {
        this->controls_->NextMap();
    }
}

void Win32ServerUI::ActionShutdownNow() {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([](ServerControls& c) { c.ShutdownNow(); });
    } else if (this->controls_ != nullptr) {
        this->controls_->ShutdownNow();
    }
}

void Win32ServerUI::ActionStartShutdownTimer(int32_t minutes) {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([minutes](ServerControls& c) { c.StartShutdownTimer(minutes); });
    } else if (this->controls_ != nullptr) {
        this->controls_->StartShutdownTimer(minutes);
    }
}

void Win32ServerUI::ActionCancelShutdownTimer() {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([](ServerControls& c) { c.CancelShutdownTimer(); });
    } else if (this->controls_ != nullptr) {
        this->controls_->CancelShutdownTimer();
    }
}

void Win32ServerUI::ActionSetDefaultShutdownDelay(int32_t minutes) {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        tenant->PostCommand([minutes](ServerControls& c) { c.SetDefaultShutdownDelay(minutes); });
    } else if (this->controls_ != nullptr) {
        this->controls_->SetDefaultShutdownDelay(minutes);
    }
}

void Win32ServerUI::ActionExecuteConsoleInput(const char* text_cp866) {
    if (text_cp866 == nullptr) {
        return;
    }
    if (this->IsHatTabSelected() && this->multi_host_ != nullptr) {
        std::string copy(text_cp866);
        const size_t tenant_count = this->multi_host_->TenantCount();
        for (size_t i = 0; i < tenant_count; ++i) {
            ServerRunner* tenant = this->multi_host_->GetTenant(i);
            if (tenant != nullptr) {
                tenant->PostCommand([copy](ServerControls& c) { c.ExecuteConsoleInput(copy.c_str()); });
            }
        }
    } else if (ServerRunner* tenant = this->ActiveTenant()) {
        std::string copy(text_cp866);
        tenant->PostCommand([copy](ServerControls& c) { c.ExecuteConsoleInput(copy.c_str()); });
    } else if (this->controls_ != nullptr) {
        this->controls_->ExecuteConsoleInput(text_cp866);
    }
}

ServerControlState Win32ServerUI::QueryControlState(bool has_selected_player) const {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        ServerControlState state = tenant->GetSnapshot().control_state;
        state.can_kick_player = has_selected_player;
        return state;
    }
    if (this->controls_ != nullptr) {
        return this->controls_->GetControlState(has_selected_player);
    }
    return ServerControlState{};
}

bool Win32ServerUI::QueryCanSendRestartWarning() const {
    if (this->closing_multi_tenant_) {
        return false;
    }
    if (this->IsHatTabSelected()) {
        return this->multi_host_ != nullptr && this->multi_host_->TenantCount() > 0;
    }
    if (ServerRunner* tenant = this->ActiveTenant()) {
        return tenant->GetSnapshot().control_state.server_active;
    }
    if (this->controls_ != nullptr) {
        return this->controls_->GetControlState(false).server_active;
    }
    return false;
}

int32_t Win32ServerUI::QueryDefaultShutdownDelay() const {
    if (ServerRunner* tenant = this->ActiveTenant()) {
        return tenant->GetSnapshot().default_shutdown_delay;
    }
    if (this->controls_ != nullptr) {
        return this->controls_->GetDefaultShutdownDelay();
    }
    return 1;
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
        if (self != nullptr) {
            self->ActionExecuteConsoleInput(buf);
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
    HMENU hmenu = nullptr;
#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    hmenu = ::CreateMenu();
    if (hmenu != nullptr) {
        ::AppendMenuA(hmenu, MF_STRING | MF_GRAYED | MF_DISABLED, 0, g_BuildVersion);
    }
#endif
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
        if (hmenu != nullptr) {
            ::DestroyMenu(hmenu);
        }
        return false;
    }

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
    this->tenant_tab_hwnd_ = nullptr;
    this->status_bar_hwnd_ = nullptr;
    this->log_list_box_hwnd_ = nullptr;
    this->servers_log_list_box_hwnd_ = nullptr;
    this->chat_list_box_hwnd_ = nullptr;
    this->log_tab_all_hwnd_ = nullptr;
    this->log_tab_servers_hwnd_ = nullptr;
    this->log_tab_chat_hwnd_ = nullptr;
    this->next_map_button_hwnd_ = nullptr;
    this->players_list_box_hwnd_ = nullptr;
    this->server_info_label_hwnd_ = nullptr;
    this->map_status_label_hwnd_ = nullptr;
    this->command_edit_hwnd_ = nullptr;
    this->cached_tab_labels_.clear();
    this->cached_tab_has_players_.clear();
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
    HGDIOBJ ui_font = ::GetStockObject(DEFAULT_GUI_FONT);

    if (this->multi_host_ != nullptr && (this->TotalTabCount() > 1 || this->hat_runner_ != nullptr)) {
        this->tenant_tab_hwnd_ = ::CreateWindowExA(
            0, WC_TABCONTROLA, "",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_TABS | TCS_OWNERDRAWFIXED,
            0, 0, 0, 0,
            this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdTenantTabBar)), hinst, nullptr);
        if (this->tenant_tab_hwnd_ != nullptr) {
            if (ui_font != nullptr) {
                ::SendMessageA(this->tenant_tab_hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font), FALSE);
            }
            this->UpdateMultiTenantTabLabels();
        }
    }

    this->status_bar_hwnd_ = ::CreateWindowExA(
        0, STATUSCLASSNAMEA, nullptr, 0x50008200, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdStatusBar)), hinst, nullptr);
    this->log_list_box_hwnd_ = ::CreateWindowExA(
        WS_EX_CLIENTEDGE, "LISTBOX", "", 0x50600040 & ~WS_VISIBLE, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdLogListBox)), hinst, nullptr);
    this->servers_log_list_box_hwnd_ = ::CreateWindowExA(
        WS_EX_CLIENTEDGE, "LISTBOX", "", 0x50600040 & ~WS_VISIBLE, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdServersLogListBox)), hinst, nullptr);
    this->chat_list_box_hwnd_ = ::CreateWindowExA(
        WS_EX_CLIENTEDGE, "LISTBOX", "", 0x50600040, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdChatListBox)), hinst, nullptr);
    this->log_tab_all_hwnd_ = ::CreateWindowExA(
        0, "BUTTON", this->IsHatTabSelected() ? "Hat log" : "All messages",
        WS_CHILD | WS_VISIBLE | WS_GROUP | WS_TABSTOP | BS_RADIOBUTTON | BS_PUSHLIKE,
        0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdLogTabAll)), hinst, nullptr);
    this->log_tab_servers_hwnd_ = ::CreateWindowExA(
        0, "BUTTON", "Servers log",
        WS_CHILD | (this->IsHatTabSelected() ? WS_VISIBLE : 0) | BS_RADIOBUTTON | BS_PUSHLIKE,
        0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdLogTabServers)), hinst, nullptr);
    this->log_tab_chat_hwnd_ = ::CreateWindowExA(
        0, "BUTTON", "Player chat",
        WS_CHILD | WS_VISIBLE | BS_RADIOBUTTON | BS_PUSHLIKE,
        0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdLogTabChat)), hinst, nullptr);
    this->next_map_button_hwnd_ = ::CreateWindowExA(
        0, "BUTTON", "Next map",
        WS_CHILD | WS_VISIBLE | WS_GROUP | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdNextMapButton)), hinst, nullptr);
    if (ui_font != nullptr) {
        if (this->log_tab_all_hwnd_ != nullptr) {
            ::SendMessageA(this->log_tab_all_hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font), FALSE);
        }
        if (this->log_tab_servers_hwnd_ != nullptr) {
            ::SendMessageA(this->log_tab_servers_hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font), FALSE);
        }
        if (this->log_tab_chat_hwnd_ != nullptr) {
            ::SendMessageA(this->log_tab_chat_hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font), FALSE);
        }
        if (this->next_map_button_hwnd_ != nullptr) {
            ::SendMessageA(this->next_map_button_hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font), FALSE);
        }
    }
    this->SetLogView(this->active_log_view_);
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
        WS_EX_CLIENTEDGE, "LISTBOX", "", 0x50700040 | LBS_NOTIFY, 0, 0, 0, 0,
        this->hwnd_, reinterpret_cast<HMENU>(static_cast<uintptr_t>(kCtrlIdPlayersListBox)), hinst, nullptr);
    this->control_dlg_.CreateEmbedded(this->hwnd_, this->hat_runner_ != nullptr);
}

void Win32ServerUI::UpdateMultiTenantTabLabels() {
    if (this->tenant_tab_hwnd_ == nullptr || this->multi_host_ == nullptr) {
        return;
    }

    int32_t existing = static_cast<int32_t>(::SendMessageA(this->tenant_tab_hwnd_, TCM_GETITEMCOUNT, 0, 0));
    std::vector<std::string> labels;
    std::vector<bool> has_players;
    if (this->hat_runner_ != nullptr) {
        labels.push_back("HAT");
        has_players.push_back(false);
    }
    const size_t tenant_count = this->multi_host_->TenantCount();
    for (size_t i = 0; i < tenant_count; ++i) {
        ServerRunner* runner = this->multi_host_->GetTenant(i);
        uint32_t sid = 0;
        size_t player_count = 0;
        if (runner != nullptr) {
            TenantUiSnapshot snap = runner->GetSnapshot();
            sid = snap.server_id;
            player_count = snap.players.size();
        }
        labels.push_back((sid != 0)
            ? StrFormat("s%u [%zu]", sid, player_count)
            : StrFormat("s#%zu [%zu]", i + 1, player_count));
        has_players.push_back(player_count > 0);
    }

    if (static_cast<size_t>(existing) == labels.size() &&
        labels == this->cached_tab_labels_ &&
        has_players == this->cached_tab_has_players_) {
        return;
    }

    std::vector<std::string> prev_labels = std::move(this->cached_tab_labels_);
    std::vector<bool> prev_has_players = std::move(this->cached_tab_has_players_);
    this->cached_tab_labels_ = std::move(labels);
    this->cached_tab_has_players_ = std::move(has_players);

    bool highlight_changed = false;
    for (size_t i = 0; i < this->cached_tab_labels_.size(); ++i) {
        const bool is_existing = (static_cast<int32_t>(i) < existing);
        const bool label_same = is_existing && i < prev_labels.size() && this->cached_tab_labels_[i] == prev_labels[i];
        const bool highlight_same = is_existing && i < prev_has_players.size() && this->cached_tab_has_players_[i] == prev_has_players[i];
        if (!highlight_same) {
            highlight_changed = true;
        }
        if (label_same) {
            continue;
        }
        TCITEMA item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<char*>(this->cached_tab_labels_[i].c_str());
        if (is_existing) {
            ::SendMessageA(this->tenant_tab_hwnd_, TCM_SETITEMA, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
        } else {
            ::SendMessageA(this->tenant_tab_hwnd_, TCM_INSERTITEMA, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
        }
    }
    if (existing == 0 && !this->cached_tab_labels_.empty()) {
        ::SendMessageA(this->tenant_tab_hwnd_, TCM_SETCURSEL, static_cast<WPARAM>(this->active_tenant_index_), 0);
    }
    if (highlight_changed) {
        ::InvalidateRect(this->tenant_tab_hwnd_, nullptr, FALSE);
    }
}

void Win32ServerUI::DrawTenantTabItem(const DRAWITEMSTRUCT* dis) const {
    if (dis == nullptr || dis->hDC == nullptr) {
        return;
    }

    const size_t idx = static_cast<size_t>(dis->itemID);
    const bool is_selected = (dis->itemState & ODS_SELECTED) != 0;
    const bool has_players = (idx < this->cached_tab_has_players_.size()) && this->cached_tab_has_players_[idx];

    COLORREF bg_color = 0;
    COLORREF text_color = 0;
    if (has_players) {
        bg_color = is_selected ? RGB(168, 232, 168) : RGB(210, 242, 210);
        text_color = is_selected ? RGB(10, 50, 10) : RGB(15, 65, 15);
    } else {
        bg_color = is_selected ? ::GetSysColor(COLOR_WINDOW) : ::GetSysColor(COLOR_BTNFACE);
        text_color = is_selected ? ::GetSysColor(COLOR_WINDOWTEXT) : ::GetSysColor(COLOR_BTNTEXT);
    }

    RECT rc = dis->rcItem;
    COLORREF prev_bk_color = ::SetBkColor(dis->hDC, bg_color);
    ::ExtTextOutA(dis->hDC, 0, 0, ETO_OPAQUE, &rc, nullptr, 0, nullptr);
    ::SetBkColor(dis->hDC, prev_bk_color);

    if (idx < this->cached_tab_labels_.size()) {
        int32_t prev_bk_mode = ::SetBkMode(dis->hDC, TRANSPARENT);
        COLORREF prev_text_color = ::SetTextColor(dis->hDC, text_color);
        ::DrawTextA(
            dis->hDC,
            this->cached_tab_labels_[idx].c_str(),
            -1,
            &rc,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        ::SetTextColor(dis->hDC, prev_text_color);
        ::SetBkMode(dis->hDC, prev_bk_mode);
    }
}

// 484127 (client: 487dc3)
void Win32ServerUI::LayoutControls() {
    if (this->hwnd_ == nullptr) {
        return;
    }

    RECT r{};
    ::GetClientRect(this->hwnd_, &r);

    int32_t top_offset = 0;
    if (this->tenant_tab_hwnd_ != nullptr) {
        ::SetWindowPos(this->tenant_tab_hwnd_, nullptr, 0, 0, r.right, kTenantTabBarHeight, SWP_NOZORDER | SWP_NOREPOSITION);
        top_offset = kTenantTabBarHeight;
    }

    int32_t mid_h = (std::max)(240, this->control_dlg_.GetNaturalHeight());
    ::SetWindowPos(this->map_status_label_hwnd_, nullptr, 0, top_offset, r.right, 40, SWP_NOZORDER | SWP_NOREPOSITION);
    ::SetWindowPos(this->players_list_box_hwnd_, nullptr, 0, top_offset + 40, 200, mid_h, SWP_NOZORDER | SWP_NOREPOSITION);

    RECT rl2{};
    ::GetClientRect(this->players_list_box_hwnd_, &rl2);
    rl2.bottom += 6;

    HWND ctrl_hwnd = this->control_dlg_.GetHwnd();
    int32_t ctrl_w = (ctrl_hwnd != nullptr) ? this->control_dlg_.GetNaturalWidth() : 0;
    int32_t info_w = (std::max)(80, static_cast<int32_t>(r.right) - 200 - ctrl_w);
    ::SetWindowPos(this->server_info_label_hwnd_, nullptr, 200, top_offset + 40, info_w, rl2.bottom, SWP_NOZORDER | SWP_NOREPOSITION);
    if (ctrl_hwnd != nullptr) {
        ::SetWindowPos(ctrl_hwnd, nullptr, 200 + info_w, top_offset + 40, ctrl_w, rl2.bottom, SWP_NOZORDER | SWP_NOREPOSITION);
    }

    int32_t toggle_top = top_offset + rl2.bottom + 40;
    const bool show_servers_tab = this->IsHatTabSelected() && this->log_tab_servers_hwnd_ != nullptr;
    ::SetWindowPos(this->log_tab_all_hwnd_, nullptr, 0, toggle_top, kLogToggleButtonWidth, kLogToggleBarHeight, SWP_NOZORDER | SWP_NOREPOSITION);
    int32_t next_x = kLogToggleButtonWidth;
    if (show_servers_tab) {
        ::SetWindowPos(this->log_tab_servers_hwnd_, nullptr, next_x, toggle_top, kLogToggleButtonWidth, kLogToggleBarHeight, SWP_NOZORDER | SWP_NOREPOSITION);
        next_x += kLogToggleButtonWidth;
    }
    ::SetWindowPos(this->log_tab_chat_hwnd_, nullptr, next_x, toggle_top, kLogToggleButtonWidth, kLogToggleBarHeight, SWP_NOZORDER | SWP_NOREPOSITION);
    next_x += kLogToggleButtonWidth;
    if (this->next_map_button_hwnd_ != nullptr) {
        int32_t next_map_x = (std::max)(next_x + 8, static_cast<int32_t>(r.right) - kNextMapButtonWidth);
        ::SetWindowPos(this->next_map_button_hwnd_, nullptr, next_map_x, toggle_top, kNextMapButtonWidth, kLogToggleBarHeight, SWP_NOZORDER | SWP_NOREPOSITION);
    }

    int32_t log_top = toggle_top + kLogToggleBarHeight;
    int32_t log_avail_h = (std::max)(24, static_cast<int32_t>(r.bottom) - log_top - 40);
    ::SetWindowPos(this->log_list_box_hwnd_, nullptr, 0, log_top, r.right, log_avail_h, SWP_NOZORDER | SWP_NOREPOSITION);
    if (this->servers_log_list_box_hwnd_ != nullptr) {
        ::SetWindowPos(this->servers_log_list_box_hwnd_, nullptr, 0, log_top, r.right, log_avail_h, SWP_NOZORDER | SWP_NOREPOSITION);
    }
    ::SetWindowPos(this->chat_list_box_hwnd_, nullptr, 0, log_top, r.right, log_avail_h, SWP_NOZORDER | SWP_NOREPOSITION);

    RECT rl1{};
    ::GetClientRect(this->log_list_box_hwnd_, &rl1);
    rl1.bottom += 6;

    int32_t cmd_top = log_top + rl1.bottom;
    int32_t cmd_h = (std::max)(20, static_cast<int32_t>(r.bottom) - cmd_top - 20);
    ::SetWindowPos(this->command_edit_hwnd_, nullptr, 0, cmd_top, r.right, cmd_h, SWP_NOZORDER | SWP_NOREPOSITION);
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

    int32_t min_height = kMinServerWindowHeight +
        (this->tenant_tab_hwnd_ != nullptr ? kTenantTabBarHeight : 0);
    if (rect->right - rect->left < kMinServerWindowWidth) {
        rect->right = rect->left + kMinServerWindowWidth;
    }
    if (rect->bottom - rect->top < min_height) {
        rect->bottom = rect->top + min_height;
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

namespace {

constexpr LRESULT kMaxUiLogLines = 2000;
constexpr LRESULT kMaxMergedUiLogLines = 10000;

void AppendBoundedListBoxLine(HWND list_hwnd, const char* text, LRESULT max_lines = kMaxUiLogLines) {
    LRESULT idx = ::SendMessageA(list_hwnd, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
    if (idx != LB_ERR && idx != LB_ERRSPACE) {
        LRESULT count = ::SendMessageA(list_hwnd, LB_GETCOUNT, 0, 0);
        while (count > max_lines) {
            ::SendMessageA(list_hwnd, LB_DELETESTRING, 0, 0);
            --count;
            if (idx > 0) {
                --idx;
            }
        }
        ::SendMessageA(list_hwnd, LB_SETCURSEL, static_cast<WPARAM>(idx), 0);
    }
}

} // namespace

void Win32ServerUI::AppendLogLine(const char* line_cp866, ServerLogCategory category) {
    if (line_cp866 == nullptr) {
        return;
    }
    std::string text = ConvertCp866ToCp1251(line_cp866);
    if (this->log_list_box_hwnd_ != nullptr) {
        AppendBoundedListBoxLine(this->log_list_box_hwnd_, text.c_str(), kMaxUiLogLines);
    }
    if (category == ServerLogCategory::kChat && this->chat_list_box_hwnd_ != nullptr) {
        AppendBoundedListBoxLine(this->chat_list_box_hwnd_, text.c_str(), kMaxUiLogLines);
    }
}

void Win32ServerUI::SetLogView(LogView view) {
    if (!this->IsHatTabSelected() && view == LogView::kServers) {
        view = LogView::kAll;
    }
    this->active_log_view_ = view;

    const bool show_all = (view == LogView::kAll);
    const bool show_servers = (view == LogView::kServers);
    const bool show_chat = (view == LogView::kChat);

    if (this->log_list_box_hwnd_ != nullptr) {
        ::ShowWindow(this->log_list_box_hwnd_, show_all ? SW_SHOW : SW_HIDE);
    }
    if (this->servers_log_list_box_hwnd_ != nullptr) {
        ::ShowWindow(this->servers_log_list_box_hwnd_, show_servers ? SW_SHOW : SW_HIDE);
    }
    if (this->chat_list_box_hwnd_ != nullptr) {
        ::ShowWindow(this->chat_list_box_hwnd_, show_chat ? SW_SHOW : SW_HIDE);
    }
    if (this->log_tab_all_hwnd_ != nullptr) {
        ::SendMessageA(this->log_tab_all_hwnd_, BM_SETCHECK, show_all ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (this->log_tab_servers_hwnd_ != nullptr) {
        ::SendMessageA(this->log_tab_servers_hwnd_, BM_SETCHECK, show_servers ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (this->log_tab_chat_hwnd_ != nullptr) {
        ::SendMessageA(this->log_tab_chat_hwnd_, BM_SETCHECK, show_chat ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

void Win32ServerUI::SetLogCategory(ServerLogCategory category) {
    this->SetLogView((category == ServerLogCategory::kChat) ? LogView::kChat : LogView::kAll);
}

ServerLogCategory Win32ServerUI::GetLogCategory() const {
    return (this->active_log_view_ == LogView::kChat) ? ServerLogCategory::kChat : ServerLogCategory::kAll;
}

int32_t Win32ServerUI::GetSelectedPlayerIndex() const {
    if (this->players_list_box_hwnd_ == nullptr) {
        return -1;
    }
    LRESULT sel = ::SendMessageA(this->players_list_box_hwnd_, LB_GETCURSEL, 0, 0);
    return (sel != LB_ERR) ? static_cast<int32_t>(sel) : -1;
}

void Win32ServerUI::ShowControlsDialog() {
    this->control_dlg_.Show(this->hwnd_);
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
#ifdef A2CLIENT
            if (ret == 0) {
                PostAppQuit(static_cast<int32_t>(msg.wParam));
            }
#endif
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
#ifdef A2CLIENT
            PostAppQuit(static_cast<int32_t>(msg.wParam));
#endif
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
    if (dlg_hwnd != nullptr && (msg.hwnd == dlg_hwnd || ::IsChild(dlg_hwnd, msg.hwnd)) && ::IsDialogMessageA(dlg_hwnd, &msg)) {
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
#ifdef A2CLIENT
        if (self->owner_ != nullptr) {
            self->owner_->m_hWnd = hwnd;
        }
#endif
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }

    self = reinterpret_cast<Win32ServerUI*>(::GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (self == nullptr) {
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }

#ifdef A2CLIENT
    MainWindow* owner = self->owner_;
#endif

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
#ifdef A2CLIENT
        if (owner != nullptr) {
            owner->DispatchAppMessage(message, wParam, lParam);
        }
#endif
        return ::DefWindowProcA(hwnd, message, wParam, lParam);

    case WM_COMMAND:
        if (HIWORD(wParam) == 0) {
            switch (LOWORD(wParam)) {
            case kCmdShutdownNow:
#ifndef A2CLIENT
                self->ActionShutdownNow();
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
                self->ActionDisconnectHat();
                return 0;
#endif
            case kCtrlIdLogTabAll:
                self->SetLogView(LogView::kAll);
                return 0;
            case kCtrlIdLogTabServers:
                self->SetLogView(LogView::kServers);
                return 0;
            case kCtrlIdLogTabChat:
                self->SetLogView(LogView::kChat);
                return 0;
            case kCtrlIdNextMapButton:
                self->ActionNextMap();
                return 0;
            default:
                break;
            }
        } else if (LOWORD(wParam) == kCtrlIdPlayersListBox && HIWORD(wParam) == LBN_SELCHANGE) {
            if (self->multi_host_ != nullptr) {
                if (self->IsHatTabSelected()) {
                    self->RefreshHatServerDetailsFromCache();
                } else {
                    self->RefreshSelectedPlayerDetailsFromCache();
                }
                self->RefreshControlStates();
            }
            return 0;
        }
        return ::DefWindowProcA(hwnd, message, wParam, lParam);

    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        if (dis != nullptr && dis->CtlType == ODT_TAB && static_cast<int32_t>(dis->CtlID) == kCtrlIdTenantTabBar) {
            self->DrawTenantTabItem(dis);
            return TRUE;
        }
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }

    case WM_NOTIFY: {
        NMHDR* hdr = reinterpret_cast<NMHDR*>(lParam);
        if (hdr != nullptr && self->tenant_tab_hwnd_ != nullptr &&
            hdr->hwndFrom == self->tenant_tab_hwnd_ && hdr->code == TCN_SELCHANGE) {
            int32_t sel = static_cast<int32_t>(::SendMessageA(self->tenant_tab_hwnd_, TCM_GETCURSEL, 0, 0));
            if (sel >= 0) {
                self->SelectTenant(static_cast<size_t>(sel));
            }
            return 0;
        }
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }

    case WM_TIMER:
        if (wParam == kMultiTenantTimerId && self->multi_host_ != nullptr) {
            self->RefreshActiveTenant();
            if ((self->closing_multi_tenant_ || self->multi_host_->IsStopRequested()) &&
                !self->multi_host_->AnyRunning()) {
                ::DestroyWindow(hwnd);
            }
            return 0;
        }
        return ::DefWindowProcA(hwnd, message, wParam, lParam);

    case kMsgTenantNotify:
        self->notify_pending_.store(false);
        if (self->multi_host_ != nullptr) {
            self->DrainActiveTenantLogs();
            if (ServerRunner* tenant = self->ActiveTenant()) {
                TenantUiSnapshot snap = tenant->GetSnapshot();
                if (!self->closing_multi_tenant_ && !snap.title.empty() && snap.title != self->last_window_title_) {
                    self->last_window_title_ = snap.title;
                    self->SetTitle(snap.title.c_str());
                }
            }
        }
        return 0;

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

    case WM_QUERYENDSESSION:
        tangar_crash::LogHostEvent("Win32 WM_QUERYENDSESSION received (lParam=0x%Ix)", static_cast<size_t>(lParam));
        return TRUE;

    case WM_ENDSESSION:
        tangar_crash::LogHostEvent("Win32 WM_ENDSESSION received (ending=%Iu, lParam=0x%Ix)",
                                   static_cast<size_t>(wParam), static_cast<size_t>(lParam));
        if (wParam != 0 && self->multi_host_ != nullptr) {
            self->closing_multi_tenant_ = true;
            self->multi_host_->RequestStopAll("Win32 WM_ENDSESSION");
        }
        return 0;

    case WM_CLOSE:
        tangar_crash::LogHostEvent("Win32 WM_CLOSE received (multi_tenant=%d, closing=%d)",
                                   self->multi_host_ != nullptr ? 1 : 0,
                                   self->closing_multi_tenant_ ? 1 : 0);
#ifdef A2CLIENT
        if (owner != nullptr) {
            // Note: DispatchAppMessage(WM_CLOSE) may synchronously delete owner (and thus self).
            owner->DispatchAppMessage(WM_CLOSE, 0, 0);
        } else
#endif
        if (self->multi_host_ != nullptr) {
            if (!self->closing_multi_tenant_) {
                self->closing_multi_tenant_ = true;
                self->SetTitle(self->TotalTabCount() > 1 ? "Shutting down servers..." : "Shutting down server...");
                self->multi_host_->RequestStopAll("Win32 WM_CLOSE");
                if (!self->multi_host_->AnyRunning()) {
                    ::DestroyWindow(hwnd);
                }
            } else {
                ::DestroyWindow(hwnd);
            }
        } else {
            ::DestroyWindow(hwnd);
        }
        return 0;

    case WM_DESTROY:
        tangar_crash::LogHostEvent("Win32 WM_DESTROY received");
        if (self->multi_host_ != nullptr) {
            ::KillTimer(hwnd, kMultiTenantTimerId);
        }
        self->control_dlg_.Close();
#ifdef A2CLIENT
        if (owner != nullptr) {
            owner->OnDestroy();
        }
#endif
        ::PostQuitMessage(0);
        return 0;

    case WM_NCDESTROY:
        self->hwnd_ = nullptr;
        self->tenant_tab_hwnd_ = nullptr;
        self->status_bar_hwnd_ = nullptr;
        self->log_list_box_hwnd_ = nullptr;
        self->servers_log_list_box_hwnd_ = nullptr;
        self->chat_list_box_hwnd_ = nullptr;
        self->log_tab_all_hwnd_ = nullptr;
        self->log_tab_servers_hwnd_ = nullptr;
        self->log_tab_chat_hwnd_ = nullptr;
        self->next_map_button_hwnd_ = nullptr;
        self->players_list_box_hwnd_ = nullptr;
        self->server_info_label_hwnd_ = nullptr;
        self->map_status_label_hwnd_ = nullptr;
        self->command_edit_hwnd_ = nullptr;
        self->cached_tab_labels_.clear();
        self->cached_tab_has_players_.clear();
        ::SetWindowLongPtrA(hwnd, GWLP_USERDATA, 0);
#ifdef A2CLIENT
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
#endif
        return 0;

    default:
        return ::DefWindowProcA(hwnd, message, wParam, lParam);
    }
}

void Win32ServerUI::SelectTenant(size_t index) {
    if (this->multi_host_ == nullptr || index >= this->TotalTabCount()) {
        return;
    }

    this->active_tenant_index_ = index;
    this->last_log_seq_ = 0;
    this->last_servers_log_seq_ = 0;
    this->last_chat_log_seq_ = 0;
    this->last_window_title_.clear();
    this->last_status_text_.clear();
    this->last_player_details_text_.clear();
    this->players_list_dirty_ = true;

    const bool is_hat = this->IsHatTabSelected();
    if (this->tenant_tab_hwnd_ != nullptr) {
        ::SendMessageA(this->tenant_tab_hwnd_, TCM_SETCURSEL, static_cast<WPARAM>(index), 0);
    }
    if (this->log_list_box_hwnd_ != nullptr) {
        ::SendMessageA(this->log_list_box_hwnd_, LB_RESETCONTENT, 0, 0);
    }
    if (this->servers_log_list_box_hwnd_ != nullptr) {
        ::SendMessageA(this->servers_log_list_box_hwnd_, LB_RESETCONTENT, 0, 0);
    }
    if (this->chat_list_box_hwnd_ != nullptr) {
        ::SendMessageA(this->chat_list_box_hwnd_, LB_RESETCONTENT, 0, 0);
    }
    if (this->log_tab_all_hwnd_ != nullptr) {
        ::SetWindowTextA(this->log_tab_all_hwnd_, is_hat ? "Hat log" : "All messages");
    }
    if (this->log_tab_servers_hwnd_ != nullptr) {
        ::ShowWindow(this->log_tab_servers_hwnd_, is_hat ? SW_SHOW : SW_HIDE);
    }
    this->SetLogView(this->active_log_view_);
    this->LayoutControls();
    if (this->players_list_box_hwnd_ != nullptr) {
        ::SendMessageA(this->players_list_box_hwnd_, LB_RESETCONTENT, 0, 0);
    }
    if (this->command_edit_hwnd_ != nullptr) {
        ::EnableWindow(this->command_edit_hwnd_, (!is_hat || this->multi_host_->TenantCount() > 0) ? TRUE : FALSE);
    }
    if (this->next_map_button_hwnd_ != nullptr) {
        ::SetWindowTextA(this->next_map_button_hwnd_, is_hat ? "Next map (all)" : "Next map");
        ::EnableWindow(this->next_map_button_hwnd_, (!is_hat || this->multi_host_->TenantCount() > 0) ? TRUE : FALSE);
    }
    if (this->control_dlg_.IsShown()) {
        this->control_dlg_.RefreshDefaultShutdownDelay();
    }

    this->DrainActiveTenantLogs();
    this->RefreshActiveTenant();
}

void Win32ServerUI::DrainHatLogs() {
#ifndef A2CLIENT
    if (this->hat_runner_ != nullptr && this->log_list_box_hwnd_ != nullptr) {
        std::vector<HatLogEntry> entries = this->hat_runner_->GetLogsSince(this->last_log_seq_);
        for (const HatLogEntry& entry : entries) {
            AppendBoundedListBoxLine(this->log_list_box_hwnd_, entry.text.c_str(), kMaxUiLogLines);
            if (entry.seq > this->last_log_seq_) {
                this->last_log_seq_ = entry.seq;
            }
        }
    }
    if (this->multi_host_ != nullptr && this->servers_log_list_box_hwnd_ != nullptr) {
        std::vector<MergedTenantLogEntry> server_entries = this->multi_host_->GetMergedServerLogsSince(this->last_servers_log_seq_);
        for (const MergedTenantLogEntry& entry : server_entries) {
            std::string prefixed = StrFormat("<s%u> %s", entry.server_id, entry.text.c_str());
            std::string text = ConvertCp866ToCp1251(prefixed.c_str());
            AppendBoundedListBoxLine(this->servers_log_list_box_hwnd_, text.c_str(), kMaxMergedUiLogLines);
            if (entry.seq > this->last_servers_log_seq_) {
                this->last_servers_log_seq_ = entry.seq;
            }
        }
    }
    if (this->multi_host_ != nullptr && this->chat_list_box_hwnd_ != nullptr) {
        std::vector<MergedTenantLogEntry> chat_entries = this->multi_host_->GetMergedChatLogsSince(this->last_chat_log_seq_);
        for (const MergedTenantLogEntry& entry : chat_entries) {
            std::string prefixed = StrFormat("<s%u> %s", entry.server_id, entry.text.c_str());
            std::string text = ConvertCp866ToCp1251(prefixed.c_str());
            AppendBoundedListBoxLine(this->chat_list_box_hwnd_, text.c_str(), kMaxMergedUiLogLines);
            if (entry.seq > this->last_chat_log_seq_) {
                this->last_chat_log_seq_ = entry.seq;
            }
        }
    }
#endif
}

void Win32ServerUI::DrainActiveTenantLogs() {
    if (this->IsHatTabSelected()) {
        this->DrainHatLogs();
        return;
    }
    ServerRunner* tenant = this->ActiveTenant();
    if (tenant == nullptr) {
        return;
    }

    if (this->log_list_box_hwnd_ != nullptr) {
        std::vector<TenantLogEntry> entries = tenant->GetLogsSince(this->last_log_seq_);
        for (const TenantLogEntry& entry : entries) {
            std::string text = ConvertCp866ToCp1251(entry.text.c_str());
            AppendBoundedListBoxLine(this->log_list_box_hwnd_, text.c_str(), kMaxUiLogLines);
            if (entry.seq > this->last_log_seq_) {
                this->last_log_seq_ = entry.seq;
            }
        }
    }
    if (this->chat_list_box_hwnd_ != nullptr) {
        std::vector<TenantLogEntry> chat_entries = tenant->GetChatLogsSince(this->last_chat_log_seq_);
        for (const TenantLogEntry& entry : chat_entries) {
            std::string text = ConvertCp866ToCp1251(entry.text.c_str());
            AppendBoundedListBoxLine(this->chat_list_box_hwnd_, text.c_str(), kMaxUiLogLines);
            if (entry.seq > this->last_chat_log_seq_) {
                this->last_chat_log_seq_ = entry.seq;
            }
        }
    }
}

void Win32ServerUI::RefreshHatServerDetailsFromCache() {
    if (this->hwnd_ == nullptr) {
        return;
    }
    int32_t sel = this->GetSelectedPlayerIndex();
    std::string next_text;
    if (sel >= 0 && static_cast<size_t>(sel) < this->cached_hat_server_details_.size()) {
        next_text = this->cached_hat_server_details_[static_cast<size_t>(sel)];
    }
    if (this->players_list_dirty_ || next_text != this->last_player_details_text_) {
        this->last_player_details_text_ = next_text;
        ::SetDlgItemTextA(this->hwnd_, kCtrlIdServerInfo, next_text.c_str());
    }
}

void Win32ServerUI::RefreshHatTab() {
#ifndef A2CLIENT
    if (this->hat_runner_ == nullptr || this->hwnd_ == nullptr) {
        return;
    }

    this->DrainHatLogs();

    HatUiSnapshot snap = this->hat_runner_->GetSnapshot();
    if (!this->closing_multi_tenant_) {
        std::string title = StrFormat(
            "Allods2 Hat - %s:%u (srv :%u) [%s]",
            snap.listen_address.c_str(), snap.client_port, snap.server_port, snap.db_type.c_str());
        if (title != this->last_window_title_) {
            this->last_window_title_ = title;
            this->SetTitle(title.c_str());
        }
    }

#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    server_icon::Apply(this->hwnd_, 0);
#endif

    uint32_t online_servers = 0;
    std::vector<std::string> next_labels;
    std::vector<std::string> next_details;
    next_labels.reserve(snap.servers.size());
    next_details.reserve(snap.servers.size());

    for (const HatServerSummary& srv : snap.servers) {
        if (srv.active) {
            ++online_servers;
        }
        const char* state_tag = srv.active ? "ON" : (srv.connected ? "INIT" : "OFF");
        next_labels.push_back(StrFormat("[%s] s%u (%u) %s", state_tag, srv.server_id, srv.player_count, srv.name.c_str()));

        std::string det = StrFormat(
            "Server ID: %u\r\nName: %s\r\nAddress: %s\r\nStatus: %s",
            srv.server_id, srv.name.c_str(), srv.address.c_str(),
            srv.active ? "Online" : (srv.connected ? "Connected" : "Offline"));
        if (srv.active) {
            det += StrFormat("\r\nMap: %s\r\nPlayers (%u):", srv.map_name.c_str(), srv.player_count);
            for (const std::string& p : srv.player_names) {
                det += "\r\n  " + p;
            }
        }
        next_details.push_back(std::move(det));
    }

    std::string next_status = StrFormat(
        "HAT %s:%u (servers :%u) | DB: %s | Servers: %u/%zu online | Players: %u",
        snap.listen_address.c_str(), snap.client_port, snap.server_port,
        snap.db_type.c_str(), online_servers, snap.servers.size(), snap.total_players);
    if (this->players_list_dirty_ || next_status != this->last_status_text_) {
        this->last_status_text_ = next_status;
        ::SetDlgItemTextA(this->hwnd_, kCtrlIdMapStatus, next_status.c_str());
    }

    bool list_changed = this->players_list_dirty_ || (next_labels != this->cached_hat_server_labels_);
    this->cached_hat_server_labels_ = std::move(next_labels);
    this->cached_hat_server_details_ = std::move(next_details);
    if (list_changed && this->players_list_box_hwnd_ != nullptr) {
        int32_t prev_sel = this->GetSelectedPlayerIndex();
        ::SendMessageA(this->players_list_box_hwnd_, LB_RESETCONTENT, 0, 0);
        for (const std::string& lbl : this->cached_hat_server_labels_) {
            ::SendMessageA(this->players_list_box_hwnd_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
        }
        if (!this->cached_hat_server_labels_.empty()) {
            int32_t target = (prev_sel >= 0 && static_cast<size_t>(prev_sel) < this->cached_hat_server_labels_.size())
                ? prev_sel
                : 0;
            ::SendMessageA(this->players_list_box_hwnd_, LB_SETCURSEL, static_cast<WPARAM>(target), 0);
        }
    }
    this->RefreshHatServerDetailsFromCache();
    this->players_list_dirty_ = false;
    this->RefreshControlStates();
#endif
}

void Win32ServerUI::RefreshSelectedPlayerDetailsFromCache() {
    int32_t sel = this->GetSelectedPlayerIndex();
    ServerPlayerDetails details{};
    if (sel >= 0 && static_cast<size_t>(sel) < this->cached_players_.size()) {
        uint16_t pid = this->cached_players_[static_cast<size_t>(sel)].player_id;
        auto it = this->cached_player_details_.find(pid);
        if (it != this->cached_player_details_.end()) {
            details = it->second;
        }
    }
    const std::string& next_text = details.valid ? details.formatted_text : std::string();
    if (this->players_list_dirty_ || next_text != this->last_player_details_text_) {
        this->last_player_details_text_ = next_text;
        this->RefreshSelectedPlayerDetails(details);
    }
}

void Win32ServerUI::RefreshActiveTenant() {
    this->UpdateMultiTenantTabLabels();
    if (this->IsHatTabSelected()) {
        this->RefreshHatTab();
        return;
    }
    ServerRunner* tenant = this->ActiveTenant();
    if (tenant == nullptr || this->hwnd_ == nullptr) {
        return;
    }

    this->DrainActiveTenantLogs();

    TenantUiSnapshot snap = tenant->GetSnapshot();
    if (!this->closing_multi_tenant_) {
        std::string title = !snap.title.empty()
            ? snap.title
            : StrFormat("Server ID %u (map not loaded)", snap.server_id);
        if (title != this->last_window_title_) {
            this->last_window_title_ = title;
            this->SetTitle(title.c_str());
        }
    }

#if !defined(A2CLIENT) && defined(A2TANGAR_HAT)
    if (snap.server_id != 0) {
        server_icon::Apply(this->hwnd_, snap.server_id);
    }
#endif

    std::string next_status = snap.status.has_world ? snap.status.formatted_text : "Map not loaded";
    if (this->players_list_dirty_ || next_status != this->last_status_text_) {
        this->last_status_text_ = next_status;
        if (snap.status.has_world) {
            this->RefreshStatus(snap.status);
        } else {
            ::SetDlgItemTextA(this->hwnd_, kCtrlIdMapStatus, "Map not loaded");
        }
    }

    bool players_changed = this->players_list_dirty_ || (snap.players.size() != this->cached_players_.size());
    if (!players_changed) {
        for (size_t i = 0; i < snap.players.size(); ++i) {
            if (snap.players[i].player_id != this->cached_players_[i].player_id ||
                snap.players[i].display_name != this->cached_players_[i].display_name) {
                players_changed = true;
                break;
            }
        }
    }

    this->cached_players_ = snap.players;
    this->cached_player_details_ = snap.player_details;
    if (players_changed) {
        this->RefreshPlayers(this->cached_players_);
    }
    this->RefreshSelectedPlayerDetailsFromCache();
    this->players_list_dirty_ = false;
    this->RefreshControlStates();
}

void Win32ServerUI::SignalTenantUpdate() {
    if (this->hwnd_ == nullptr) {
        return;
    }
    bool expected = false;
    if (this->notify_pending_.compare_exchange_strong(expected, true)) {
        ::PostMessageA(this->hwnd_, kMsgTenantNotify, 0, 0);
    }
}

int32_t Win32ServerUI::RunMultiTenantMessageLoop() {
    if (this->hwnd_ == nullptr) {
        return 1;
    }

    ::SetTimer(this->hwnd_, kMultiTenantTimerId, kMultiTenantTimerMs, nullptr);

    MSG msg{};
    BOOL ret = 0;
    while ((ret = ::GetMessageA(&msg, nullptr, 0, 0)) > 0) {
        HWND dlg_hwnd = this->control_dlg_.GetHwnd();
        if (dlg_hwnd != nullptr && (msg.hwnd == dlg_hwnd || ::IsChild(dlg_hwnd, msg.hwnd)) && ::IsDialogMessageA(dlg_hwnd, &msg)) {
            continue;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessageA(&msg);
    }

    tangar_crash::LogHostEvent("Win32 RunMultiTenantMessageLoop exited (GetMessageA=%d, wParam=%Iu, err=%lu)",
                               static_cast<int>(ret),
                               static_cast<size_t>(msg.wParam),
                               ret == -1 ? static_cast<unsigned long>(::GetLastError()) : 0ul);
    return static_cast<int32_t>(msg.wParam);
}

int32_t RunMultiTenantWin32Window(MultiTenantHost& host, int32_t cmd_show, HatRunner* hat_runner) {
    constexpr int32_t kDefaultMultiTenantWidth = 740;
    constexpr int32_t kDefaultMultiTenantHeight = 786;

    Win32ServerUI ui(host, hat_runner);
    if (!ui.Create(nullptr, kDefaultMultiTenantWidth, kDefaultMultiTenantHeight)) {
        tangar_crash::LogHostEvent("Win32ServerUI::Create failed");
        return 1;
    }

    host.SetNotifyCallbackAll([&ui]() {
        ui.SignalTenantUpdate();
    });
#ifndef A2CLIENT
    if (hat_runner != nullptr) {
        hat_runner->SetNotifyCallback([&ui]() {
            ui.SignalTenantUpdate();
        });
    }
#endif

    ui.SelectTenant(0);
    ui.Show(cmd_show);
    ui.Update();

    ui.RunMultiTenantMessageLoop();

    host.SetNotifyCallbackAll(nullptr);
#ifndef A2CLIENT
    if (hat_runner != nullptr) {
        hat_runner->SetNotifyCallback(nullptr);
    }
#endif
    host.RequestStopAll("Win32 message loop exited");
    return host.WaitAll();
}

std::unique_ptr<IServerUI> CreateWin32ServerUI(ServerControls& controls) {
    return std::make_unique<Win32ServerUI>(controls);
}
