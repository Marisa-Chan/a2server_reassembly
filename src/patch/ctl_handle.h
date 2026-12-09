#pragma once

#include <deque>
#include <mutex>
#include <string>
#include <thread>

#include "../core/sync_event.h"

namespace tangar_ctl {

enum class ActionKind {
    Say,
    Cheat,
};

struct ControlAction {
    ActionKind kind;
    std::string caster;
    std::string text;
};

struct ControlState {
    std::thread control_thread;
    SyncEvent stop_event{true, false};
    std::mutex queue_mutex;
    std::deque<ControlAction> pending_actions;
    bool full_rights_override = false;
};

// Start/stop the background control-directory watcher thread
// (ported from srvmgr/ctl_handle.cpp and srvmgr.cpp DllMain).
void StartControlThread();
void StopControlThread();

// Drain queued say.* and cheat.* control actions on the main server thread.
void PollControlActions();

// True while PollControlActions is dispatching a cheat.* command on behalf of a
// named player (matching RunCommand(..., rights = 0xFFFFFFFF, console = false)).
bool IsFullRightsOverride();

} // namespace tangar_ctl
