#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../vis_core.h"
#include "key_bindings.h"

class KeyBindingListBox;

enum class SettingsTab : int32_t {
    kVideo = 0,
    kGameplay = 1,
    kControls = 2,
    kAudio = 3,
    kAllods1 = 4,
    kSystem = 5,
};

constexpr int32_t kSettingsTabCount = 6;

// Unified tabbed settings dialog covering Video, Gameplay, Controls (key
// bindings), Audio, Allods 1 look-and-feel, and System properties. Persists
// everything into settings.conf.
class SettingsWindow : public VisWindow {
public:
    SettingsWindow(int32_t _id, int32_t l, int32_t t, int32_t r, int32_t b, SettingsTab initial_tab, bool return_to_main_menu);
    virtual ~SettingsWindow();

    virtual void OnCreate() override;
    virtual int32_t MsgProc(uint32_t msg, uintptr_t wparam, uintptr_t lparam) override;

private:
    struct Draft {
        // Video / client_config
        int32_t res_preset = 0; // 0 = Auto, 1..N-1 = fixed presets, N = Custom
        std::string custom_w = "1024";
        std::string custom_h = "768";
        bool window = false;
        int32_t presenter_idx = 0;
        int32_t max_fps_idx = 0;
        uint32_t custom_max_fps = 0; // preserved when migrating a non-preset cap
        bool r_fps = false;
        bool r_time = false;
        bool map_edge = false;

        // Retail graphics / HUD
        int32_t smoothing = 1;
        int32_t shadows = 1;
        int32_t lighting = 1;
        int32_t animation = 1;
        int32_t show_time_flow = 1;
        int32_t show_all_hp = 0;
        int32_t show_flying_hp = 0;
        int32_t message_colors = 0;

        // Gameplay
        int32_t game_speed = 4;
        int32_t scroll_speed = 97; // 0..100 slider (0 = slowest, 100 = fastest)
        bool scroll_touched = false;
        uint32_t orig_scroll_intv = 25;
        bool rclick_deselect = true;
        bool mission_dialogs = true;
        bool g_altchat = false;
        int32_t tips_mode = 1;
        int32_t clan_names = 1;
        int32_t formation_mode = 0;
        int32_t wimpy_mode = 0;
        int32_t autocast_tier = 1; // 0 = min, 1 = mid, 2 = max
        int32_t autocast_own = 1;
        int32_t autocast_allies = 0;
        int32_t autocast_neutral = 0;

        // Audio
        int32_t acknowledgement = 1;
        int32_t random_tracks = 0;

        // Allods 1 style
        bool a1_style = false;
        int8_t a1_cursors = 1;
        int8_t a1_interface = 1;
        int8_t a1_windows = -1;
        int8_t a1_menu = 1;
        int8_t a1_terrain = -1;
        int8_t a1_heal = -1;
        int8_t a1_sfx = -1;
        int8_t a1_music_intro = -1;
        int8_t a1_music = 2;

        // System
        int32_t lang_mode = 0; // 0 = Auto, 1 = English, 2 = Russian
        bool autoupdate = true;
        bool z_screendir = true;
        bool z_logsdir = true;
        bool menu_medallions = true;
        bool stats_based_level_selection = true;

        // Controls
        tangar_keys::KeyBindings key_bindings;
    };

    void CaptureInitialState();
    void SwitchTab(SettingsTab tab);
    void DestroyTabControls();
    void BuildActiveTab();
    void ReadActiveTabIntoDraft();
    void AddTabControl(CVisualObject* obj);

    void BuildVideoTab();
    void BuildGameplayTab();
    void BuildAudioTab();
    void BuildAllods1Tab();
    void BuildSystemTab();
    void BuildControlsTab();

    bool NeedsRestart() const;
    bool HasActiveCliOverride() const;
    void UpdateFooterStatus();
    void UpdateTabButtonStyles();
    void RedrawInterior();
    void OnCustomResolutionEdited();
    void RefreshVideoDynamicControls();
    void RefreshAllods1DynamicControls();

    // Controls tab
    tangar_keys::KeyAction SelectedKeyAction() const;
    void RefreshKeyList();
    void SetKeysInfo(const std::string& text);
    void ShowKeysHint();
    void BeginKeyCapture();
    void CancelKeyCapture();
    void OnKeyCaptured(uint32_t vk, uint8_t mods);
    void UnbindSelectedKey();
    bool HandleControlsKey(uint32_t vk);

    void ApplyAndSave();
    void RevertAudioPreview();
    void CloseDialog(uint32_t close_msg);

    static int32_t ConvVolumeToSlider(int32_t vol, int32_t max_val);
    static int32_t ConvSliderToVolume(int32_t pos, int32_t max_val);

    SettingsTab active_tab;
    bool return_to_main_menu;
    bool in_game;
    Draft initial;
    Draft draft;

    // Audio preview snapshot so Cancel cleanly restores volume/random/music state.
    int32_t orig_mus_pos = 0;
    int32_t orig_sfx_pos = 0;
    int32_t orig_speech_pos = 0;
    int32_t orig_random = 0;
    int32_t orig_music_enabled = 1;
    int32_t track_index = 0;

    std::vector<CVisualObject*> tab_controls;
    VisButton* tab_buttons[kSettingsTabCount] = {};
    VisLabel* status_label = nullptr;
    VisButton* restart_button = nullptr;

    // Controls tab state (the row/slot survive tab switches).
    KeyBindingListBox* keys_list = nullptr;
    VisLabel* keys_info = nullptr;
    int32_t keys_row = 0;
    int32_t keys_slot = 0;
    bool keys_capturing = false;
};
