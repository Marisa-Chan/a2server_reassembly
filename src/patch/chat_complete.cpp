#include "chat_complete.h"

#include <algorithm>
#include <cctype>

#include "flags.h"
#include "quest_filters.h"

#include "../game_app.h" 
#include "../table.h"

namespace chat_complete {

namespace {

char ToLowerAscii(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

std::string ToLowerStr(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = ToLowerAscii(c);
    }
    return out;
}

std::string NormalizeMobFilter(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c == '-') {
            c = '_';
        } else {
            c = ToLowerAscii(c);
        }
    }
    return out;
}

bool StartsWithNoCase(const std::string& str, const std::string& prefix_lower) {
    if (str.size() < prefix_lower.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix_lower.size(); i++) {
        if (ToLowerAscii(str[i]) != prefix_lower[i]) {
            return false;
        }
    }
    return true;
}

bool ContainsNoCase(const std::string& str, const std::string& needle_lower) {
    if (needle_lower.empty()) {
        return true;
    }
    return ToLowerStr(str).find(needle_lower) != std::string::npos;
}

bool LessNoCase(const std::string& a, const std::string& b) {
    const size_t limit = (std::min)(a.size(), b.size());
    for (size_t i = 0; i < limit; i++) {
        const char ca = ToLowerAscii(a[i]);
        const char cb = ToLowerAscii(b[i]);
        if (ca != cb) {
            return ca < cb;
        }
    }
    if (a.size() != b.size()) {
        return a.size() < b.size();
    }
    return a < b;
}

std::string LongestCommonPrefixNoCase(const std::vector<std::string>& matches) {
    if (matches.empty()) {
        return std::string();
    }
    std::string lcp = matches[0];
    for (size_t i = 1; i < matches.size(); i++) {
        size_t len = 0;
        const size_t limit = (std::min)(lcp.size(), matches[i].size());
        while (len < limit && ToLowerAscii(lcp[len]) == ToLowerAscii(matches[i][len])) {
            len++;
        }
        lcp.resize(len);
        if (lcp.empty()) {
            break;
        }
    }
    return lcp;
}

void SortAndDedupe(std::vector<std::string>& items) {
    std::sort(items.begin(), items.end(), LessNoCase);
    items.erase(std::unique(items.begin(), items.end()), items.end());
}

void ApplyMatches(std::string& line,
                  const std::string& prefix,
                  const std::string& normalized_query,
                  std::vector<std::string> matches,
                  bool is_substring_fallback,
                  TabCompleteState& state) {
    if (matches.empty()) {
        state.Reset();
        return;
    }

    SortAndDedupe(matches);

    if (matches.size() == 1) {
        line = prefix + matches[0];
        state.Reset();
        return;
    }

    const std::string lcp = LongestCommonPrefixNoCase(matches);
    bool use_lcp = false;
    if (lcp.size() > normalized_query.size()) {
        if (!is_substring_fallback) {
            use_lcp = true;
        } else if (ContainsNoCase(lcp, normalized_query)) {
            use_lcp = true;
        }
    }

    if (use_lcp) {
        line = prefix + lcp;
        state.Reset();
        return;
    }

    // Already at the longest common prefix (or diverging substring matches):
    // cycle through candidates on consecutive Tab presses.
    size_t start_idx = 0;
    if (ToLowerStr(matches[0]) == normalized_query && matches.size() > 1) {
        start_idx = 1;
    }

    line = prefix + matches[start_idx];
    state.active = true;
    state.prefix = prefix;
    state.matches = std::move(matches);
    state.index = start_idx;
    state.last_result = line;
}

std::vector<std::string> FilterPrefix(const std::vector<std::string>& candidates, const std::string& query_lower) {
    std::vector<std::string> matches;
    for (const std::string& cand : candidates) {
        if (StartsWithNoCase(cand, query_lower)) {
            matches.push_back(cand);
        }
    }
    return matches;
}

bool HasGmFlag(const CompletionContext& ctx, uint32_t flag) {
    if (!ctx.is_hat_session) {
        return true;
    }
    if ((ctx.gm_flags & 0xFF000000u) != GMF_ANY) {
        return false;
    }
    if (flag == GMF_ANY) {
        return true;
    }
    return (ctx.gm_flags & (flag & 0x00FFFFFFu)) != 0;
}

std::vector<std::string> GetAvailableCommands(const CompletionContext& ctx) {
    std::vector<std::string> cmds;
#ifdef A2TANGAR_HAT
    // Player-facing commands (available to everyone).
    cmds.push_back("#autobuff");
    cmds.push_back("#diplomacy");
    cmds.push_back("#fren");
    cmds.push_back("#hell");
    cmds.push_back("#mapinfo");
    cmds.push_back("#quest");
    cmds.push_back("#quest_state");
    cmds.push_back("#reborn");
    cmds.push_back("#treasure");
    cmds.push_back("#version");
    cmds.push_back("#vote_map");

    // GM commands (gated by GMF_* permissions when connected via hat).
    if (HasGmFlag(ctx, GMF_ANY)) {
        cmds.push_back("#check_cell");
    }
    if (HasGmFlag(ctx, GMF_CMD_INFO)) {
        cmds.push_back("#hide map");
        cmds.push_back("#info");
        cmds.push_back("#locate");
        cmds.push_back("#show map");
    }
    if (HasGmFlag(ctx, GMF_CMD_KILL)) {
        cmds.push_back("#kill");
        cmds.push_back("#killai");
        cmds.push_back("#killall");
        cmds.push_back("#murder");
    }
    if (HasGmFlag(ctx, GMF_CMD_PICKUP)) {
        cmds.push_back("#pickup");
    }
    if (HasGmFlag(ctx, GMF_CMD_MODIFY) || HasGmFlag(ctx, GMF_CMD_SUMMON)) {
        cmds.push_back("#own");
        cmds.push_back("#own_for");
    }
    if (HasGmFlag(ctx, GMF_CMD_SUMMON)) {
        cmds.push_back("#summon");
        cmds.push_back("#repop");
    }
    if (HasGmFlag(ctx, GMF_CMD_CREATE)) {
        cmds.push_back("#create");
    }
    if (HasGmFlag(ctx, GMF_CMD_MODIFY)) {
        cmds.push_back("#modify");
    }
    if (HasGmFlag(ctx, GMF_CMD_KICK)) {
        cmds.push_back("#disconnect");
        cmds.push_back("#kick");
        cmds.push_back("#kick_silent");
        cmds.push_back("#kickall");
        cmds.push_back("#kickme");
    }
    if (HasGmFlag(ctx, GMF_CMD_SCREENSHOT)) {
        cmds.push_back("#screenshot");
    }
    if (HasGmFlag(ctx, GMF_CMD_SET)) {
        cmds.push_back("#inn");
        cmds.push_back("#mapwide");
        cmds.push_back("#nextmap");
        cmds.push_back("#perf");
        cmds.push_back("#prevmap");
        cmds.push_back("#resetmap");
        cmds.push_back("#set mode");
        cmds.push_back("#shutdown");
        cmds.push_back("#speed");
        cmds.push_back("#suspend");
    }
#else
    (void)ctx;
    cmds.push_back("#create");
    cmds.push_back("#event");
    cmds.push_back("#hide map");
    cmds.push_back("#kick");
    cmds.push_back("#kill");
    cmds.push_back("#kill all");
    cmds.push_back("#kill cheaters");
    cmds.push_back("#killall");
    cmds.push_back("#locate");
    cmds.push_back("#modify");
    cmds.push_back("#pickup all");
    cmds.push_back("#ready");
    cmds.push_back("#set latency");
    cmds.push_back("#show latency");
    cmds.push_back("#show map");
    cmds.push_back("#summon");
    cmds.push_back("#treasure");
    cmds.push_back("#version");
    cmds.push_back("#victory");
#endif
    return cmds;
}

bool IsAllDigits(const std::string& s) {
    if (s.empty()) {
        return false;
    }
    for (char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    return true;
}

const std::vector<std::string>& GetGameSummonNames() {
    static std::vector<std::string> names;
    if (names.empty()) {
        for (const MonsterInfo& m : GetGameDataRes().monsters) {
            if (!m.name.empty()) {
                names.push_back(m.name);
            }
        }
        for (const HumanInfo& h : GetGameDataRes().humans) {
            if (!h.name.empty()) {
                names.push_back(h.name);
            }
        }
        SortAndDedupe(names);
    }
    return names;
}

} // namespace

void TabCompleteState::Reset() {
    this->active = false;
    this->prefix.clear();
    this->matches.clear();
    this->index = 0;
    this->last_result.clear();
}

bool CompleteChatCommand(std::string& line, TabCompleteState& state, const CompletionContext& ctx) {
    if (line.empty() || line[0] != '#') {
        state.Reset();
        return false;
    }

    // Continue cycling through matches if the user pressed Tab again without editing.
    if (state.active && line == state.last_result && !state.matches.empty()) {
        state.index = (state.index + 1) % state.matches.size();
        line = state.prefix + state.matches[state.index];
        state.last_result = line;
        return true;
    }

    state.Reset();

    const std::vector<std::string> commands = GetAvailableCommands(ctx);
    const size_t first_space = line.find(' ');

    // Case 1: Completing the command token itself (no space typed yet).
    if (first_space == std::string::npos) {
        const std::string query = ToLowerStr(line);
        std::vector<std::string> matches = FilterPrefix(commands, query);
        ApplyMatches(line, "", query, std::move(matches), false, state);
        return true;
    }

    // Case 2: Multi-word command completion (e.g. "#show m" -> "#show map").
    {
        const std::string full_lower = ToLowerStr(line);
        std::vector<std::string> multi_matches;
        for (const std::string& cmd : commands) {
            if (cmd.find(' ') != std::string::npos && StartsWithNoCase(cmd, full_lower)) {
                multi_matches.push_back(cmd);
            }
        }
        if (!multi_matches.empty()) {
            ApplyMatches(line, "", full_lower, std::move(multi_matches), false, state);
            return true;
        }
    }

    // Case 3: Command-specific argument completion.
    const std::string cmd = ToLowerStr(line.substr(0, first_space));
    size_t arg_start = line.find_first_not_of(' ', first_space);
    if (arg_start == std::string::npos) {
        arg_start = line.size();
    }
    const std::string prefix = line.substr(0, arg_start);
    const std::string arg = line.substr(arg_start);

#ifdef A2TANGAR_HAT
    if (cmd == "#q" || cmd == "#quest") {
        // Only complete the first argument (mob filter), not the optional count after a space.
        if (arg.find(' ') != std::string::npos) {
            return true;
        }
        if (ctx.mob_names == nullptr || ctx.mob_names->empty()) {
            return true;
        }

        const std::string norm_arg = NormalizeMobFilter(arg);
        std::vector<std::string> matches = FilterPrefix(*ctx.mob_names, norm_arg);
        bool is_substring = false;
        if (matches.empty() && !norm_arg.empty()) {
            for (const std::string& mob : *ctx.mob_names) {
                if (mob.find(norm_arg) != std::string::npos) {
                    matches.push_back(mob);
                }
            }
            is_substring = true;
        }
        ApplyMatches(line, prefix, norm_arg, std::move(matches), is_substring, state);
        return true;
    }

    if (cmd == "#ab" || cmd == "#autobuff") {
        static const std::vector<std::string> kAutobuffSpells = {
            "air protection",
            "bless",
            "earth protection",
            "fire protection",
            "haste",
            "heal",
            "invisibility",
            "shield",
            "water protection",
        };
        const std::string query = ToLowerStr(arg);
        std::vector<std::string> matches = FilterPrefix(kAutobuffSpells, query);
        ApplyMatches(line, prefix, query, std::move(matches), false, state);
        return true;
    }

    if (cmd == "#diplomacy") {
        static const std::vector<std::string> kDiplomacyModes = {
            "ally",
            "nothing",
            "silent",
            "vision",
            "war",
        };
        std::string sub_prefix = prefix;
        std::string sub_arg = arg;
        const size_t plus_pos = arg.rfind('+');
        if (plus_pos != std::string::npos) {
            size_t part_start = arg.find_first_not_of(' ', plus_pos + 1);
            if (part_start == std::string::npos) {
                part_start = arg.size();
            }
            sub_prefix = prefix + arg.substr(0, part_start);
            sub_arg = arg.substr(part_start);
        }
        const std::string query = ToLowerStr(sub_arg);
        std::vector<std::string> matches = FilterPrefix(kDiplomacyModes, query);
        ApplyMatches(line, sub_prefix, query, std::move(matches), false, state);
        return true;
    }

    if (cmd == "#perf" && HasGmFlag(ctx, GMF_CMD_SET)) {
        if (arg.find(' ') == std::string::npos) {
            static const std::vector<std::string> kPerfArgs = {"off", "on"};
            const std::string query = ToLowerStr(arg);
            std::vector<std::string> matches = FilterPrefix(kPerfArgs, query);
            ApplyMatches(line, prefix, query, std::move(matches), false, state);
        }
        return true;
    }
#endif

    if (cmd == "#summon" && HasGmFlag(ctx, GMF_CMD_SUMMON)) {
        if (ctx.summon_names == nullptr || ctx.summon_names->empty()) {
            return true;
        }
        std::string unit_prefix = prefix;
        std::string unit_arg = arg;

        // Skip optional leading integer count (e.g. "#summon 5 Foot_").
        const size_t sp = unit_arg.find(' ');
        if (sp != std::string::npos && IsAllDigits(unit_arg.substr(0, sp))) {
            size_t next_start = unit_arg.find_first_not_of(' ', sp);
            if (next_start == std::string::npos) {
                next_start = unit_arg.size();
            }
            unit_prefix += unit_arg.substr(0, next_start);
            unit_arg = unit_arg.substr(next_start);
        }

#ifndef A2TANGAR_HAT
        // Vanilla also supports "#summon hero <name>".
        const size_t sp2 = unit_arg.find(' ');
        if (sp2 != std::string::npos && ToLowerStr(unit_arg.substr(0, sp2)) == "hero") {
            size_t next_start = unit_arg.find_first_not_of(' ', sp2);
            if (next_start == std::string::npos) {
                next_start = unit_arg.size();
            }
            unit_prefix += unit_arg.substr(0, next_start);
            unit_arg = unit_arg.substr(next_start);
        }
#endif

        const std::string query = ToLowerStr(unit_arg);
        std::vector<std::string> matches = FilterPrefix(*ctx.summon_names, query);
        ApplyMatches(line, unit_prefix, query, std::move(matches), false, state);
        return true;
    }

    // Fall back to player-name completion for commands taking a player name
    // (e.g. #locate, #info, #kill, #murder, #kick, #own, #screenshot, #modify).
    return false;
}

bool CompleteChatCommandFromGame(std::string& line, TabCompleteState& state, uint32_t gm_flags, bool is_hat_session) {
    CompletionContext ctx;
    ctx.gm_flags = gm_flags;
    ctx.is_hat_session = is_hat_session;
    ctx.mob_names = &tangar_quests::AllNormalizedMobNames();
    ctx.summon_names = &GetGameSummonNames();
    return CompleteChatCommand(line, state, ctx);
}

} // namespace chat_complete
