// MapData::RecalcLighting (editor: 42a3a0) and CopyLightToDyn (editor: 42a620).
import { idiv } from './bytes.js';
import { g } from './globals.js';

// The light of every cell from the heights of it and its neighbours, in the direction of the
// sun. The outer ring is never written.
export function recalcLighting(map, x1, y1, x2, y2) {
    const useTod = g.showTimeOfDay !== 0;
    const sunAngle = useTod ? g.sunAngle : map.sun_angle;
    const absAngle = Math.abs(sunAngle);
    const tanA = Math.tan(absAngle);
    const step = 32.0 / Math.cos(absAngle);

    if (x1 === 0 && x2 === 0 && y1 === 0 && y2 === 0) {
        x1 = 1;
        y1 = 1;
        x2 = map.width - 1;
        y2 = map.height - 1;
    }
    if (map.heights === null || map.light_map === null || map.width < 3 || map.height < 3) {
        return;
    }
    x1 = Math.max(x1, 1);
    y1 = Math.max(y1, 1);
    x2 = Math.min(x2, map.width - 1);
    y2 = Math.min(y2, map.height - 1);
    if (x1 >= x2 || y1 >= y2) {
        return;
    }

    const mid = useTod ? (g.ambientLight + idiv(g.sunLight, 2) + 32) : (map.darkness + idiv(map.contrast, 2));
    const contrastD = useTod ? g.sunLight : map.contrast;
    const maxV1 = useTod ? 94.0 : 62.0;
    const maxV2 = useTod ? 94.0 : 63.0;
    const heights = map.heights;
    const light = map.light_map;
    const width = map.width;
    const sunFromEast = sunAngle >= 0;

    for (let x = x1; x < x2; x++) {
        for (let y = y1; y < y2; y++) {
            const idx = y * width + x;
            const cur = heights[idx];
            const up = heights[(y - 1) * width + x];
            const down = heights[(y + 1) * width + x];

            let hDown;
            if (sunFromEast) {
                hDown = down - (down - heights[(y + 1) * width + x - 1]) * tanA;
            } else {
                hDown = down + (heights[(y + 1) * width + x + 1] - down) * tanA;
            }
            let v1 = mid - Math.sin(0.5235987666666667 - Math.atan2(hDown - cur, step)) * contrastD;
            if (v1 > maxV1) {
                v1 = maxV1;
            }
            if (v1 < 0.0) {
                v1 = 0.0;
            }

            let hUp;
            if (sunFromEast) {
                hUp = up + (heights[(y - 1) * width + x + 1] - up) * tanA;
            } else {
                hUp = up - (up - heights[(y - 1) * width + x - 1]) * tanA;
            }
            let v2 = mid - Math.sin(0.5235987666666667 - Math.atan2(cur - hUp, step)) * contrastD;
            if (v2 > maxV2) {
                v2 = maxV2;
            }
            if (v2 < 0.0) {
                v2 = 0.0;
            }

            light[idx] = Math.trunc((v1 + v2) * 0.5) & 0xff;
        }
    }
}

// The computed light becomes the light the view draws with.
export function copyLightToDyn(map) {
    const count = Math.imul(map.width, map.height);
    const length = Math.min(count, map.light_map.length, map.dyn_light_map.length);
    map.dyn_light_map.set(map.light_map.subarray(0, length));
}
