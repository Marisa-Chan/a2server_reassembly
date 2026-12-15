#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace chat_complete {

struct TabCompleteState {
    bool active = false;
    std::string prefix;
    std::vector<std::string> matches;
    size_t index = 0;
    std::string last_result;

    void Reset();
};

struct CompletionContext {
    uint32_t gm_flags = 0;
    bool is_hat_session = false;
    const std::vector<std::string>* mob_names = nullptr;
    const std::vector<std::string>* summon_names = nullptr;
};

// Complete a '#'-prefixed chat line (cheat commands and command arguments like
// '#q <mob>', '#autobuff <spell>', '#diplomacy <mode>', '#summon <unit>').
// Returns true if the line was handled as a command completion (so caller
// should NOT fall back to player-name completion).
bool CompleteChatCommand(std::string& line, TabCompleteState& state, const CompletionContext& ctx);

// Convenience wrapper that populates CompletionContext from game globals
// (GetGameDataRes(), tangar_quests::AllNormalizedMobNames).
bool CompleteChatCommandFromGame(std::string& line, TabCompleteState& state, uint32_t gm_flags, bool is_hat_session);

} // namespace chat_complete
