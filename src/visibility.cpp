#include "visibility.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

#include "file.h"
#include "map_stuff.h"
#include "resource.h"
#include "unit.h"

// 58e1c1 (client: 514f28)
void Visibility::ClearVisScratch() {
    if (this->cur_vis_stamp >= 0xFFFEu) {
        std::memset(this->vis_stamp, 0, sizeof(this->vis_stamp));
        this->cur_vis_stamp = 0;
    }
    this->cur_vis_stamp++;
    this->vis_boxes.clear();
}

void Visibility::MarkExtraVisible(uint16_t yx) {
    if (this->vis_stamp[yx] != this->cur_vis_stamp) {
        this->vis_stamp[yx] = this->cur_vis_stamp;
        uint8_t sx = static_cast<uint8_t>((yx & 0xFFu) >> 3);
        uint8_t sy = static_cast<uint8_t>(yx >> 11);
        this->vis_boxes.push_back({ sx, sx, sy, sy });
    }
}

// 58de69 (client: 55d319)
void Visibility::RefreshUnitVisibility(Unit* unit, uint16_t yx) {
    this->ScanUnitVisibility(unit, yx);
}

// 58cd84 (client: 55c234) - Builds part of the path-cost lookup tables
void Visibility::BuildDistSqTable() {
    for (int32_t y = 0; y <= Visibility::CENTER; y++) {
        for (int32_t x = 0; x <= Visibility::CENTER; x++) {
            int16_t dist_sq = static_cast<int16_t>(y * y + x * x);
            this->dist_sq_table[y + Visibility::CENTER][x + Visibility::CENTER] = dist_sq;
            this->dist_sq_table[y + Visibility::CENTER][Visibility::CENTER - x] = dist_sq;
            this->dist_sq_table[Visibility::CENTER - y][x + Visibility::CENTER] = dist_sq;
            this->dist_sq_table[Visibility::CENTER - y][Visibility::CENTER - x] = dist_sq;
        }
    }
}

// 58ce74 (client: 55c324) - Builds part of the path-cost lookup tables
void Visibility::BuildRayTables() {
    for (int32_t y = 0; y <= Visibility::CENTER; y++) {
        for (int32_t x = 0; x <= Visibility::CENTER; x++) {
            uint16_t p1;
            uint16_t p2;
            uint16_t p3;
            uint16_t p4;
            if (x < (y / 2)) {
                p1 = 0x00FF;
                p2 = 0x0001;
                p3 = 0x00FF;
                p4 = 0x0001;
            } else if (x > (y * 2)) {
                p1 = 0xFF00;
                p2 = 0x0100;
                p3 = 0x0100;
                p4 = 0xFF00;
            } else {
                p1 = 0xFFFF;
                p2 = 0x0101;
                p3 = 0x01FF;
                p4 = 0xFF01;
            }
            this->ray_dir_table[y + Visibility::CENTER][x + Visibility::CENTER] = p1;
            this->ray_dir_table[Visibility::CENTER - y][Visibility::CENTER - x] = p2;
            this->ray_dir_table[y + Visibility::CENTER][Visibility::CENTER - x] = p3;
            this->ray_dir_table[Visibility::CENTER - y][x + Visibility::CENTER] = p4;

            int32_t max_val = (y > x) ? y : x;
            int16_t value = 0;
            if (max_val != 0) {
                value = std::sqrt(y * y + x * x) * this->scan_radius / max_val;
            }
            this->dist_scale_table[y + Visibility::CENTER][x + Visibility::CENTER] = value;
            this->dist_scale_table[Visibility::CENTER - y][Visibility::CENTER - x] = value;
            this->dist_scale_table[y + Visibility::CENTER][Visibility::CENTER - x] = value;
            this->dist_scale_table[Visibility::CENTER - y][x + Visibility::CENTER] = value;
        }
    }

    this->ray_dir_table[Visibility::CENTER + 1][Visibility::CENTER] = 0x00FF;
    this->ray_dir_table[Visibility::CENTER - 1][Visibility::CENTER] = 0x0001;
}

// 58e1e4 (client: 55d694)
Visibility::Visibility() {
    int32_t scan_shift = 7;
    ResArchiveFile f;
    if (f.Open("World\\Data\\map.reg", BinaryFile::kRead, nullptr)) {
        RegFile reg;
        reg.ReadFromFile(&f, -1);
        scan_shift = reg.GetInt("Scanning", "ScanShift", 7);
    }

    this->scan_shift = scan_shift;
    this->scan_radius = 1 << scan_shift;
    this->map_stuff = nullptr;

    this->BuildDistSqTable();
    this->BuildRayTables();

    memset(this->gap_0x0, 0, sizeof(this->gap_0x0));
    std::memset(this->vis_scratch, 0, sizeof(this->vis_scratch));
    std::memset(this->vis_stamp, 0, sizeof(this->vis_stamp));
    std::memset(this->vis_budget_compact, 0, sizeof(this->vis_budget_compact));
    this->cur_vis_stamp = 1;
    this->vis_boxes.reserve(16);
}

// 58d638 (client: 55cae8)
int32_t Visibility::StepVisRay(int32_t x, int32_t y, int32_t base_yx, int32_t base_height) {
    PosYX pos = PosYX(x, y);
    PosYX direction = PosYX(this->ray_dir_table[x][y]);
    PosYX with_offset = PosYX(base_yx + pos.val);
    // Patch deviation: read the height unsigned (maps with heights >= 128 stay walkable).
    int32_t height = this->map_stuff->height_map[with_offset.val];

    PosYX with_direction = PosYX(x + direction.x, y + direction.y);

    this->vis_budget_scratch[x][y] = this->vis_budget_scratch[with_direction.x][with_direction.y] - (this->dist_scale_table[x][y] + height - base_height);

    if (this->vis_budget_scratch[x][y] >= 1) {
        this->vis_stamp[with_offset.val] = this->cur_vis_stamp;
        return 0;
    }

    return 1;
}

// 58d768 (client: 55cc18)
void Visibility::ScanUnitVisibility(Unit* unit, uint16_t yx) {
    PosYX pos = PosYX(yx);
    const int32_t base_x = static_cast<int32_t>(pos.x) - Visibility::CENTER;
    const int32_t base_y = static_cast<int32_t>(pos.y) - Visibility::CENTER;
    const int32_t base_yx = base_y * 0x100 + base_x;

    this->vis_budget_compact[Visibility::CENTER][Visibility::CENTER] = ((unit->EffectiveScanRange() >> 8) << this->scan_shift) + (1 << (this->scan_shift - 1));

    const uint16_t unit_yx = unit->position->CompatGetYX();
    const uint16_t stamp = this->cur_vis_stamp;
    this->vis_stamp[unit_yx] = stamp;

    // The retail binaries read the height byte signed (58d82a MOVSX), so 255 is -1; maps with
    // heights >= 128 are rare. Patched builds read it unsigned, which keeps such cells visible.
    const uint8_t* height_map = this->map_stuff->height_map;
    const int32_t base_height = height_map[unit_yx];

    const int32_t min_x = this->map_stuff->map_min_x;
    const int32_t max_x = this->map_stuff->map_max_x;
    const int32_t min_y = this->map_stuff->map_min_y;
    const int32_t max_y = this->map_stuff->map_max_y;

    auto step_or_zero = [this, height_map, base_x, base_y, base_yx, base_height, stamp, min_x, max_x, min_y, max_y](int32_t x1, int32_t y1) -> bool {
        int32_t wx = base_x + x1;
        int32_t wy = base_y + y1;
        if (wx >= min_x && wx <= max_x && wy >= min_y && wy <= max_y) {
            PosYX direction(this->ray_dir_table[x1][y1]);
            uint16_t world_yx = static_cast<uint16_t>(base_yx + (y1 << 8) + x1);
            int32_t height = height_map[world_yx];
            uint8_t px = static_cast<uint8_t>(x1 + direction.x);
            uint8_t py = static_cast<uint8_t>(y1 + direction.y);
            int32_t budget = this->vis_budget_compact[px][py] - (this->dist_scale_table[x1][y1] + height - base_height);
            this->vis_budget_compact[x1][y1] = budget;
            if (budget >= 1) {
                this->vis_stamp[world_yx] = stamp;
                return true;
            }
            return false;
        }
        this->vis_budget_compact[x1][y1] = 0;
        return false;
    };

    int32_t last_visible_radius = 0;
    bool keep_going = true;
    for (int32_t radius = 1; radius < Visibility::CENTER && keep_going; radius++) {
        keep_going = false;
        int32_t top_y = Visibility::CENTER - radius;
        int32_t bot_y = Visibility::CENTER + radius;
        for (int32_t offset = -radius; offset <= radius; offset++) {
            int32_t x1 = Visibility::CENTER + offset;
            if (step_or_zero(x1, top_y)) {
                keep_going = true;
            }
            if (step_or_zero(x1, bot_y)) {
                keep_going = true;
            }
        }
        int32_t left_x = Visibility::CENTER - radius;
        int32_t right_x = Visibility::CENTER + radius;
        for (int32_t offset = -radius + 1; offset <= radius - 1; offset++) {
            int32_t y1 = Visibility::CENTER + offset;
            if (step_or_zero(left_x, y1)) {
                keep_going = true;
            }
            if (step_or_zero(right_x, y1)) {
                keep_going = true;
            }
        }
        if (keep_going) {
            last_visible_radius = radius;
        }
    }

    int32_t bx0 = (std::max)(min_x, static_cast<int32_t>(pos.x) - last_visible_radius);
    int32_t bx1 = (std::min)(max_x, static_cast<int32_t>(pos.x) + last_visible_radius);
    int32_t by0 = (std::max)(min_y, static_cast<int32_t>(pos.y) - last_visible_radius);
    int32_t by1 = (std::min)(max_y, static_cast<int32_t>(pos.y) + last_visible_radius);
    if (bx0 <= bx1 && by0 <= by1) {
        this->vis_boxes.push_back({
            static_cast<uint8_t>(bx0 >> 3),
            static_cast<uint8_t>(bx1 >> 3),
            static_cast<uint8_t>(by0 >> 3),
            static_cast<uint8_t>(by1 >> 3),
        });
    }
    if (unit_yx != yx || bx0 > bx1 || by0 > by1) {
        uint8_t usx = static_cast<uint8_t>((unit_yx & 0xFFu) >> 3);
        uint8_t usy = static_cast<uint8_t>(unit_yx >> 11);
        this->vis_boxes.push_back({ usx, usx, usy, usy });
    }
}

void Visibility::ScanShadowField(int32_t origin_x, int32_t origin_y, int32_t scan_range, const int8_t* heights, int32_t map_width, int32_t map_height, int32_t out_light[41][41]) {
    memset(this->vis_budget_scratch, 0, sizeof(this->vis_budget_scratch));

    if (heights == nullptr) {
        memset(out_light, 0, 41 * 41 * sizeof(int32_t));
        return;
    }

    auto in_bounds = [map_width, map_height](int32_t wx, int32_t wy) -> bool {
        return wx >= 7 && wy >= 7 && wx < map_width - 7 && wy < map_height - 7;
    };

    auto get_height = [heights, map_width, &in_bounds](int32_t wx, int32_t wy) -> int32_t {
        if (!in_bounds(wx, wy)) {
            return 0;
        }
        return static_cast<uint8_t>(heights[wy * map_width + wx]);
    };

    // Darkness underflow fix: a strong darkness spell can push scan_range below zero,
    // which otherwise wraps into an effectively unlimited scan range.
    int32_t effective_scan_range = (std::max)(0, scan_range);
    int32_t initial_budget = (effective_scan_range >> (8 - this->scan_shift)) + (1 << (this->scan_shift - 1));
    int32_t base_height = get_height(origin_x, origin_y);
    int32_t base_x = origin_x - Visibility::CENTER;
    int32_t base_y = origin_y - Visibility::CENTER;

    this->vis_budget_scratch[Visibility::CENTER][Visibility::CENTER] = initial_budget;

    auto step_ray = [this, base_x, base_y, base_height, &in_bounds, &get_height](int32_t x, int32_t y) -> bool {
        int32_t wx = base_x + x;
        int32_t wy = base_y + y;
        if (!in_bounds(wx, wy)) {
            return false;
        }
        PosYX direction = PosYX(this->ray_dir_table[x][y]);
        PosYX with_direction = PosYX(x + direction.x, y + direction.y);
        int32_t height = get_height(wx, wy);
        this->vis_budget_scratch[x][y] = this->vis_budget_scratch[with_direction.x][with_direction.y] - (this->dist_scale_table[x][y] + height - base_height);
        return this->vis_budget_scratch[x][y] >= 1;
    };

    bool keep_going = true;
    for (int32_t radius = 1; radius < Visibility::CENTER && keep_going; radius++) {
        keep_going = false;
        for (int32_t offset = -radius; offset <= radius; offset++) {
            if (step_ray(Visibility::CENTER + offset, Visibility::CENTER - radius)) {
                keep_going = true;
            }
            if (step_ray(Visibility::CENTER + offset, Visibility::CENTER + radius)) {
                keep_going = true;
            }
            if (step_ray(Visibility::CENTER - radius, Visibility::CENTER + offset)) {
                keep_going = true;
            }
            if (step_ray(Visibility::CENTER + radius, Visibility::CENTER - offset)) {
                keep_going = true;
            }
        }
    }

    for (int32_t x = 0; x < 41; x++) {
        memcpy(out_light[x], this->vis_budget_scratch[x], 41 * sizeof(int32_t));
    }
}
