#include "editor/editor_headless.h"

#include <windows.h>
#include <dbghelp.h>
#include <afxwin.h>
#include <afxtempl.h>
#include <afxadv.h>

#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <crtdbg.h>
#include <string.h>
#include <string>
#include <vector>

#include "editor/editor_assets.h"
#include "editor/editor_doc.h"
#include "editor/editor_gfx.h"
#include "editor/editor_headless_dump.h"
#include "editor/editor_mapdata.h"
#include "editor/editor_state.h"
#include "editor/editor_templates.h"
#include "editor/editor_view.h"
#include "patch/build_version.h"

namespace {

// ============================================================================
// State
// ============================================================================

constexpr int32_t kExitOk = 0;
constexpr int32_t kExitVerbFailed = 1;
constexpr int32_t kExitUsage = 2;
constexpr int32_t kExitBringUp = 3;

constexpr uint32_t kVerbOk = 0;
constexpr uint32_t kVerbFailed = 1;
constexpr uint32_t kVerbCrashed = 2;
constexpr uint32_t kVerbAssert = 3;
constexpr uint32_t kVerbFatal = 4;

constexpr const char* kFatalLoadPrefix = "FATAL ERROR: can't load ";

// FatalLoadError shows its box and aborts the process right after it. The
// runner leaves the box by exception instead: the verb fails, the run goes on,
// and the next draw asks for the same file with the same outcome.
struct FatalLoad {
};

// The editor view without a frame. CView keeps m_pDocument protected, so the
// little the runner needs beyond the public surface is reachable from here.
class COracleView : public CMapEditorView {
public:
    void Resize(int32_t cx, int32_t cy) {
        this->OnSize(0, cx, cy);
    }

    void RaiseAllHeights() {
        this->OnRaiseAllHeights();
    }

    void LowerAllHeights() {
        this->OnLowerAllHeights();
    }
};

bool g_headless = false;
std::string g_script_path;
std::string g_out_dir;
FILE* g_log_file = nullptr;
FILE* g_manifest_file = nullptr;
bool g_keep = false;
CMapEditorDoc* g_doc = nullptr;
COracleView* g_view = nullptr;
CWnd g_view_parent;
bool g_render_done = false;
int32_t g_failed_verbs = 0;
std::string g_verb_messages;
std::vector<uint16_t> g_framebuffer;
std::vector<uint8_t> g_clipboard;
uint32_t g_fault_code = 0;
bool g_verb_active = false;
bool g_symbols_ready = false;

using Args = std::vector<std::string>;
using VerbFn = bool (*)(const Args& args, int32_t verb_number);

// ============================================================================
// Output
// ============================================================================

void Log(const char* format, ...) {
    if (g_log_file != nullptr) {
        va_list args;
        va_start(args, format);
        vfprintf(g_log_file, format, args);
        va_end(args);
        fputc('\n', g_log_file);
    }
}

// Creates the output directory and opens the log and the manifest once.
void OpenOutputs() {
    if (g_log_file != nullptr) {
        return;
    }
    if (g_out_dir.empty()) {
        char temp_dir[MAX_PATH];
        ::GetTempPathA(MAX_PATH, temp_dir);
        g_out_dir = std::string(temp_dir) + "rea2mep-headless-out";
    }
    MakeDirectories(g_out_dir);
    // Unbuffered: the CRT may write reports to the same descriptor.
    g_log_file = fopen((g_out_dir + "\\log.txt").c_str(), "w");
    if (g_log_file != nullptr) {
        setvbuf(g_log_file, nullptr, _IONBF, 0);
    }
    g_manifest_file = fopen((g_out_dir + "\\manifest.tsv").c_str(), "w");
}

std::string OneLine(const std::string& text) {
    std::string flat;
    for (size_t i = 0; i < text.size(); i++) {
        char ch = text[i];
        if (ch == '\t' || ch == '\r' || ch == '\n') {
            ch = ' ';
        }
        flat += ch;
    }
    return flat;
}

// Row: verb number, kind, status, bytes, SHA-256, key, note.
void Manifest(int32_t verb_number, const char* kind, const char* status, const std::string& key, size_t size,
              const std::string& sha, const std::string& note) {
    if (g_manifest_file == nullptr) {
        return;
    }
    fprintf(g_manifest_file, "%d\t%s\t%s\t%zu\t%s\t%s\t%s\n", verb_number, kind, status, size,
            sha.c_str(), OneLine(key).c_str(), OneLine(note).c_str());
    fflush(g_manifest_file);
}

[[noreturn]] void ExitWith(int32_t code) {
    if (g_log_file != nullptr) {
        fflush(g_log_file);
    }
    if (g_manifest_file != nullptr) {
        fflush(g_manifest_file);
    }
    ::ExitProcess(static_cast<UINT>(code));
}

// Keeps assertion and error reports out of modal dialogs and in log.txt.
int LogReportHook(int report_type, char* message, int* return_value) {
    if (g_log_file != nullptr && message != nullptr) {
        fprintf(g_log_file, "crt report %d: %s", report_type, message);
        if (message[0] != '\0' && message[strlen(message) - 1] != '\n') {
            fputc('\n', g_log_file);
        }
    }
    // Answer "ignore": the caller carries on past the assertion.
    if (return_value != nullptr) {
        *return_value = 1;
    }
    return 1;
}

void InstallQuietReports() {
    _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, LogReportHook);
    _set_error_mode(_OUT_TO_STDERR);
    // Fallback for reports that bypass the hook.
    if (g_log_file != nullptr) {
        _HFILE log_handle = reinterpret_cast<_HFILE>(static_cast<intptr_t>(_fileno(g_log_file)));
        _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ASSERT, log_handle);
        _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ERROR, log_handle);
        _CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_DEBUG);
    }
}

// ============================================================================
// Argument parsing
// ============================================================================

// Splits on blanks and line breaks; double quotes group an argument,
// backslashes are literal unless they run into a quote (the C runtime
// command-line rules).
void SplitTokens(const char* line, Args& out) {
    const char* p = line;
    while (*p != '\0') {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        std::string token;
        bool in_quotes = false;
        while (*p != '\0' && (in_quotes || (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n'))) {
            int32_t backslashes = 0;
            while (*p == '\\') {
                backslashes++;
                p++;
            }
            if (*p == '"') {
                token.append(static_cast<size_t>(backslashes / 2), '\\');
                if ((backslashes % 2) != 0) {
                    token += '"';
                } else {
                    in_quotes = !in_quotes;
                }
                p++;
            } else {
                token.append(static_cast<size_t>(backslashes), '\\');
                if (*p != '\0') {
                    token += *p;
                    p++;
                }
            }
        }
        out.push_back(token);
    }
}

bool ToI32(const std::string& token, int32_t* value) {
    if (token.empty()) {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    long parsed = std::strtol(token.c_str(), &end, 0);
    if (end == nullptr || *end != '\0' || errno == ERANGE) {
        return false;
    }
    *value = static_cast<int32_t>(parsed);
    return true;
}

bool ToU32(const std::string& token, uint32_t* value) {
    if (token.empty()) {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    unsigned long parsed = std::strtoul(token.c_str(), &end, 0);
    if (end == nullptr || *end != '\0' || errno == ERANGE) {
        return false;
    }
    *value = static_cast<uint32_t>(parsed);
    return true;
}

bool ToF32(const std::string& token, float* value) {
    if (token.empty()) {
        return false;
    }
    char* end = nullptr;
    *value = std::strtof(token.c_str(), &end);
    return end != nullptr && *end == '\0';
}

// Positional integer argument; logs and returns false when absent or invalid.
bool ArgI32(const Args& args, size_t index, int32_t* value) {
    if (index >= args.size() || !ToI32(args[index], value)) {
        Log("  bad or missing argument %u", index);
        return false;
    }
    return true;
}

// Reads count integers starting at first.
bool ArgI32Range(const Args& args, size_t first, int32_t* values, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        if (!ArgI32(args, first + static_cast<size_t>(i), &values[i])) {
            return false;
        }
    }
    return true;
}

bool Fail(const char* message) {
    Log("  %s", message);
    return false;
}

std::string DirectoryPart(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    return (slash == std::string::npos) ? std::string() : path.substr(0, slash);
}

// ============================================================================
// Document and view
// ============================================================================

CMapEditorDoc* RequireDoc() {
    if (g_doc == nullptr || g_doc->map_data == nullptr) {
        Log("  no document; run load or new first");
    }
    return (g_doc != nullptr && g_doc->map_data != nullptr) ? g_doc : nullptr;
}

void CloseDoc() {
    if (g_view != nullptr) {
        COracleView* view = g_view;
        g_view = nullptr;
        g_render_done = false;
        if (view->GetSafeHwnd() != nullptr) {
            // CView deletes itself once its window is gone.
            view->DestroyWindow();
        } else {
            delete view;
        }
    }
    if (g_doc != nullptr) {
        CMapEditorDoc* doc = g_doc;
        g_doc = nullptr;
        delete doc;
    }
}

void CloseDocGuarded() {
    __try {
        CloseDoc();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("  exception 0x%08X while closing the document", static_cast<unsigned int>(::GetExceptionCode()));
    }
}

CMapEditorDoc* CreateDoc() {
    CObject* object = RUNTIME_CLASS(CMapEditorDoc)->CreateObject();
    CMapEditorDoc* doc = STATIC_DOWNCAST(CMapEditorDoc, object);
    // A document deletes itself when its last view goes (OnChangedViewList);
    // the runner owns it and removes views before deleting it.
    doc->m_bAutoDelete = FALSE;
    return doc;
}

// The view is a real hidden child window so OnSize and OnDraw run unmodified.
COracleView* EnsureView(int32_t width, int32_t height) {
    if (g_view != nullptr) {
        return g_view;
    }
    if (g_view_parent.GetSafeHwnd() == nullptr) {
        if (!g_view_parent.CreateEx(0, AfxRegisterWndClass(0), nullptr, WS_POPUP, CRect(0, 0, 16, 16), nullptr, 0)) {
            return nullptr;
        }
    }
    COracleView* view = new COracleView();
    if (!view->Create(nullptr, "rea2mep oracle", WS_CHILD, CRect(0, 0, width, height), &g_view_parent, 0x7FFE,
                      nullptr)) {
        delete view;
        return nullptr;
    }
    // AddView attaches the document; it asserts if the view is already attached.
    try {
        g_doc->AddView(view);
        view->OnInitialUpdate();
    } catch (...) {
        // CView deletes itself once its window is gone.
        view->DestroyWindow();
        throw;
    }
    g_view = view;
    return view;
}

// View-derived object fields are stale after any change.
void InvalidateView() {
    g_render_done = false;
}

// RecalcLighting never writes the outer ring of cells, so those bytes are
// whatever the allocator left behind. Pin them to zero: the other side starts
// from zeroed arrays and the editor never computes a value for them.
void PinBorderLight(MapData* map) {
    int32_t width = map->width;
    int32_t height = map->height;
    if (map->light_map == nullptr || map->dyn_light_map == nullptr || width <= 0 || height <= 0) {
        return;
    }
    for (int32_t x = 0; x < width; x++) {
        int32_t indices[2] = { x, (height - 1) * width + x };
        for (int32_t i = 0; i < 2; i++) {
            map->light_map[indices[i]] = 0;
            map->dyn_light_map[indices[i]] = 0;
        }
    }
    for (int32_t y = 0; y < height; y++) {
        int32_t indices[2] = { y * width, y * width + width - 1 };
        for (int32_t i = 0; i < 2; i++) {
            map->light_map[indices[i]] = 0;
            map->dyn_light_map[indices[i]] = 0;
        }
    }
}

// Hashes an artifact, and writes it to key when keep is on.
void EmitArtifact(int32_t verb_number, const char* kind, const std::string& key, const void* data, size_t size,
                  const std::string& note) {
    std::string full_note = note;
    if (g_keep) {
        if (!DirectoryPart(key).empty()) {
            MakeDirectories(DirectoryPart(key));
        }
        full_note += WriteFileBytes(key.c_str(), data, size) ? " written" : " WRITE FAILED";
    }
    Manifest(verb_number, kind, "ok", key, size, Sha256Hex(data, size), full_note);
}

// Where a verb writes: the given path when keep is on, else a scratch file in
// the output directory that carries the artifact only long enough to hash it.
std::string OutputPath(const std::string& key, const char* scratch_name) {
    if (g_keep) {
        return key;
    }
    return g_out_dir + "\\" + scratch_name;
}

bool ReadWholeFile(const char* path, std::vector<uint8_t>& out) {
    FILE* file = fopen(path, "rb");
    if (file == nullptr) {
        return false;
    }
    uint8_t buffer[65536];
    size_t got = 0;
    while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        out.insert(out.end(), buffer, buffer + got);
    }
    fclose(file);
    return true;
}

CGameObject* FindObject(CMapEditorDoc* doc, uint32_t id) {
    CGameObject* object = nullptr;
    if (!doc->map_data->objects_by_id.Lookup(static_cast<uint16_t>(id), object)) {
        return nullptr;
    }
    return object;
}

// ============================================================================
// Session verbs
// ============================================================================

bool VerbSelfTest(const Args& /*args*/, int32_t /*verb_number*/) {
    static const char* kAbcDigest = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    static const char* kEmptyDigest = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    bool ok = Sha256Hex("abc", 3) == kAbcDigest && Sha256Hex("", 0) == kEmptyDigest;
    Log("  sha256 selftest %s", ok ? "passed" : "FAILED");
    return ok;
}

// Acceptance check for the quiet report routing: the assertion must reach the
// log and the run must go on. The default probe is an MFC ASSERT; "crt" fires
// a runtime one instead.
bool VerbProbeAssert(const Args& args, int32_t /*verb_number*/) {
    volatile int32_t probe = 0;
    if (args.size() > 1 && args[1] == "crt") {
        _ASSERTE(probe != 0);
    } else {
        ASSERT(probe != 0);
    }
    Log("  continued past the assertion");
    return true;
}

bool VerbKeep(const Args& args, int32_t /*verb_number*/) {
    if (args.size() != 2 || (args[1] != "on" && args[1] != "off")) {
        return Fail("keep on|off");
    }
    g_keep = (args[1] == "on");
    return true;
}

bool VerbSrand(const Args& args, int32_t /*verb_number*/) {
    int32_t seed = 0;
    if (!ArgI32(args, 1, &seed)) {
        return false;
    }
    std::srand(seed);
    return true;
}

bool VerbRand(const Args& args, int32_t verb_number) {
    int32_t count = 0;
    if (!ArgI32(args, 1, &count) || count < 0 || count > 4096) {
        return Fail("rand <count 0..4096>");
    }
    std::string sequence;
    char number[16];
    for (int32_t i = 0; i < count; i++) {
        snprintf(number, sizeof(number), "%s%d", (i == 0) ? "" : ",", std::rand());
        sequence += number;
    }
    Manifest(verb_number, "rand", "ok", "", 0, "", sequence);
    return true;
}

// Only leaves a row in the manifest; handy as a separator or label.
bool VerbEcho(const Args& args, int32_t verb_number) {
    std::string text;
    for (size_t i = 1; i < args.size(); i++) {
        text += (i == 1) ? args[i] : " " + args[i];
    }
    Manifest(verb_number, "echo", "ok", text, 0, "", "");
    return true;
}

bool VerbFlag(const Args& args, int32_t /*verb_number*/) {
    struct FlagEntry {
        const char* name;
        int32_t* value;
    };
    static const FlagEntry kFlags[] = {
        { "RandomTiles", &g_RandomTiles },
        { "SmoothBrush", &g_SmoothBrush },
        { "BrushRadius", &g_BrushRadius },
        { "FlattenUnderStruct", &g_FlattenUnderStruct },
        { "ShowIdLabels", &g_ShowIdLabels },
        { "ShowOccupancy", &g_ShowOccupancy },
        { "SaveSimpleMode", &g_SaveSimpleMode },
        { "RandomUnitAngle", &g_RandomUnitAngle },
        { "PasteTiles", &g_PasteTiles },
        { "PasteHeights", &g_PasteHeights },
        { "PasteObjects", &g_PasteObjects },
        { "PasteEmptyObjects", &g_PasteEmptyObjects },
        { "DrawOverlay", &g_DrawOverlay },
        { "ShowTimeOfDay", &g_ShowTimeOfDay },
    };
    int32_t value = 0;
    if (args.size() != 3 || !ToI32(args[2], &value)) {
        return Fail("flag <name> <value>");
    }
    for (const FlagEntry& entry : kFlags) {
        if (args[1] == entry.name) {
            *entry.value = value;
            return true;
        }
    }
    return Fail("unknown flag");
}

bool VerbReloadPalettes(const Args& /*args*/, int32_t /*verb_number*/) {
    ReloadAllPalettes();
    return true;
}

// ============================================================================
// Sheet and palette lookup
// ============================================================================

// Matches "<prefix><number>"; the number defaults to zero when only the
// prefix is given.
bool SpecIndex(const std::string& spec, const char* prefix, int32_t* index) {
    size_t length = strlen(prefix);
    if (spec.size() < length || _strnicmp(spec.c_str(), prefix, length) != 0) {
        return false;
    }
    std::string tail = spec.substr(length);
    return ToI32(tail.empty() ? "0" : tail, index);
}

// sheet: unit<N> | unitb<N> | object<N> | objectb<N> | struct<N> | structb<N> |
//        backpack | backpackb. Loads on first use, exactly as a draw would.
bool LoadSheet(const std::string& spec, CSprite256** out) {
    *out = nullptr;
    int32_t index = 0;
    if (spec == "backpack") {
        *out = g_BackpackSprites;
    } else if (spec == "backpackb") {
        *out = g_BackpackSpritesB;
    } else if (SpecIndex(spec, "unit", &index) || SpecIndex(spec, "unitb", &index)) {
        if (index < 0 || index >= g_UnitSpriteFiles.GetSize()) {
            return false;
        }
        UnitSpriteFile* sheet_file = g_UnitSpriteFiles[index];
        if (sheet_file->loaded == 0) {
            sheet_file->Load();
        }
        *out = (spec[4] == 'b') ? sheet_file->spritesb : sheet_file->sprites;
    } else if (SpecIndex(spec, "object", &index) || SpecIndex(spec, "objectb", &index)) {
        if (index < 0 || index >= g_ObjectSpriteFiles.GetSize()) {
            return false;
        }
        ObjectSpriteFile* sheet_file = g_ObjectSpriteFiles[index];
        if (sheet_file->loaded == 0) {
            sheet_file->Load();
        }
        *out = (spec[6] == 'b') ? sheet_file->spritesb : sheet_file->sprites;
    } else if (SpecIndex(spec, "struct", &index) || SpecIndex(spec, "structb", &index)) {
        if (index < 0 || index >= g_StructureInfos.GetSize() || g_StructureInfos[index] == nullptr) {
            return false;
        }
        StructureInfo* info = g_StructureInfos[index];
        if (info->loaded == 0) {
            info->Load();
        }
        *out = (spec[6] == 'b') ? info->spritesb : info->sprites;
    } else {
        return false;
    }
    return *out != nullptr;
}

bool VerbLoadSheet(const Args& args, int32_t /*verb_number*/) {
    CSprite256* sheet = nullptr;
    if (args.size() != 2 || !LoadSheet(args[1], &sheet)) {
        return Fail("loadsheet <unit<N>|unitb<N>|object<N>|objectb<N>|struct<N>|structb<N>|backpack|backpackb>");
    }
    return true;
}

// pal: self | player<N> | unit<idx>:<p>. Unit palettes are built on first use
// the way CUnit::Draw builds them.
bool ResolvePalette(const std::string& spec, CSprite256* sheet, CGamePalette** out) {
    *out = nullptr;
    int32_t index = 0;
    if (spec == "self") {
        *out = &sheet->palette;
        return (*out)->colors != nullptr;
    }
    if (SpecIndex(spec, "player", &index)) {
        if (index < 0 || index >= g_PlayerPalettes.GetSize()) {
            return false;
        }
        *out = g_PlayerPalettes[index];
        return *out != nullptr;
    }
    size_t colon = spec.find(':');
    if (colon == std::string::npos || _strnicmp(spec.c_str(), "unit", 4) != 0 ||
        !ToI32(spec.substr(4, colon - 4), &index) || index < 0 || index >= g_UnitInfos.GetSize() ||
        g_UnitInfos[index] == nullptr) {
        return false;
    }
    UnitInfo* info = g_UnitInfos[index];
    int32_t palette_index = 0;
    if (!ToI32(spec.substr(colon + 1), &palette_index) || palette_index < 0 || palette_index >= 8 ||
        palette_index >= info->palette_count || info->palettes[palette_index] == nullptr ||
        info->raw_palettes[palette_index] == nullptr) {
        return false;
    }
    if (info->palettes[palette_index]->colors == nullptr) {
        info->palettes[palette_index]->SetPalette(info->raw_palettes[palette_index], 16, 2, 1);
    }
    *out = info->palettes[palette_index];
    return true;
}

// ============================================================================
// Document verbs
// ============================================================================

bool VerbLoad(const Args& args, int32_t verb_number) {
    if (args.size() != 2) {
        return Fail("load <alm>");
    }
    CloseDocGuarded();
    g_doc = CreateDoc();
    if (g_doc == nullptr) {
        return Fail("cannot create a document");
    }
    InvalidateView();
    // The real path, lighting and undo history included.
    bool ok = g_doc->OnOpenDocument(args[1].c_str()) != FALSE;
    MapData* map = g_doc->map_data;
    std::string note = g_verb_messages;
    if (ok && map != nullptr) {
        PinBorderLight(map);
        char stats[256];
        snprintf(stats, sizeof(stats), "%dx%d v%u players=%d objects=%d sacks=%d effects=%d groups=%d logic=%d",
                 map->width, map->height,
                 static_cast<unsigned int>(map->version), map->players.GetSize(),
                 map->objects_by_id.GetCount(), map->sacks.GetSize(),
                 map->effects.GetSize(), map->groups.GetSize(),
                 map->checks.GetCount() + map->instances.GetCount() + map->triggers.GetSize());
        note += (note.empty() ? "" : " | ") + std::string(stats);
    }
    // A rejected map is a recorded outcome, not a runner failure.
    Manifest(verb_number, "load", ok ? "ok" : "fail", args[1], 0, "", note);
    if (!ok) {
        Log("  load rejected");
        CloseDocGuarded();
    }
    return true;
}

bool VerbNew(const Args& args, int32_t verb_number) {
    int32_t values[4] = {};
    if (args.size() != 5 || !ArgI32Range(args, 1, values, 4) || values[0] < 1 || values[0] > 1024 ||
        values[1] < 1 || values[1] > 1024) {
        return Fail("new <w 1..1024> <h 1..1024> <tile> <height>");
    }
    CloseDocGuarded();
    g_doc = CreateDoc();
    if (g_doc == nullptr) {
        return Fail("cannot create a document");
    }
    InvalidateView();
    // The deterministic part of CMapEditorDoc::OnNewDocument.
    g_doc->map_data = new MapData(values[0] + 16, values[1] + 16, static_cast<uint16_t>(values[2]),
                                  static_cast<int8_t>(values[3]));
    g_doc->map_data->RecalcLighting(0, 0, 0, 0);
    g_doc->map_data->CopyLightToDyn();
    PinBorderLight(g_doc->map_data);
    g_doc->InitUndoHistory();
    Manifest(verb_number, "new", "ok", args[1] + "x" + args[2], 0, "", "");
    return true;
}

bool VerbSave(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    if (args.size() != 2) {
        return Fail("save <alm>");
    }
    std::string path = OutputPath(args[1], "scratch_save.alm");
    ::DeleteFileA(path.c_str());
    // The real save path, including the commit of an open transaction.
    doc->OnSaveDocument(path.c_str());
    std::vector<uint8_t> bytes;
    if (!ReadWholeFile(path.c_str(), bytes)) {
        return Fail("save produced no file");
    }
    std::string note = (g_SaveSimpleMode != 0) ? "simple" : "full";
    note += g_verb_messages;
    EmitArtifact(verb_number, "save", args[1], bytes.data(), bytes.size(), note);
    if (!g_keep) {
        ::DeleteFileA(path.c_str());
    }
    InvalidateView();
    return true;
}

bool VerbDump(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    if (args.size() != 2) {
        return Fail("dump <file>");
    }
    std::vector<uint8_t> snapshot;
    BuildMapSnapshot(doc->map_data, g_render_done, snapshot);
    EmitArtifact(verb_number, "dump", args[1], snapshot.data(), snapshot.size(), "");
    return true;
}

// Direct header field write; relight with light or props afterwards.
bool VerbHeader(const Args& args, int32_t /*verb_number*/) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    if (args.size() != 3) {
        return Fail("header <field> <value>");
    }
    MapData* map = doc->map_data;
    const std::string& field = args[1];
    const std::string& value = args[2];
    int32_t number = 0;
    uint32_t unsigned_number = 0;
    float angle = 0.0f;
    if (field == "sun_angle") {
        if (!ToF32(value, &angle)) {
            return Fail("not a number");
        }
        map->sun_angle = angle;
    } else if (field == "map_name" || field == "author") {
        char* target = (field == "map_name") ? map->map_name : map->author;
        size_t cap = (field == "map_name") ? sizeof(map->map_name) : sizeof(map->author);
        memset(target, 0, cap);
        strncpy(target, value.c_str(), cap - 1);
    } else if (field == "use_tiles" || field == "next_id" || field == "max_group_id") {
        if (!ToU32(value, &unsigned_number)) {
            return Fail("not a number");
        }
        if (field == "use_tiles") {
            map->use_tiles = unsigned_number;
        } else if (field == "next_id") {
            map->next_id = unsigned_number;
        } else {
            map->max_group_id = unsigned_number;
        }
    } else {
        int32_t* target = nullptr;
        if (field == "time_in_minutes") {
            target = &map->time_in_minutes;
        } else if (field == "darkness") {
            target = &map->darkness;
        } else if (field == "contrast") {
            target = &map->contrast;
        } else if (field == "rec_players") {
            target = &map->rec_players;
        } else if (field == "level") {
            target = &map->level;
        } else if (field == "map_flags") {
            target = &map->map_flags;
        } else if (field == "id0_unk2") {
            target = &map->id0_unk2;
        } else if (field == "light_dirty") {
            target = &map->light_dirty;
        }
        if (target == nullptr || !ToI32(value, &number)) {
            return Fail("unknown field or not a number");
        }
        *target = number;
    }
    InvalidateView();
    return true;
}

// CMapPropsDlg::OnOK followed by the IDOK branch of CMapEditorView::OnMapProps.
bool VerbProps(const Args& args, int32_t /*verb_number*/) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    int32_t values[4] = {};
    if (args.size() != 5 || !ArgI32Range(args, 1, values, 4)) {
        return Fail("props <sun_pos -45..45> <bright_pos 0..64> <contrast_pos 0..64> <time_pos 0..96>");
    }
    MapData* map = doc->map_data;
    int32_t init_sun_pos = static_cast<int32_t>(static_cast<double>(map->sun_angle) * (-57.29577951308232));
    int32_t init_bright_pos = 64 - map->darkness;
    int32_t init_contrast_pos = map->contrast;
    int32_t init_time_pos = map->time_in_minutes / 15;

    doc->BeginUndoTransaction();
    if (values[0] != init_sun_pos) {
        map->sun_angle = static_cast<float>(static_cast<double>(values[0]) * (-0.017453292222222222));
    }
    if (values[1] != init_bright_pos) {
        map->darkness = 64 - values[1];
    }
    if (values[2] != init_contrast_pos) {
        map->contrast = values[2];
    }
    if (values[3] != init_time_pos) {
        map->time_in_minutes = values[3] * 15;
    }
    if (doc->CommitUndoTransaction()) {
        if (g_ShowTimeOfDay == 0) {
            map->RecalcLighting(0, 0, 0, 0);
        } else {
            UpdateTimeOfDay(map->time_in_minutes);
            map->RecalcLighting(0, 0, 0, 0);
            ReloadAllPalettes();
        }
        map->CopyLightToDyn();
    }
    doc->UpdateAllViews(nullptr, 0, nullptr);
    InvalidateView();
    return true;
}

// ============================================================================
// View verbs
// ============================================================================

bool VerbView(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    int32_t values[4] = {};
    if (args.size() != 5 || !ArgI32Range(args, 1, values, 4) || values[2] < 32 || values[2] > 8192 ||
        values[3] < 32 || values[3] > 8192) {
        return Fail("view <scroll_x> <scroll_y> <client_w 32..8192> <client_h 32..8192>");
    }
    COracleView* view = (g_view == nullptr) ? EnsureView(values[2], values[3]) : g_view;
    if (view == nullptr) {
        return Fail("cannot create the view window");
    }
    view->scroll_x = values[0];
    view->scroll_y = values[1];
    // Real resizes, so OnDraw's GetClientRect agrees with the buffers. The
    // scroll bars OnSize brings up take space from the client area, so size
    // again by the difference: the client ends up exactly w x h whatever the
    // desktop metrics are.
    view->SetWindowPos(nullptr, 0, 0, values[2], values[3], SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    view->Resize(values[2], values[3]);
    CRect client;
    view->GetClientRect(&client);
    if (client.Width() != values[2] || client.Height() != values[3]) {
        view->SetWindowPos(nullptr, 0, 0, values[2] * 2 - client.Width(), values[3] * 2 - client.Height(),
                           SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        view->Resize(values[2], values[3]);
        view->GetClientRect(&client);
    }
    InvalidateView();
    char note[200];
    snprintf(note, sizeof(note), "client_w=%d client_h=%d scroll_x=%d scroll_y=%d tiles_x=%d tiles_y=%d",
             client.Width(), client.Height(), view->scroll_x, view->scroll_y,
             view->view_tiles_x, view->view_tiles_y);
    Manifest(verb_number, "view", "ok", args[1] + " " + args[2], 0, "", note);
    return true;
}

bool VerbGrid(const Args& args, int32_t /*verb_number*/) {
    int32_t value = 0;
    if (g_view == nullptr || args.size() != 2 || !ArgI32(args, 1, &value)) {
        return Fail("grid <0|1>, after view");
    }
    g_view->show_grid = value;
    return true;
}

bool VerbShowSelection(const Args& args, int32_t /*verb_number*/) {
    int32_t value = 0;
    if (g_view == nullptr || args.size() != 2 || !ArgI32(args, 1, &value)) {
        return Fail("showsel <0|1>, after view");
    }
    g_view->show_selection = value;
    return true;
}

bool VerbSel(const Args& args, int32_t /*verb_number*/) {
    int32_t values[4] = {};
    if (g_view == nullptr || args.size() != 5 || !ArgI32Range(args, 1, values, 4)) {
        return Fail("sel <x1> <y1> <x2> <y2>, after view");
    }
    g_view->sel_x1 = values[0];
    g_view->sel_y1 = values[1];
    g_view->sel_x2 = values[2];
    g_view->sel_y2 = values[3];
    return true;
}

bool VerbSelect(const Args& args, int32_t /*verb_number*/) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t id = 0;
    if (doc == nullptr || args.size() != 2 || !ArgI32(args, 1, &id) || id < 0 || id > 0xFFFF) {
        return Fail("select <id>");
    }
    CGameObject* object = FindObject(doc, static_cast<uint32_t>(id));
    if (object == nullptr) {
        return Fail("no object with that id");
    }
    object->SetSelected(1);
    InvalidateView();
    return true;
}

bool VerbUnselect(const Args& /*args*/, int32_t /*verb_number*/) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    MapData* map = doc->map_data;
    POSITION it = map->objects_by_id.GetStartPosition();
    while (it != nullptr) {
        uint16_t key = 0;
        CGameObject* object = nullptr;
        map->objects_by_id.GetNextAssoc(it, key, object);
        if (object != nullptr) {
            object->SetSelected(0);
        }
    }
    InvalidateView();
    return true;
}

// Every object as id:kind:type@tile,x,y: the quick check of what an edit left.
bool VerbIds(const Args& /*args*/, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    MapData* map = doc->map_data;
    std::vector<std::pair<uint16_t, CGameObject*>> objects;
    POSITION it = map->objects_by_id.GetStartPosition();
    while (it != nullptr) {
        uint16_t key = 0;
        CGameObject* object = nullptr;
        map->objects_by_id.GetNextAssoc(it, key, object);
        if (object != nullptr) {
            objects.push_back(std::make_pair(key, object));
        }
    }
    std::sort(objects.begin(), objects.end(),
              [](const std::pair<uint16_t, CGameObject*>& a, const std::pair<uint16_t, CGameObject*>& b) {
                  return a.first < b.first;
              });
    std::string note;
    char item[64];
    for (size_t i = 0; i < objects.size(); i++) {
        CGameObject* object = objects[i].second;
        const char* kind = "object";
        if (object->IsKindOf(RUNTIME_CLASS(CBridge))) {
            kind = "bridge";
        } else if (object->IsKindOf(RUNTIME_CLASS(CStructure))) {
            kind = "structure";
        } else if (object->IsKindOf(RUNTIME_CLASS(CUnit))) {
            kind = "unit";
        } else if (object->IsKindOf(RUNTIME_CLASS(CBackPack))) {
            kind = "backpack";
        }
        snprintf(item, sizeof(item), "%s%d:%s:%d@%d,%d", (i == 0) ? "" : " ", objects[i].first, kind, object->type_id,
                 object->x / 256, object->y / 256);
        note += item;
    }
    Manifest(verb_number, "ids", "ok", "", 0, "", note);
    return true;
}

bool VerbRender(const Args& args, int32_t verb_number) {
    if (g_view == nullptr) {
        return Fail("render <file>, after view");
    }
    if (args.size() != 2) {
        return Fail("render <file>");
    }
    CClientDC dc(g_view);
    g_view->OnDraw(&dc);
    if (g_view->sw_backbuf.empty() || g_view->sw_buf_w <= 0 || g_view->sw_buf_h <= 0) {
        return Fail("OnDraw produced no frame");
    }
    g_render_done = true;
    char note[200];
    snprintf(note, sizeof(note), "w=%d h=%d scroll_x=%d scroll_y=%d tiles_x=%d tiles_y=%d", g_view->sw_buf_w,
             g_view->sw_buf_h, g_view->scroll_x, g_view->scroll_y,
             g_view->view_tiles_x, g_view->view_tiles_y);
    EmitArtifact(verb_number, "render", args[1], g_view->sw_backbuf.data(), g_view->sw_backbuf.size() * 2, note);
    return true;
}

bool VerbHit(const Args& args, int32_t verb_number) {
    int32_t values[2] = {};
    if (g_view == nullptr || args.size() != 3 || !ArgI32Range(args, 1, values, 2)) {
        return Fail("hit <px> <py>, after render");
    }
    if (!g_render_done) {
        return Fail("hit needs a current frame; run render first");
    }
    CPoint point(values[0], values[1]);
    std::string ids;
    char number[16];
    for (int32_t i = 0; i < g_view->hit_count; i++) {
        if (::PtInRect(&g_view->hit_rects[i], point) != FALSE) {
            snprintf(number, sizeof(number), "%s%d", (ids.empty()) ? "" : ",", g_view->hit_ids[i]);
            ids += number;
        }
    }
    char note[96];
    snprintf(note, sizeof(note), "row=%d ids=%s", g_view->HitTestTileY(values[0], values[1]), ids.c_str());
    Manifest(verb_number, "hit", "ok", args[1] + " " + args[2], 0, "", note);
    return true;
}

// ============================================================================
// Primitive verbs
// ============================================================================

bool VerbClear(const Args& args, int32_t verb_number) {
    int32_t values[2] = {};
    if (args.size() != 3 || !ArgI32Range(args, 1, values, 2) || values[0] < 1 || values[0] > 8192 ||
        values[1] < 1 || values[1] > 8192) {
        return Fail("clear <w 1..8192> <h 1..8192>");
    }
    // The +32 column margin is what OnDraw reserves for partial tiles.
    int32_t stride = values[0] + 32;
    g_framebuffer.assign(static_cast<size_t>(stride) * static_cast<size_t>(values[1]), 0);
    memset(&g_selDrawBitmap, 0, sizeof(g_selDrawBitmap));
    g_selDrawBitmap.dwSize = sizeof(DDSURFACEDESC);
    g_selDrawBitmap.dwWidth = static_cast<DWORD>(stride);
    g_selDrawBitmap.dwHeight = static_cast<DWORD>(values[1]);
    g_selDrawBitmap.lPitch = static_cast<LONG>(stride * 2);
    g_selDrawBitmap.lpSurface = g_framebuffer.data();
    SetClipRect(0, 0, stride, values[1]);
    Manifest(verb_number, "clear", "ok", args[1] + "x" + args[2], 0, "", "");
    return true;
}

bool TerrainSource(int32_t tileset, int32_t variant, int32_t subtile, const uint8_t** pixels,
                   const uint16_t** palette) {
    if (tileset < 0 || tileset >= 32 || variant < 0 || variant >= 4 || subtile < 0 || subtile > 15 ||
        g_TerrainTiles[tileset][variant] == nullptr || g_TerrainPalettes[tileset] == nullptr) {
        return Fail("no such terrain tile");
    }
    *pixels = static_cast<const uint8_t*>(g_TerrainTiles[tileset][variant]->GetData()) + subtile * 1024;
    *palette = g_TerrainPalettes[tileset]->colors;
    return true;
}

// tile <x> <y> <c1> <c2> <c3> <c4> <tileset> <variant> <subtile>
bool VerbTile(const Args& args, int32_t /*verb_number*/) {
    int32_t values[9] = {};
    if (args.size() != 10 || !ArgI32Range(args, 1, values, 9)) {
        return Fail("tile <x> <y> <c1> <c2> <c3> <c4> <tileset> <variant> <subtile>");
    }
    const uint8_t* pixels = nullptr;
    const uint16_t* palette = nullptr;
    if (!TerrainSource(values[6], values[7], values[8], &pixels, &palette)) {
        return false;
    }
    DrawFlatTile(values[0], values[1], values[2], values[3], values[4], values[5], pixels, palette);
    return true;
}

// slope <x0> <x1> <y_tl> <y_tr> <y_bl> <y_br> <c1> <c2> <c3> <c4> <tileset> <variant> <subtile>
bool VerbSlope(const Args& args, int32_t /*verb_number*/) {
    int32_t values[13] = {};
    if (args.size() != 14 || !ArgI32Range(args, 1, values, 13)) {
        return Fail("slope <x0> <x1> <y_tl> <y_tr> <y_bl> <y_br> <c1> <c2> <c3> <c4> <tileset> <variant> <subtile>");
    }
    const uint8_t* pixels = nullptr;
    const uint16_t* palette = nullptr;
    if (!TerrainSource(values[10], values[11], values[12], &pixels, &palette)) {
        return false;
    }
    DrawSlopeTile(values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7], values[8],
                  values[9], pixels, palette);
    return true;
}

// blit <sheet> <frame> <mode> <x> <y> <light> <flip> [pal] [tilt]
bool VerbBlit(const Args& args, int32_t /*verb_number*/) {
    CSprite256* sheet = nullptr;
    int32_t values[6] = {};
    if (args.size() < 8 || args.size() > 10 || !LoadSheet(args[1], &sheet) || !ArgI32(args, 2, &values[0]) ||
        !ArgI32Range(args, 4, &values[1], 4) || (args.size() > 9 && !ArgI32(args, 9, &values[5]))) {
        return Fail("blit <sheet> <frame> <mode> <x> <y> <light> <flip> [pal] [tilt]");
    }
    int32_t frame = values[0];
    if (frame < 0 || frame >= static_cast<int32_t>(sheet->frames_count)) {
        return Fail("frame out of range");
    }
    const std::string& mode = args[3];
    if (mode == "draw") {
        sheet->Draw(values[1], values[2], frame, values[3], values[4]);
    } else if (mode == "drawblend") {
        sheet->DrawBlend(values[1], values[2], frame, values[3], values[4]);
    } else if (mode == "bright") {
        sheet->DrawBrightened(values[1], values[2], frame, values[3], values[4]);
    } else if (mode == "shadow") {
        sheet->DrawShadowed(values[1], values[2], frame, values[3], values[5], values[4]);
    } else if (mode == "palette" || mode == "paletteblend") {
        CGamePalette* palette = nullptr;
        if (!ResolvePalette(args.size() > 8 ? args[8] : "self", sheet, &palette)) {
            return Fail("bad palette spec");
        }
        if (mode == "palette") {
            sheet->DrawWithPalette(values[1], values[2], frame, values[3], palette, values[4]);
        } else {
            sheet->DrawWithPaletteBlend(values[1], values[2], frame, values[3], palette, values[4]);
        }
    } else {
        return Fail("unknown mode");
    }
    return true;
}

bool VerbLine(const Args& args, int32_t /*verb_number*/) {
    int32_t values[7] = {};
    if (args.size() != 8 || !ArgI32Range(args, 1, values, 7)) {
        return Fail("line <x0> <y0> <x1> <y1> <r> <g> <b>");
    }
    DrawLine16(values[0], values[1], values[2], values[3],
               MakeRgb16(static_cast<uint8_t>(values[4]), static_cast<uint8_t>(values[5]),
                         static_cast<uint8_t>(values[6])));
    return true;
}

bool VerbFill(const Args& args, int32_t /*verb_number*/) {
    int32_t values[7] = {};
    if (args.size() != 8 || !ArgI32Range(args, 1, values, 7)) {
        return Fail("fill <x0> <y0> <x1> <y1> <r> <g> <b>");
    }
    FillRect16(values[0], values[1], values[2], values[3],
               MakeRgb16(static_cast<uint8_t>(values[4]), static_cast<uint8_t>(values[5]),
                         static_cast<uint8_t>(values[6])));
    return true;
}

uint16_t* FontRamp(int32_t ramp) {
    uint16_t* ramps[13] = {
        clrsh_Black, clrsh_ShockingBlack, clrsh_TechBlack, clrsh_DullGold, clrsh_CoralRed,
        clrsh_ScreaminGreen, clrsh_Oxley, clrsh_GoldenFizz, clrsh_LuxorGold, clrsh_Cumin,
        clrsh_CharlieBrown, clrsh_CreteToRed, clrsh_ScreamGreenToRed,
    };
    return (ramp >= 0 && ramp < 13) ? ramps[ramp] : nullptr;
}

CGameFont* Font(int32_t font) {
    CGameFont* fonts[4] = { g_font1, g_font2, g_font3, g_font4 };
    return (font >= 1 && font <= 4) ? fonts[font - 1] : nullptr;
}

// text <font 1..4> <x> <y> <ramp 0..12> <shadow 0|1> <str>
bool VerbText(const Args& args, int32_t /*verb_number*/) {
    int32_t values[5] = {};
    if (args.size() != 7 || !ArgI32Range(args, 1, values, 5) || Font(values[0]) == nullptr ||
        FontRamp(values[3]) == nullptr) {
        return Fail("text <font 1..4> <x> <y> <ramp 0..12> <shadow 0|1> <str>");
    }
    if (values[4] != 0) {
        // The call DrawIdLabel makes.
        Font(values[0])->DrawTextWithShadow(values[1], values[2], args[6].c_str(), 0, FontRamp(values[3]), 1);
    } else {
        Font(values[0])->DrawTxt(values[1], values[2], args[6].c_str(), 0, FontRamp(values[3]));
    }
    return true;
}

bool VerbStrWidth(const Args& args, int32_t verb_number) {
    int32_t font = 0;
    if (args.size() != 3 || !ArgI32(args, 1, &font) || Font(font) == nullptr) {
        return Fail("strwidth <font 1..4> <str>");
    }
    char note[48];
    snprintf(note, sizeof(note), "width=%d", Font(font)->GetStrWidth(args[2].c_str()));
    Manifest(verb_number, "strwidth", "ok", args[2], 0, "", note);
    return true;
}

bool VerbFrame(const Args& args, int32_t verb_number) {
    if (args.size() != 2) {
        return Fail("frame <file>, after clear");
    }
    if (g_framebuffer.empty()) {
        return Fail("frame <file>, after clear");
    }
    EmitArtifact(verb_number, "frame", args[1], g_framebuffer.data(), g_framebuffer.size() * sizeof(uint16_t), "");
    return true;
}

// ============================================================================
// Table dumps
// ============================================================================

bool VerbGfxDump(const Args& args, int32_t verb_number) {
    if (args.size() != 2) {
        return Fail("gfx-dump <dir>");
    }
    std::string dir = args[1];
    MakeDirectories(dir);
    bool failed = false;
    auto emit = [&](const char* name, const void* data, size_t size) {
        std::string path = dir + "\\" + name;
        bool ok = WriteFileBytes(path.c_str(), data, size);
        failed = failed || !ok;
        Manifest(verb_number, "gfx", ok ? "ok" : "write-failed", name, size, Sha256Hex(data, size), "");
    };
    DumpGfxTables(emit);
    return !failed;
}

bool VerbAssetDump(const Args& args, int32_t verb_number) {
    if (args.size() != 2) {
        return Fail("asset-dump <file>");
    }
    if (!DirectoryPart(args[1]).empty()) {
        MakeDirectories(DirectoryPart(args[1]));
    }
    bool ok = false;
    auto emit = [&](const char* /*name*/, const void* data, size_t size) {
        ok = WriteFileBytes(args[1].c_str(), data, size);
        Manifest(verb_number, "assets", ok ? "ok" : "write-failed", args[1], size, Sha256Hex(data, size), "");
    };
    DumpAssets(emit);
    return ok;
}

bool VerbSpriteTables(const Args& args, int32_t verb_number) {
    if (args.size() != 2) {
        return Fail("sprite-tables <file>");
    }
    if (!DirectoryPart(args[1]).empty()) {
        MakeDirectories(DirectoryPart(args[1]));
    }
    bool ok = false;
    auto emit = [&](const char* /*name*/, const void* data, size_t size) {
        ok = WriteFileBytes(args[1].c_str(), data, size);
        Manifest(verb_number, "sprite_tables", ok ? "ok" : "write-failed", args[1], size, Sha256Hex(data, size),
                 "");
    };
    DumpSpriteTables(emit);
    return ok;
}

// ============================================================================
// Model operation verbs
// ============================================================================

// settile <x> <y> <tile> | setheight <x> <y> <h> | setobject <x> <y> <v>
bool VerbSetCell(const Args& args, int32_t /*verb_number*/, int32_t which) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t values[3] = {};
    if (doc == nullptr || args.size() != 4 || !ArgI32Range(args, 1, values, 3)) {
        return Fail("expected <x> <y> <value>");
    }
    MapData* map = doc->map_data;
    if (which == 0) {
        map->SetTile(values[0], values[1], static_cast<uint16_t>(values[2]));
    } else if (which == 1) {
        map->SetHeight(values[0], values[1], static_cast<int8_t>(values[2]));
    } else {
        map->SetObject(values[0], values[1], static_cast<uint8_t>(values[2]));
    }
    InvalidateView();
    return true;
}

bool VerbSetTile(const Args& args, int32_t verb_number) {
    return VerbSetCell(args, verb_number, 0);
}

bool VerbSetHeight(const Args& args, int32_t verb_number) {
    return VerbSetCell(args, verb_number, 1);
}

bool VerbSetObject(const Args& args, int32_t verb_number) {
    return VerbSetCell(args, verb_number, 2);
}

bool VerbAtTile(const Args& args, int32_t verb_number, int32_t which) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t values[2] = {};
    if (doc == nullptr || args.size() != 3 || !ArgI32Range(args, 1, values, 2)) {
        return Fail("expected <x> <y>");
    }
    MapData* map = doc->map_data;
    switch (which) {
    case 0: {
        map->AutoTile(values[0], values[1]);
        break;
    }
    case 1: {
        map->ApplyRoadPattern(values[0], values[1]);
        break;
    }
    case 2: {
        map->CycleTileVariant(values[0], values[1]);
        break;
    }
    case 3: {
        map->SmoothHeights(values[0], values[1]);
        break;
    }
    default: {
        map->FlattenStructuresNear(values[0], values[1]);
        break;
    }
    }
    InvalidateView();
    return true;
}

bool VerbAutoTile(const Args& args, int32_t verb_number) {
    return VerbAtTile(args, verb_number, 0);
}

bool VerbRoad(const Args& args, int32_t verb_number) {
    return VerbAtTile(args, verb_number, 1);
}

bool VerbCycle(const Args& args, int32_t verb_number) {
    return VerbAtTile(args, verb_number, 2);
}

bool VerbSmooth(const Args& args, int32_t verb_number) {
    return VerbAtTile(args, verb_number, 3);
}

bool VerbFlatten(const Args& args, int32_t verb_number) {
    return VerbAtTile(args, verb_number, 4);
}

bool VerbOccupancy(const Args& args, int32_t /*verb_number*/) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t mark = 0;
    if (doc == nullptr || args.size() != 2 || !ArgI32(args, 1, &mark)) {
        return Fail("occupancy <mark>");
    }
    doc->map_data->UpdateOccupancyFlags(static_cast<uint32_t>(mark));
    InvalidateView();
    return true;
}

bool VerbLight(const Args& args, int32_t /*verb_number*/) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t values[4] = {};
    if (doc == nullptr || args.size() != 5 || !ArgI32Range(args, 1, values, 4)) {
        return Fail("light <x1> <y1> <x2> <y2>; all zero means the whole map");
    }
    doc->map_data->RecalcLighting(values[0], values[1], values[2], values[3]);
    doc->map_data->CopyLightToDyn();
    InvalidateView();
    return true;
}

// find <x> <y>: what the click handlers ask the map before they act.
bool VerbFind(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t values[2] = {};
    if (doc == nullptr || args.size() != 3 || !ArgI32Range(args, 1, values, 2)) {
        return Fail("find <x> <y>");
    }
    MapData* map = doc->map_data;
    char note[160];
    snprintf(note, sizeof(note), "object=%u tile=%u altitude=%d map_object=%u",
             map->FindObjectAtTile(values[0], values[1]),
             map->GetTile(values[0], values[1]), map->GetHeight(values[0], values[1]),
             map->GetObject(values[0], values[1]));
    Manifest(verb_number, "find", "ok", args[1] + " " + args[2], 0, "", note);
    return true;
}

bool VerbFreeId(const Args& /*args*/, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    char note[48];
    snprintf(note, sizeof(note), "id=%u next_id=%u", doc->map_data->FindFreeId(), doc->map_data->next_id);
    Manifest(verb_number, "freeid", "ok", "", 0, "", note);
    return true;
}

bool VerbUndoStep(const Args& /*args*/, int32_t verb_number, int32_t which) {
    CMapEditorDoc* doc = RequireDoc();
    if (doc == nullptr) {
        return false;
    }
    const char* name = "undo-begin";
    const char* result = "";
    switch (which) {
    case 0: {
        doc->BeginUndoTransaction();
        break;
    }
    case 1: {
        result = doc->CommitUndoTransaction() ? "committed" : "empty";
        break;
    }
    case 2: {
        doc->CancelUndoTransaction();
        break;
    }
    case 3: {
        name = "undo";
        result = doc->Undo() ? "done" : "nothing";
        break;
    }
    default: {
        name = "redo";
        result = doc->Redo() ? "done" : "nothing";
        break;
    }
    }
    char note[64];
    snprintf(note, sizeof(note), "%s can_undo=%d can_redo=%d", result, doc->CanUndo() ? 1 : 0,
             doc->CanRedo() ? 1 : 0);
    Manifest(verb_number, name, "ok", "", 0, "", note);
    InvalidateView();
    return true;
}

bool VerbUndoBegin(const Args& args, int32_t verb_number) {
    return VerbUndoStep(args, verb_number, 0);
}

bool VerbUndoCommit(const Args& args, int32_t verb_number) {
    return VerbUndoStep(args, verb_number, 1);
}

bool VerbUndoCancel(const Args& args, int32_t verb_number) {
    return VerbUndoStep(args, verb_number, 2);
}

bool VerbUndo(const Args& args, int32_t verb_number) {
    return VerbUndoStep(args, verb_number, 3);
}

bool VerbRedo(const Args& args, int32_t verb_number) {
    return VerbUndoStep(args, verb_number, 4);
}

// OnEditCopy / OnEditCut without the clipboard: the selection goes to the
// in-memory clipboard and its bytes into the manifest.
bool VerbCopy(const Args& args, int32_t verb_number, bool is_cut) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t values[4] = {};
    if (doc == nullptr || g_view == nullptr || args.size() != 5 || !ArgI32Range(args, 1, values, 4)) {
        return Fail("copy|cut <x1> <y1> <x2> <y2>, after view");
    }
    g_view->sel_x1 = values[0];
    g_view->sel_y1 = values[1];
    g_view->sel_x2 = values[2];
    g_view->sel_y2 = values[3];

    CSharedFile shared(GMEM_MOVEABLE | GMEM_DDESHARE, 4096);
    CArchive archive(&shared, CArchive::store);
    if (is_cut) {
        doc->BeginUndoTransaction();
    }
    g_view->SerializeSelection(archive, is_cut ? 1 : 0);
    archive.Close();
    if (is_cut) {
        doc->CommitUndoTransaction();
    }
    HANDLE memory = shared.Detach();
    SIZE_T size = ::GlobalSize(memory);
    void* bytes = ::GlobalLock(memory);
    if (bytes == nullptr) {
        ::GlobalFree(memory);
        return Fail("cannot read the selection");
    }
    g_clipboard.assign(static_cast<uint8_t*>(bytes), static_cast<uint8_t*>(bytes) + size);
    ::GlobalUnlock(memory);
    ::GlobalFree(memory);

    InvalidateView();
    Manifest(verb_number, is_cut ? "cut" : "copy", "ok", "", g_clipboard.size(),
             Sha256Hex(g_clipboard.data(), g_clipboard.size()), g_verb_messages);
    return true;
}

bool VerbCopyOnly(const Args& args, int32_t verb_number) {
    return VerbCopy(args, verb_number, false);
}

bool VerbCut(const Args& args, int32_t verb_number) {
    return VerbCopy(args, verb_number, true);
}

// The 0xE125 branch of OnLButtonUp without the clipboard, inside the
// transaction the mouse down opened.
bool VerbPaste(const Args& args, int32_t /*verb_number*/) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t values[2] = {};
    if (doc == nullptr || g_view == nullptr || args.size() != 3 || !ArgI32Range(args, 1, values, 2)) {
        return Fail("paste <x> <y>, after view");
    }
    if (g_clipboard.empty()) {
        return Fail("nothing to paste; run copy or cut first");
    }
    HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, g_clipboard.size());
    if (memory == nullptr) {
        return Fail("out of memory");
    }
    memcpy(::GlobalLock(memory), g_clipboard.data(), g_clipboard.size());
    ::GlobalUnlock(memory);

    CSharedFile shared(GMEM_MOVEABLE | GMEM_DDESHARE, 4096);
    shared.SetHandle(memory, FALSE);
    CArchive archive(&shared, CArchive::load);
    // OnLButtonDown records the clicked tile; the paste offsets from it.
    g_LastTileX = values[0];
    g_LastTileY = values[1];
    doc->BeginUndoTransaction();
    g_view->SerializeSelection(archive, 0);
    archive.Close();
    shared.Detach();
    ::GlobalFree(memory);
    doc->CommitUndoTransaction();
    doc->UpdateAllViews(nullptr, 0, nullptr);
    InvalidateView();
    return true;
}

bool VerbRaiseAll(const Args& /*args*/, int32_t /*verb_number*/) {
    if (g_view == nullptr || RequireDoc() == nullptr) {
        return Fail("raiseall, after view");
    }
    g_view->RaiseAllHeights();
    InvalidateView();
    return true;
}

bool VerbLowerAll(const Args& /*args*/, int32_t /*verb_number*/) {
    if (g_view == nullptr || RequireDoc() == nullptr) {
        return Fail("lowerall, after view");
    }
    g_view->LowerAllHeights();
    InvalidateView();
    return true;
}

// unittemplate <field> <value>: the placement template the unit bar edits.
bool VerbUnitTemplate(const Args& args, int32_t /*verb_number*/) {
    int32_t number = 0;
    if (args.size() != 3 || !ToI32(args[2], &number) || g_CurrentUnitTemplate == nullptr) {
        return Fail("unittemplate <field> <value>");
    }
    CUnit* unit = g_CurrentUnitTemplate;
    const std::string& field = args[1];
    if (field == "type_id") {
        unit->type_id = number;
    } else if (field == "face") {
        unit->face = number;
    } else if (field == "server_id") {
        unit->server_id = number;
    } else if (field == "hp") {
        unit->hp = static_cast<int16_t>(number);
    } else if (field == "max_hp") {
        unit->max_hp = static_cast<int16_t>(number);
    } else if (field == "view_range") {
        unit->view_range = number;
    } else if (field == "group_id") {
        unit->group_id = number;
    } else if (field == "unit_flags") {
        unit->unit_flags = static_cast<uint32_t>(number);
    } else if (field == "quest_flags") {
        unit->quest_flags = number;
    } else if (field == "angle") {
        unit->angle = number;
    } else if (field == "sack_idx") {
        unit->sack_idx = number;
    } else if (field == "id") {
        unit->id = static_cast<uint16_t>(number);
    } else {
        return Fail("unknown field");
    }
    return true;
}

// structtemplate <field> <value>; player is a 1-based player id, 0 for none.
bool VerbStructTemplate(const Args& args, int32_t /*verb_number*/) {
    int32_t number = 0;
    if (args.size() != 3 || !ToI32(args[2], &number)) {
        return Fail("structtemplate <field> <value>");
    }
    CGameObject* structure = &g_CurrentStructTemplate;
    const std::string& field = args[1];
    if (field == "type_id") {
        structure->type_id = number;
    } else if (field == "hp") {
        structure->hp = static_cast<int16_t>(number);
    } else if (field == "id") {
        structure->id = static_cast<uint16_t>(number);
    } else if (field == "angle") {
        structure->angle = number;
    } else if (field == "anim_frame") {
        structure->anim_frame = number;
    } else if (field == "player") {
        structure->player = nullptr;
        if (number > 0 && g_doc != nullptr && number <= g_doc->map_data->players.GetSize()) {
            structure->player = g_doc->map_data->players[number - 1];
        }
    } else {
        return Fail("unknown field");
    }
    return true;
}

// The free-area branch of the 0x8043 tool in OnLButtonUp. player_id is
// 1-based; 0 leaves the template's player as it is. hp is the struct bar's
// selected value in the GUI.
bool VerbAddStruct(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t tx = 0;
    int32_t ty = 0;
    int32_t type_id = 0;
    int32_t player_id = 0;
    int32_t hp = 100;
    if (doc == nullptr || args.size() < 4 || args.size() > 6 || !ArgI32(args, 1, &tx) || !ArgI32(args, 2, &ty) ||
        !ArgI32(args, 3, &type_id) || (args.size() > 4 && !ArgI32(args, 4, &player_id)) ||
        (args.size() > 5 && !ArgI32(args, 5, &hp))) {
        return Fail("addstruct <tx> <ty> <type_id> [player_id] [hp]");
    }
    MapData* map = doc->map_data;
    if (type_id < 0 || type_id >= g_StructureInfos.GetSize() || g_StructureInfos[type_id] == nullptr) {
        return Fail("no such structure type");
    }
    if (player_id < 0 || player_id > map->players.GetSize()) {
        return Fail("no such player");
    }

    doc->BeginUndoTransaction();
    g_CurrentStructTemplate.type_id = type_id;
    if (player_id > 0) {
        g_CurrentStructTemplate.player = map->players[player_id - 1];
    }
    g_CurrentStructTemplate.x = tx * 256 + 128;
    g_CurrentStructTemplate.y = ty * 256 + 128;
    g_CurrentStructTemplate.hp = static_cast<int16_t>(hp);
    g_CurrentStructTemplate.id = 0xFFFF;
    map->AddStructureFromTemplate(g_CurrentStructTemplate);
    doc->CommitUndoTransaction();
    doc->UpdateAllViews(nullptr, 0, nullptr);
    InvalidateView();
    char note[96];
    snprintf(note, sizeof(note), "objects=%d", map->objects_by_id.GetCount());
    Manifest(verb_number, "addstruct", "ok", args[1] + " " + args[2], 0, "", note);
    return true;
}

// The 0x8049 tool in OnLButtonDown. The GUI passes map->light_dirty as the
// player; the defaults reproduce that call (2 x 3, type 33).
bool VerbAddBridge(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t tx = 0;
    int32_t ty = 0;
    int32_t bw = 2;
    int32_t bh = 3;
    int32_t player_id = -1;
    int32_t type_id = 33;
    if (doc == nullptr || args.size() < 3 || args.size() > 7 || !ArgI32(args, 1, &tx) || !ArgI32(args, 2, &ty) ||
        (args.size() > 3 && !ArgI32(args, 3, &bw)) || (args.size() > 4 && !ArgI32(args, 4, &bh)) ||
        (args.size() > 5 && !ArgI32(args, 5, &player_id)) || (args.size() > 6 && !ArgI32(args, 6, &type_id))) {
        return Fail("addbridge <tx> <ty> [w 2] [h 3] [player_id] [type_id 33]");
    }
    MapData* map = doc->map_data;
    if (player_id < 0) {
        player_id = map->light_dirty;
    }

    doc->BeginUndoTransaction();
    CBridge* bridge = map->AddBridge(tx, ty, 100, player_id, bw, bh, type_id);
    doc->CommitUndoTransaction();
    doc->UpdateAllViews(nullptr, 0, nullptr);
    InvalidateView();
    Manifest(verb_number, "addbridge", bridge != nullptr ? "ok" : "rejected", args[1] + " " + args[2], 0, "", "");
    return true;
}

// The "empty tile" branch of the 0x804A tool in OnLButtonUp. player_id is
// 1-based; 0 leaves the template's player as it is.
bool VerbAddUnit(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t tx = 0;
    int32_t ty = 0;
    int32_t player_id = 0;
    if (doc == nullptr || args.size() < 3 || args.size() > 4 || !ArgI32(args, 1, &tx) || !ArgI32(args, 2, &ty) ||
        (args.size() > 3 && !ArgI32(args, 3, &player_id))) {
        return Fail("addunit <tx> <ty> [player_id]");
    }
    MapData* map = doc->map_data;
    if (player_id < 0 || player_id > map->players.GetSize()) {
        return Fail("no such player");
    }
    CUnit* unit = g_CurrentUnitTemplate;

    doc->BeginUndoTransaction();
    if (player_id > 0) {
        unit->player = map->players[player_id - 1];
    }
    unit->x = tx * 256 + 128;
    unit->y = ty * 256 + 128;
    if (map->max_group_id < static_cast<uint32_t>(unit->group_id)) {
        map->max_group_id = static_cast<uint32_t>(unit->group_id);
    }
    if (g_RandomUnitAngle != 0) {
        unit->angle = (std::rand() * 15) / 0x7FFF;
    }
    unit->id = static_cast<uint16_t>(map->FindFreeId());
    map->AddUnit(unit);
    doc->CommitUndoTransaction();
    doc->UpdateAllViews(nullptr, 0, nullptr);
    InvalidateView();
    Manifest(verb_number, "addunit", "ok", args[1] + " " + args[2], 0, "", "");
    return true;
}

// The new-sack branch of the 0x8052 tool: an empty sack, money included.
bool VerbAddBackpack(const Args& args, int32_t verb_number) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t tx = 0;
    int32_t ty = 0;
    int32_t money = 0;
    if (doc == nullptr || args.size() < 3 || args.size() > 4 || !ArgI32(args, 1, &tx) || !ArgI32(args, 2, &ty) ||
        (args.size() > 3 && !ArgI32(args, 3, &money))) {
        return Fail("addbackpack <tx> <ty> [money]");
    }
    MapData* map = doc->map_data;

    doc->BeginUndoTransaction();
    SackData* sack = new SackData();
    sack->money = money;
    map->AddBackpack(static_cast<uint16_t>(map->FindFreeId()), tx, ty, sack);
    doc->CommitUndoTransaction();
    doc->UpdateAllViews(nullptr, 0, nullptr);
    InvalidateView();
    Manifest(verb_number, "addbackpack", "ok", args[1] + " " + args[2], 0, "", "");
    return true;
}

bool VerbRemoveAt(const Args& args, int32_t verb_number, int32_t which) {
    CMapEditorDoc* doc = RequireDoc();
    int32_t values[2] = {};
    const char* name = "removestruct";
    if (which == 1) {
        name = "removeunit";
    } else if (which == 2) {
        name = "removebackpack";
    }
    if (doc == nullptr || args.size() != 3 || !ArgI32Range(args, 1, values, 2)) {
        return Fail("expected <x> <y>");
    }
    doc->BeginUndoTransaction();
    if (which == 0) {
        doc->map_data->RemoveStructureAt(values[0], values[1]);
    } else if (which == 1) {
        doc->map_data->RemoveUnitAt(values[0], values[1]);
    } else {
        doc->map_data->RemoveBackpackAt(values[0], values[1]);
    }
    doc->CommitUndoTransaction();
    doc->UpdateAllViews(nullptr, 0, nullptr);
    InvalidateView();
    Manifest(verb_number, name, "ok", args[1] + " " + args[2], 0, "", "");
    return true;
}

bool VerbRemoveStruct(const Args& args, int32_t verb_number) {
    return VerbRemoveAt(args, verb_number, 0);
}

bool VerbRemoveUnit(const Args& args, int32_t verb_number) {
    return VerbRemoveAt(args, verb_number, 1);
}

bool VerbRemoveBackpack(const Args& args, int32_t verb_number) {
    return VerbRemoveAt(args, verb_number, 2);
}

// ============================================================================
// Runner
// ============================================================================

struct VerbEntry {
    const char* name;
    VerbFn fn;
};

const VerbEntry kVerbs[] = {
    { "sha256-selftest", VerbSelfTest },
    { "probe-assert", VerbProbeAssert },
    { "keep", VerbKeep },
    { "srand", VerbSrand },
    { "rand", VerbRand },
    { "echo", VerbEcho },
    { "flag", VerbFlag },
    { "reloadpalettes", VerbReloadPalettes },
    { "loadsheet", VerbLoadSheet },
    { "load", VerbLoad },
    { "new", VerbNew },
    { "save", VerbSave },
    { "dump", VerbDump },
    { "header", VerbHeader },
    { "props", VerbProps },
    { "view", VerbView },
    { "grid", VerbGrid },
    { "showsel", VerbShowSelection },
    { "sel", VerbSel },
    { "select", VerbSelect },
    { "unselect", VerbUnselect },
    { "render", VerbRender },
    { "hit", VerbHit },
    { "clear", VerbClear },
    { "tile", VerbTile },
    { "slope", VerbSlope },
    { "blit", VerbBlit },
    { "line", VerbLine },
    { "fill", VerbFill },
    { "text", VerbText },
    { "strwidth", VerbStrWidth },
    { "frame", VerbFrame },
    { "gfx-dump", VerbGfxDump },
    { "asset-dump", VerbAssetDump },
    { "sprite-tables", VerbSpriteTables },
    { "settile", VerbSetTile },
    { "setheight", VerbSetHeight },
    { "setobject", VerbSetObject },
    { "autotile", VerbAutoTile },
    { "road", VerbRoad },
    { "cycle", VerbCycle },
    { "smooth", VerbSmooth },
    { "flatten", VerbFlatten },
    { "occupancy", VerbOccupancy },
    { "light", VerbLight },
    { "find", VerbFind },
    { "freeid", VerbFreeId },
    { "ids", VerbIds },
    { "undo-begin", VerbUndoBegin },
    { "undo-commit", VerbUndoCommit },
    { "undo-cancel", VerbUndoCancel },
    { "undo", VerbUndo },
    { "redo", VerbRedo },
    { "copy", VerbCopyOnly },
    { "cut", VerbCut },
    { "paste", VerbPaste },
    { "raiseall", VerbRaiseAll },
    { "lowerall", VerbLowerAll },
    { "unittemplate", VerbUnitTemplate },
    { "structtemplate", VerbStructTemplate },
    { "addstruct", VerbAddStruct },
    { "addbridge", VerbAddBridge },
    { "addunit", VerbAddUnit },
    { "addbackpack", VerbAddBackpack },
    { "removestruct", VerbRemoveStruct },
    { "removeunit", VerbRemoveUnit },
    { "removebackpack", VerbRemoveBackpack },
};

const VerbEntry* FindVerb(const std::string& name) {
    for (const VerbEntry& entry : kVerbs) {
        if (name == entry.name) {
            return &entry;
        }
    }
    return nullptr;
}

// C++ exceptions are handled here; the frame with the structured handler
// must not hold objects that need unwinding.
uint32_t ExecuteVerb(const Args& tokens, int32_t verb_number) {
    const VerbEntry* entry = FindVerb(tokens[0]);
    if (entry == nullptr) {
        Log("  unknown verb");
        return kVerbFailed;
    }
    try {
        return entry->fn(tokens, verb_number) ? kVerbOk : kVerbFailed;
    } catch (const FatalLoad& /*fatal*/) {
        // LogMessageBox has written the message.
        return kVerbFatal;
    } catch (CException* error) {
        TCHAR message[512];
        message[0] = '\0';
        error->GetErrorMessage(message, sizeof(message) / sizeof(message[0]));
        Log("  CException: %hs", message);
        error->Delete();
        return kVerbFailed;
    } catch (const std::exception& error) {
        Log("  exception: %s", error.what());
        return kVerbFailed;
    } catch (...) {
        Log("  unknown exception");
        return kVerbFailed;
    }
}

bool OpenSymbols() {
    if (!g_symbols_ready) {
        ::SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
        g_symbols_ready = ::SymInitialize(::GetCurrentProcess(), nullptr, TRUE) != FALSE;
    }
    return g_symbols_ready;
}

// Module and offset of an address, plus the symbol and source line when the
// PDB is found.
std::string DescribeAddress(DWORD64 address) {
    const char* module_name = "?";
    DWORD64 offset = address;
    HMODULE module = nullptr;
    if (::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCSTR>(static_cast<uintptr_t>(address)), &module) != FALSE) {
        char module_file[MAX_PATH];
        if (::GetModuleFileNameA(module, module_file, MAX_PATH) != 0) {
            const char* slash = strrchr(module_file, '\\');
            module_name = (slash != nullptr) ? slash + 1 : module_file;
        }
        offset = address - reinterpret_cast<uintptr_t>(module);
    }
    char text[600];
    snprintf(text, sizeof(text), "%s+0x%08llX", module_name, static_cast<unsigned long long>(offset));
    if (!g_symbols_ready) {
        return text;
    }
    HANDLE process = ::GetCurrentProcess();
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 256] = {};
    SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;
    DWORD64 displacement = 0;
    if (::SymFromAddr(process, address, &displacement, symbol) != FALSE) {
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " %s+0x%llX", symbol->Name,
                 static_cast<unsigned long long>(displacement));
        IMAGEHLP_LINE64 line = {};
        line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
        DWORD line_offset = 0;
        if (::SymGetLineFromAddr64(process, address, &line_offset, &line) != FALSE) {
            snprintf(text + strlen(text), sizeof(text) - strlen(text), " (%s:%lu)", line.FileName, line.LineNumber);
        }
    }
    return text;
}

// What an exception is and where it happened.
void LogException(EXCEPTION_POINTERS* info) {
    EXCEPTION_RECORD* record = info->ExceptionRecord;
    uint32_t code = record->ExceptionCode;
    const char* kind = (code == EXCEPTION_BREAKPOINT) ? "assertion break" : "structured exception";
    char detail[80] = "";
    if (code == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
        snprintf(detail, sizeof(detail), " (%s 0x%08llX)",
                 (record->ExceptionInformation[0] == 0) ? "read from" : "write to",
                 static_cast<unsigned long long>(record->ExceptionInformation[1]));
    }
    Log("  %s 0x%08X%s at %s", kind, code, detail,
        DescribeAddress(reinterpret_cast<uintptr_t>(record->ExceptionAddress)).c_str());
}

// The registers StackWalk64 starts from, those of the faulting instruction.
bool InitStackFrame(const CONTEXT& context, STACKFRAME64& frame, DWORD* machine) {
#if defined(_M_IX86)
    frame.AddrPC.Offset = context.Eip;
    frame.AddrFrame.Offset = context.Ebp;
    frame.AddrStack.Offset = context.Esp;
    *machine = IMAGE_FILE_MACHINE_I386;
#elif defined(_M_X64)
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
    *machine = IMAGE_FILE_MACHINE_AMD64;
#else
    (void)context;
    (void)frame;
    (void)machine;
    return false;
#endif
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;
    return true;
}

// The stack from the faulting instruction outward.
void LogFaultStack(EXCEPTION_POINTERS* info) {
    CONTEXT context = *info->ContextRecord;
    STACKFRAME64 frame = {};
    DWORD machine = 0;
    if (!InitStackFrame(context, frame, &machine)) {
        return;
    }
    // The first walk only reports the frame it starts from.
    Log("    at %s", DescribeAddress(frame.AddrPC.Offset).c_str());
    HANDLE process = ::GetCurrentProcess();
    HANDLE thread = ::GetCurrentThread();
    auto walk = [&]() {
        return ::StackWalk64(machine, process, thread, &frame, &context, nullptr, ::SymFunctionTableAccess64,
                             ::SymGetModuleBase64, nullptr) != FALSE;
    };
    if (!walk()) {
        return;
    }
    for (int32_t depth = 1; depth < 24; depth++) {
        if (!walk() || frame.AddrPC.Offset == 0) {
            break;
        }
        Log("    at %s", DescribeAddress(frame.AddrPC.Offset).c_str());
    }
}

void LogFaultUnguarded(EXCEPTION_POINTERS* info) {
    if (info->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW) {
        // There is no stack left to look symbols up on.
        Log("  structured exception 0xC00000FD (stack overflow)");
        return;
    }
    LogException(info);
    LogFaultStack(info);
}

// Reporting a fault must not turn the recorded verb into a dead process.
void LogFault(EXCEPTION_POINTERS* info) {
    __try {
        LogFaultUnguarded(info);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("  fault 0x%08X while reporting", static_cast<unsigned int>(::GetExceptionCode()));
    }
}

// The __except filter of a verb. It runs in the first pass, while the faulting
// frames are still on the stack and GetExceptionInformation() is valid. The
// handler body runs after the unwind, when its own calls have overwritten
// both, so it gets the code only.
int32_t ReportFault(EXCEPTION_POINTERS* info) {
    g_fault_code = info->ExceptionRecord->ExceptionCode;
    LogFault(info);
    return EXCEPTION_EXECUTE_HANDLER;
}

// A fault or an assertion break ends the verb and is recorded; the run goes
// on with the next verb.
uint32_t RunVerbGuarded(const Args& tokens, int32_t verb_number) {
    __try {
        return ExecuteVerb(tokens, verb_number);
    } __except (ReportFault(GetExceptionInformation())) {
        return (g_fault_code == EXCEPTION_BREAKPOINT) ? kVerbAssert : kVerbCrashed;
    }
}

// A fault outside a verb is a dead process. This is the only trace it leaves
// in log.txt; inside a verb the guard reports instead. C++ throws are control
// flow and are not logged.
LONG WINAPI LogFirstChance(EXCEPTION_POINTERS* info) {
    uint32_t code = info->ExceptionRecord->ExceptionCode;
    if (!g_verb_active && code != 0xE06D7363) {
        OpenOutputs();
        Log("fault outside a verb:");
        LogFault(info);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

const char* StatusText(uint32_t status) {
    switch (status) {
    case kVerbFailed: {
        return "failed";
    }
    case kVerbCrashed: {
        return "crashed";
    }
    case kVerbAssert: {
        return "assert";
    }
    case kVerbFatal: {
        return "fatal";
    }
    default: {
        return "ok";
    }
    }
}

[[noreturn]] void Run() {
    OpenOutputs();
    InstallQuietReports();
    // Nobody is there to answer a system box.
    ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    g_ShowMiniMap = 0;       // the minimap rebuilds through the MDI frame
    g_AnimateStructures = 0; // its frame depends on the wall clock
    // Load the PDB now: a fault report is no place to parse sixty megabytes.
    if (OpenSymbols()) {
        DescribeAddress(reinterpret_cast<uintptr_t>(&Run));
    }
    Log("rea2mep headless oracle, build %s", (g_BuildVersion != nullptr) ? g_BuildVersion : "");
    if (g_script_path.empty()) {
        Log("no script after -headless");
        ExitWith(kExitUsage);
    }
    std::vector<uint8_t> script;
    if (!ReadWholeFile(g_script_path.c_str(), script)) {
        Log("cannot read script %s", g_script_path.c_str());
        ExitWith(kExitUsage);
    }
    std::string text(script.begin(), script.end());

    int32_t verb_number = 0;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = text.substr(start, end - start);
        start = end + 1;

        Args tokens;
        SplitTokens(line.c_str(), tokens);
        if (tokens.empty() || tokens[0][0] == '#') {
            continue;
        }
        ++verb_number;
        g_verb_messages.clear();
        g_verb_active = true;
        uint32_t status = RunVerbGuarded(tokens, verb_number);
        g_verb_active = false;
        const char* status_text = StatusText(status);
        Log("verb %d %s -> %s", verb_number, OneLine(line).c_str(), status_text);
        if (status != kVerbOk) {
            Manifest(verb_number, tokens[0].c_str(), status_text, "", 0, "", g_verb_messages);
            ++g_failed_verbs;
            if (status != kVerbFailed && status != kVerbFatal) {
                // The document may be half way through something; drop it.
                CloseDocGuarded();
            }
        }
    }

    CloseDocGuarded();
    Log("%d verbs, %d failed", verb_number, g_failed_verbs);
    ExitWith((g_failed_verbs != 0) ? kExitVerbFailed : kExitOk);
}

} // namespace

namespace EditorHeadless {

bool DetectCommandLine() {
    Args args;
    SplitTokens(::GetCommandLineA(), args);
    for (size_t i = 1; i < args.size(); i++) {
        if (_stricmp(args[i].c_str(), "-headless") == 0) {
            g_headless = true;
            if (i + 1 < args.size()) {
                g_script_path = args[i + 1];
            }
        } else if (_stricmp(args[i].c_str(), "-out") == 0 && i + 1 < args.size()) {
            g_out_dir = args[i + 1];
        }
    }
    if (g_headless) {
        ::AddVectoredExceptionHandler(1, LogFirstChance);
    }
    return g_headless;
}

void RunIfRequested() {
    if (g_headless) {
        Run();
    }
}

bool FailBringUp(const char* message) {
    if (!g_headless) {
        return false;
    }
    OpenOutputs();
    Log("bring-up failed: %s", message);
    ExitWith(kExitBringUp);
}

bool LogMessageBox(const char* text, uint32_t type, int32_t* result) {
    if (!g_headless) {
        return false;
    }
    OpenOutputs();
    Log("message box suppressed (type %u): %s", type, (text != nullptr) ? text : "");
    g_verb_messages += std::string((text != nullptr) ? text : "") + "\n";
    if (text != nullptr && strncmp(text, kFatalLoadPrefix, strlen(kFatalLoadPrefix)) == 0) {
        throw FatalLoad();
    }
    if (result != nullptr) {
        *result = IDOK;
    }
    return true;
}

bool ShiftHeld() {
    return !g_headless && (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
}

void AfterMainFrameCreated(CFrameWnd* /*main_frame*/, CDocTemplate* /*doc_template*/) {
    // Reserved for the optional GUI automation mode.
}

}
