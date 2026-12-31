#include "patch/signs.h"

#include "core/charset.h"
#include "file.h"
#include "game_app.h"
#include "gfx.h"
#include "main_window.h"
#include "patch/client_config.h"
#include "patch/locale.h"
#include "vis_core.h"

#include <cctype>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace tangar_signs {
namespace {

struct SignEntry {
    std::string title;
    std::string body;
};

std::unordered_map<int32_t, SignEntry> s_signs;
std::string s_active_title;
std::string s_active_body;

bool IsBlankLine(const std::string& line) {
    for (char ch : line) {
        if (ch != ' ' && ch != '\t') {
            return false;
        }
    }
    return true;
}

std::string TrimHorizontal(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        start++;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) {
        end--;
    }
    return s.substr(start, end - start);
}

// Match a section header starting at column 0: "[<digits>]" followed by EOL or space/tab.
bool ParseHeaderLine(const std::string& line, int32_t& out_id, std::string& out_title) {
    if (line.size() < 3 || line[0] != '[') {
        return false;
    }
    size_t pos = 1;
    while (pos < line.size() && std::isdigit(static_cast<unsigned char>(line[pos]))) {
        pos++;
    }
    if (pos == 1 || pos >= line.size() || line[pos] != ']') {
        return false;
    }
    size_t after = pos + 1;
    if (after < line.size() && line[after] != ' ' && line[after] != '\t') {
        return false;
    }

    char* endptr = nullptr;
    long val = std::strtol(line.c_str() + 1, &endptr, 10);
    if (endptr != line.c_str() + pos || val < 0) {
        return false;
    }

    out_id = static_cast<int32_t>(val);
    out_title = (after < line.size()) ? TrimHorizontal(line.substr(after)) : std::string();
    return true;
}

void FlushEntry(int32_t id, const std::string& title, std::vector<std::string>& lines) {
    if (id < 0) {
        return;
    }
    size_t first = 0;
    while (first < lines.size() && IsBlankLine(lines[first])) {
        first++;
    }
    size_t last = lines.size();
    while (last > first && IsBlankLine(lines[last - 1])) {
        last--;
    }
    if (first >= last) {
        return;
    }

    std::string body;
    for (size_t i = first; i < last; i++) {
        if (i > first) {
            body += "\r\n";
        }
        body += lines[i];
    }

    s_signs[id] = SignEntry{title, std::move(body)};
}

class VisSignDialog : public VisMessageBoxWithList {
public:
    VisSignDialog(int32_t id, int32_t l, int32_t t, int32_t r, int32_t b, const char* body, const char* title)
        : VisMessageBoxWithList(id, l, t, r, b, body, title, 0) {}

    void OnCreate() override {
        constexpr int32_t kMarginX = 40;
        constexpr int32_t kOkGapBottom = 72; // 12px above OK button (at Height - 60)

        int32_t content_top = 40;
        if (this->title != nullptr && this->title[0] != '\0') {
            if (g_font1->GetStrWidth(this->title) > this->rect.Width() - kMarginX * 2) {
                VisMultiText* hdr = new VisMultiText(0, kMarginX, 32, this->rect.Width() - 50, 104, this->title, g_font1, p_clrsh_Black, 0);
                this->AddChild(hdr);
                hdr->SizesCheck();
                content_top = hdr->GetRect().bottom + 12;
            } else {
                VisLabel* lbl = new VisLabel(1, kMarginX, 32, this->rect.Width() - kMarginX, 56, this->title, g_font1, p_clrsh_Black, CGameFont::ALIGN_HCENTER);
                this->AddChild(lbl);
                content_top = 64;
            }
        }

        Rect content_rect(kMarginX, content_top, this->rect.Width() - kMarginX, this->rect.Height() - kOkGapBottom);
        VisMultiText* txt = new VisMultiText(2, ToWinRect(content_rect), static_cast<const char*>(this->payload), g_font1, p_clrsh_Black, 0);
        this->AddChild(txt);
        txt->SizesCheck();

        // Shrink-to-fit for short signs while keeping full height when scrolling.
        // VisWindow::UpdateWinRect() floors height to ((h - 104) / 64) * 64 + 104,
        // so round up to the next tile boundary to guarantee the text + OK button fit.
        int32_t needed_h = txt->GetRect().bottom + kOkGapBottom;
        if (needed_h < this->rect.Height()) {
            int32_t snapped_h = 104;
            if (needed_h > 104) {
                snapped_h = ((needed_h - 104 + 63) / 64) * 64 + 104;
            }
            if (snapped_h < this->rect.Height()) {
                this->rect.bottom = this->rect.top + snapped_h;
                this->UpdateWinRect();
            }
        }

        Rect ok_rect(this->rect.Width() / 2 - 48, this->rect.Height() - 60, this->rect.Width() / 2 + 48, this->rect.Height() - 36);
        VisButton* btn = new VisButton(4, ToWinRect(ok_rect), txt_dialogs.GetLine(0), g_font1, nullptr, 0x445, 0, "");
        this->AddChild(btn);
        btn->ChangeFlags(FLAG_DEFAULT_BUTTON, true);
    }
};

} // namespace

static void ParseSignsFile(const char* path) {
    ResArchiveFile f;
    if (!f.Open(path, BinaryFile::kRead)) {
        return;
    }

    uint32_t len = static_cast<uint32_t>(f.GetLength());
    if (len == 0) {
        f.Close();
        return;
    }

    std::vector<char> buf(len + 1, '\0');
    f.Read(buf.data(), len);
    f.Close();

    Cp1251ToCp866(buf.data(), buf.data());

    int32_t current_id = -1;
    std::string current_title;
    std::vector<std::string> current_lines;

    const char* p = buf.data();
    const char* end = buf.data() + len;
    while (p <= end) {
        const char* line_start = p;
        while (p < end && *p != '\r' && *p != '\n') {
            p++;
        }
        std::string line(line_start, static_cast<size_t>(p - line_start));

        int32_t header_id = -1;
        std::string header_title;
        if (ParseHeaderLine(line, header_id, header_title)) {
            FlushEntry(current_id, current_title, current_lines);
            current_id = header_id;
            current_title = std::move(header_title);
            current_lines.clear();
        } else if (current_id >= 0) {
            current_lines.push_back(std::move(line));
        }

        if (p >= end) {
            break;
        }
        if (*p == '\r' && (p + 1) < end && *(p + 1) == '\n') {
            p += 2;
        } else {
            p += 1;
        }
    }

    FlushEntry(current_id, current_title, current_lines);
}

void LoadSigns() {
    s_signs.clear();

    const char* lang = tangar_cfg::z_russian ? "ru" : "en";
    char camp_path[128];
    snprintf(camp_path, sizeof(camp_path), "campaign_a2\\locale\\%s\\signs.txt", lang);
    ParseSignsFile(camp_path);
    ParseSignsFile(tangar_locale::signs);
}

void FreeSigns() {
    s_signs.clear();
    s_active_title.clear();
    s_active_body.clear();
}

bool ShowSignDialog(MainWindow* wnd, int32_t event_id) {
    auto it = s_signs.find(event_id);
    if (it == s_signs.end()) {
        return false;
    }

    s_active_title = it->second.title;
    s_active_body = it->second.body;

    // Max dialog size: matches the diplomacy dialog's 584x552 size.
    // VisWindow::UpdateWinRect() snaps width to 96*k + 8 and height to 64*m + 104
    // (and auto-centers inside g_ScreenSize). Adjust these constants to resize.
    constexpr int32_t kDialogWidth = 620;  // snaps to 584 (6 * 96 + 8)
    constexpr int32_t kDialogHeight = 592; // snaps to 552 (7 * 64 + 104)

    const char* title_ptr = s_active_title.empty() ? nullptr : s_active_title.c_str();
    wnd->PopUpScreen(new VisSignDialog(1, 0, 0, kDialogWidth, kDialogHeight, s_active_body.c_str(), title_ptr));
    return true;
}

} // namespace tangar_signs
