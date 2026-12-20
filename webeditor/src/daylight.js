// The time of day (src/editor/editor_assets.cpp): UpdateTimeOfDay (editor: 40ec80) and
// ReloadAllPalettes (412100). While g_ShowTimeOfDay is off the day is fixed and nothing moves.
// With it on, the map's time selects a colour delta (g_DeltaR/G/B, added to every palette as it
// is built), the shadow darkness and a sun angle; the palettes are then built again.
import { g } from './globals.js';
import { gfx, GamePalette } from './gfx.js';
import { TILESET_COUNT, PALETTE_ROWS } from './assets.js';

const K_PI_OVER_4 = 0.78539815;
const K_PI_OVER_480 = 0.006544984583333333;
const K_PI_OVER_1440 = 0.0021816615277777777;

export function updateTimeOfDay(minutes) {
    if (g.showTimeOfDay === 0) {
        gfx.deltaR = 0;
        gfx.deltaG = 0;
        gfx.deltaB = 0;
        g.ambientLight = 14;
        g.sunLight = 32;
        g.shadowLevel = 4;
        g.shadowLevelB = 2;
        g.sunAngle = K_PI_OVER_4;
        return;
    }

    const hour = Math.trunc(minutes / 60) % 24;
    if (hour > 5 && hour < 18) {
        // Day.
        gfx.deltaR = 0;
        gfx.deltaG = 0;
        gfx.deltaB = 0;
        g.ambientLight = 14;
        g.sunLight = 32;
        g.shadowLevel = 4;
        g.shadowLevelB = 2;
        g.sunAngle = ((minutes + 360) % 720) * K_PI_OVER_1440 - K_PI_OVER_4;
        return;
    }

    if (hour < 2 || hour > 21) {
        // Night.
        g.sunAngle = K_PI_OVER_4 - ((minutes + 120) % 240) * K_PI_OVER_480;
        g.shadowLevelB = 4;
        g.shadowLevel = 8;
        g.sunLight = 8;
        g.ambientLight = 32;
        gfx.deltaB = 48;
        gfx.deltaG = 12;
        gfx.deltaR = 0;
        return;
    }

    if (hour < 4) {
        // Dawn.
        const t = minutes % 120;
        g.sunLight = Math.trunc(t * 12 / 120) + 8;
        g.ambientLight = 32 - Math.trunc(t * 4 / 120);
        gfx.deltaB = 48 - Math.trunc(t * 48 / 120);
        gfx.deltaG = 12;
        gfx.deltaR = Math.trunc(t * 24 / 120);
        g.shadowLevel = 6;
        g.shadowLevelB = 3;
        g.sunAngle = -K_PI_OVER_4;
        return;
    }

    if (hour > 5) {
        const t = minutes % 120;
        if (hour < 20) {
            // Dusk.
            gfx.deltaR = Math.trunc(t * 24 / 120);
            gfx.deltaG = 0;
            gfx.deltaB = Math.trunc(t * 8 / 120);
            g.ambientLight = Math.trunc(t * 10 / 120) + 14;
            g.sunLight = 32 - Math.trunc(t * 12 / 120);
            g.shadowLevel = 6;
            g.shadowLevelB = 3;
            g.sunAngle = K_PI_OVER_4;
            return;
        }
        // Evening.
        const d12 = Math.trunc(t * 12 / 120);
        g.sunLight = 20 - d12;
        g.ambientLight = Math.trunc(t * 8 / 120) + 24;
        gfx.deltaB = Math.trunc(t * 40 / 120) + 8;
        gfx.deltaG = d12;
        gfx.deltaR = 24 - Math.trunc(t * 24 / 120);
        g.shadowLevel = 6;
        g.shadowLevelB = 3;
        g.sunAngle = K_PI_OVER_4;
        return;
    }

    // Morning.
    const t = minutes % 120;
    const d12 = Math.trunc(t * 12 / 120);
    gfx.deltaR = 24 - Math.trunc(t * 24 / 120);
    gfx.deltaG = 12 - d12;
    gfx.deltaB = 0;
    g.ambientLight = 28 - Math.trunc(t * 14 / 120);
    g.sunLight = d12 + 20;
    g.shadowLevel = 6;
    g.shadowLevelB = 3;
    g.sunAngle = -K_PI_OVER_4;
}

export function renderSunAngle() {
    if (g.sunAngle < 0.0 && g.sunAngle > -0.05) {
        return -0.05;
    }
    if (g.sunAngle > 0.0 && g.sunAngle < 0.05) {
        return 0.05;
    }
    return g.sunAngle / 1.5;
}

// ReloadAllPalettes (editor: 412100) after UpdateTimeOfDay: the terrain palettes (96 rows, the
// third mode), the player palettes, the loaded sheets and the backpack are built again with the
// new deltas; the unit palettes are only dropped and come back at the next draw.
export function reloadAllPalettes(graphics, assets) {
    for (let tileset = 0; tileset < TILESET_COUNT; tileset++) {
        const pal = new GamePalette();
        pal.setPalette(assets.paletteBytes[tileset], PALETTE_ROWS, 3, 1);
        assets.palettes.set(pal.colors, tileset * PALETTE_ROWS * 256);
    }
    graphics.reloadAllPalettes();
}

// The default day, as the editor starts with it (editor_app.cpp: UpdateTimeOfDay(720)).
export function resetTimeOfDay(graphics, assets) {
    updateTimeOfDay(720);
    reloadAllPalettes(graphics, assets);
}
