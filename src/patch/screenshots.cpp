// Ported from srvmgr/screenshots.cpp.

#include "screenshots.h"

#include <ctime>
#include <vector>

#include "../director.h"
#include "config_new.h"

uint32_t ClientScreenshot_Enqueue(Player* gm, Player* target) {
    uint32_t now = static_cast<uint32_t>(time(nullptr));
    // Evict stale unanswered requests older than 120 seconds.
    for (auto it = g_Director->screenshots.begin(); it != g_Director->screenshots.end(); ) {
        if (now > it->RequestedAt && now - it->RequestedAt > 120) {
            it = g_Director->screenshots.erase(it);
        } else {
            ++it;
        }
    }
    ClientScreenshot cs;
    cs.SourcePlayer = gm;
    cs.TargetPlayer = target;
    cs.RequestedAt = now;
    cs.UID = (static_cast<uint32_t>(g_Director->config.IPAddressP) << 16) | ((++g_Director->screenshot_uid) & 0xFFFFu);
    g_Director->screenshots.push_back(cs);
    return cs.UID;
}

ClientScreenshot* ClientScreenshot_FindByUID(uint32_t uid) {
    for (ClientScreenshot& cs : g_Director->screenshots) {
        if (cs.UID == uid) {
            return &cs;
        }
    }
    return nullptr;
}

void ClientScreenshot_Drop(uint32_t uid) {
    for (auto it = g_Director->screenshots.begin(); it != g_Director->screenshots.end();) {
        if (it->UID == uid) {
            it = g_Director->screenshots.erase(it);
        } else {
            ++it;
        }
    }
}

void ClientScreenshot_DropPlayer(Player* player) {
    for (auto it = g_Director->screenshots.begin(); it != g_Director->screenshots.end(); ) {
        if (it->SourcePlayer == player) {
            it->SourcePlayer = nullptr;
        }
        if (it->TargetPlayer == player) {
            // Target disconnected: screenshot can never complete, drop immediately.
            it = g_Director->screenshots.erase(it);
            continue;
        }
        if (it->SourcePlayer == nullptr && it->TargetPlayer == nullptr) {
            it = g_Director->screenshots.erase(it);
            continue;
        }
        ++it;
    }
}
