#pragma once

#include <cstdint>
#include <vector>



class Unit;
struct TerrainMap;

struct VisSectorBox {
    uint8_t sx0;
    uint8_t sx1;
    uint8_t sy0;
    uint8_t sy1;
};

struct Visibility {
public:
    static const int32_t CENTER = 20;

public:
    uint16_t gap_0x0[65536];      // 0x0
    uint16_t dist_sq_table[64][64]; // 0x20000
    uint16_t ray_dir_table[64][64]; // 0x22000
    int32_t vis_budget_scratch[64][64];  // 0x24000
    uint16_t dist_scale_table[64][64]; // 0x28000
    int32_t scan_radius;          // 0x2a000
    int32_t scan_shift;             // 0x2a004
    uint8_t vis_scratch[65536];   // 0x2a008
    TerrainMap* map_stuff;            // 0x3a008

    // Generation-stamped visibility grid & per-unit dirty sector boxes (appended to preserve offsets).
    uint16_t vis_stamp[65536];
    int32_t vis_budget_compact[41][41];
    uint16_t cur_vis_stamp;
    std::vector<VisSectorBox> vis_boxes;

public:
    Visibility(); // 58e1e4 (client: 55d694)
    void BuildDistSqTable(); // 58cd84 (client: 55c234) - Builds part of the path-cost lookup tables
    void BuildRayTables(); // 58ce74 (client: 55c324) - Builds part of the path-cost lookup tables
    void ClearVisScratch(); // 58e1c1 (client: 514f28)
    void MarkExtraVisible(uint16_t yx);
    inline bool IsCellVisible(uint16_t yx) const {
        return this->vis_stamp[yx] == this->cur_vis_stamp;
    }
    void RefreshUnitVisibility(Unit* unit, uint16_t yx); // 58de69 (client: 55d319)
    void ScanUnitVisibility(Unit* unit, uint16_t yx); // 58d768 (client: 55cc18)
    int32_t StepVisRay(int32_t x, int32_t y, int32_t base_yx, int32_t base_height); // 58d638 (client: 55cae8)
    void ScanShadowField(int32_t origin_x, int32_t origin_y, int32_t scan_range, const int8_t* heights, int32_t map_width, int32_t map_height, int32_t out_light[41][41]);
};
