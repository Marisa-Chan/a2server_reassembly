#pragma once

#include "config.h"

#if A2_ENABLE_EFFECTS_HUD
#include <vector>
#include "vis_core.h"

class VisPlayingArea;

// Global toggle for the active-effects HUD overlay.
extern bool g_VisEffectsEnabled;

// Layout configuration (edited globally; used as defaults for VisEffects).
// Orientation: 0 = horizontal (row), 1 = vertical (column).
extern int32_t g_VisEffectsOrientation;
// Alignment: 0 = left/top, 1 = center, 2 = right/bottom.
extern int32_t g_VisEffectsAlign;
// Position: 0 = top, 1 = bottom, 2 = left, 3 = right.
extern int32_t g_VisEffectsPosition;

// Transparent overlay showing active spell effects on the local player unit.
// Icons are taken from the spellbook icon sheet (SpellBook.bmp).
class VisEffects : public CVisualObject {
public:
    enum Orientation : int32_t {
        ORIENT_HORIZONTAL = 0,
        ORIENT_VERTICAL   = 1,
    };
    enum Alignment : int32_t {
        ALIGN_LEFT_TOP     = 0,
        ALIGN_CENTER_MID   = 1,
        ALIGN_RIGHT_BOTTOM = 2,
    };
    enum Position : int32_t {
        POS_TOP    = 0,
        POS_BOTTOM = 1,
        POS_LEFT   = 2,
        POS_RIGHT  = 3,
    };

    explicit VisEffects(VisPlayingArea* area);
    virtual ~VisEffects();

    virtual void Draw() override;
    virtual const char* GetHint() override;

    // Adds the screen area occupied by the overlay (and its previous frame
    // area) to the world dirty rectangle so the CPU path clears old icons.
    void AppendDirtyRect(Rect& dirty_rect);

    const Rect& GetLastRect() const { return this->last_rect_; }

    int32_t orientation = ORIENT_HORIZONTAL;
    int32_t alignment = ALIGN_LEFT_TOP;
    int32_t position = POS_TOP;

private:
    struct EffectEntry {
        int32_t spell_id;
        int32_t slot; // 0..23 spellbook cell index
        uint16_t ticks; // remaining ticks
        bool duration_known;
    };

    void CollectEntries(std::vector<EffectEntry>& out);
    bool ComputeLayout(const std::vector<EffectEntry>& entries,
                       Rect& area_rect, Rect& visible_rect,
                       Point& origin, Point& step, Size& block_size);
    Size GetIconSize();

    VisPlayingArea* area_;
    Rect last_rect_;
};

#endif // A2_ENABLE_EFFECTS_HUD
