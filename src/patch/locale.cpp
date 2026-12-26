// Ported from a2mgr language.cpp DecideLanguage + path tables.

#include "locale.h"
#include "client_config.h"
#include "../core/charset.h"
#include "../file.h"

#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_stdinc.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

namespace tangar_locale {

static std::string g_locale_paths[34];
static std::unordered_map<std::string, std::string> g_settings_strings;
static bool g_settings_strings_loaded = false;

const char* credits = "main\\text\\credits.txt";
const char* globalmap = "main\\text\\globalmap.txt";
const char* help = "main\\text\\help.txt";
const char* main_txt = "main\\text\\main.txt";
const char* heropicture = "main\\text\\heropicture.txt";
const char* stats = "main\\text\\stats.txt";
const char* spells = "main\\text\\spells.txt";
const char* spell = "main\\text\\spell.txt";
const char* dialogs = "main\\text\\dialogs.txt";
const char* unitname = "main\\text\\unitname.txt";
const char* building = "main\\text\\building.txt";
const char* itemname = "main\\text\\itemname.txt";
const char* npcnames = "main\\text\\npcnames.txt";
const char* cutscene = "main\\text\\cutscene.txt";
const char* cutpaths = "main\\text\\cutpaths.txt";
const char* tunes = "main\\text\\tunes.txt";
const char* patch_txt = "patch\\patch.txt";
const char* town = "main\\text\\town.txt";
const char* mission_fmt = "main\\text\\mission%d.txt";
const char* quest = "main\\text\\quest.txt";
const char* signs = "main\\text\\signs.txt";
const char* settings_txt = "locale\\en\\settings.txt";
const char* docs_fmt = "main\\text\\docs\\%d.txt";

const char* gfx_chrgen_leftup = "main\\graphics\\chrgen\\leftup.bmp";
const char* gfx_logo_dir = "main\\graphics\\logo\\";
const char* gfx_famehall = "main\\graphics\\famehall\\hall.bmp";
const char* gfx_umoir = "main\\graphics\\Global.Map\\Umoir.bmp";
const char* gfx_gmap = "main\\graphics\\Global.Map\\GMap.bmp";
const char* gfx_logo_allods = "main\\graphics\\logo\\allods.bmp";
const char* gfx_menu_mask = "main\\graphics\\MainMenu\\MenuMask.bmp";
const char* gfx_menu = "main\\graphics\\MainMenu\\menu_.bmp";
const char* gfx_button_p_fmt = "main\\graphics\\MainMenu\\button%up.bmp";
const char* gfx_button_fmt = "main\\graphics\\MainMenu\\button%u.bmp";
const char* gfx_text_fmt = "main\\graphics\\MainMenu\\text%u.bmp";

void DecideLanguage() {
    if (!tangar_cfg::z_lang_override) {
        int count = 0;
        SDL_Locale** locales = SDL_GetPreferredLocales(&count);
        bool is_ru = false;
        if (locales != nullptr && count > 0 && locales[0] != nullptr && locales[0]->language != nullptr) {
            is_ru = (SDL_strcasecmp(locales[0]->language, "ru") == 0);
        }
        SDL_free(locales);
        tangar_cfg::z_russian = is_ru;
    }
    bool is_russian = tangar_cfg::z_russian;

    const char* dir = is_russian ? "locale\\ru" : "locale\\en";

    char buf[128];
    int32_t slot = 0;
#define SET(var, suffix)                                  \
    do {                                                  \
        _snprintf(buf, sizeof(buf), "%s%s", dir, suffix); \
        g_locale_paths[slot] = buf;                       \
        var = g_locale_paths[slot].c_str();               \
        slot++;                                           \
    } while (0)

    SET(credits, "\\credits.txt");
    SET(globalmap, "\\globalmap.txt");
    SET(help, "\\help.txt");
    SET(main_txt, "\\main.txt");
    SET(heropicture, "\\heropicture.txt");
    SET(stats, "\\stats.txt");
    SET(spells, "\\spells.txt");
    SET(spell, "\\spell.txt");
    SET(dialogs, "\\dialogs.txt");
    SET(unitname, "\\unitname.txt");
    SET(building, "\\building.txt");
    SET(itemname, "\\itemname.txt");
    SET(npcnames, "\\npcnames.txt");
    SET(cutscene, "\\cutscene.txt");
    SET(cutpaths, "\\cutpaths.txt");
    SET(tunes, "\\tunes.txt");
    SET(patch_txt, "\\patch.txt");
    SET(town, "\\town.txt");
    SET(mission_fmt, "\\mission%d.txt");
    SET(quest, "\\quest.txt");
    SET(signs, "\\signs.txt");
    SET(settings_txt, "\\settings.txt");
    SET(docs_fmt, "\\docs\\%d.txt");

    SET(gfx_chrgen_leftup, "\\graphics\\chrgen\\leftup.bmp");
    SET(gfx_logo_dir, "\\graphics\\logo\\");
    SET(gfx_famehall, "\\graphics\\famehall\\hall.bmp");
    SET(gfx_umoir, "\\graphics\\Global.Map\\Umoir.bmp");
    SET(gfx_gmap, "\\graphics\\Global.Map\\GMap.bmp");
    SET(gfx_logo_allods, "\\graphics\\logo\\allods.bmp");
    SET(gfx_menu_mask, "\\graphics\\MainMenu\\MenuMask.bmp");
    SET(gfx_menu, "\\graphics\\MainMenu\\menu_.bmp");
    SET(gfx_button_p_fmt, "\\graphics\\MainMenu\\button%up.bmp");
    SET(gfx_button_fmt, "\\graphics\\MainMenu\\button%u.bmp");
    SET(gfx_text_fmt, "\\graphics\\MainMenu\\text%u.bmp");
#undef SET
    g_settings_strings_loaded = false;
}

static std::string TrimSpaces(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) {
        a++;
    }
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) {
        b--;
    }
    return s.substr(a, b - a);
}

void ReloadSettingsStrings() {
    g_settings_strings.clear();
    g_settings_strings_loaded = true;

    ResArchiveFile fil;
    if (!fil.Open(settings_txt, BinaryFile::kRead)) {
        return;
    }

    uint32_t fsize = fil.GetLength();
    if (fsize == 0) {
        fil.Close();
        return;
    }

    std::string content(fsize, '\0');
    fil.Read(&content[0], fsize);
    fil.Close();

    size_t pos = 0;
    if (content.size() >= 3 &&
        static_cast<uint8_t>(content[0]) == 0xEF &&
        static_cast<uint8_t>(content[1]) == 0xBB &&
        static_cast<uint8_t>(content[2]) == 0xBF) {
        pos = 3;
    }

    while (pos < content.size()) {
        size_t nl = content.find('\n', pos);
        std::string line = (nl == std::string::npos) ? content.substr(pos) : content.substr(pos, nl - pos);
        pos = (nl == std::string::npos) ? content.size() : (nl + 1);

        line = TrimSpaces(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }

        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            continue;
        }

        std::string key = TrimSpaces(line.substr(0, eq));
        std::string val = TrimSpaces(line.substr(eq + 1));
        if (key.empty()) {
            continue;
        }

        g_settings_strings[key] = Utf8ToCp866(Cp1251OrUtf8ToUtf8(val));
    }
}

const char* GetSettingsString(const char* key, const char* fallback) {
    if (!g_settings_strings_loaded) {
        ReloadSettingsStrings();
    }
    if (key != nullptr) {
        auto it = g_settings_strings.find(key);
        if (it != g_settings_strings.end()) {
            return it->second.c_str();
        }
    }
    return (fallback != nullptr) ? fallback : "";
}

} // namespace tangar_locale
