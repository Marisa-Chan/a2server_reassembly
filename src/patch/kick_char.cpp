#include "kick_char.h"
#include "../director.h"

#include <string>

#include "flags.h"

#include "../game_app.h"
#include "../player.h"
#include "../players_list.h"
#include "../server.h"
#include "../unit.h"

// Port of the manager's zxmgr::Kick. The kick notice is suppressed for
// silent kicks and for invisible GMs (GMF_INVISIBLE), matching the patched
// server; the rest matches the earlier kick_char port.
void KickPlayer(Player* player, bool silent) {
    if (player == nullptr || player->is_ai) {
        return;
    }

    if (player->main_unit != nullptr) {
        g_Director->server->SaveCharacter(player->main_unit);
    }

    NetClientPeer* node = g_Director->net_main.GetClientByPlayerID(player->player_id);
    if (node != nullptr) {
        g_Director->net_main.DisconnectClient(node);
        g_Director->net_main.ProcessConnections();
    }

    if (!silent && (player->flags & GMF_INVISIBLE) != GMF_INVISIBLE) {
        g_Director->net_main.AnnouncePlayer(player);
    }
    player->drop_deadline_tick16 = (g_Director->server->tick16 > 1) ? (g_Director->server->tick16 - 1) : 1;
    g_Director->players->ProcessPlayerTimeouts();
}

// Port of zxmgr::KickAll / KickAllSilent: kick every non-AI player except
// `except_player` (may be null).
void TangarKickAll(Player* except_player, bool silent) {
    for (auto pos = g_Director->players->list.begin(); pos != g_Director->players->list.end();) {
        Player* other = *pos++;
        if (other != nullptr && other != except_player && !other->is_ai) {
            KickPlayer(other, silent);
        }
    }
}

// Port of zxmgr::Disconnect: save the character and drop the connection
// without the kick notice or the immediate player-list cleanup.
void DisconnectPlayer(Player* player) {
    if (player == nullptr || player->is_ai) {
        return;
    }

    g_Director->server->SaveCharacter(player->main_unit);

    NetClientPeer* node = g_Director->net_main.GetClientByPlayerID(player->player_id);
    if (node == nullptr) {
        return;
    }

    g_Director->net_main.AnnouncePlayer(player);
    g_Director->net_main.ProcessConnections();
}

// Port of zxmgr::FindByNickname: match a player by name; AI names are stored
// in CP-866 and get converted before comparing.
Player* FindPlayerByNickname(const char* nickname) {
    for (Player* other : g_Director->players->list) {
        if (other == nullptr) {
            continue;
        }
        std::string pl_nickname = other->name;
        if (other->is_ai) {
            // convert to cp-866
            for (size_t i = 0; i < pl_nickname.length(); i++) {
                uint8_t ch = pl_nickname[i];
                if (ch == 0xA8) {
                    ch = 0xF0;
                } else if (ch == 0xB8) {
                    ch = 0xF1;
                } else if (ch >= 0xC0 && ch <= 0xEF) {
                    ch -= 0x40;
                } else if (ch >= 0xF0 && ch <= 0xFF) {
                    ch -= 0x10;
                }
                pl_nickname[i] = (char)ch;
            }
        }

        if (pl_nickname == nickname) {
            return other;
        }
    }
    return nullptr;
}
