#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Player;

// UI log filter categories (file logs always receive every message).
enum class ServerLogCategory : uint8_t {
    kAll = 0,
    kChat = 1,
};

// Snapshot of server control availability and shutdown timer state.
// All text fields use the game's internal CP866 encoding.
struct ServerControlState {
    bool server_active = false;
    bool can_disconnect_hat = false;
    bool can_kick_player = false;
    bool can_change_speed = false;
    bool can_shutdown_now = false;
    bool can_edit_shutdown_delay = false;
    bool can_cancel_shutdown = false;
    bool shutdown_scheduled = false;
    int32_t shutdown_remaining_ms = 0x7FFFFFFF;
    int32_t game_speed = 0;
    std::string shutdown_countdown_text;

    bool CanStartShutdownTimer(int32_t delay_minutes) const;
};

// Entry in the list of connected human players (CP866 strings).
struct ServerPlayerEntry {
    uint16_t player_id = 0;
    std::string name;
    bool is_logged_in = false;
    std::string display_name;
};

// Detailed stats for a single selected human player (CP866 strings).
struct ServerPlayerDetails {
    bool valid = false;
    uint16_t player_id = 0;
    std::string name;
    std::string hat_login;
    std::string address;
    uint32_t hat_player_id = 0;
    uint32_t flags = 0;
    uint32_t monster_kills = 0;
    uint32_t player_kills = 0;
    int32_t frags = 0;
    uint32_t deaths = 0;
    int32_t money = 0;
    int32_t pos_x = 0;
    int32_t pos_y = 0;
    std::string connected_time;
    std::string bandwidth;
    std::string formatted_text;
};

// Summary snapshot of the running map/server state (CP866 strings).
struct ServerStatusSnapshot {
    bool has_world = false;
    int32_t human_players = 0;
    int32_t total_units = 0;
    int32_t buildings = 0;
    int32_t map_units = 0;
    int32_t sacks = 0;
    int32_t last_window_load = 0;
    int32_t avg_load = 0;
    std::string map_name;
    int32_t game_speed = 0;
    std::string speed_name;
    std::string formatted_text;
};

// UI-agnostic controller for dedicated/hosted server administration.
// Encapsulates all control actions, console commands, shutdown countdown logic,
// and state/status snapshots so any UI backend (Win32, TUI, SDL/ImGui, headless)
// can drive or inspect the server without touching game internals directly.
class ServerControls {
public:
    static constexpr int32_t kNoShutdownScheduled = 0x7FFFFFFF;
    static constexpr int32_t kMinShutdownDelayMinutes = 1;
    static constexpr int32_t kMaxShutdownDelayMinutes = 99;
    // CP866: "Server restart! Ready? Перезагрузка сервера! Готовы?"
    static constexpr const char* kRestartWarningMessageCp866 =
        "Server restart! Ready? \x8f\xa5\xe0\xa5\xa7\xa0\xa3\xe0\xe3\xa7\xaa\xa0 \xe1\xa5\xe0\xa2\xa5\xe0\xa0! \x83\xae\xe2\xae\xa2\xeb?";

    ServerControls() = default;

    // Control actions
    bool SpeedDown(); // 49544c (client: 499d05)
    bool SpeedUp(); // 49549b (client: 499d2f)
    bool SetSpeed(int32_t speed);
    bool KickPlayerByIndex(int32_t human_index); // 4954ea (client: 499d59)
    bool KickPlayerById(uint32_t player_id);
    bool KickPlayer(Player* player);
    bool DisconnectHat(); // 495774 / 495743 (client: none)
    void NextMap();
    void ShutdownNow(); // 4957ad / 495010 (client: none)
    bool StartShutdownTimer(int32_t minutes); // 4957e2 (client: none)
    void CancelShutdownTimer(); // 49583e (client: none)
    bool SetDefaultShutdownDelay(int32_t minutes);
    int32_t GetDefaultShutdownDelay() const;

    // Advance the scheduled shutdown countdown by elapsed_ms (called once per 16 ticks).
    void TickShutdownCountdown(int32_t elapsed_ms);

    // Execute a server console line (chat announcement or '#' command), CP866-encoded.
    void ExecuteConsoleInput(const char* text_cp866); // 494f0b (client: 499a66)

    // Broadcast the bilingual server restart warning to connected players.
    void SendRestartWarning();

    // State & status queries
    ServerControlState GetControlState(bool has_selected_player) const; // 49585b (client: none)
    ServerStatusSnapshot GetStatusSnapshot() const; // 484259 (client: 487ef5)
    std::vector<ServerPlayerEntry> GetHumanPlayers() const; // 484259 (client: 487ef5)
    ServerPlayerDetails GetPlayerDetailsByIndex(int32_t human_index) const; // 484259 (client: 487ef5)
    ServerPlayerDetails GetPlayerDetailsById(uint32_t player_id) const;

    static bool IsValidShutdownDelay(int32_t minutes);
    static std::string FormatShutdownCountdown(int32_t remaining_ms);

private:
    Player* FindHumanPlayerByIndex(int32_t human_index) const;
    Player* FindHumanPlayerById(uint32_t player_id) const;
    ServerPlayerDetails BuildPlayerDetails(Player* player) const;
};
