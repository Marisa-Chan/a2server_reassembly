// Ported from srvmgr/ctl_handle.cpp and srvmgr.cpp (DllMain ThreadProc).

#include "ctl_handle.h"

#include "config_new.h"
#include "crash_filter.h"
#include "kick_char.h"
#include "tangar_log.h"

#include "../core/charset.h"
#include "../core/dir_finder.h"
#include "../core/fs_util.h"
#include "../core/sync_event.h"
#include "../director.h"
#include "../net.h"
#include "../player.h"
#include "../server.h"

#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tangar_ctl {

namespace {

void ConvertLineFromWin1251(std::string& s) {
    if (!s.empty() && s.back() == '\r') {
        s.pop_back();
    }
    if (!s.empty()) {
        Cp1251ToCp866Buf(s.c_str(), &s[0], s.size());
    }
}

std::vector<std::string> ReadLines(const std::string& filename) {
    std::vector<std::string> lines;
    std::ifstream f(FsResolvePath(filename).c_str());
    if (!f.is_open()) {
        return lines;
    }
    std::string line;
    while (std::getline(f, line)) {
        lines.push_back(line);
    }
    return lines;
}

void ControlThreadProc(Director* owner) {
    ScopedDirector director_guard(owner);
    ControlState& ctl = g_Director->ctl;

    try {
        if (ctl.stop_event.WaitFor(5000)) {
            return;
        }

        while (!ctl.stop_event.WaitFor(0)) {
            if (!g_Director->config.ControlDirectory.empty()) {
                std::string mask = FsJoinPath(g_Director->config.ControlDirectory, "*");
                for (const DirEntry& entry : FindMatchingFiles(mask)) {
                    if (entry.filename.empty() || entry.filename[0] == '.' || entry.is_directory) {
                        continue;
                    }
                    const std::string& full_path = entry.path;
                    std::string prefix = entry.filename;
                    size_t dot_pos = prefix.find('.');
                    if (dot_pos != std::string::npos) {
                        prefix.erase(dot_pos);
                    }

                    bool identified = true;
                    if (prefix == "say") {
                        std::vector<std::string> ll = ReadLines(full_path);
                        if (!ll.empty()) {
                            ConvertLineFromWin1251(ll[0]);
                            ControlAction act;
                            act.kind = ActionKind::Say;
                            act.text = ll[0];
                            std::lock_guard<std::mutex> lock(ctl.queue_mutex);
                            ctl.pending_actions.push_back(std::move(act));
                        }
                    } else if (prefix == "cheat") {
                        std::vector<std::string> ll = ReadLines(full_path);
                        if (!ll.empty()) {
                            ConvertLineFromWin1251(ll[0]);
                            ControlAction act;
                            act.kind = ActionKind::Cheat;
                            if (ll.size() == 1) {
                                act.text = ll[0];
                            } else {
                                ConvertLineFromWin1251(ll[1]);
                                act.caster = ll[0];
                                act.text = ll[1];
                            }
                            std::lock_guard<std::mutex> lock(ctl.queue_mutex);
                            ctl.pending_actions.push_back(std::move(act));
                        }
                    } else {
                        identified = false;
                    }

                    if (identified) {
                        FsRemoveFile(full_path.c_str());
                    }
                }
            }

            if (ctl.stop_event.WaitFor(100)) {
                break;
            }
        }
    } catch (const std::exception& ex) {
        tangar_crash::LogHostEvent("Unhandled std::exception in ControlThreadProc (server_id=%u): %s",
                                   static_cast<unsigned>(g_Director->config.ServerID), ex.what());
        tangar_crash::WriteDiagnostic("Unhandled std::exception in ControlThreadProc");
    } catch (...) {
        tangar_crash::LogHostEvent("Unhandled unknown C++ exception in ControlThreadProc (server_id=%u)",
                                   static_cast<unsigned>(g_Director->config.ServerID));
        tangar_crash::WriteDiagnostic("Unhandled unknown C++ exception in ControlThreadProc");
    }
}

} // namespace

void StartControlThread() {
    ControlState& ctl = g_Director->ctl;
    if (ctl.control_thread.joinable()) {
        return;
    }

    Director* owner = g_Director;
    ctl.stop_event.Reset();
    ctl.control_thread = std::thread(&ControlThreadProc, owner);
}

void StopControlThread() {
    ControlState& ctl = g_Director->ctl;
    ctl.stop_event.Set();
    if (ctl.control_thread.joinable()) {
        ctl.control_thread.join();
    }
}

void PollControlActions() {
    if (g_Director->server == nullptr) {
        return;
    }

    ControlState& ctl = g_Director->ctl;
    std::deque<ControlAction> batch;
    {
        std::lock_guard<std::mutex> lock(ctl.queue_mutex);
        if (ctl.pending_actions.empty()) {
            return;
        }
        batch.swap(ctl.pending_actions);
    }

    for (const ControlAction& act : batch) {
        if (act.kind == ActionKind::Say) {
            PrintfChat("[ctl] %s", act.text.c_str());
            g_Director->net_main.AnnouncePlayerName(act.text.c_str(), nullptr);
        } else if (act.kind == ActionKind::Cheat) {
            if (!act.caster.empty()) {
                Player* pp = FindPlayerByNickname(act.caster.c_str());
                if (pp != nullptr) {
                    Printf("[ctl] %s: %s", act.caster.c_str(), act.text.c_str());
                    ctl.full_rights_override = true;
                    g_Director->server->CheatCommand(pp, act.text);
                    ctl.full_rights_override = false;
                }
            } else {
#ifndef A2TANGAR_HAT
                // The retail cheat interpreter dereferences the player, so a
                // command without a caster line needs the Tangar one.
                Printf("[ctl] ignored a command without a player: %s", act.text.c_str());
#else
                Printf("[ctl] <server>: %s", act.text.c_str());
                g_Director->server->CheatCommand(nullptr, act.text);
#endif
            }
        }
    }
}

bool IsFullRightsOverride() {
    return g_Director->ctl.full_rights_override;
}

} // namespace tangar_ctl
