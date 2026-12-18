// The editor's global state the model reads: src/editor/editor_assets.h and editor_state.cpp.
// One object, set up once by the page (or the test) before any map is touched.

export const g = {
    // Registries and templates, the content of data/assets.json (see assets.js).
    assets: null,

    // g_FlattenUnderStruct (editor: 4a4a1c), g_BrushRadius (47d75c)
    flattenUnderStruct: 0,
    brushRadius: 6,

    // g_RandomTiles (editor: 47afc4, on) and g_SmoothBrush (47afd0, on)
    randomTiles: 1,
    smoothBrush: 1,

    // g_ShowOccupancy (editor: 4a4a28): the 0x4000 tile flag lightens occupied tiles
    showOccupancy: 0,

    // g_ShowMiniMap (editor: 47afcc) and the minimap window's zoom (CMiniMapWnd::zoom): -1 is
    // 1:2, 0 is 1:1, 1 is 2:1.
    showMiniMap: 1,
    minimapZoom: -1,

    // g_ShowMiniMap (editor: 47afcc) and the minimap window's zoom (CMiniMapWnd::zoom): -1 is
    // 1:2, 0 is 1:1, 1 is 2:1.
    showMiniMap: 1,
    minimapZoom: -1,

    // The renderer flags of editor_objects.h and editor_state.cpp with their initial values:
    // g_DrawOverlay (47a5c0) draws the spritesb overlays, g_ShowIdLabels (47b364) the ID labels
    // (both on), g_AnimateStructures (49f294) the structure animation (off: its frame depends
    // on the wall clock).
    drawOverlay: 1,
    showIdLabels: 1,
    animateStructures: 0,

    // The tool state of editor_state.cpp with its initial values. g_ActiveTool (47afbc) is the
    // command id of the tool: 0x8009 terrain, 0x8007 tile variant, 0x8008 height, 0x8025 road,
    // 0x8028 object, 0x8032 select, 0x8043 structure, 0x8049 bridge, 0x804a unit, 0x8052 and
    // 0x8053 effect and trigger, 0x8067 music, 0xe125 the paste click. g_ActiveTerrainTile
    // (47afc0) is the terrain brush's id (0x8013 grass).
    activeTool: 0x8009,
    prevActiveTool: 0,
    activeTerrainTile: 0x8013,
    selectedObjectId: 1,

    // The paste switches (47b358..47b360, 4a4a80) and g_RandomUnitAngle (4a4a24), g_SaveSimpleMode
    // (4a4a30).
    pasteTiles: 1,
    pasteHeights: 1,
    pasteObjects: 1,
    pasteEmptyObjects: 0,
    randomUnitAngle: 0,
    saveSimpleMode: 0,

    // The mouse state the view's handlers keep between messages (editor_state.cpp, 4a4a38..
    // 4a4a90): which button is down, the tile and pixel the press happened at, the object being
    // dragged and how far the height drag went.
    mouseDownButton: 0,
    draggedObjKey: 0,
    draggedObjMoved: 0,
    lastTileX: 0,
    lastTileY: 0,
    dragHeightActive: 0,
    dragTerrainFirst: 0,
    lastMouseX: 0,
    lastMouseY: 0,
    mouseDownX: 0,
    mouseDownY: 0,
    dragOffsetX: 0,
    dragOffsetY: 0,
    maxDragRadius: 0,
    activeBridge: null,

    // The lighting of the time of day (editor_assets.cpp), as UpdateTimeOfDay (40ec80) leaves
    // them for the fixed day: g_ShadowLevel and g_ShadowLevelB darken shadows. The colour
    // deltas it may set live in gfx.js, where the palettes are built.
    showTimeOfDay: 0,
    shadowLevel: 4,
    shadowLevelB: 2,

    // g_DefaultInn, g_DefaultPointer, g_DefaultShop (editor: 4a3838, 4a3848, 4a3858)
    defaultInn: { struct_id: 0, flags: 0, delivery_item_id: 0 },
    defaultPointer: { struct_id: 0, flags: 0, instance_id: 0 },
    defaultShop: { struct_id: 0, data: new Array(20).fill(0) },

    // The placement templates (editor_state.cpp): g_CurrentUnitTemplate is a CUnit the unit bar
    // edits and every placement copies; g_CurrentStructTemplate is the CGameObject the structure
    // bar edits. entity_bars.js initTemplates() fills them in as InitInstance does
    // (editor_app.cpp).
    currentUnitTemplate: null,
    currentStructTemplate: null,

    // The bars' flags (editor_bars.cpp): g_StructBarHasSettings (4a4a2c) says the structure
    // bar's "&Special..." button has a dialog to open; g_UnitBarInitialized (4a4adc) turns the
    // unit bar's change handlers on once its dialog is up; g_UnitBarResetOnRadio (47ddb0)
    // makes the kind radio buttons reset the template.
    structBarHasSettings: 0,
    unitBarInitialized: 0,
    unitBarResetOnRadio: 1,
};

// The unit templates of data/assets.json, as the oracle's asset-dump wrote them, by column.
export const HUMAN = { type_id: 0, server_id: 1, mind: 2, reaction: 3, scan_range: 4, skills: 5, name: 6, health_max: 7 };
export const MONSTER = { face: 0, type_id: 1, server_id: 2, vision: 3, name: 4, health_max: 5 };

// The spells the effect dialogs name (rom2me.rc, DLGINIT): the traps manager's drop-down list
// has the twenty-nine spells; the cast-from-structure and Select Magic lists have "None" in
// front of them. An effect's spell_id counts the spells from one.
export const SPELL_NAMES = ['Fire Arrow', 'Fire Ball', 'Wall of Fire', 'Protection from Fire', 'Ice Missile',
    'Poison Cloud', 'Blizzard', 'Protection from Water', 'Acid Stream', 'Lightning', 'Prismatic Spray',
    'Invisibility', 'Protection from Air', 'Darkness', 'Light', 'Diamond Dust', 'Wall of Earth', 'Stone Curse',
    'Protection from Earth', 'Bless', 'Haste', 'Control Spirit', 'Teleport', 'Heal', 'Summon', 'Drain Life',
    'Sheld', 'Curse', 'Slow'];
export const SPELL_NAMES_WITH_NONE = ['None', ...SPELL_NAMES];

// The magic schools of CSelectMagicDlg's first drop-down list.
export const MAGIC_TYPE_NAMES = ['none', 'Fire', 'Water', 'Air', 'Earth', 'Astral'];

// kMagicEffectNames (editor_dialogs_items.cpp, editor: 47ac6c): the modifiers an item's magic
// may carry; what a sack's effect keeps for one is its place in this list.
export const MAGIC_EFFECT_NAMES = ['none', 'price', 'body', 'mind', 'reaction', 'spirit', 'health', 'healthmax',
    'healthregeneration', 'mana', 'manamax', 'manaregeneration', 'tohit', 'damagemin', 'damagemax', 'defence',
    'absorbtion', 'speed', 'rotationspeed', 'scanrange', 'protection0', 'protectionfire', 'protectionwater',
    'protectionair', 'protectionearth', 'protectionastral', 'fighterskill0', 'skillblade', 'skillaxe',
    'skillbludgeon', 'skillpike', 'skillshooting', 'mageskill0', 'skillfire', 'skillwater', 'skillair',
    'skillearth', 'skillastral', 'itemlore', 'magiclore', 'creaturelore', 'damagebonus'];

// CStructure::IsShop (editor: 40b4d0), IsInn (40b510) and IsPointer (40b550) read type_id alone.
export function isShop(typeId) {
    return typeId === 0x22 || typeId === 0x23 || typeId === 0x5d || typeId === 0x5e || typeId === 0x5f ||
        typeId === 0x69 || typeId === 0x6a || typeId === 0x6b;
}

export function isInn(typeId) {
    return typeId === 0x43 || typeId === 0x44 || typeId === 0x45 || typeId === 99 || typeId === 100 ||
        typeId === 0x65 || typeId === 0x6f || typeId === 0x70 || typeId === 0x71;
}

export function isPointer(typeId) {
    return typeId > 0x45 && typeId < 0x4e;
}

// g_StructureInfos[id]->tile_width and ->tile_height, as [width, height]. The editor reads
// straight past the end of the array for an unknown id; here that is an error instead.
export function structureSize(typeId) {
    const info = g.assets.structures[typeId];
    if (info === undefined || info === null) {
        throw new RangeError('structure type ' + typeId + ' is not in the registry');
    }
    return [info.tile_width, info.tile_height];
}

// g_UnitInfos[id]->tile_size
export function unitTileSize(typeId) {
    const info = g.assets.units[typeId];
    if (info === undefined || info === null) {
        throw new RangeError('unit type ' + typeId + ' is not in the registry');
    }
    return info.tile_size;
}
