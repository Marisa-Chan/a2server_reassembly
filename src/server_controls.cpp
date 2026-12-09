#include "server_controls.h"
#include "director.h"

#include "buildings_list.h"
#include "core/int_size.h"
#include "core/map_util.h"
#include "core/str_util.h"
#include "game_app.h"
#include "main_window.h"
#include "net.h"
#include "perf.h"
#include "patch/config_new.h"
#include "patch/tangar_log.h"
#include "patch/tangar_utils.h"
#include "player.h"
#include "players_list.h"
#include "sack.h"
#include "server.h"
#include "txtfile.h"
#include "unit.h"
#include "unit_list.h"

#ifndef A2CLIENT
#include "patch/kick_char.h"
#endif

bool ServerControlState::CanStartShutdownTimer(int32_t delay_minutes) const {
    return this->server_active && !this->shutdown_scheduled &&
           ServerControls::IsValidShutdownDelay(delay_minutes);
}

ServerControls::ServerControls(MainWindow* owner) : owner_(owner) {
}

void ServerControls::SetOwner(MainWindow* owner) {
    this->owner_ = owner;
}

MainWindow* ServerControls::ResolveMainWindow() const {
    if (this->owner_ != nullptr) {
        return this->owner_;
    }
    return GetMainWindow();
}

bool ServerControls::IsValidShutdownDelay(int32_t minutes) {
    return minutes >= kMinShutdownDelayMinutes && minutes <= kMaxShutdownDelayMinutes;
}

std::string ServerControls::FormatShutdownCountdown(int32_t remaining_ms) {
    if (remaining_ms == kNoShutdownScheduled) {
        return "";
    }
    if (remaining_ms < 0) {
        remaining_ms = 0;
    }
    return StrFormat("T-%d:%02d", remaining_ms / 60000, (remaining_ms / 1000) % 60);
}

// 49544c (client: 499d05)
bool ServerControls::SpeedDown() {
    MainWindow* main_wnd = this->ResolveMainWindow();
    if (main_wnd == nullptr) {
        return false;
    }
    return this->SetSpeed(main_wnd->game_speed - 1);
}

// 49549b (client: 499d2f)
bool ServerControls::SpeedUp() {
    MainWindow* main_wnd = this->ResolveMainWindow();
    if (main_wnd == nullptr) {
        return false;
    }
    return this->SetSpeed(main_wnd->game_speed + 1);
}

bool ServerControls::SetSpeed(int32_t speed) {
    MainWindow* main_wnd = this->ResolveMainWindow();
    if (main_wnd == nullptr) {
        return false;
    }
    if (main_wnd->SetSpeed(speed) != 0) {
        g_Director->server_config.game_speed = main_wnd->game_speed;
        g_Director->net_main.SendGameInfo(g_Director->server_config.game_speed, nullptr);
        return true;
    }
    return false;
}

Player* ServerControls::FindHumanPlayerByIndex(int32_t human_index) const {
    if (human_index < 0 || g_Director->players == nullptr) {
        return nullptr;
    }

    int32_t index = 0;
    for (Player* player : g_Director->players->list) {
        if (player->is_ai == 0) {
            if (index == human_index) {
                return player;
            }
            ++index;
        }
    }
    return nullptr;
}

Player* ServerControls::FindHumanPlayerById(uint32_t player_id) const {
    if (g_Director->players == nullptr) {
        return nullptr;
    }

    for (Player* player : g_Director->players->list) {
        if (player->is_ai == 0 && player->player_id == player_id) {
            return player;
        }
    }
    return nullptr;
}

// 4954ea (client: 499d59)
bool ServerControls::KickPlayerByIndex(int32_t human_index) {
    if (g_Director->server == nullptr) {
        return false;
    }
    Player* player = this->FindHumanPlayerByIndex(human_index);
    return this->KickPlayer(player);
}

bool ServerControls::KickPlayerById(uint32_t player_id) {
    if (g_Director->server == nullptr) {
        return false;
    }
    Player* player = this->FindHumanPlayerById(player_id);
    return this->KickPlayer(player);
}

bool ServerControls::KickPlayer(Player* player) {
    if (g_Director->server == nullptr || player == nullptr) {
        return false;
    }

    LogMessage("Player " + player->name + " kicked from server");

#ifdef A2CLIENT
    NetClientPeer* node = g_Director->net_main.GetClientByPlayerID(player->player_id);
    if (node == nullptr) {
        return false;
    }

    g_Director->net_main.DisconnectClient(node);
    g_Director->net_main.ProcessConnections();
    g_Director->net_main.AnnouncePlayer(player);

    player->drop_deadline_tick16 = g_Director->server->tick16 - 1;

    g_Director->players->ProcessPlayerTimeouts();
#else
    ::KickPlayer(player);
#endif
    return true;
}

// 495774 / 495743 (client: none)
bool ServerControls::DisconnectHat() {
    if (g_Director->server != nullptr && !g_Director->hat_ll_driver.IsListen()) {
        g_Director->server->hat_disconnect_tick = 1;
        return true;
    }
    return false;
}

// 4957ad / 495010 (client: none)
void ServerControls::ShutdownNow() {
    MainWindow* main_wnd = this->ResolveMainWindow();
    if (g_Director->server != nullptr) {
        g_Director->server->KickAllPlayers();
    }
    if (main_wnd != nullptr) {
        main_wnd->shutdown_pending = 1;
    }
}

// 4957e2 (client: none)
bool ServerControls::StartShutdownTimer(int32_t minutes) {
    if (!ServerControls::IsValidShutdownDelay(minutes)) {
        return false;
    }
    g_Director->server_config.shutdown_delay = minutes;
    g_Director->shutdown_in = minutes * 60000;
    return true;
}

// 49583e (client: none)
void ServerControls::CancelShutdownTimer() {
    g_Director->shutdown_in = kNoShutdownScheduled;
}

bool ServerControls::SetDefaultShutdownDelay(int32_t minutes) {
    if (!ServerControls::IsValidShutdownDelay(minutes)) {
        return false;
    }
    g_Director->server_config.shutdown_delay = minutes;
    return true;
}

int32_t ServerControls::GetDefaultShutdownDelay() const {
    return g_Director->server_config.shutdown_delay;
}

void ServerControls::TickShutdownCountdown(int32_t elapsed_ms) {
    if (g_Director->shutdown_in == kNoShutdownScheduled) {
        return;
    }

    // Server shutdown notifications (message 0x0D).
    if (g_Director->shutdown_in < 6000000 && g_Director->shutdown_in > 1000) { // > 1 second
        if ((g_Director->shutdown_in % 60000) < elapsed_ms) {
            if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
                g_Director->net_main.SendTeamNotify(0x0D, g_Director->shutdown_in / 1000, nullptr);
            }
        }

        if (g_Director->shutdown_in < 60000) {
            if ((g_Director->shutdown_in % 15000) < elapsed_ms) {
                if (g_Director->server_config.gameType == GAME_TYPE_COOPERATIVE) {
                    g_Director->net_main.SendTeamNotify(0x0D, g_Director->shutdown_in / 1000, nullptr);
                }
            }
        }
    }

    g_Director->shutdown_in -= elapsed_ms;

    if (g_Director->shutdown_in < 0) {
        g_Director->shutdown_in = 0;
        this->ShutdownNow();
    }
}

// 494f0b (client: 499a66)
void ServerControls::ExecuteConsoleInput(const char* text_cp866) {
    if (text_cp866 == nullptr) {
        return;
    }

#ifndef A2CLIENT
    if (text_cp866[0] != '#') {
        std::string msg_str = StrFormat("<server>: %s", text_cp866);
        PrintfChat("%s", msg_str.c_str());
        g_Director->net_main.AnnouncePlayerName(msg_str, nullptr);
    } else {
        if (text_cp866[1] == '!' || text_cp866[1] == '@') {
            PrintfChat("<server>: %s", text_cp866);
        } else {
            Printf("<server>: %s", text_cp866);
        }
        std::string cmd_lower = ToLower(Trim(std::string(text_cp866)));
        if (cmd_lower == "#perf" || cmd_lower == "#perf on" || cmd_lower == "#perf off") {
            bool enable = (cmd_lower == "#perf") ? !g_Director->server_perf.IsEnabled() : (cmd_lower == "#perf on");
            g_Director->server_perf.SetEnabled(enable);
            Printf("[PERF] Tracing %s (10s window).", enable ? "enabled" : "disabled");
            return;
        }
        if (cmd_lower == "#astar" || cmd_lower == "#astar on" || cmd_lower == "#astar off") {
            bool enable = (cmd_lower == "#astar") ? !g_Director->server_config.astar_pathfinding : (cmd_lower == "#astar on");
            g_Director->server_config.astar_pathfinding = enable;
            Printf("[PATH] A* pathfinding %s.", enable ? "enabled" : "disabled");
            return;
        }
        if (g_Director->server != nullptr) {
#ifdef A2TANGAR_HAT
            g_Director->server->CheatCommand(nullptr, std::string(text_cp866));
#else
            // The retail cheat interpreter dereferences the player, so a console
            // command runs as the local host player - the one the retail rules
            // give the admin commands. Without one (dedicated server) it is logged
            // and dropped.
            Player* console_player = nullptr;
            for (NetClientPeer* cli : g_Director->net_main.active_connects) {
                if (cli->is_local_player != 0 && g_Director->players != nullptr) {
                    console_player = g_Director->players->FindById(cli->player_id);
                    break;
                }
            }
            if (console_player != nullptr) {
                g_Director->server->CheatCommand(console_player, std::string(text_cp866));
            } else {
                Printf("Console command ignored, there is no local player to run it as: %s", text_cp866);
            }
#endif
        }
    }
#else
    g_Director->net_main.AnnouncePlayerName(text_cp866, nullptr);
    PostConsoleLine(text_cp866, ServerLogCategory::kChat);
#endif
}

// 49585b (client: none)
ServerControlState ServerControls::GetControlState(bool has_selected_player) const {
    ServerControlState state;
    MainWindow* main_wnd = this->ResolveMainWindow();

    if (g_Director->server == nullptr) {
        return state;
    }

    state.server_active = true;
    state.can_disconnect_hat = (!g_Director->hat_ll_driver.IsListen() && g_Director->server->hat_disconnect_tick != 1);
    state.can_kick_player = has_selected_player;
    state.can_change_speed = (g_Director->server->has_world_state != 0);
    state.can_shutdown_now = (main_wnd == nullptr || main_wnd->shutdown_pending == 0);
    state.shutdown_scheduled = (g_Director->shutdown_in < kNoShutdownScheduled);
    state.can_edit_shutdown_delay = !state.shutdown_scheduled;
    state.can_cancel_shutdown = state.shutdown_scheduled;
    state.shutdown_remaining_ms = g_Director->shutdown_in;
    state.game_speed = (main_wnd != nullptr) ? main_wnd->game_speed : g_Director->server_config.game_speed;
    state.shutdown_countdown_text = ServerControls::FormatShutdownCountdown(g_Director->shutdown_in);
    return state;
}

// 484259 (client: 487ef5)
ServerStatusSnapshot ServerControls::GetStatusSnapshot() const {
    ServerStatusSnapshot snapshot;
    MainWindow* main_wnd = this->ResolveMainWindow();

    if (g_Director->server == nullptr || main_wnd == nullptr) {
        return snapshot;
    }

    int32_t avg_load = 0;
    if (g_Director->server->tic16 != 0) {
        avg_load = g_Director->server->total_ms / g_Director->server->tic16 / 10;
    }

    snapshot.last_window_load = g_Director->server->last_window_ms / 10;
    snapshot.avg_load = avg_load;
    snapshot.map_name = main_wnd->current_map_name;
    snapshot.game_speed = main_wnd->game_speed;
    snapshot.speed_name = txt_main.GetLine(108 + main_wnd->game_speed);

    if (g_Director->server->object_lists != nullptr && g_Director->server->object_lists->sack_list != nullptr) {
        snapshot.has_world = true;
        snapshot.human_players = g_Director->players->CountHumanPlayers();
        snapshot.total_units = IntSize(g_Director->server_units->unit_list);
        snapshot.buildings = IntSize(*g_Director->server->object_lists->building_list);
        snapshot.map_units = IntSize(g_Director->server->object_lists->units_list->unit_list);
        snapshot.sacks = IntSize(g_Director->server->object_lists->sack_list->list);
        snapshot.formatted_text = StrFormat(
            txt_patch.GetLine(66),
            snapshot.human_players,
            snapshot.total_units,
            snapshot.buildings,
            snapshot.map_units,
            snapshot.sacks,
            snapshot.last_window_load,
            snapshot.avg_load,
            snapshot.map_name.c_str(),
            snapshot.speed_name.c_str());
    }

    return snapshot;
}

// 484259 (client: 487ef5)
std::vector<ServerPlayerEntry> ServerControls::GetHumanPlayers() const {
    std::vector<ServerPlayerEntry> result;
    if (g_Director->players == nullptr) {
        return result;
    }

    for (Player* pl : g_Director->players->list) {
        if (pl->is_ai == 0) {
            ServerPlayerEntry entry;
            entry.player_id = pl->player_id;
            entry.name = pl->name;
            entry.is_logged_in = (pl->is_logged_in != 0);
            entry.display_name = entry.is_logged_in ? pl->name : ("(-)" + pl->name);
            result.push_back(std::move(entry));
        }
    }
    return result;
}

ServerPlayerDetails ServerControls::BuildPlayerDetails(Player* selpl) const {
    ServerPlayerDetails details;
    if (selpl == nullptr) {
        return details;
    }

    details.valid = true;
    details.player_id = selpl->player_id;
    details.name = selpl->name;
    details.hat_player_id = selpl->hat_player_id;
    details.flags = selpl->flags;
    details.monster_kills = selpl->monster_kills;
    details.player_kills = selpl->player_kills;
    details.frags = selpl->frags;
    details.deaths = selpl->deaths;
    details.money = selpl->money;

    NetClientPeer* con = g_Director->net_main.GetClientByPlayerID(selpl->player_id);
    if (con != nullptr) {
        uint32_t conid = con->GetUid();
        if (g_Director->ll_driver.GetProvider() == PROVIDER_HAT_TCP) {
            con = g_Director->net_main.GetClientByLowUid(conid & 0x3fff);
            if (con != nullptr) {
                details.hat_login = con->str;
                details.address = reinterpret_cast<const char*>(con->buf);
            }
        }
        ConnStatInfo* stat = nullptr;
        if (MapLookup(g_Director->net_main.client_stat, conid, stat)) {
            details.connected_time = StrFormat("%d:%02d:%02d", stat->time / 3600, (stat->time % 3600) / 60, stat->time % 60);

            int32_t avg_bs = 0;
            if (stat->time != 0) {
                avg_bs = stat->total_bytes / stat->time;
            }
            details.bandwidth = StrFormat("%d/%d/%d", stat->cur_bs, avg_bs, stat->max_bs);
        }
    }

    if (selpl->main_unit != nullptr && selpl->main_unit->position != nullptr) {
        details.pos_x = selpl->main_unit->position->GetX();
        details.pos_y = selpl->main_unit->position->GetY();
    }

    details.formatted_text = StrFormat(
        txt_patch.GetLine(67),
        details.name.c_str(), "\n",
        details.hat_login.c_str(), "\n",
        details.address.c_str(), "\n",
        details.hat_player_id, details.flags, "\n",
        static_cast<int16_t>(details.player_id), "\n",
        details.monster_kills, "\n",
        details.player_kills, "\n",
        details.frags, "\n",
        details.deaths, "\n",
        details.money, "\n",
        details.pos_x, details.pos_y, "\n",
        details.connected_time.c_str(), "\n",
        details.bandwidth.c_str());

    return details;
}

// 484259 (client: 487ef5)
ServerPlayerDetails ServerControls::GetPlayerDetailsByIndex(int32_t human_index) const {
    return this->BuildPlayerDetails(this->FindHumanPlayerByIndex(human_index));
}

ServerPlayerDetails ServerControls::GetPlayerDetailsById(uint32_t player_id) const {
    return this->BuildPlayerDetails(this->FindHumanPlayerById(player_id));
}
