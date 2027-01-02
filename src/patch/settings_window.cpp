#include "settings_window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../cli.h"
#include "../core/fs_util.h"
#include "../game_app.h"
#include "../gfx.h"
#include "../gfx_render_pipeline.h"
#include "../main_window.h"
#include "../sdl_platform.h"
#include "../sound.h"
#include "../txtfile.h"
#include "../vis_playing_area.h"
#include "client_config.h"
#include "locale.h"

namespace {

enum SettingsMsg : uint32_t {
    MSG_TAB_BASE         = 0x520, // one per SettingsTab: 0x520..0x525
    MSG_CYCLE_RESOLUTION = 0x526,
    MSG_CYCLE_PRESENTER  = 0x527,
    MSG_CYCLE_MAX_FPS    = 0x528,
    MSG_CYCLE_LANGUAGE   = 0x529,
    MSG_CYCLE_A1_BASE    = 0x52A, // 9 buttons: 0x52A..0x532
    MSG_RESTART_NOW      = 0x533,
    MSG_KEYS_CHANGE      = 0x534,
    MSG_KEYS_UNBIND      = 0x535,
    MSG_KEYS_DEFAULT     = 0x536,
    MSG_KEYS_RESET_ALL   = 0x537,
    MSG_KEYS_CAPTURED    = 0x538, // from tangar_keys capture: wparam = vk, lparam = KeyMod
    MSG_KEYS_CELL_CLICK  = 0x539, // from KeyBindingListBox: wparam = slot
    MSG_KEYS_CELL_UNBIND = 0x53A, // from KeyBindingListBox: wparam = slot
};

enum CtrlId : int32_t {
    // Persistent chrome
    ID_TITLE          = 100,
    ID_TAB_BASE       = 110, // 110..115
    ID_STATUS_LABEL   = 120,
    ID_BTN_OK         = 121,
    ID_BTN_RESTART    = 122,
    ID_BTN_CANCEL     = 123,

    // Video tab
    ID_VID_RES_BTN    = 201,
    ID_VID_W_BOX      = 202,
    ID_VID_H_BOX      = 203,
    ID_VID_WINDOWED   = 204,
    ID_VID_PRES_BTN   = 205,
    ID_VID_FPS_BTN    = 206,
    ID_VID_SHOW_FPS   = 207,
    ID_VID_SHOW_TIME  = 208,
    ID_VID_SMOOTHING  = 209,
    ID_VID_SHADOWS    = 210,
    ID_VID_LIGHTING   = 211,
    ID_VID_ANIMATION  = 212,
    ID_VID_DAYNIGHT   = 213,
    ID_VID_SHOW_HP    = 214,
    ID_VID_FLYING_HP  = 215,
    ID_VID_ALT_COLORS = 216,
    ID_VID_MAP_EDGE   = 217,

    // Gameplay tab
    ID_GP_SPEED_SCRL  = 301,
    ID_GP_SCROLL_LBL  = 302,
    ID_GP_SCROLL_SCRL = 303,
    ID_GP_RCLICK      = 304,
    ID_GP_ALTCHAT     = 305,
    ID_GP_CLANTIPS    = 306,
    ID_GP_AC_OWN      = 307,
    ID_GP_AC_ALLIES   = 308,
    ID_GP_AC_NEUTRAL  = 309,
    ID_GP_AC_TIER     = 310,
    ID_GP_FORMATION   = 311,
    ID_GP_RETREAT     = 312,
    ID_GP_MISSION_DLGS = 313,

    // Audio tab
    ID_AUD_LIST       = 401,
    ID_AUD_LIST_SCRL  = 402,
    ID_AUD_ACK        = 403,
    ID_AUD_RANDOM     = 404,
    ID_AUD_PLAY       = 405,
    ID_AUD_STOP       = 406,
    ID_AUD_MUS_VOL    = 407,
    ID_AUD_SFX_VOL    = 408,
    ID_AUD_SPEECH_VOL = 409,

    // Allods 1 tab
    ID_A1_MASTER      = 501,
    ID_A1_CAT_BASE    = 510, // 510..518

    // System tab
    ID_SYS_LANG_BTN   = 601,
    ID_SYS_AUTOUPDATE = 603,
    ID_SYS_SCREENDIR  = 604,
    ID_SYS_LOGSDIR    = 605,
    ID_SYS_MEDALLIONS = 607,
    ID_SYS_STATS_LVL  = 608,

    // Controls tab
    ID_KEYS_INFO      = 701,
    ID_KEYS_LIST      = 702,
    ID_KEYS_LIST_SCRL = 703,
    ID_KEYS_CHANGE    = 704,
    ID_KEYS_UNBIND    = 705,
    ID_KEYS_DEFAULT   = 706,
    ID_KEYS_RESET_ALL = 707,
};

// Controls tab list columns, relative to the list's left edge.
constexpr int32_t kKeyColSlot0 = 272;
constexpr int32_t kKeyColSlot1 = 384;

struct ResPreset {
    uint32_t w;
    uint32_t h;
};

static const ResPreset kResPresets[] = {
    { 0, 0 },       // 0: Auto (Desktop)
    { 800, 600 },   // 1
    { 1024, 768 },  // 2
    { 1280, 720 },  // 3
    { 1920, 1080 }, // 4
};
static constexpr int32_t kResPresetCount = static_cast<int32_t>(sizeof(kResPresets) / sizeof(kResPresets[0]));
static constexpr int32_t kResCustomIndex = kResPresetCount;

static const char* const kPresenters[] = {
    "auto",
    "opengl",
    "d3d11",
    "d3d12",
    "vulkan",
    "software",
    "rawgl3",
};
static constexpr int32_t kPresenterCount = static_cast<int32_t>(sizeof(kPresenters) / sizeof(kPresenters[0]));

static const uint32_t kFpsPresets[] = { 0, 30, 60, 90, 120, 144, 240 };
static constexpr int32_t kFpsPresetCount = static_cast<int32_t>(sizeof(kFpsPresets) / sizeof(kFpsPresets[0]));

// Persists across dialog re-opens within the same process once any restart-only
// setting has been saved to settings.conf.
static bool s_restart_pending = false;

// Look up a localized UI label from locale\<lang>\settings.txt with an English fallback.
const char* Str(const char* key, const char* fallback) {
    return tangar_locale::GetSettingsString(key, fallback);
}

std::string FormatResLabel(int32_t preset_idx) {
    if (preset_idx == 0) {
        return Str("res_auto", "Auto (Desktop)");
    }
    if (preset_idx == kResCustomIndex) {
        return Str("res_custom", "Custom");
    }
    char buf[64];
    snprintf(buf, sizeof(buf), "%ux%u", kResPresets[preset_idx].w, kResPresets[preset_idx].h);
    buf[sizeof(buf) - 1] = '\0';
    return buf;
}

std::string FormatMaxFpsLabel(int32_t idx, uint32_t custom_fps) {
    uint32_t val = (idx < kFpsPresetCount) ? kFpsPresets[idx] : custom_fps;
    if (val == 0) {
        return Str("fps_unlimited", "Unlimited");
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%u FPS", val);
    buf[sizeof(buf) - 1] = '\0';
    return buf;
}

std::string FormatLangLabel(int32_t lang_mode) {
    if (lang_mode == 1) {
        return Str("lang_en", "English");
    }
    if (lang_mode == 2) {
        return Str("lang_ru", "Russian");
    }
    return Str("lang_auto", "Auto");
}

std::string FormatTriBool(int8_t val, bool master_a1) {
    if (val < 0) {
        return std::string(Str("state_auto", "Auto")) + " (" +
            (master_a1 ? Str("state_on", "On") : Str("state_off", "Off")) + ")";
    }
    return val != 0 ? Str("state_on", "On") : Str("state_off", "Off");
}

std::string FormatMusicMode(int8_t val, bool master_a1) {
    if (val < 0) {
        return std::string(Str("state_auto", "Auto")) + " (" +
            (master_a1 ? Str("music_a1", "A1") : Str("music_a2", "A2")) + ")";
    }
    if (val == 0) {
        return Str("music_a2", "A2");
    }
    if (val == 1) {
        return Str("music_a1", "A1");
    }
    return Str("music_mix", "Mix");
}

int32_t ParseUIntClamped(const std::string& s, int32_t fallback, int32_t lo, int32_t hi) {
    if (s.empty()) {
        return fallback;
    }
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0') {
        return fallback;
    }
    if (v < lo) {
        v = lo;
    }
    if (v > hi) {
        v = hi;
    }
    return static_cast<int32_t>(v);
}

int8_t CycleTriBool(int8_t v) {
    if (v < 0) {
        return 1;
    }
    if (v > 0) {
        return 0;
    }
    return -1;
}

int8_t CycleMusicMode(int8_t v) {
    if (v < 0) {
        return 0;
    }
    if (v == 0) {
        return 1;
    }
    if (v == 1) {
        return 2;
    }
    return -1;
}

} // namespace

// VisLabel that wraps text to fit its rect (up to as many lines as fit), used
// for the Controls tab hint and key-capture status line.
class WrappedVisLabel : public VisLabel {
public:
    WrappedVisLabel(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b,
        const char* _text, CGameFont* _font, uint16_t* _colorsh)
        : VisLabel(_id, l, t, r, b, _text, _font, _colorsh, CGameFont::ALIGN_LEFT_TOP) {
    }

    virtual void Draw() override {
        if (this->parent == nullptr) {
            return;
        }
        Rect res = this->ClientRectToScreen(this->rect);
        RenderScope scope(RenderLayer::Gui);
        this->parent->DrawBackground(&res);
        if (this->text.empty()) {
            return;
        }

        Rect saved_clip;
        GetClipRect(&saved_clip);
        SetClipRect(res);

        std::vector<std::string>& lines = this->font->StringArrayForRect(res, this->text.c_str());
        int32_t font_h = this->font->GetHeight();
        int32_t line_h = font_h + 1;
        int32_t y = res.top;
        if (lines.size() == 1 && res.Height() > font_h) {
            y = res.top + (res.Height() - font_h) / 2;
        }
        for (size_t i = 0; i < lines.size(); i++) {
            if (y + font_h > res.bottom + 1) {
                break;
            }
            this->font->DrawTextWithShadow(res.left, y, lines[i].c_str(), CGameFont::ALIGN_LEFT_TOP, this->color_sh, 1);
            y += line_h;
        }

        SetClipRect(saved_clip);
    }
};

// Controls tab list: one row per tangar_keys::KeyAction, drawn as
// "<action>  <key 1>  <key 2>". Clicking a key cell asks the owner window to
// capture a new key for it, right-clicking unbinds it.
class KeyBindingListBox : public VisListBox {
public:
    KeyBindingListBox(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, int32_t scroll_id)
        : VisListBox(_id, l, t, r, b, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, scroll_id, "") {
    }

    virtual void DrawItem(int32_t idx, Point pos, uint16_t* clr) override {
        if (this->IsValidIndex(idx) == 0 || this->bindings == nullptr || idx >= tangar_keys::kActionCount) {
            return;
        }

        Rect saved_clip;
        GetClipRect(&saved_clip);
        Rect rt = this->ClientRectToScreen(this->rect);
        int32_t bottom = pos.y + 2 + this->font->GetHeight();

        SetClipRect(pos.x, pos.y, rt.left + kKeyColSlot0 - 8, bottom);
        this->font->DrawTextWithShadow(pos.x, pos.y, this->entries[idx].c_str(), CGameFont::ALIGN_LEFT_TOP, clr, 1);

        for (int32_t slot = 0; slot < tangar_keys::kSlotsPerAction; slot++) {
            int32_t x0 = rt.left + ((slot == 0) ? kKeyColSlot0 : kKeyColSlot1);
            int32_t x1 = (slot == 0) ? rt.left + kKeyColSlot1 - 4 : rt.right - 4;
            bool active = idx == this->selected_index && slot == this->selected_slot;
            tangar_keys::KeyCombo combo = this->bindings->slots[idx][slot];
            // Keys changed from their defaults (including unbound ones) stand out in yellow.
            bool rebound = combo != tangar_keys::DefaultCombo(tangar_keys::ActionFromIndex(idx), slot);
            std::string text;
            if (active && this->capturing) {
                text = Str("keys_press_key", "Press a key");
                rebound = false;
            } else {
                text = tangar_keys::ComboLabel(combo);
                if (text.empty()) {
                    text = "-"; // the minus key itself is labeled "Minus"
                }
            }
            if (active) {
                text = "[" + text + "]";
            }
            SetClipRect(x0, pos.y, x1, bottom);
            this->font->DrawTextWithShadow(x0, pos.y, text.c_str(), CGameFont::ALIGN_LEFT_TOP, rebound ? clrsh_GoldenFizz : clr, 1);
        }

        SetClipRect(saved_clip.left, saved_clip.top, saved_clip.right, saved_clip.bottom);
    }

    virtual int32_t OnLButtonUp(uint32_t wparam, Point pos) override {
        int32_t res = VisListBox::OnLButtonUp(wparam, pos);
        int32_t slot = this->SlotAt(pos.x);
        if (slot >= 0 && this->RowAt(pos.y) >= 0) {
            this->parent->MsgProc(MSG_KEYS_CELL_CLICK, slot, this->selected_index);
        }
        return res;
    }

    virtual int32_t OnRButtonDown(uint32_t wparam, Point pos) override {
        int32_t row = this->RowAt(pos.y);
        int32_t slot = this->SlotAt(pos.x);
        if (row < 0 || slot < 0) {
            return 1;
        }
        if (row != this->selected_index) {
            this->SelectItem(row);
        }
        this->parent->MsgProc(MSG_KEYS_CELL_UNBIND, slot, row);
        return 1;
    }

    // Key column under a screen x, -1 for the action name column.
    int32_t SlotAt(int32_t x) {
        int32_t rel = x - this->ClientPtToScreen(this->rect.TopLeft()).x;
        if (rel >= kKeyColSlot1) {
            return 1;
        }
        if (rel >= kKeyColSlot0) {
            return 0;
        }
        return -1;
    }

    // Entry index under a screen y, -1 if none.
    int32_t RowAt(int32_t y) {
        int32_t idx = this->YToIndex(y);
        if (idx < 0 || idx >= this->num_vis_entry) {
            return -1;
        }
        idx += this->vis_start_index;
        return (idx < IntSize(this->entries)) ? idx : -1;
    }

public:
    const tangar_keys::KeyBindings* bindings = nullptr;
    int32_t selected_slot = 0;
    bool capturing = false;
};

SettingsWindow::SettingsWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, SettingsTab initial_tab, bool return_to_main_menu)
    : VisWindow(_id, l, t, r, b, nullptr),
      active_tab(initial_tab),
      return_to_main_menu(return_to_main_menu),
      in_game(false) {
    MainWindow* mwnd = GetMainWindow();
    if (mwnd != nullptr && (mwnd->dialogsMask & DIALOG_MASK_INGAME) != 0) {
        this->in_game = true;
    }
}

SettingsWindow::~SettingsWindow() {
    tangar_keys::EndCapture(this);
}

int32_t SettingsWindow::ConvVolumeToSlider(int32_t vol, int32_t max_val) {
    if (max_val <= 0) {
        return 0;
    }
    return max_val - static_cast<int32_t>(std::sqrt(static_cast<float>(-vol) / static_cast<float>(max_val)) * static_cast<float>(max_val));
}

int32_t SettingsWindow::ConvSliderToVolume(int32_t pos, int32_t max_val) {
    if (max_val <= 0) {
        return 0;
    }
    float v = static_cast<float>(pos - max_val) / static_cast<float>(max_val);
    return static_cast<int32_t>(static_cast<float>(max_val) * -(v * v));
}

void SettingsWindow::CaptureInitialState() {
    Draft d;

    // Video
    if (tangar_cfg::z_resolution == 0) {
        d.res_preset = 0;
        int32_t eff_w = 1024;
        int32_t eff_h = 768;
        tangar_cfg::GetResolution(&eff_w, &eff_h);
        d.custom_w = std::to_string(eff_w);
        d.custom_h = std::to_string(eff_h);
    } else {
        d.res_preset = kResCustomIndex;
        for (int32_t i = 1; i < kResPresetCount; i++) {
            if (kResPresets[i].w == tangar_cfg::r_width && kResPresets[i].h == tangar_cfg::r_height) {
                d.res_preset = i;
                break;
            }
        }
        d.custom_w = std::to_string(tangar_cfg::r_width);
        d.custom_h = std::to_string(tangar_cfg::r_height);
    }

    d.window = tangar_cfg::window;

    d.presenter_idx = 0;
    const std::string& pres = tangar_cfg::GetConfiguredPresenter();
    for (int32_t i = 0; i < kPresenterCount; i++) {
        if (_stricmp(pres.c_str(), kPresenters[i]) == 0) {
            d.presenter_idx = i;
            break;
        }
    }

    d.max_fps_idx = kFpsPresetCount;
    d.custom_max_fps = tangar_cfg::max_fps;
    for (int32_t i = 0; i < kFpsPresetCount; i++) {
        if (kFpsPresets[i] == tangar_cfg::max_fps) {
            d.max_fps_idx = i;
            d.custom_max_fps = 0;
            break;
        }
    }

    d.r_fps = tangar_cfg::r_fps;
    d.r_time = tangar_cfg::r_time;
    d.map_edge = tangar_cfg::map_edge;

    // Retail graphics / HUD
    d.smoothing = g_settings.Smoothing & 1;
    d.shadows = g_Shadows & 1;
    d.lighting = g_Lightning & 1;
    d.animation = g_Animation & 1;
    d.show_time_flow = g_settings.ShowTimeFlow & 1;
    d.show_all_hp = (g_settings.pShowAllHitPoints != nullptr) ? (*g_settings.pShowAllHitPoints & 1) : 0;
    d.show_flying_hp = (g_settings.pShowFlyingHP != nullptr) ? (*g_settings.pShowFlyingHP & 1) : 0;
    d.message_colors = g_MessageColors & 1;

    // Gameplay
    d.game_speed = (g_settings.pGameSpeed != nullptr) ? *g_settings.pGameSpeed : 4;
    d.orig_scroll_intv = tangar_cfg::g_scrollintv;
    int32_t step = static_cast<int32_t>(tangar_cfg::g_scrollintv / 10);
    if (step > 100) {
        step = 100;
    }
    d.scroll_speed = 100 - step;
    d.scroll_touched = false;

    d.rclick_deselect = tangar_cfg::rclick_deselect;
    d.mission_dialogs = tangar_cfg::mission_dialogs;
    d.g_altchat = tangar_cfg::g_altchat;
    d.tips_mode = g_settings.TipsMode & 1;
    d.clan_names = g_settings.ClanNames & 1;
    d.formation_mode = (g_settings.pFormationMode != nullptr) ? *g_settings.pFormationMode : 0;
    d.wimpy_mode = (g_settings.pWimpyMode != nullptr) ? *g_settings.pWimpyMode : 0;

    AutoCastSettings acast_cfg(static_cast<uint8_t>(g_settings.AutoCasting));
    d.autocast_tier = (acast_cfg.tier_high != 0) ? 2 : ((acast_cfg.tier_medium != 0) ? 1 : 0);
    d.autocast_own = acast_cfg.own_units != 0 ? 1 : 0;
    d.autocast_allies = acast_cfg.allied_units != 0 ? 1 : 0;
    d.autocast_neutral = acast_cfg.neutral_units != 0 ? 1 : 0;

    // Audio
    d.acknowledgement = g_settings.Acknowledgement & 1;
    d.random_tracks = g_SoundSettings.random != 0 ? 1 : 0;
    this->orig_mus_pos = g_SoundSettings.mus_pos;
    this->orig_sfx_pos = g_SoundSettings.sfx_pos;
    this->orig_speech_pos = g_SoundSettings.speech_pos;
    this->orig_random = g_SoundSettings.random;
    this->orig_music_enabled = g_SoundSettings.music_enabled;
    this->track_index = 0;

    // Allods 1
    d.a1_style = tangar_cfg::a1_style;
    d.a1_cursors = tangar_cfg::GetRawA1Cursors();
    d.a1_interface = tangar_cfg::GetRawA1Interface();
    d.a1_windows = tangar_cfg::GetRawA1Windows();
    d.a1_menu = tangar_cfg::GetRawA1Menu();
    d.a1_terrain = tangar_cfg::GetRawA1Terrain();
    d.a1_heal = tangar_cfg::GetRawA1Heal();
    d.a1_sfx = tangar_cfg::GetRawA1Sfx();
    d.a1_music_intro = tangar_cfg::GetRawA1MusicIntro();
    d.a1_music = tangar_cfg::GetRawA1Music();

    // System
    if (!tangar_cfg::z_lang_override) {
        d.lang_mode = 0;
    } else {
        d.lang_mode = tangar_cfg::z_russian ? 2 : 1;
    }
    d.autoupdate = tangar_cfg::autoupdate;
    d.z_screendir = tangar_cfg::z_screendir;
    d.z_logsdir = tangar_cfg::z_logsdir;
    d.menu_medallions = tangar_cfg::menu_medallions;
    d.stats_based_level_selection = tangar_cfg::stats_based_level_selection;

    // Controls
    d.key_bindings = tangar_keys::Current();

    this->initial = d;
    this->draft = d;
}

void SettingsWindow::OnCreate() {
    tangar_locale::ReloadSettingsStrings();
    this->CaptureInitialState();

    const int32_t win_w = this->rect.Width();
    const int32_t win_h = this->rect.Height();

    this->AddChild(new VisLabel(
        ID_TITLE, 28, 16, win_w - 28, 34,
        Str("title", "Settings"),
        g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER));

    // Indexed by SettingsTab.
    const char* tab_labels[kSettingsTabCount] = {
        Str("tab_video", "Video"),
        Str("tab_gameplay", "Gameplay"),
        Str("tab_controls", "Controls"),
        Str("tab_audio", "Audio"),
        Str("tab_allods1", "Allods 1"),
        Str("tab_system", "System"),
    };

    const int32_t tab_w = 84;
    const int32_t tab_gap = 4;
    const int32_t total_tabs_w = kSettingsTabCount * tab_w + (kSettingsTabCount - 1) * tab_gap;
    const int32_t tab_x0 = (win_w - total_tabs_w) / 2;
    for (int32_t i = 0; i < kSettingsTabCount; i++) {
        int32_t x = tab_x0 + i * (tab_w + tab_gap);
        VisButton* tb = new VisButton(
            ID_TAB_BASE + i, x, 38, x + tab_w, 62,
            tab_labels[i], g_font1, nullptr, MSG_TAB_BASE + i, 0, "");
        this->tab_buttons[i] = tb;
        this->AddChild(tb);
    }

    // Footer status + OK / Restart Now / Cancel, anchored inside the bottom border.
    const int32_t status_y = win_h - 78;
    const int32_t btn_y = win_h - 54;

    this->status_label = new VisLabel(
        ID_STATUS_LABEL, 28, status_y, win_w - 28, status_y + 18,
        "", g_font1, p_clrsh_Gold, CGameFont::ALIGN_HCENTER);
    this->AddChild(this->status_label);

    const int32_t btn_w = 160;
    const int32_t btn_gap = 20;
    const int32_t btn_x0 = (win_w - (3 * btn_w + 2 * btn_gap)) / 2;

    VisButton* btn_ok = new VisButton(
        ID_BTN_OK, btn_x0, btn_y, btn_x0 + btn_w, btn_y + 24,
        txt_dialogs.GetLine(0), g_font1, nullptr, VIS_MSG_HIDE_SCREEN, 0, "");
    btn_ok->ChangeFlags(FLAG_DEFAULT_BUTTON, true);
    this->AddChild(btn_ok);

    this->restart_button = new VisButton(
        ID_BTN_RESTART, btn_x0 + btn_w + btn_gap, btn_y, btn_x0 + 2 * btn_w + btn_gap, btn_y + 24,
        Str("restart_now", "Restart Now"),
        g_font1, nullptr, MSG_RESTART_NOW, 0, "");
    this->AddChild(this->restart_button);

    VisButton* btn_cancel = new VisButton(
        ID_BTN_CANCEL, btn_x0 + 2 * (btn_w + btn_gap), btn_y, btn_x0 + 3 * btn_w + 2 * btn_gap, btn_y + 24,
        txt_dialogs.GetLine(1), g_font1, nullptr, VIS_MSG_CLOSE_SCREEN, 0, "");
    this->AddChild(btn_cancel);

    btn_ok->SetRightObj(this->restart_button);
    this->restart_button->SetRightObj(btn_cancel);

    this->UpdateTabButtonStyles();
    this->BuildActiveTab();
    this->UpdateFooterStatus();
}

void SettingsWindow::AddTabControl(CVisualObject* obj) {
    this->tab_controls.push_back(obj);
    this->AddChild(obj);
}

void SettingsWindow::DestroyTabControls() {
    MainWindow* mwnd = GetMainWindow();
    if (this->active_tab == SettingsTab::kAudio && mwnd != nullptr && mwnd->music_player != nullptr) {
        mwnd->music_player->SetPlayNotify(0);
    }
    this->CancelKeyCapture();
    this->keys_list = nullptr;
    this->keys_info = nullptr;

    if (this->focus_obj != nullptr) {
        this->focus_obj->ChangeFlags(FLAG_FOCUS, false);
    }
    if (this->cursor_over_obj != nullptr) {
        this->cursor_over_obj->ChangeFlags(FLAG_OVERCURSOR, false);
    }
    this->focus_obj = nullptr;
    this->last_focus_obj = nullptr;
    this->cursor_over_obj = nullptr;
    this->cursor_over_obj_last = nullptr;

    for (CVisualObject* ctrl : this->tab_controls) {
        this->DestroyChild(ctrl);
    }
    this->tab_controls.clear();
}

void SettingsWindow::UpdateTabButtonStyles() {
    int32_t cur = static_cast<int32_t>(this->active_tab);
    for (int32_t i = 0; i < kSettingsTabCount; i++) {
        VisButton* tb = this->tab_buttons[i];
        if (tb != nullptr) {
            tb->clr = (i == cur) ? p_clrsh_Gold : nullptr;
            if (i != cur) {
                tb->ChangeFlags(FLAG_FOCUS | FLAG_OVERCURSOR, false);
                tb->mouse_on = 0;
                tb->downed = 0;
            }
        }
    }
}

void SettingsWindow::RedrawInterior() {
    // Repaint only inside the outer frame so VisScreen::DrawBackground does not
    // re-darken the semi-transparent 8px drop shadow on the right/bottom edges.
    Rect r = this->ClientRectToScreen(this->rect);
    Rect inner(r.left + 12, r.top + 12, r.right - 16, r.bottom - 16);
    this->DrawBackground(&inner);
    for (uint32_t i = 0; i < IntSize(this->childs); i++) {
        CVisualObject* obj = this->childs[i];
        if (!obj->TestFlags(FLAG_HIDDEN)) {
            obj->Draw();
        }
    }
    gfxFlushRect(inner);
}

void SettingsWindow::SwitchTab(SettingsTab tab) {
    if (tab == this->active_tab) {
        return;
    }
    this->ReadActiveTabIntoDraft();
    this->DestroyTabControls();
    this->active_tab = tab;
    this->UpdateTabButtonStyles();
    this->BuildActiveTab();
    this->UpdateFooterStatus();
    this->RedrawInterior();
}

void SettingsWindow::BuildActiveTab() {
    switch (this->active_tab) {
    case SettingsTab::kVideo:
        this->BuildVideoTab();
        break;
    case SettingsTab::kGameplay:
        this->BuildGameplayTab();
        break;
    case SettingsTab::kAudio:
        this->BuildAudioTab();
        break;
    case SettingsTab::kAllods1:
        this->BuildAllods1Tab();
        break;
    case SettingsTab::kSystem:
        this->BuildSystemTab();
        break;
    case SettingsTab::kControls:
        this->BuildControlsTab();
        break;
    }
}

void SettingsWindow::BuildVideoTab() {
    const bool compact = (this->rect.Height() < 460);
    const int32_t lx0 = 32;
    const int32_t lx1 = 282;
    const int32_t rx0 = 302;
    const int32_t rx1 = 552;
    const int32_t y0 = compact ? 68 : 76;
    const int32_t step = compact ? 25 : 28;

    // Left column: Display & Framerate
    std::string res_hdr = Str("resolution", "Resolution");
    if (g_Cli.has_resolution) {
        res_hdr += " (CLI)";
    }
    this->AddTabControl(new VisLabel(-1, lx0, y0, lx1, y0 + 16, res_hdr.c_str(), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    int32_t y = y0 + 18;
    VisButton* res_btn = new VisButton(
        ID_VID_RES_BTN, lx0, y, lx1, y + 24,
        FormatResLabel(this->draft.res_preset).c_str(), g_font1, nullptr, MSG_CYCLE_RESOLUTION, 0, "");
    this->AddTabControl(res_btn);

    y += compact ? 28 : 30;
    this->AddTabControl(new VisLabel(-1, lx0, y + 4, lx0 + 20, y + 24, "W:", g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));
    VisTextBox* w_box = new VisTextBox(ID_VID_W_BOX, lx0 + 22, y, lx0 + 112, y + 24, g_font1, p_clrsh_Black, "");
    w_box->ReadData(this->draft.custom_w.c_str());
    this->AddTabControl(w_box);

    this->AddTabControl(new VisLabel(-1, lx0 + 126, y + 4, lx0 + 146, y + 24, "H:", g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));
    VisTextBox* h_box = new VisTextBox(ID_VID_H_BOX, lx0 + 148, y, lx1, y + 24, g_font1, p_clrsh_Black, "");
    h_box->ReadData(this->draft.custom_h.c_str());
    this->AddTabControl(h_box);

    y += compact ? 28 : 32;
    std::string win_lbl = Str("windowed", "Windowed mode");
    if (g_Cli.window) {
        win_lbl += " (CLI)";
    }
    VisCheckBoxGroup* win_chk = new VisCheckBoxGroup(ID_VID_WINDOWED, lx0, y, lx1, y + 24, g_font1, p_clrsh_Black, nullptr);
    win_chk->AddEntry(win_lbl.c_str());
    int32_t win_v = this->draft.window ? 1 : 0;
    win_chk->ReadData(&win_v);
    this->AddTabControl(win_chk);

    y += compact ? 28 : 32;
    std::string pres_hdr = Str("presenter", "Video presenter");
    if (!g_Cli.presenter.empty()) {
        pres_hdr += " (CLI)";
    }
    this->AddTabControl(new VisLabel(-1, lx0, y, lx1, y + 16, pres_hdr.c_str(), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    y += 18;
    VisButton* pres_btn = new VisButton(
        ID_VID_PRES_BTN, lx0, y, lx1, y + 24,
        kPresenters[this->draft.presenter_idx], g_font1, nullptr, MSG_CYCLE_PRESENTER, 0, "");
    this->AddTabControl(pres_btn);

    y += compact ? 28 : 34;
    this->AddTabControl(new VisLabel(-1, lx0, y, lx1, y + 16,
        Str("max_fps", "Max FPS"), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    y += 18;
    VisButton* fps_btn = new VisButton(
        ID_VID_FPS_BTN, lx0, y, lx1, y + 24,
        FormatMaxFpsLabel(this->draft.max_fps_idx, this->draft.custom_max_fps).c_str(),
        g_font1, nullptr, MSG_CYCLE_MAX_FPS, 0, "");
    this->AddTabControl(fps_btn);

    y += compact ? 28 : 34;
    VisCheckBoxGroup* fps_chk = new VisCheckBoxGroup(ID_VID_SHOW_FPS, lx0, y, lx1, y + 24, g_font1, p_clrsh_Black, nullptr);
    fps_chk->AddEntry(Str("show_fps", "Show FPS"));
    int32_t v = this->draft.r_fps ? 1 : 0;
    fps_chk->ReadData(&v);
    this->AddTabControl(fps_chk);

    y += step;
    VisCheckBoxGroup* clk_chk = new VisCheckBoxGroup(ID_VID_SHOW_TIME, lx0, y, lx1, y + 24, g_font1, p_clrsh_Black, nullptr);
    clk_chk->AddEntry(Str("show_clock", "Show clock"));
    v = this->draft.r_time ? 1 : 0;
    clk_chk->ReadData(&v);
    this->AddTabControl(clk_chk);

    // Right column: Rendering & Visual HUD
    this->AddTabControl(new VisLabel(-1, rx0, y0, rx1, y0 + 16,
        Str("graphics", "Graphics"), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    auto add_chk = [&](int32_t id, int32_t cy, const char* label, int32_t val) {
        VisCheckBoxGroup* c = new VisCheckBoxGroup(id, rx0, cy, rx1, cy + 24, g_font1, p_clrsh_Black, nullptr);
        c->AddEntry(label);
        c->ReadData(&val);
        this->AddTabControl(c);
    };

    int32_t ry = y0 + 20;
    add_chk(ID_VID_SMOOTHING, ry, txt_dialogs.GetLine(53), this->draft.smoothing); ry += step;
    add_chk(ID_VID_SHADOWS, ry, txt_patch.GetLine(52), this->draft.shadows); ry += step;
    add_chk(ID_VID_LIGHTING, ry, txt_patch.GetLine(53), this->draft.lighting); ry += step;
    add_chk(ID_VID_ANIMATION, ry, txt_patch.GetLine(54), this->draft.animation); ry += step + (compact ? 2 : 6);
    add_chk(ID_VID_DAYNIGHT, ry, txt_dialogs.GetLine(55), this->draft.show_time_flow); ry += step;
    add_chk(ID_VID_SHOW_HP, ry, txt_dialogs.GetLine(57), this->draft.show_all_hp); ry += step;
    add_chk(ID_VID_FLYING_HP, ry, txt_dialogs.GetLine(78), this->draft.show_flying_hp); ry += step;
    add_chk(ID_VID_ALT_COLORS, ry, txt_patch.GetLine(87), this->draft.message_colors); ry += step;
#ifndef A2TANGAR_HAT
    add_chk(ID_VID_MAP_EDGE, ry, Str("map_edge", "Map edge overscroll"), this->draft.map_edge ? 1 : 0);
#endif
}

void SettingsWindow::BuildGameplayTab() {
    MainWindow* mwnd = GetMainWindow();
    const bool is_local_battle = (mwnd != nullptr && mwnd->sessionMode == SESSION_LOCAL_BATTLE);
    const bool compact = (this->rect.Height() < 460);
    const int32_t lx0 = 32;
    const int32_t lx1 = 282;
    const int32_t rx0 = 302;
    const int32_t rx1 = 552;
    const int32_t y0 = compact ? 68 : 76;
    const int32_t chk_step = compact ? 21 : 25;

    // Top-left: Game Speed & Scroll Speed & UX toggles
    VisLabel* spd_lbl = new VisLabel(-1, lx0, y0, lx1, y0 + 18, txt_dialogs.GetLine(50), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddTabControl(spd_lbl);

    int32_t y = y0 + (compact ? 16 : 20);
    VisScrollBar* spd_scrl = new VisScrollBar(ID_GP_SPEED_SCRL, lx0, y, lx1, y + 24, txt_dialogs.GetLine(51));
    this->AddTabControl(spd_scrl);
    if (!this->in_game || (mwnd != nullptr && mwnd->sessionMode == SESSION_SINGLEPLAYER)) {
        spd_scrl->ChangeFlags(FLAG_ENABLED, false);
    }
    VisScrollBar::Data sd;
    sd.v = this->draft.game_speed;
    sd.vmax = 8;
    spd_scrl->ReadData(&sd);
    spd_scrl->SetCaptionLabel(spd_lbl);

    y += compact ? 26 : 32;
    char scroll_buf[64];
    snprintf(scroll_buf, sizeof(scroll_buf), "%s: %d",
        Str("scroll_speed", "Scroll speed"),
        this->draft.scroll_speed);
    scroll_buf[sizeof(scroll_buf) - 1] = '\0';
    VisLabel* scr_lbl = new VisLabel(ID_GP_SCROLL_LBL, lx0, y, lx1, y + 18, scroll_buf, g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddTabControl(scr_lbl);

    y += compact ? 16 : 20;
    VisScrollBar* scr_scrl = new VisScrollBar(ID_GP_SCROLL_SCRL, lx0, y, lx1, y + 24, nullptr);
    this->AddTabControl(scr_scrl);
    sd.v = this->draft.scroll_speed;
    sd.vmax = 101;
    scr_scrl->ReadData(&sd);
    scr_scrl->SetCaptionLabel(scr_lbl);

    y += compact ? 26 : 30;
    VisCheckBoxGroup* rclick_chk = new VisCheckBoxGroup(ID_GP_RCLICK, lx0, y, lx1, y + 24, g_font1, p_clrsh_Black, nullptr);
    rclick_chk->AddEntry(Str("rclick_deselect", "Right-click deselect"));
    int32_t v = this->draft.rclick_deselect ? 1 : 0;
    rclick_chk->ReadData(&v);
    this->AddTabControl(rclick_chk);

    y += chk_step;
    VisCheckBoxGroup* chat_chk = new VisCheckBoxGroup(ID_GP_ALTCHAT, lx0, y, lx1, y + 24, g_font1, p_clrsh_Black, nullptr);
    chat_chk->AddEntry(Str("alt_chat", "Chat type prefixes"));
    v = this->draft.g_altchat ? 1 : 0;
    chat_chk->ReadData(&v);
    this->AddTabControl(chat_chk);

    y += chk_step;
    VisCheckBoxGroup* ct_chk = new VisCheckBoxGroup(ID_GP_CLANTIPS, lx0, y, lx1, y + 24, g_font1, p_clrsh_Black, nullptr);
    if (is_local_battle) {
        ct_chk->AddEntry(txt_dialogs.GetLine(156));
        ct_chk->ReadData(&this->draft.tips_mode);
    } else {
        ct_chk->AddEntry(txt_dialogs.GetLine(175));
        ct_chk->ReadData(&this->draft.clan_names);
    }
    this->AddTabControl(ct_chk);

    y += chk_step;
    VisCheckBoxGroup* mission_dlgs_chk = new VisCheckBoxGroup(ID_GP_MISSION_DLGS, lx0, y, lx1, y + 24, g_font1, p_clrsh_Black, nullptr);
    mission_dlgs_chk->AddEntry(Str("mission_dialogs", "Mission dialogs"));
    v = this->draft.mission_dialogs ? 1 : 0;
    mission_dlgs_chk->ReadData(&v);
    this->AddTabControl(mission_dlgs_chk);

    // Top-right: Auto-cast targets & tier
    int32_t ry = y0;
    this->AddTabControl(new VisLabel(-1, rx0, ry, rx1, ry + 18, txt_dialogs.GetLine(166), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    ry += compact ? 18 : 22;
    VisCheckBoxGroup* ac_own = new VisCheckBoxGroup(ID_GP_AC_OWN, rx0, ry, rx1, ry + 24, g_font1, p_clrsh_Black, nullptr);
    ac_own->AddEntry(txt_dialogs.GetLine(167));
    ac_own->ReadData(&this->draft.autocast_own);
    this->AddTabControl(ac_own);

    ry += chk_step;
    VisCheckBoxGroup* ac_allies = new VisCheckBoxGroup(ID_GP_AC_ALLIES, rx0, ry, rx1, ry + 24, g_font1, p_clrsh_Black, nullptr);
    ac_allies->AddEntry(txt_dialogs.GetLine(168));
    ac_allies->ReadData(&this->draft.autocast_allies);
    this->AddTabControl(ac_allies);

    ry += chk_step;
    VisCheckBoxGroup* ac_neutral = new VisCheckBoxGroup(ID_GP_AC_NEUTRAL, rx0, ry, rx1, ry + 24, g_font1, p_clrsh_Black, nullptr);
    ac_neutral->AddEntry(txt_dialogs.GetLine(169));
    ac_neutral->ReadData(&this->draft.autocast_neutral);
    this->AddTabControl(ac_neutral);

    ry += compact ? 26 : 32;
    this->AddTabControl(new VisLabel(-1, rx0, ry, rx1, ry + 18, txt_dialogs.GetLine(170), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));
    ry += compact ? 18 : 20;
    VisRadioGroup* ac_tier = new VisRadioGroup(ID_GP_AC_TIER, rx0, ry, rx1, ry + 72, g_font1, p_clrsh_Black, txt_dialogs.GetLine(174));
    ac_tier->AddEntry(txt_dialogs.GetLine(171));
    ac_tier->AddEntry(txt_dialogs.GetLine(172));
    ac_tier->AddEntry(txt_dialogs.GetLine(173));
    ac_tier->ReadData(&this->draft.autocast_tier);
    this->AddTabControl(ac_tier);

    // Bottom: Formation & Auto-retreat
    const int32_t bot_y = compact ? 248 : 288;
    this->AddTabControl(new VisLabel(-1, lx0, bot_y, lx1, bot_y + 18, txt_dialogs.GetLine(58), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));
    VisRadioGroup* form = new VisRadioGroup(ID_GP_FORMATION, lx0, bot_y + 20, lx1, bot_y + 92, g_font1, p_clrsh_Black, txt_dialogs.GetLine(59));
    form->AddEntry(txt_dialogs.GetLine(60));
    form->AddEntry(txt_dialogs.GetLine(61));
    form->AddEntry(txt_dialogs.GetLine(62));
    form->ReadData(&this->draft.formation_mode);
    this->AddTabControl(form);

    this->AddTabControl(new VisLabel(-1, rx0, bot_y, rx1, bot_y + 18, txt_dialogs.GetLine(63), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));
    VisRadioGroup* retreat = new VisRadioGroup(ID_GP_RETREAT, rx0, bot_y + 20, rx1, bot_y + 92, g_font1, p_clrsh_Black, txt_dialogs.GetLine(64));
    retreat->AddEntry(txt_dialogs.GetLine(65));
    retreat->AddEntry(txt_dialogs.GetLine(66));
    retreat->AddEntry(txt_dialogs.GetLine(67));
    retreat->ReadData(&this->draft.wimpy_mode);
    this->AddTabControl(retreat);
}

void SettingsWindow::BuildAudioTab() {
    MainWindow* mwnd = GetMainWindow();
    MusicPlayer* player = (mwnd != nullptr) ? mwnd->music_player : nullptr;
    int32_t playlist_size = (player != nullptr) ? player->GetPlaylistSize() : 0;
    const bool compact = (this->rect.Height() < 460);
    const int32_t y0 = compact ? 68 : 76;
    const int32_t list_h = compact ? 84 : 110;

    VisLabel* lbl_melodies = new VisLabel(-1, 32, y0, 552, y0 + 18, txt_dialogs.GetLine(143), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP);
    this->AddTabControl(lbl_melodies);

    VisListBox* lst_melody = new VisListBox(ID_AUD_LIST, 32, y0 + 20, 528, y0 + 20 + list_h, g_font1, p_clrsh_Black, p_clrsh_ShockingBlack, ID_AUD_LIST_SCRL, txt_dialogs.GetLine(11));
    for (int32_t i = 0; i < playlist_size; i++) {
        std::string trk = player->GetPlaylistEntry(i);
        StrMakeLower(trk);
        trk = StrMid(trk, 6); // strip "music\"
        std::string name;
        MapLookup(g_TunesMap, trk, name);
        lst_melody->AddItem(name.empty() ? trk.c_str() : name.c_str());
    }
    if (this->track_index >= playlist_size) {
        this->track_index = 0;
    }
    lst_melody->SetSelectedIndex(this->track_index);
    lst_melody->SetCaptionLabel(lbl_melodies);
    this->AddTabControl(lst_melody);

    Rect lr = lst_melody->GetRect();
    this->AddTabControl(new VisScrollBar(ID_AUD_LIST_SCRL, lr.right, lr.top, lr.right + 24, lr.bottom, nullptr));

    const int32_t bot_y = lr.bottom + (compact ? 12 : 18);

    // Bottom-left: Acknowledgements, Random tracks, Play/Stop
    VisCheckBoxGroup* btn_ack = new VisCheckBoxGroup(ID_AUD_ACK, 32, bot_y + 4, 276, bot_y + 28, g_font1, p_clrsh_Black, txt_dialogs.GetLine(165));
    btn_ack->AddEntry(txt_dialogs.GetLine(165));
    btn_ack->ReadData(&this->draft.acknowledgement);
    if (this->in_game && mwnd != nullptr && (mwnd->sessionMode == SESSION_SINGLEPLAYER || mwnd->sessionMode == SESSION_CLIENT)) {
        btn_ack->ChangeFlags(FLAG_ENABLED, false);
    }
    this->AddTabControl(btn_ack);

    VisCheckBoxGroup* btn_rnd = new VisCheckBoxGroup(ID_AUD_RANDOM, 32, bot_y + 36, 276, bot_y + 60, g_font1, p_clrsh_Black, nullptr);
    btn_rnd->AddEntry(Str("random_tracks", "Random tracks"));
    btn_rnd->ReadData(&this->draft.random_tracks);
    this->AddTabControl(btn_rnd);

    const int32_t play_y = bot_y + (compact ? 74 : 84);
    VisButton* btn_play = new VisButton(ID_AUD_PLAY, 32, play_y, 148, play_y + 24, txt_dialogs.GetLine(12), g_font1, nullptr, VIS_MSG_MUSIC_ENABLE, 0, txt_dialogs.GetLine(13));
    VisButton* btn_stop = new VisButton(ID_AUD_STOP, 160, play_y, 276, play_y + 24, txt_dialogs.GetLine(14), g_font1, nullptr, VIS_MSG_MUSIC_DISABLE, 0, txt_dialogs.GetLine(15));
    if (g_SoundSettings.music_allowed == 0) {
        btn_play->ChangeFlags(FLAG_ENABLED, false);
        btn_play->SetHint(txt_dialogs.GetLine(23));
        btn_stop->ChangeFlags(FLAG_ENABLED, false);
        btn_stop->SetHint(txt_dialogs.GetLine(23));
    } else if (playlist_size == 0) {
        btn_play->ChangeFlags(FLAG_ENABLED, false);
        btn_play->SetHint(txt_dialogs.GetLine(75));
        btn_stop->ChangeFlags(FLAG_ENABLED, false);
        btn_stop->SetHint(txt_dialogs.GetLine(75));
    }
    this->AddTabControl(btn_play);
    this->AddTabControl(btn_stop);

    // Bottom-right: Volume sliders
    const int32_t vol_step = compact ? 48 : 54;
    int32_t vy = bot_y;
    VisLabel* lbl_mvol = new VisLabel(-1, 296, vy, 552, vy + 16, txt_dialogs.GetLine(16), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddTabControl(lbl_mvol);
    VisScrollBar* scrl_mvol = new VisScrollBar(ID_AUD_MUS_VOL, 296, vy + 18, 552, vy + 42, txt_dialogs.GetLine(19));
    this->AddTabControl(scrl_mvol);
    scrl_mvol->SetCaptionLabel(lbl_mvol);

    VisScrollBar::Data sd;
    sd.v = ConvVolumeToSlider(g_SoundSettings.mus_pos, g_SoundSettings.mus_pos_max);
    sd.vmax = g_SoundSettings.mus_pos_max;
    scrl_mvol->ReadData(&sd);
    if (g_SoundSettings.music_allowed == 0) {
        scrl_mvol->ChangeFlags(FLAG_ENABLED, false);
        scrl_mvol->SetHint(txt_dialogs.GetLine(23));
    } else if (playlist_size == 0) {
        scrl_mvol->ChangeFlags(FLAG_ENABLED, false);
        scrl_mvol->SetHint(txt_dialogs.GetLine(75));
    }

    vy += vol_step;
    VisLabel* lbl_efvol = new VisLabel(-1, 296, vy, 552, vy + 16, txt_dialogs.GetLine(17), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddTabControl(lbl_efvol);
    VisScrollBar* scrl_efvol = new VisScrollBar(ID_AUD_SFX_VOL, 296, vy + 18, 552, vy + 42, txt_dialogs.GetLine(20));
    this->AddTabControl(scrl_efvol);
    scrl_efvol->SetCaptionLabel(lbl_efvol);
    sd.v = ConvVolumeToSlider(g_SoundSettings.sfx_pos, g_SoundSettings.sfx_pos_max);
    sd.vmax = g_SoundSettings.sfx_pos_max;
    scrl_efvol->ReadData(&sd);

    vy += vol_step;
    VisLabel* lbl_svol = new VisLabel(-1, 296, vy, 552, vy + 16, txt_dialogs.GetLine(18), g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
    this->AddTabControl(lbl_svol);
    VisScrollBar* scrl_svol = new VisScrollBar(ID_AUD_SPEECH_VOL, 296, vy + 18, 552, vy + 42, txt_dialogs.GetLine(21));
    this->AddTabControl(scrl_svol);
    scrl_svol->SetCaptionLabel(lbl_svol);
    sd.v = ConvVolumeToSlider(g_SoundSettings.speech_pos, g_SoundSettings.speech_pos_max);
    sd.vmax = g_SoundSettings.sfx_pos_max;
    scrl_svol->ReadData(&sd);

    if (player != nullptr) {
        player->SetPlayNotify(1);
    }
}

void SettingsWindow::BuildAllods1Tab() {
    std::string master_lbl = Str("a1_preset", "Allods 1 style preset (a1_style)");
    if (g_Cli.a1_style) {
        master_lbl += " (CLI)";
    }
    VisCheckBoxGroup* master_chk = new VisCheckBoxGroup(ID_A1_MASTER, 32, 76, 552, 100, g_font1, p_clrsh_Black, nullptr);
    master_chk->AddEntry(master_lbl.c_str());
    int32_t v = this->draft.a1_style ? 1 : 0;
    master_chk->ReadData(&v);
    this->AddTabControl(master_chk);

    this->AddTabControl(new VisLabel(
        -1, 32, 104, 552, 122,
        Str("a1_hint", "Click any category to cycle: Auto / On / Off"),
        g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    for (int32_t i = 0; i < 9; i++) {
        int32_t col = i / 5;
        int32_t row = i % 5;
        int32_t x = (col == 0) ? 32 : 302;
        int32_t y = 130 + row * 34;
        VisButton* btn = new VisButton(
            ID_A1_CAT_BASE + i, x, y, x + 250, y + 26,
            "", g_font1, nullptr, MSG_CYCLE_A1_BASE + i, 0, "");
        this->AddTabControl(btn);
    }

    this->RefreshAllods1DynamicControls();
}

void SettingsWindow::RefreshAllods1DynamicControls() {
    if (this->active_tab != SettingsTab::kAllods1) {
        return;
    }

    const char* cat_names[9] = {
        Str("a1_cursors", "Cursors"),
        Str("a1_interface", "Interface"),
        Str("a1_windows", "Windows"),
        Str("a1_menu", "Main menu"),
        Str("a1_terrain", "Terrain"),
        Str("a1_heal", "Heal icon"),
        Str("a1_sfx", "SFX"),
        Str("a1_music_intro", "Menu music"),
        Str("a1_music_game", "Game music"),
    };

    const int8_t raw_vals[9] = {
        this->draft.a1_cursors,
        this->draft.a1_interface,
        this->draft.a1_windows,
        this->draft.a1_menu,
        this->draft.a1_terrain,
        this->draft.a1_heal,
        this->draft.a1_sfx,
        this->draft.a1_music_intro,
        this->draft.a1_music,
    };

    const int8_t cli_vals[9] = {
        g_Cli.a1_cursors,
        g_Cli.a1_interface,
        g_Cli.a1_windows,
        g_Cli.a1_menu,
        g_Cli.a1_terrain,
        g_Cli.a1_heal,
        g_Cli.a1_sfx,
        g_Cli.a1_music_intro,
        g_Cli.a1_music,
    };

    for (int32_t i = 0; i < 9; i++) {
        VisButton* btn = static_cast<VisButton*>(this->FindChild(ID_A1_CAT_BASE + i));
        if (btn == nullptr) {
            continue;
        }
        std::string val_str = (i == 8)
            ? FormatMusicMode(raw_vals[i], this->draft.a1_style)
            : FormatTriBool(raw_vals[i], this->draft.a1_style);
        std::string text = std::string(cat_names[i]) + ": " + val_str;
        if (cli_vals[i] >= 0) {
            text += " *";
        }
        btn->caption = text;
        btn->Redraw();
    }
}

void SettingsWindow::BuildSystemTab() {
    // Left column: Language, Update, Directories
    this->AddTabControl(new VisLabel(-1, 32, 76, 282, 92,
        Str("language", "Language"), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    VisButton* lang_btn = new VisButton(
        ID_SYS_LANG_BTN, 32, 94, 282, 118,
        FormatLangLabel(this->draft.lang_mode).c_str(), g_font1, nullptr, MSG_CYCLE_LANGUAGE, 0, "");
    this->AddTabControl(lang_btn);

    auto add_chk = [&](int32_t id, int32_t x, int32_t y, int32_t r, const char* label, bool val) {
        VisCheckBoxGroup* c = new VisCheckBoxGroup(id, x, y, r, y + 24, g_font1, p_clrsh_Black, nullptr);
        c->AddEntry(label);
        int32_t iv = val ? 1 : 0;
        c->ReadData(&iv);
        this->AddTabControl(c);
    };

    int32_t ly = 134;
#ifdef A2TANGAR_HAT
    add_chk(ID_SYS_AUTOUPDATE, 32, ly, 282, Str("autoupdate", "Auto-update on launch"), this->draft.autoupdate);
    ly += 30;
#endif
    add_chk(ID_SYS_SCREENDIR, 32, ly, 282, Str("screenshots_dir", "Screenshots subfolder"), this->draft.z_screendir);
    ly += 30;
    add_chk(ID_SYS_LOGSDIR, 32, ly, 282, Str("separate_logs", "Separate logs"), this->draft.z_logsdir);

#ifdef A2TANGAR_HAT
    // Right column: Menus & Lobby (Tangar-only)
    this->AddTabControl(new VisLabel(-1, 302, 76, 552, 92,
        Str("menus_lobby", "Menus & Lobby"), g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));

    add_chk(ID_SYS_MEDALLIONS, 302, 98, 552, Str("menu_medallions", "Main menu medallions"), this->draft.menu_medallions);
    add_chk(ID_SYS_STATS_LVL, 302, 128, 552, Str("stats_levels", "Stats-based server levels"), this->draft.stats_based_level_selection);

    this->AddTabControl(new VisLabel(
        -1, 302, 174, 552, 194,
        Str("config_file", "Config file: settings.conf"),
        g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));
#else
    this->AddTabControl(new VisLabel(
        -1, 302, 96, 552, 116,
        Str("config_file", "Config file: settings.conf"),
        g_font1, p_clrsh_Black, CGameFont::ALIGN_LEFT_TOP));
#endif
}

void SettingsWindow::BuildControlsTab() {
    const bool compact = (this->rect.Height() < 460);
    const int32_t x0 = 32;
    const int32_t x1 = 552;
    const int32_t y0 = compact ? 68 : 76;
    const int32_t btn_y = this->rect.Height() - 78 - 30;

    const int32_t hy = y0;
    this->AddTabControl(new VisLabel(-1, x0 + 4, hy, x0 + kKeyColSlot0 - 8, hy + 16,
        Str("keys_action", "Action"), g_font1, p_clrsh_Gold, CGameFont::ALIGN_LEFT_TOP));
    this->AddTabControl(new VisLabel(-1, x0 + kKeyColSlot0, hy, x0 + kKeyColSlot1 - 4, hy + 16,
        Str("keys_primary", "Key"), g_font1, p_clrsh_Gold, CGameFont::ALIGN_LEFT_TOP));
    this->AddTabControl(new VisLabel(-1, x0 + kKeyColSlot1, hy, x1 - 24, hy + 16,
        Str("keys_secondary", "Alternate"), g_font1, p_clrsh_Gold, CGameFont::ALIGN_LEFT_TOP));

    // Leave room for up to 2 wrapped lines of keys_info between the list and buttons.
    KeyBindingListBox* list = new KeyBindingListBox(ID_KEYS_LIST, x0, hy + 18, x1 - 24, btn_y - 36, ID_KEYS_LIST_SCRL);
    for (int32_t i = 0; i < tangar_keys::kActionCount; i++) {
        list->AddItem(tangar_keys::ActionLabel(tangar_keys::ActionFromIndex(i)));
    }
    list->bindings = &this->draft.key_bindings;
    if (this->keys_row < 0 || this->keys_row >= tangar_keys::kActionCount) {
        this->keys_row = 0;
    }
    list->SetSelectedIndex(this->keys_row);
    if (list->num_vis_entry > 0 && this->keys_row >= list->num_vis_entry) {
        list->vis_start_index = this->keys_row - list->num_vis_entry + 1;
    }
    list->selected_slot = this->keys_slot;
    this->keys_list = list;
    this->AddTabControl(list);

    Rect lr = list->GetRect();
    VisScrollBar* scrl = new VisScrollBar(ID_KEYS_LIST_SCRL, lr.right, lr.top, lr.right + 24, lr.bottom, nullptr);
    this->AddTabControl(scrl);
    scrl->SetPos(this->keys_row, tangar_keys::kActionCount);

    this->keys_info = new WrappedVisLabel(ID_KEYS_INFO, x0, lr.bottom + 2, x1, btn_y - 2, "", g_font1, p_clrsh_Black);
    this->AddTabControl(this->keys_info);

    const int32_t btn_gap = 8;
    const int32_t btn_w = (x1 - x0 - 3 * btn_gap) / 4;
    const char* btn_labels[4] = {
        Str("keys_change", "Change"),
        Str("keys_unbind", "Unbind"),
        Str("keys_default", "Default"),
        Str("keys_reset_all", "Reset all"),
    };
    const int32_t btn_ids[4] = { ID_KEYS_CHANGE, ID_KEYS_UNBIND, ID_KEYS_DEFAULT, ID_KEYS_RESET_ALL };
    const uint32_t btn_msgs[4] = { MSG_KEYS_CHANGE, MSG_KEYS_UNBIND, MSG_KEYS_DEFAULT, MSG_KEYS_RESET_ALL };
    for (int32_t i = 0; i < 4; i++) {
        int32_t bx = x0 + i * (btn_w + btn_gap);
        this->AddTabControl(new VisButton(btn_ids[i], bx, btn_y, bx + btn_w, btn_y + 24,
            btn_labels[i], g_font1, nullptr, btn_msgs[i], 0, ""));
    }

    this->ShowKeysHint();
}

tangar_keys::KeyAction SettingsWindow::SelectedKeyAction() const {
    return tangar_keys::ActionFromIndex(this->keys_row);
}

void SettingsWindow::RefreshKeyList() {
    if (this->keys_list == nullptr) {
        return;
    }
    this->keys_list->selected_slot = this->keys_slot;
    this->keys_list->capturing = this->keys_capturing;
    this->keys_list->Redraw();
}

void SettingsWindow::SetKeysInfo(const std::string& text) {
    if (this->keys_info == nullptr) {
        return;
    }
    this->keys_info->text = text;
    Rect rt = this->keys_info->ClientRectToScreen(this->keys_info->GetRect());
    this->DrawBackground(&rt);
    this->keys_info->Redraw();
}

void SettingsWindow::ShowKeysHint() {
    this->SetKeysInfo(Str("keys_hint", "Click a key to change it, right-click or Del to unbind"));
}

void SettingsWindow::BeginKeyCapture() {
    tangar_keys::KeyAction action = this->SelectedKeyAction();
    if (this->keys_list == nullptr || action == tangar_keys::KeyAction::NONE) {
        return;
    }
    this->keys_capturing = true;
    tangar_keys::BeginCapture(this, MSG_KEYS_CAPTURED);
    this->SetKeysInfo(StrFormat(Str("keys_capture", "Press a key for \"%s\" (Esc to cancel)"), tangar_keys::ActionLabel(action)));
    this->RefreshKeyList();
}

void SettingsWindow::CancelKeyCapture() {
    if (!this->keys_capturing) {
        return;
    }
    this->keys_capturing = false;
    tangar_keys::EndCapture(this);
    this->RefreshKeyList();
}

void SettingsWindow::OnKeyCaptured(uint32_t vk, uint8_t mods) {
    tangar_keys::KeyAction action = this->SelectedKeyAction();
    if (!this->keys_capturing || action == tangar_keys::KeyAction::NONE) {
        this->CancelKeyCapture();
        return;
    }
    if (vk == VK_ESCAPE) {
        this->CancelKeyCapture();
        this->ShowKeysHint();
        return;
    }
    if (!tangar_keys::IsBindableKey(vk)) {
        // Keep waiting for a usable key.
        if (vk >= '0' && vk <= '9') {
            this->SetKeysInfo(Str("keys_reserved_digits", "Number keys select unit groups, press another key"));
        } else {
            this->SetKeysInfo(Str("keys_unbindable", "This key can't be used, press another key"));
        }
        return;
    }

    this->CancelKeyCapture();
    tangar_keys::KeyCombo combo{static_cast<uint16_t>(vk), mods};
    tangar_keys::KeyAction displaced = this->draft.key_bindings.Assign(action, this->keys_slot, combo);
    std::string label = tangar_keys::ComboLabel(combo);
    if (displaced != tangar_keys::KeyAction::NONE) {
        this->SetKeysInfo(StrFormat(Str("keys_moved", "%s was taken from \"%s\""), label.c_str(), tangar_keys::ActionLabel(displaced)));
    } else {
        this->ShowKeysHint();
    }
    this->RefreshKeyList();
}

void SettingsWindow::UnbindSelectedKey() {
    this->CancelKeyCapture();
    this->draft.key_bindings.Clear(this->SelectedKeyAction(), this->keys_slot);
    this->ShowKeysHint();
    this->RefreshKeyList();
}

// Keyboard shortcuts of the focused key list: Del/Backspace unbind, Left/Right
// pick the key column. Keys being captured never get here (RouteCapture).
bool SettingsWindow::HandleControlsKey(uint32_t vk) {
    if (this->active_tab != SettingsTab::kControls || this->keys_list == nullptr || this->focus_obj != this->keys_list) {
        return false;
    }
    switch (vk) {
    case VK_DELETE:
    case VK_BACK:
        this->UnbindSelectedKey();
        return true;
    case VK_LEFT:
    case VK_RIGHT:
        this->keys_slot = (vk == VK_LEFT) ? 0 : tangar_keys::kSlotsPerAction - 1;
        this->RefreshKeyList();
        return true;
    }
    return false;
}

void SettingsWindow::OnCustomResolutionEdited() {
    if (this->active_tab != SettingsTab::kVideo) {
        return;
    }
    this->ReadActiveTabIntoDraft();
    if (this->draft.res_preset != kResCustomIndex) {
        this->draft.res_preset = kResCustomIndex;
        VisButton* res_btn = static_cast<VisButton*>(this->FindChild(ID_VID_RES_BTN));
        if (res_btn != nullptr) {
            res_btn->caption = FormatResLabel(this->draft.res_preset);
            res_btn->Redraw();
        }
    }
    this->UpdateFooterStatus();
}

void SettingsWindow::RefreshVideoDynamicControls() {
    if (this->active_tab != SettingsTab::kVideo) {
        return;
    }
    VisButton* res_btn = static_cast<VisButton*>(this->FindChild(ID_VID_RES_BTN));
    if (res_btn != nullptr) {
        res_btn->caption = FormatResLabel(this->draft.res_preset);
        res_btn->Redraw();
    }
    VisTextBox* w_box = static_cast<VisTextBox*>(this->FindChild(ID_VID_W_BOX));
    VisTextBox* h_box = static_cast<VisTextBox*>(this->FindChild(ID_VID_H_BOX));
    if (this->draft.res_preset == 0) {
        int32_t eff_w = 1024;
        int32_t eff_h = 768;
        int32_t desk_w = 0;
        int32_t desk_h = 0;
        SdlPlatformGetDesktopSize(&desk_w, &desk_h);
        if (desk_w >= 1024 && desk_h >= 768) {
            eff_w = 1024;
            eff_h = 768;
        } else if (desk_w >= 800 && desk_h >= 600) {
            eff_w = 800;
            eff_h = 600;
        } else {
            eff_w = 640;
            eff_h = 480;
        }
        this->draft.custom_w = std::to_string(eff_w);
        this->draft.custom_h = std::to_string(eff_h);
    } else if (this->draft.res_preset > 0 && this->draft.res_preset < kResPresetCount) {
        this->draft.custom_w = std::to_string(kResPresets[this->draft.res_preset].w);
        this->draft.custom_h = std::to_string(kResPresets[this->draft.res_preset].h);
    }
    if (w_box != nullptr) {
        w_box->ReadData(this->draft.custom_w.c_str());
        w_box->Redraw();
    }
    if (h_box != nullptr) {
        h_box->ReadData(this->draft.custom_h.c_str());
        h_box->Redraw();
    }
    VisButton* pres_btn = static_cast<VisButton*>(this->FindChild(ID_VID_PRES_BTN));
    if (pres_btn != nullptr) {
        pres_btn->caption = kPresenters[this->draft.presenter_idx];
        pres_btn->Redraw();
    }
    VisButton* fps_btn = static_cast<VisButton*>(this->FindChild(ID_VID_FPS_BTN));
    if (fps_btn != nullptr) {
        fps_btn->caption = FormatMaxFpsLabel(this->draft.max_fps_idx, this->draft.custom_max_fps);
        fps_btn->Redraw();
    }
}

void SettingsWindow::ReadActiveTabIntoDraft() {
    auto read_bool = [&](int32_t id, bool& dst) {
        CVisualObject* c = this->FindChild(id);
        if (c != nullptr) {
            int32_t v = 0;
            c->WriteData(&v);
            dst = ((v & 1) != 0);
        }
    };
    auto read_int = [&](int32_t id, int32_t& dst) {
        CVisualObject* c = this->FindChild(id);
        if (c != nullptr) {
            c->WriteData(&dst);
        }
    };
    auto read_str = [&](int32_t id, std::string& dst) {
        CVisualObject* c = this->FindChild(id);
        if (c != nullptr) {
            dst = static_cast<VisTextBox*>(c)->text;
        }
    };

    switch (this->active_tab) {
    case SettingsTab::kVideo:
        read_str(ID_VID_W_BOX, this->draft.custom_w);
        read_str(ID_VID_H_BOX, this->draft.custom_h);
        read_bool(ID_VID_WINDOWED, this->draft.window);
        read_bool(ID_VID_SHOW_FPS, this->draft.r_fps);
        read_bool(ID_VID_SHOW_TIME, this->draft.r_time);
        read_int(ID_VID_SMOOTHING, this->draft.smoothing);
        read_int(ID_VID_SHADOWS, this->draft.shadows);
        read_int(ID_VID_LIGHTING, this->draft.lighting);
        read_int(ID_VID_ANIMATION, this->draft.animation);
        read_int(ID_VID_DAYNIGHT, this->draft.show_time_flow);
        read_int(ID_VID_SHOW_HP, this->draft.show_all_hp);
        read_int(ID_VID_FLYING_HP, this->draft.show_flying_hp);
        read_int(ID_VID_ALT_COLORS, this->draft.message_colors);
#ifndef A2TANGAR_HAT
        read_bool(ID_VID_MAP_EDGE, this->draft.map_edge);
#endif
        break;

    case SettingsTab::kGameplay: {
        CVisualObject* spd = this->FindChild(ID_GP_SPEED_SCRL);
        if (spd != nullptr) {
            VisScrollBar::Data dat;
            spd->WriteData(&dat);
            this->draft.game_speed = dat.v;
        }
        CVisualObject* scr = this->FindChild(ID_GP_SCROLL_SCRL);
        if (scr != nullptr) {
            VisScrollBar::Data dat;
            scr->WriteData(&dat);
            if (dat.v != this->draft.scroll_speed) {
                this->draft.scroll_speed = dat.v;
                this->draft.scroll_touched = true;
            }
        }
        read_bool(ID_GP_RCLICK, this->draft.rclick_deselect);
        read_bool(ID_GP_MISSION_DLGS, this->draft.mission_dialogs);
        read_bool(ID_GP_ALTCHAT, this->draft.g_altchat);
        MainWindow* mwnd = GetMainWindow();
        if (mwnd != nullptr && mwnd->sessionMode == SESSION_LOCAL_BATTLE) {
            read_int(ID_GP_CLANTIPS, this->draft.tips_mode);
        } else {
            read_int(ID_GP_CLANTIPS, this->draft.clan_names);
        }
        read_int(ID_GP_AC_OWN, this->draft.autocast_own);
        read_int(ID_GP_AC_ALLIES, this->draft.autocast_allies);
        read_int(ID_GP_AC_NEUTRAL, this->draft.autocast_neutral);
        read_int(ID_GP_AC_TIER, this->draft.autocast_tier);
        read_int(ID_GP_FORMATION, this->draft.formation_mode);
        read_int(ID_GP_RETREAT, this->draft.wimpy_mode);
        break;
    }

    case SettingsTab::kAudio:
        read_int(ID_AUD_ACK, this->draft.acknowledgement);
        read_int(ID_AUD_RANDOM, this->draft.random_tracks);
        break;

    case SettingsTab::kAllods1:
        read_bool(ID_A1_MASTER, this->draft.a1_style);
        break;

    case SettingsTab::kSystem:
#ifdef A2TANGAR_HAT
        read_bool(ID_SYS_AUTOUPDATE, this->draft.autoupdate);
        read_bool(ID_SYS_MEDALLIONS, this->draft.menu_medallions);
        read_bool(ID_SYS_STATS_LVL, this->draft.stats_based_level_selection);
#endif
        read_bool(ID_SYS_SCREENDIR, this->draft.z_screendir);
        read_bool(ID_SYS_LOGSDIR, this->draft.z_logsdir);
        break;

    case SettingsTab::kControls:
        break; // edits go straight into draft.key_bindings
    }
}

bool SettingsWindow::NeedsRestart() const {
    if (s_restart_pending) {
        return true;
    }
    if (this->draft.res_preset != this->initial.res_preset) {
        return true;
    }
    if (this->draft.res_preset == kResCustomIndex &&
        (this->draft.custom_w != this->initial.custom_w || this->draft.custom_h != this->initial.custom_h)) {
        return true;
    }
    if (this->draft.presenter_idx != this->initial.presenter_idx) {
        return true;
    }
    if (this->draft.z_logsdir != this->initial.z_logsdir) {
        return true;
    }
    if (this->draft.a1_style != this->initial.a1_style ||
        this->draft.a1_cursors != this->initial.a1_cursors ||
        this->draft.a1_interface != this->initial.a1_interface ||
        this->draft.a1_windows != this->initial.a1_windows ||
        this->draft.a1_menu != this->initial.a1_menu ||
        this->draft.a1_terrain != this->initial.a1_terrain ||
        this->draft.a1_heal != this->initial.a1_heal ||
        this->draft.a1_sfx != this->initial.a1_sfx ||
        this->draft.a1_music_intro != this->initial.a1_music_intro ||
        this->draft.a1_music != this->initial.a1_music) {
        return true;
    }
    return false;
}

bool SettingsWindow::HasActiveCliOverride() const {
    return g_Cli.has_resolution || g_Cli.window || !g_Cli.presenter.empty() ||
           g_Cli.a1_style ||
           g_Cli.a1_cursors >= 0 || g_Cli.a1_interface >= 0 || g_Cli.a1_windows >= 0 ||
           g_Cli.a1_menu >= 0 || g_Cli.a1_terrain >= 0 || g_Cli.a1_heal >= 0 ||
           g_Cli.a1_sfx >= 0 || g_Cli.a1_music_intro >= 0 || g_Cli.a1_music >= 0;
}

void SettingsWindow::UpdateFooterStatus() {
    bool needs_restart = this->NeedsRestart();
    if (this->restart_button != nullptr) {
        this->restart_button->ChangeFlags(FLAG_ENABLED, needs_restart);
        this->restart_button->Redraw();
    }
    if (this->status_label != nullptr) {
        if (needs_restart) {
            this->status_label->text = Str("restart_required", "Restart required to apply some changes");
        } else if (this->HasActiveCliOverride()) {
            this->status_label->text = Str("cli_override", "Some options are overridden by CLI flags");
        } else {
            this->status_label->text.clear();
        }
        Rect rt = this->status_label->ClientRectToScreen(this->status_label->GetRect());
        this->DrawBackground(&rt);
        this->status_label->Redraw();
    }
}

void SettingsWindow::ApplyAndSave() {
    this->CancelKeyCapture();
    this->ReadActiveTabIntoDraft();
    if (this->NeedsRestart()) {
        s_restart_pending = true;
    }

    MainWindow* mwnd = GetMainWindow();
    int32_t old_smoothing = g_settings.Smoothing;
    int32_t old_shadows = g_Shadows;
    int32_t old_animation = g_Animation;
    int32_t old_lightning = g_Lightning;
    int32_t old_show_time_flow = g_settings.ShowTimeFlow;
    bool old_map_edge = tangar_cfg::map_edge;
    bool old_windowed = tangar_cfg::IsWindowed();

    // Video / client_config
    if (this->draft.res_preset == 0) {
        tangar_cfg::z_resolution = 0;
        tangar_cfg::r_width = 640;
        tangar_cfg::r_height = 480;
    } else if (this->draft.res_preset < kResPresetCount) {
        tangar_cfg::z_resolution = 2;
        tangar_cfg::r_width = kResPresets[this->draft.res_preset].w;
        tangar_cfg::r_height = kResPresets[this->draft.res_preset].h;
    } else {
        tangar_cfg::z_resolution = 2;
        tangar_cfg::r_width = static_cast<uint32_t>(ParseUIntClamped(this->draft.custom_w, 1024, 640, 7680));
        tangar_cfg::r_height = static_cast<uint32_t>(ParseUIntClamped(this->draft.custom_h, 768, 480, 4320));
    }

    tangar_cfg::window = this->draft.window;
    if (tangar_cfg::IsWindowed() != old_windowed) {
        SdlPlatformSetFullscreen(!tangar_cfg::IsWindowed(), g_ScreenSize.right, g_ScreenSize.bottom);
    }
    tangar_cfg::SetConfiguredPresenter(kPresenters[this->draft.presenter_idx]);
    tangar_cfg::max_fps = (this->draft.max_fps_idx < kFpsPresetCount)
        ? kFpsPresets[this->draft.max_fps_idx]
        : this->draft.custom_max_fps;
    tangar_cfg::r_fps = this->draft.r_fps;
    tangar_cfg::r_time = this->draft.r_time;
#ifndef A2TANGAR_HAT
    tangar_cfg::map_edge = this->draft.map_edge;
#endif

    // Retail graphics / HUD
    g_settings.Smoothing = this->draft.smoothing & 1;
    g_Shadows = this->draft.shadows & 1;
    g_Animation = this->draft.animation & 1;
    g_Lightning = (g_Animation == 0) ? 0 : (this->draft.lighting & 1);
    g_settings.ShowTimeFlow = this->draft.show_time_flow & 1;
    if (g_settings.pShowAllHitPoints != nullptr) {
        *g_settings.pShowAllHitPoints = this->draft.show_all_hp & 1;
    }
    if (g_settings.pShowFlyingHP != nullptr) {
        *g_settings.pShowFlyingHP = this->draft.show_flying_hp & 1;
    }
    g_MessageColors = this->draft.message_colors & 1;
    SetMessageColors(g_MessageColors);

    // Gameplay
    if (this->in_game && mwnd != nullptr) {
        mwnd->SetSpeed(this->draft.game_speed);
    } else if (g_settings.pGameSpeed != nullptr) {
        *g_settings.pGameSpeed = this->draft.game_speed;
    }

    if (this->draft.scroll_touched) {
        int32_t clamped_speed = (std::max)(0, (std::min)(100, this->draft.scroll_speed));
        tangar_cfg::g_scrollintv = static_cast<uint32_t>(10 * (100 - clamped_speed));
    } else {
        tangar_cfg::g_scrollintv = this->draft.orig_scroll_intv;
    }

    tangar_cfg::rclick_deselect = this->draft.rclick_deselect;
    tangar_cfg::mission_dialogs = this->draft.mission_dialogs;
    tangar_cfg::g_altchat = this->draft.g_altchat;
    g_settings.TipsMode = this->draft.tips_mode;
    g_settings.ClanNames = this->draft.clan_names;
    if (g_settings.pFormationMode != nullptr) {
        *g_settings.pFormationMode = this->draft.formation_mode;
    }
    if (g_settings.pWimpyMode != nullptr) {
        *g_settings.pWimpyMode = this->draft.wimpy_mode;
    }

    AutoCastSettings acast_cfg(AutoCastSettings::TIER_LOW);
    if (this->draft.autocast_tier == 1) {
        acast_cfg |= AutoCastSettings::TIER_MEDIUM;
    } else if (this->draft.autocast_tier == 2) {
        acast_cfg |= AutoCastSettings::TIER_HIGH;
    }
    if (this->draft.autocast_own != 0) {
        acast_cfg.own_units = 1;
    }
    if (this->draft.autocast_allies != 0) {
        acast_cfg.allied_units = 1;
    }
    if (this->draft.autocast_neutral != 0) {
        acast_cfg.neutral_units = 1;
    }
    g_settings.AutoCasting = acast_cfg.raw;

    // Audio
    g_settings.Acknowledgement = this->draft.acknowledgement;
    g_SoundSettings.random = this->draft.random_tracks;
    if (mwnd != nullptr && mwnd->music_player != nullptr) {
        mwnd->music_player->SetRandom(this->draft.random_tracks);
        mwnd->music_player->SetPlayNotify(0);
    }

    // Allods 1
    tangar_cfg::a1_style = this->draft.a1_style;
    tangar_cfg::SetRawA1Cursors(this->draft.a1_cursors);
    tangar_cfg::SetRawA1Interface(this->draft.a1_interface);
    tangar_cfg::SetRawA1Windows(this->draft.a1_windows);
    tangar_cfg::SetRawA1Menu(this->draft.a1_menu);
    tangar_cfg::SetRawA1Terrain(this->draft.a1_terrain);
    tangar_cfg::SetRawA1Heal(this->draft.a1_heal);
    tangar_cfg::SetRawA1Sfx(this->draft.a1_sfx);
    tangar_cfg::SetRawA1MusicIntro(this->draft.a1_music_intro);
    tangar_cfg::SetRawA1Music(this->draft.a1_music);

    // System
    const bool old_russian = tangar_cfg::z_russian;
    if (this->draft.lang_mode == 0) {
        tangar_cfg::z_lang_override = false;
    } else {
        tangar_cfg::z_lang_override = true;
        tangar_cfg::z_russian = (this->draft.lang_mode == 2);
    }
    tangar_locale::DecideLanguage();
    if (tangar_cfg::z_russian != old_russian) {
        ReloadClientLanguage();
    }
    tangar_cfg::z_screendir = this->draft.z_screendir;
    if (tangar_cfg::z_screendir && !FsExists("screenshots")) {
        FsCreateDirectory("screenshots");
    }
    tangar_cfg::z_logsdir = this->draft.z_logsdir;
#ifdef A2TANGAR_HAT
    tangar_cfg::autoupdate = this->draft.autoupdate;
    tangar_cfg::menu_medallions = this->draft.menu_medallions;
    tangar_cfg::stats_based_level_selection = this->draft.stats_based_level_selection;
#endif

    // Controls
    tangar_keys::SetCurrent(this->draft.key_bindings);

    // Live in-game sync
    if (this->in_game && mwnd != nullptr && mwnd->vis_map_context != nullptr) {
        mwnd->vis_map_context->SendFormationMode(*g_settings.pFormationMode % 3);
        mwnd->vis_map_context->SendWimpyMode(*g_settings.pWimpyMode % 3);
        mwnd->vis_map_context->SendAutoCastSetting();
        if (g_settings.ShowTimeFlow != old_show_time_flow) {
            mwnd->vis_map_context->UpdateDayNightCycle(1);
        }
        if (tangar_cfg::map_edge != old_map_edge) {
            mwnd->vis_map_context->OnMapEdgeSettingChanged();
        }
        if (g_settings.Smoothing != old_smoothing ||
            g_Shadows != old_shadows ||
            g_Animation != old_animation ||
            g_Lightning != old_lightning) {
            mwnd->vis_map_context->force_full_redraw = 1;
            mwnd->vis_map_context->full_redraw_requested = 1;
        }
    }

    SaveSettings();
}

void SettingsWindow::RevertAudioPreview() {
    MainWindow* mwnd = GetMainWindow();
    g_SoundSettings.mus_pos = this->orig_mus_pos;
    g_SoundSettings.sfx_pos = this->orig_sfx_pos;
    g_SoundSettings.speech_pos = this->orig_speech_pos;
    g_SoundSettings.random = this->orig_random;
    g_SoundSettings.music_enabled = this->orig_music_enabled;

    if (mwnd != nullptr && mwnd->music_player != nullptr) {
        mwnd->music_player->SetPlayNotify(0);
        mwnd->music_player->SetRandom(this->orig_random);
        if (mwnd->music_player->GetState() != 2) {
            mwnd->music_player->SetVolume(this->orig_mus_pos);
        }
    }
}

void SettingsWindow::CloseDialog(uint32_t close_msg) {
    MainWindow* mwnd = GetMainWindow();
    bool go_main = this->return_to_main_menu;
    this->CancelKeyCapture();
    VisScreen::MsgProc(close_msg, 0, 0);
    if (go_main && mwnd != nullptr) {
        mwnd->PostMessage(MAIN_MSG_MAIN_MENU, 0, 0);
    }
}

int32_t SettingsWindow::MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) {
    MainWindow* mwnd = GetMainWindow();

    if (msg >= MSG_TAB_BASE && msg < MSG_TAB_BASE + kSettingsTabCount) {
        this->SwitchTab(static_cast<SettingsTab>(msg - MSG_TAB_BASE));
        return 1;
    }

    if (msg == MSG_KEYS_CAPTURED) {
        this->OnKeyCaptured(static_cast<uint32_t>(wparam), static_cast<uint8_t>(lparam));
        return 1;
    }

    if (msg == MSG_KEYS_CELL_CLICK) {
        this->keys_row = static_cast<int32_t>(lparam);
        this->keys_slot = static_cast<int32_t>(wparam);
        this->BeginKeyCapture();
        return 1;
    }

    if (msg == MSG_KEYS_CELL_UNBIND) {
        this->keys_row = static_cast<int32_t>(lparam);
        this->keys_slot = static_cast<int32_t>(wparam);
        this->UnbindSelectedKey();
        return 1;
    }

    if (msg == MSG_KEYS_CHANGE) {
        this->BeginKeyCapture();
        return 1;
    }

    if (msg == MSG_KEYS_UNBIND) {
        this->UnbindSelectedKey();
        return 1;
    }

    if (msg == MSG_KEYS_DEFAULT) {
        this->CancelKeyCapture();
        this->draft.key_bindings.ResetAction(this->SelectedKeyAction());
        this->ShowKeysHint();
        this->RefreshKeyList();
        return 1;
    }

    if (msg == MSG_KEYS_RESET_ALL) {
        this->CancelKeyCapture();
        this->draft.key_bindings = tangar_keys::KeyBindings::Defaults();
        this->ShowKeysHint();
        this->RefreshKeyList();
        return 1;
    }

    if (msg == VIS_MSG_LIST_ACTIVATE && wparam == ID_KEYS_LIST) {
        this->BeginKeyCapture();
        return 1;
    }

    if (msg == WM_KEYDOWN && this->HandleControlsKey(static_cast<uint32_t>(wparam))) {
        return 1;
    }

    if (msg == MSG_CYCLE_RESOLUTION) {
        this->ReadActiveTabIntoDraft();
        this->draft.res_preset = (this->draft.res_preset + 1) % (kResCustomIndex + 1);
        this->RefreshVideoDynamicControls();
        this->UpdateFooterStatus();
        return 1;
    }

    if (msg == MSG_CYCLE_PRESENTER) {
        this->ReadActiveTabIntoDraft();
        this->draft.presenter_idx = (this->draft.presenter_idx + 1) % kPresenterCount;
        this->RefreshVideoDynamicControls();
        this->UpdateFooterStatus();
        return 1;
    }

    if (msg == MSG_CYCLE_MAX_FPS) {
        this->ReadActiveTabIntoDraft();
        int32_t total = (this->draft.custom_max_fps != 0) ? (kFpsPresetCount + 1) : kFpsPresetCount;
        this->draft.max_fps_idx = (this->draft.max_fps_idx + 1) % total;
        this->RefreshVideoDynamicControls();
        this->UpdateFooterStatus();
        return 1;
    }

    if (msg == MSG_CYCLE_LANGUAGE) {
        this->ReadActiveTabIntoDraft();
        this->draft.lang_mode = (this->draft.lang_mode + 1) % 3;
        VisButton* lang_btn = static_cast<VisButton*>(this->FindChild(ID_SYS_LANG_BTN));
        if (lang_btn != nullptr) {
            lang_btn->caption = FormatLangLabel(this->draft.lang_mode);
            lang_btn->Redraw();
        }
        this->UpdateFooterStatus();
        return 1;
    }

    if (msg >= MSG_CYCLE_A1_BASE && msg < MSG_CYCLE_A1_BASE + 9) {
        this->ReadActiveTabIntoDraft();
        int32_t idx = static_cast<int32_t>(msg - MSG_CYCLE_A1_BASE);
        switch (idx) {
        case 0: this->draft.a1_cursors = CycleTriBool(this->draft.a1_cursors); break;
        case 1: this->draft.a1_interface = CycleTriBool(this->draft.a1_interface); break;
        case 2: this->draft.a1_windows = CycleTriBool(this->draft.a1_windows); break;
        case 3: this->draft.a1_menu = CycleTriBool(this->draft.a1_menu); break;
        case 4: this->draft.a1_terrain = CycleTriBool(this->draft.a1_terrain); break;
        case 5: this->draft.a1_heal = CycleTriBool(this->draft.a1_heal); break;
        case 6: this->draft.a1_sfx = CycleTriBool(this->draft.a1_sfx); break;
        case 7: this->draft.a1_music_intro = CycleTriBool(this->draft.a1_music_intro); break;
        case 8: this->draft.a1_music = CycleMusicMode(this->draft.a1_music); break;
        }
        this->RefreshAllods1DynamicControls();
        this->UpdateFooterStatus();
        return 1;
    }

    if (msg == MSG_RESTART_NOW) {
        this->ApplyAndSave();
        if (!tangar_cfg::RestartClient()) {
            this->CloseDialog(VIS_MSG_HIDE_SCREEN);
        }
        return 1;
    }

    if (msg == VIS_MSG_HIDE_SCREEN) {
        this->ApplyAndSave();
        this->CloseDialog(VIS_MSG_HIDE_SCREEN);
        return 1;
    }

    if (msg == VIS_MSG_CLOSE_SCREEN) {
        this->RevertAudioPreview();
        this->CloseDialog(VIS_MSG_CLOSE_SCREEN);
        return 1;
    }

    if (msg == VIS_MSG_MUSIC_POSITION) {
        return 1;
    }

    if (msg == VIS_MSG_MUSIC_ENABLE) {
        if (mwnd != nullptr && mwnd->music_player != nullptr) {
            g_SoundSettings.music_enabled = 1;
            mwnd->music_player->SetFadeout(0);
            if (this->track_index == mwnd->music_player->GetCurrentTrackIndex()) {
                mwnd->music_player->SetVolume(g_SoundSettings.mus_pos);
                mwnd->music_player->Play();
            } else {
                mwnd->music_player->OnEndTrack();
                mwnd->music_player->StartPlayTrack(this->track_index);
                mwnd->music_player->SetVolume(g_SoundSettings.mus_pos);
                mwnd->music_player->Play();
            }
        }
        return 1;
    }

    if (msg == VIS_MSG_MUSIC_DISABLE) {
        if (mwnd != nullptr && mwnd->music_player != nullptr) {
            int32_t state = mwnd->music_player->GetState();
            if (state == 2) {
                mwnd->music_player->OnEndTrack();
            }
            if (state == 1) {
                mwnd->music_player->BeginFadeOut(2000, 8000);
            }
            g_SoundSettings.music_enabled = 0;
        }
        return 1;
    }

    if (msg == VIS_MSG_SFX_TEST) {
        if (wparam == ID_AUD_SFX_VOL && g_SfxArray[sfx_id::volume_test] != nullptr) {
            g_SfxArray[sfx_id::volume_test]->Play(g_SoundSettings.sfx_pos, 0, 0, 220, 0);
        } else if (wparam == ID_AUD_SPEECH_VOL && SoundBank_fighter[0].select[1] != nullptr) {
            SoundBank_fighter[0].select[1]->Play(g_SoundSettings.speech_pos, 0, 0, 220, 0);
        }
        return 1;
    }

    if (msg == VIS_MSG_SET_OPTION) {
        switch (wparam) {
        case ID_VID_W_BOX:
        case ID_VID_H_BOX:
            this->OnCustomResolutionEdited();
            return 1;
        case ID_GP_SCROLL_SCRL: {
            this->draft.scroll_speed = static_cast<int32_t>(lparam);
            this->draft.scroll_touched = true;
            VisLabel* scr_lbl = static_cast<VisLabel*>(this->FindChild(ID_GP_SCROLL_LBL));
            if (scr_lbl != nullptr) {
                char buf[64];
                snprintf(buf, sizeof(buf), "%s: %d",
                    Str("scroll_speed", "Scroll speed"),
                    this->draft.scroll_speed);
                buf[sizeof(buf) - 1] = '\0';
                scr_lbl->text = buf;
                Rect rt = scr_lbl->ClientRectToScreen(scr_lbl->GetRect());
                this->DrawBackground(&rt);
                scr_lbl->Redraw();
            }
            return 1;
        }
        case ID_AUD_RANDOM:
            this->draft.random_tracks = static_cast<int32_t>(lparam);
            g_SoundSettings.random = this->draft.random_tracks;
            if (mwnd != nullptr && mwnd->music_player != nullptr) {
                mwnd->music_player->SetRandom(this->draft.random_tracks);
            }
            return 1;
        case ID_AUD_LIST:
            this->track_index = static_cast<int32_t>(lparam);
            return 1;
        case ID_AUD_MUS_VOL:
            if (mwnd != nullptr && mwnd->music_player != nullptr) {
                int32_t vol = ConvSliderToVolume(static_cast<int32_t>(lparam), g_SoundSettings.mus_pos_max);
                if (vol != mwnd->music_player->GetVolume()) {
                    g_SoundSettings.mus_pos = vol;
                    if (mwnd->music_player->GetState() != 2) {
                        mwnd->music_player->SetVolume(vol);
                    }
                }
            }
            return 1;
        case ID_AUD_SFX_VOL:
            g_SoundSettings.sfx_pos = ConvSliderToVolume(static_cast<int32_t>(lparam), g_SoundSettings.sfx_pos_max);
            PostMainWindowMessage(0x485, 0, 0);
            return 1;
        case ID_AUD_SPEECH_VOL:
            g_SoundSettings.speech_pos = ConvSliderToVolume(static_cast<int32_t>(lparam), g_SoundSettings.speech_pos_max);
            return 1;
        case ID_A1_MASTER:
            this->draft.a1_style = (lparam != 0);
            this->RefreshAllods1DynamicControls();
            this->UpdateFooterStatus();
            return 1;
        case ID_KEYS_LIST:
            if (static_cast<int32_t>(lparam) != this->keys_row) {
                this->CancelKeyCapture();
                this->keys_row = static_cast<int32_t>(lparam);
                this->ShowKeysHint();
            }
            return 1;
        default:
            this->ReadActiveTabIntoDraft();
            this->UpdateFooterStatus();
            return 1;
        }
    }

    int32_t res = VisScreen::MsgProc(msg, wparam, lparam);
    if (msg == WM_KEYDOWN && (wparam == VK_BACK || wparam == VK_DELETE)) {
        if (this->active_tab == SettingsTab::kVideo &&
            this->focus_obj != nullptr &&
            (this->focus_obj->GetId() == ID_VID_W_BOX || this->focus_obj->GetId() == ID_VID_H_BOX)) {
            this->OnCustomResolutionEdited();
        } else {
            this->ReadActiveTabIntoDraft();
            this->UpdateFooterStatus();
        }
    }
    return res;
}
