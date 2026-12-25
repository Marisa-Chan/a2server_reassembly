#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "core/math.h"

namespace alm_section {
enum : uint32_t {
    general    = 0,
    landscape  = 1,
    heights    = 2,
    objects    = 3,
    buildings  = 4,
    players    = 5,
    units      = 6,
    logic      = 7,
    sacks      = 8,
    effects    = 9,
    groups     = 10,
    inns_shops = 11,
    music      = 12,
};
} // namespace alm_section

struct AlmFileHeader {
    char magic[4]; // "M7R\0"
    uint32_t header_size;
    uint32_t body_size;
    uint32_t block_count;
    uint32_t file_version;
};

struct AlmBlockHeader {
    uint32_t block_ver;
    uint32_t header_size;
    uint32_t data_size;
    uint32_t block_type;
    uint32_t extra;
};

// Computes per-tile directional height-slope lighting over [x1, x2) x [y1, y2).
// Shared between Scenario::UpdateTerrainShading (client) and MapData::RecalcLighting (editor).
inline void ComputeTerrainShading(int32_t width,
                                  int32_t height,
                                  const int8_t* heights,
                                  uint8_t* out_light,
                                  int32_t x1,
                                  int32_t y1,
                                  int32_t x2,
                                  int32_t y2,
                                  double sun_angle,
                                  double mid,
                                  double contrast,
                                  double max_v1,
                                  double max_v2) {
    if (heights == nullptr || out_light == nullptr || width < 3 || height < 3) {
        return;
    }

    x1 = (std::max)(x1, 1);
    y1 = (std::max)(y1, 1);
    x2 = (std::min)(x2, width - 1);
    y2 = (std::min)(y2, height - 1);
    if (x1 >= x2 || y1 >= y2) {
        return;
    }

    const double abs_angle = std::fabs(sun_angle);
    const double tan_a = std::tan(abs_angle);
    const double step = 32.0 / std::cos(abs_angle);

    for (int32_t x = x1; x < x2; ++x) {
        for (int32_t y = y1; y < y2; ++y) {
            const int32_t idx = y * width + x;
            const int8_t* p_cur = &heights[idx];
            const int8_t* p_up = &heights[(y - 1) * width + x];
            const int8_t* p_down = &heights[(y + 1) * width + x];

            double h_down;
            if (sun_angle >= 0.0) {
                h_down = static_cast<double>(*p_down) - static_cast<double>(*p_down - p_down[-1]) * tan_a;
            } else {
                h_down = static_cast<double>(*p_down) + static_cast<double>(p_down[1] - *p_down) * tan_a;
            }
            double v1 = mid - std::sin(kPi / 6.0 - std::atan2(h_down - static_cast<double>(*p_cur), step)) * contrast;
            if (v1 > max_v1) {
                v1 = max_v1;
            }
            if (v1 < 0.0) {
                v1 = 0.0;
            }

            double h_up;
            if (sun_angle >= 0.0) {
                h_up = static_cast<double>(*p_up) + static_cast<double>(p_up[1] - *p_up) * tan_a;
            } else {
                h_up = static_cast<double>(*p_up) - static_cast<double>(*p_up - p_up[-1]) * tan_a;
            }
            double v2 = mid - std::sin(kPi / 6.0 - std::atan2(static_cast<double>(*p_cur) - h_up, step)) * contrast;
            if (v2 > max_v2) {
                v2 = max_v2;
            }
            if (v2 < 0.0) {
                v2 = 0.0;
            }

            out_light[idx] = static_cast<uint8_t>(static_cast<int32_t>((v1 + v2) * 0.5));
        }
    }
}
