#include "config.h"

#if A2_ENABLE_EFFECTS_HUD
#include "vis_effects.h"

#include "vis_playing_area.h"
#include "main_window.h"
#include "game_app.h"
#include "gameobj.h"
#include "constants.h"
#include "spell.h"
#include "gfx.h"
#include "gfx_render_pipeline.h"

#include <algorithm>
#include <cstdio>
#include "txtfile.h"

bool g_VisEffectsEnabled = false;
int32_t g_VisEffectsOrientation = VisEffects::ORIENT_HORIZONTAL;
int32_t g_VisEffectsAlign = VisEffects::ALIGN_LEFT_TOP;
int32_t g_VisEffectsPosition = VisEffects::POS_TOP;

namespace {
constexpr int32_t kSpellBookCols = 12;
constexpr int32_t kSpellBookCellMargin = 6;
constexpr int32_t kSpellBookCellPitch = 0x26;
constexpr int32_t kFallbackIconSize = 0x24;

int32_t SpellIdToBookSlot(int32_t spell_id) {
    for (size_t pos = 1; pos < BOOK_POS_TO_SPELL_ID.size(); ++pos) {
        if (BOOK_POS_TO_SPELL_ID[pos] == static_cast<uint32_t>(spell_id)) {
            return static_cast<int32_t>(pos - 1);
        }
    }
    return -1;
}

uint16_t* GetWhiteTextPalette() {
    static uint16_t colors[16];
    static bool initialized = false;
    if (!initialized) {
        const uint16_t white = static_cast<uint16_t>(GetColorRGB(0xff, 0xff, 0xff));
        for (int32_t i = 0; i < 16; i++) {
            colors[i] = white;
        }
        initialized = true;
    }
    return colors;
}
} // namespace

VisEffects::VisEffects(VisPlayingArea* area)
    : CVisualObject(MAP_CHILD_VIS_EFFECTS, 0, 0, 0, 0, nullptr),
      area_(area) {
    if (g_VisEffectsOrientation != ORIENT_HORIZONTAL && g_VisEffectsOrientation != ORIENT_VERTICAL) {
        g_VisEffectsOrientation = ORIENT_HORIZONTAL;
    }
    if (g_VisEffectsAlign < ALIGN_LEFT_TOP || g_VisEffectsAlign > ALIGN_RIGHT_BOTTOM) {
        g_VisEffectsAlign = ALIGN_LEFT_TOP;
    }
    if (g_VisEffectsPosition < POS_TOP || g_VisEffectsPosition > POS_RIGHT) {
        g_VisEffectsPosition = POS_TOP;
    }
    this->orientation = g_VisEffectsOrientation;
    this->alignment = g_VisEffectsAlign;
    this->position = g_VisEffectsPosition;
    this->last_rect_.SetRectEmpty();
}

VisEffects::~VisEffects() {
}

void VisEffects::CollectEntries(std::vector<EffectEntry>& out) {
    out.clear();
    if (this->area_ == nullptr) {
        return;
    }
    CUnit* unit = this->area_->GetMyUnit();
    if (unit == nullptr) {
        return;
    }

    for (uint32_t packed : unit->effect_timers) {
        uint32_t type_id = (packed >> 16) & 0x7fffu;
        uint32_t ticks = packed & 0xffff;
        bool duration_known = (packed & 0x80000000u) != 0;
        if (type_id < 10 || type_id > static_cast<uint32_t>(spell::max_spell_id * 2 + 8)) {
            continue;
        }
        if ((type_id & 1u) != 0) {
            continue; // direct-damage style id, not a lasting spell effect
        }
        int32_t spell_id = static_cast<int32_t>((type_id - 8) / 2);
        if (spell_id < 1 || spell_id > spell::max_spell_id || ticks == 0) {
            continue;
        }
        int32_t slot = SpellIdToBookSlot(spell_id);
        if (slot < 0) {
            continue;
        }
        EffectEntry entry;
        entry.spell_id = spell_id;
        entry.slot = slot;
        entry.ticks = static_cast<uint16_t>(ticks);
        entry.duration_known = duration_known;
        out.push_back(entry);
    }
}

Size VisEffects::GetIconSize() {
    if (g_bmp_spellback != nullptr) {
        int32_t w = g_bmp_spellback->GetWidth(0);
        int32_t h = g_bmp_spellback->GetHeight(0);
        if (w > 0 && h > 0) {
            return Size(w, h);
        }
    }
    return Size(kFallbackIconSize, kFallbackIconSize);
}

bool VisEffects::ComputeLayout(const std::vector<EffectEntry>& entries,
                               Rect& area_rect, Rect& visible_rect,
                               Point& origin, Point& step, Size& block_size) {
    if (entries.empty() || this->area_ == nullptr || this->area_->GetMyUnit() == nullptr) {
        return false;
    }
    CVisualObject* parent = this->area_;
    area_rect = parent->ClientRectToScreen(parent->GetRect());
    if (area_rect.IsRectEmpty()) {
        return false;
    }

    visible_rect = area_rect;
    if (this->position == POS_BOTTOM) {
        CVisualObject* bag = parent->FindChild(MAP_CHILD_BAG);
        CVisualObject* book = parent->FindChild(MAP_CHILD_SPELL_BOOK);
        if (bag != nullptr) {
            Rect r = bag->ClientRectToScreen(bag->GetRect());
            visible_rect.bottom = (std::min)(visible_rect.bottom, r.top + 2);
        }
        if (book != nullptr) {
            Rect r = book->ClientRectToScreen(book->GetRect());
            visible_rect.bottom = (std::min)(visible_rect.bottom, r.top + 2);
        }
    }
    if (visible_rect.Width() <= 0 || visible_rect.Height() <= 0) {
        return false;
    }

    Size icon_size = this->GetIconSize();
    const int32_t icon_w = icon_size.cx;
    const int32_t icon_h = icon_size.cy;
    int32_t gap = 3;
    int32_t max_gap = icon_w / 8;
    if (gap < 2) {
        gap = 2;
    }
    if (gap > max_gap) {
        gap = max_gap;
    }
    if (gap < 2) {
        gap = 2;
    }

    const int32_t count = static_cast<int32_t>(entries.size());
    const bool vertical = (this->orientation == ORIENT_VERTICAL);
    const int32_t total_w = vertical ? icon_w : (count * icon_w + (count - 1) * gap);
    const int32_t total_h = vertical ? (count * icon_h + (count - 1) * gap) : icon_h;
    step = vertical ? Point(0, icon_h + gap) : Point(icon_w + gap, 0);
    block_size = Size(total_w, total_h);

    const int32_t inset_x = icon_w / 2;
    const int32_t inset_y = icon_h / 2;
    int32_t x = 0;
    int32_t y = 0;
    if (!vertical) {
        if (this->position == POS_TOP) {
            y = visible_rect.top + inset_y;
        } else if (this->position == POS_BOTTOM) {
            y = visible_rect.bottom - inset_y - icon_h;
        } else {
            y = visible_rect.top + (visible_rect.Height() - icon_h) / 2;
        }
        if (this->alignment == ALIGN_LEFT_TOP) {
            x = visible_rect.left + inset_x;
        } else if (this->alignment == ALIGN_RIGHT_BOTTOM) {
            x = visible_rect.right - inset_x - total_w;
        } else {
            x = visible_rect.left + (visible_rect.Width() - total_w) / 2;
        }
    } else {
        if (this->position == POS_LEFT) {
            x = visible_rect.left + inset_x;
        } else if (this->position == POS_RIGHT) {
            x = visible_rect.right - inset_x - icon_w;
        } else {
            x = visible_rect.left + (visible_rect.Width() - icon_w) / 2;
        }
        if (this->alignment == ALIGN_LEFT_TOP) {
            y = visible_rect.top + inset_y;
        } else if (this->alignment == ALIGN_RIGHT_BOTTOM) {
            y = visible_rect.bottom - inset_y - total_h;
        } else {
            y = visible_rect.top + (visible_rect.Height() - total_h) / 2;
        }
    }

    const int32_t min_x = visible_rect.left;
    const int32_t max_x = visible_rect.right - total_w;
    if (x < min_x) {
        x = min_x;
    }
    if (max_x >= min_x && x > max_x) {
        x = max_x;
    }
    const int32_t min_y = visible_rect.top;
    const int32_t max_y = visible_rect.bottom - total_h;
    if (y < min_y) {
        y = min_y;
    }
    if (max_y >= min_y && y > max_y) {
        y = max_y;
    }
    origin = Point(x, y);
    return true;
}

void VisEffects::AppendDirtyRect(Rect& dirty_rect) {
    MainWindow* wnd = GetMainWindow();
    bool active = g_VisEffectsEnabled && wnd != nullptr && wnd->dialogsMask == DIALOG_MASK_INGAME;
    std::vector<EffectEntry> entries;
    Rect area_rect;
    Rect visible_rect;
    Point origin;
    Point step;
    Size block_size;
    if (active) {
        this->CollectEntries(entries);
        if (this->ComputeLayout(entries, area_rect, visible_rect, origin, step, block_size)) {
            Rect r(origin.x - 2, origin.y - 2,
                   origin.x + block_size.cx + 2, origin.y + block_size.cy + 2);
            if (dirty_rect.IsRectEmpty()) {
                dirty_rect = r;
            } else {
                dirty_rect.left = (std::min)(dirty_rect.left, r.left);
                dirty_rect.top = (std::min)(dirty_rect.top, r.top);
                dirty_rect.right = (std::max)(dirty_rect.right, r.right);
                dirty_rect.bottom = (std::max)(dirty_rect.bottom, r.bottom);
            }
        }
    }
    if (!this->last_rect_.IsRectEmpty()) {
        Rect r = this->last_rect_;
        r.left -= 2;
        r.top -= 2;
        r.right += 2;
        r.bottom += 2;
        if (dirty_rect.IsRectEmpty()) {
            dirty_rect = r;
        } else {
            dirty_rect.left = (std::min)(dirty_rect.left, r.left);
            dirty_rect.top = (std::min)(dirty_rect.top, r.top);
            dirty_rect.right = (std::max)(dirty_rect.right, r.right);
            dirty_rect.bottom = (std::max)(dirty_rect.bottom, r.bottom);
        }
    }
}

void VisEffects::Draw() {
    this->last_rect_.SetRectEmpty();
    MainWindow* wnd = GetMainWindow();
    if (!g_VisEffectsEnabled || wnd == nullptr || wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return;
    }
    if (this->TestFlags(FLAG_HIDDEN)) {
        return;
    }
    if (g_bmp_spellbook == nullptr) {
        return;
    }

    std::vector<EffectEntry> entries;
    this->CollectEntries(entries);
    Rect area_rect;
    Rect visible_rect;
    Point origin;
    Point step;
    Size block_size;
    if (!this->ComputeLayout(entries, area_rect, visible_rect, origin, step, block_size)) {
        return;
    }

    Size icon_size = this->GetIconSize();
    const int32_t icon_w = icon_size.cx;
    const int32_t icon_h = icon_size.cy;
    const int32_t tic_ms = (wnd->game_tic_time > 0) ? wnd->game_tic_time : 62;

    this->last_rect_ = Rect(origin.x, origin.y,
                            origin.x + block_size.cx, origin.y + block_size.cy);

    Rect saved_clip;
    GetClipRect(&saved_clip);

    RenderScope scope(RenderLayer::Gui);

    for (size_t i = 0; i < entries.size(); i++) {
        const EffectEntry& entry = entries[i];
        Rect icon_rect(origin.x + static_cast<int32_t>(i) * step.x,
                       origin.y + static_cast<int32_t>(i) * step.y,
                       origin.x + static_cast<int32_t>(i) * step.x + icon_w,
                       origin.y + static_cast<int32_t>(i) * step.y + icon_h);

        Rect clipped;
        clipped.IntersectRect(&icon_rect, &saved_clip);
        if (clipped.IsRectEmpty()) {
            continue;
        }
        const int32_t col = entry.slot % kSpellBookCols;
        const int32_t row = entry.slot / kSpellBookCols;
        const int32_t src_l = kSpellBookCellMargin + col * kSpellBookCellPitch;
        const int32_t src_t = kSpellBookCellMargin + row * kSpellBookCellPitch;
        const int32_t src_r = src_l + icon_w;
        const int32_t src_b = src_t + icon_h;
        if (src_r > g_bmp_spellbook->GetWidth(0) || src_b > g_bmp_spellbook->GetHeight(0)) {
            continue;
        }
        SetClipRect(clipped);
        g_bmp_spellbook->DrawSubRectMasked(icon_rect.left, icon_rect.top, src_l, src_t, src_r, src_b);
        SetClipRect(saved_clip);

        if (entry.duration_known) {
            char buf[32];
            double seconds = static_cast<double>(entry.ticks) * static_cast<double>(tic_ms) / 1000.0;
            snprintf(buf, sizeof(buf), "%.1fs", seconds);
            int32_t cx = icon_rect.left + icon_w / 2;
            int32_t cy = icon_rect.top + icon_h / 2;
            SetClipRect(saved_clip);
            g_font1->DrawTextWithShadow(cx, cy, buf, CGameFont::ALIGN_CENTER, GetWhiteTextPalette(), 1);
        }
    }
    SetClipRect(saved_clip);
}

const char* VisEffects::GetHint() {
    MainWindow* wnd = GetMainWindow();
    if (!g_VisEffectsEnabled || wnd == nullptr || wnd->dialogsMask != DIALOG_MASK_INGAME) {
        return nullptr;
    }
    if (this->TestFlags(FLAG_HIDDEN)) {
        return nullptr;
    }

    std::vector<EffectEntry> entries;
    this->CollectEntries(entries);
    Rect area_rect;
    Rect visible_rect;
    Point origin;
    Point step;
    Size block_size;
    if (!this->ComputeLayout(entries, area_rect, visible_rect, origin, step, block_size)) {
        return nullptr;
    }

    const Size icon_size = this->GetIconSize();
    const Point mouse(g_mousept.GetX(), g_mousept.GetY());
    const EffectEntry* hovered = nullptr;
    for (size_t i = 0; i < entries.size(); i++) {
        Rect icon_rect(origin.x + static_cast<int32_t>(i) * step.x,
                       origin.y + static_cast<int32_t>(i) * step.y,
                       origin.x + static_cast<int32_t>(i) * step.x + icon_size.cx,
                       origin.y + static_cast<int32_t>(i) * step.y + icon_size.cy);
        if (icon_rect.PtInRect(mouse)) {
            hovered = &entries[i];
            break;
        }
    }
    if (hovered == nullptr) {
        return nullptr;
    }

    const int32_t idx = hovered->slot;
    if (idx < 0 || idx >= 24) {
        return nullptr;
    }
    if (hovered->spell_id <= 0 || hovered->spell_id > spell::max_spell_id) {
        return nullptr;
    }

    Spell s(static_cast<uint8_t>(hovered->spell_id));
    if (s.spell_info == nullptr) {
        return nullptr;
    }
    CUnit* unit = this->area_->GetMyUnit();
    int32_t v = 0;
    if (unit != nullptr) {
        const int32_t sphere = s.spell_info->Values()[0].sphere;
        if (sphere >= 1 && sphere <= 5) {
            v = (static_cast<int32_t>(unit->skill_levels[sphere - 1]) - 30) +
                static_cast<int32_t>(unit->mind);
        } else {
            v = static_cast<int32_t>(unit->mind) - 30;
        }
        if (v < 0) {
            v = 0;
        }
        if (v >= 256) {
            v = 255;
        }
    }
    s.SetPower(static_cast<uint32_t>(v));

    std::string str = StrFormat("%s#%s: %d", txt_spells.GetLine(idx), TxtFile::AllLines[0x75],
                                static_cast<int32_t>(s.mana_cost));
    std::string dmg_str;
    std::string range_str;
    std::string power_str;
    std::string vals_str;

    const int32_t dmg_min = s.damage_min;
    const int32_t dmg_max = s.damage_min + s.damage_spread;
    if (dmg_max != 0) {
        if (dmg_min == dmg_max) {
            dmg_str = StrFormat("#%s: %d", TxtFile::AllLines[0x76], dmg_min);
        } else {
            dmg_str = StrFormat("#%s: %d-%d", TxtFile::AllLines[0x76], dmg_min, dmg_max);
        }
    }
    if (s.max_range != 0) {
        range_str = StrFormat("#%s: %d", TxtFile::AllLines[0x7B], static_cast<int32_t>(s.max_range));
    }
    if (s.spell_power != 0) {
        power_str = StrFormat("#%s: %5.1f", TxtFile::AllLines[0x7C],
                              static_cast<double>(s.spell_power) / 16.0);
    }

    const uint8_t spd = s.GetSpeed(static_cast<uint8_t>(v));
    if (spd != 0) {
        vals_str = StrFormat("#%s: %d", TxtFile::AllLines[0xB6], static_cast<int32_t>(spd));
    }
    const uint8_t res = s.GetResistance(static_cast<uint8_t>(v));
    if (res != 0) {
        vals_str = StrFormat("#%s: +%d", TxtFile::AllLines[0xB7], static_cast<int32_t>(res));
    }
    const int16_t sight = s.GetSight(static_cast<uint8_t>(v));
    if (sight != 0) {
        vals_str = StrFormat("#%s: %d", TxtFile::AllLines[0xB8], static_cast<int32_t>(sight));
    }
    const uint8_t max_prob = s.GetMaximumDamageProbability(static_cast<uint8_t>(v));
    if (max_prob != 0) {
        vals_str = StrFormat("#%s: +%d%%", TxtFile::AllLines[0xB9], static_cast<int32_t>(max_prob));
    }
    const uint8_t min_prob = s.GetMinimumDamageProbability(static_cast<uint8_t>(v));
    if (min_prob != 0) {
        vals_str = StrFormat("#%s: +%d%%", TxtFile::AllLines[0xBB], static_cast<int32_t>(min_prob));
    }
    const uint8_t rays = s.GetRays(static_cast<uint8_t>(v));
    if (rays != 0) {
        vals_str = StrFormat("#%s: %d", TxtFile::AllLines[0xBA], static_cast<int32_t>(rays));
    }
    const uint8_t absorb = s.GetShieldAbsorb(static_cast<uint8_t>(v));
    if (absorb != 0) {
        vals_str = StrFormat("#%s: %d", TxtFile::AllLines[0xD9], static_cast<int32_t>(absorb));
    }

    snprintf(g_HintBuf, sizeof(g_HintBuf), "%s%s%s%s%s", str.c_str(), dmg_str.c_str(),
             range_str.c_str(), power_str.c_str(), vals_str.c_str());
    return g_HintBuf;
}

#endif // A2_ENABLE_EFFECTS_HUD
