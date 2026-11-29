#include "visibility.h"

#include <cmath>
#include <cstring>
#include <memory>

#include "file.h"
#include "map_stuff.h"
#include "resource.h"
#include "unit.h"

// 58e1c1 (client: 514f28)
void Visibility::ClearVisScratch() {
    memset(this->vis_scratch, 0, sizeof(this->vis_scratch));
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
    ResArchiveFile f;
    f.Open("World\\Data\\map.reg", CFile::modeRead, nullptr);

    RegFile reg;
    reg.ReadFromFile(&f, -1);

    int32_t scan_shift = reg.GetInt("Scanning", "ScanShift", 7);

    this->scan_shift = scan_shift;
    this->scan_radius = 1 << scan_shift;

    this->BuildDistSqTable();
    this->BuildRayTables();

    memset(this->gap_0x0, 0, sizeof(this->gap_0x0));
}

// 58d638 (client: 55cae8)
int32_t Visibility::StepVisRay(int32_t x, int32_t y, int32_t base_yx, int32_t base_height) {
    PosYX pos = PosYX(x, y);
    PosYX direction = PosYX(this->ray_dir_table[x][y]);
    PosYX with_offset = PosYX(base_yx + pos.val);
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    // Patch deviation: read the height unsigned (maps with heights >= 128 stay walkable).
    int32_t height = this->map_stuff->height_map[with_offset.val];
#else
    int32_t height = (int8_t)this->map_stuff->height_map[with_offset.val]; // 58d6d9 MOVSX
#endif

    PosYX with_direction = PosYX(x + direction.x, y + direction.y);

    this->vis_budget_scratch[x][y] = this->vis_budget_scratch[with_direction.x][with_direction.y] - (this->dist_scale_table[x][y] + height - base_height);

    if (this->vis_budget_scratch[x][y] >= 1) {
        this->vis_scratch[with_offset.val] = 1;
        return 0;
    }

    return 1;
}

// 58d768 (client: 55cc18)
void Visibility::ScanUnitVisibility(Unit* unit, uint16_t yx) {
    PosYX pos = PosYX(yx);
    int32_t base_x = pos.x - Visibility::CENTER;
    int32_t base_y = pos.y - Visibility::CENTER;
    int32_t base_yx = base_y * 0x100 + base_x;

    memset(this->vis_budget_scratch, 0, sizeof(this->vis_budget_scratch));
    this->vis_budget_scratch[Visibility::CENTER][Visibility::CENTER] = ((unit->EffectiveScanRange() >> 8) << this->scan_shift) + (1 << (this->scan_shift - 1));

    uint16_t unit_yx = unit->position->CompatGetYX();
    this->vis_scratch[unit_yx] = 1;

    // The retail binaries read the height byte signed (58d82a MOVSX), so 255 is -1; maps with
    // heights >= 128 are rare. Patched builds read it unsigned, which keeps such cells visible.
#if defined(A2SERVER_PATCH) || defined(A2CLIENT_PATCH)
    int32_t base_height = this->map_stuff->height_map[unit_yx];
#else
    int32_t base_height = (int8_t)this->map_stuff->height_map[unit_yx];
#endif

    bool keep_going = true;
    for (int32_t radius = 1; radius < Visibility::CENTER && keep_going; radius++) {
        keep_going = false;
        for (int32_t offset = -radius; offset <= radius; offset++) {
            int32_t x1 = Visibility::CENTER + offset;
            int32_t y1 = Visibility::CENTER - radius;
            if (this->map_stuff->IsInMapBounds(base_x + x1, base_y + y1) && !this->StepVisRay(x1, y1, base_yx, base_height)) {
                keep_going = true;
            }

            x1 = Visibility::CENTER + offset;
            y1 = Visibility::CENTER + radius;
            if (this->map_stuff->IsInMapBounds(base_x + x1, base_y + y1) && !this->StepVisRay(x1, y1, base_yx, base_height)) {
                keep_going = true;
            }

            x1 = Visibility::CENTER - radius;
            y1 = Visibility::CENTER + offset;
            if (this->map_stuff->IsInMapBounds(base_x + x1, base_y + y1) && !this->StepVisRay(x1, y1, base_yx, base_height)) {
                keep_going = true;
            }

            x1 = Visibility::CENTER + radius;
            y1 = Visibility::CENTER - offset;
            if (this->map_stuff->IsInMapBounds(base_x + x1, base_y + y1) && !this->StepVisRay(x1, y1, base_yx, base_height)) {
                keep_going = true;
            }
        }
    }
}
