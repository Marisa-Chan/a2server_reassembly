// The placement bars of the editor (CStructBar with IDD_BAR_226 and CUnitBar with
// IDD_BAR_227: editor_bars.cpp, rom2me.rc) as two panels of the side panel. The controls are
// those of the bars' models (entity_bars.js) bound to elements (bindings.js); the picture is
// the bitmap the bar makes for what its list has selected (previews.js). Which panel shows is
// the frame's business (SelectMainTool shows the tool's bar). DOM only: nothing here touches
// the map or the templates but through the models.
import { g } from './globals.js';
import { ModelBinding } from './bindings.js';
import { SB, UB } from './entity_bars.js';
import { FramePresenter } from './present.js';
import { previewPaths, structurePreviewPixels, unitPreviewPixels } from './previews.js';
import { button, check, column, combo, ctl, edit, field, filterInput, group, list, numberEdit, radio, readonlyEdit, row, text } from './layout.js';

// The bar's picture: the bitmap of the control's size as the resource has it (a dialog unit
// is two pixels here), shown as large as the side panel allows.
const STRUCT_PICTURE = [230, 224];
const UNIT_PICTURE = [180, 180];

// What the editor does where a bar draws its picture (ReplaceStaticBitmap): the sheet is
// loaded where the first draw needs it, so the page fetches it first. The request of a
// picture that came after an earlier one wins.
export class PreviewPicture {
    constructor(canvas, host) {
        this.canvas = canvas;
        this.host = host;
        this.presenter = new FramePresenter(canvas);
        this.request = 0;
        this.shown = false;
    }

    async show(kind, id) {
        const request = ++this.request;
        const [width, height] = kind === 'structure' ? STRUCT_PICTURE : UNIT_PICTURE;
        // The control shows the last bitmap until another replaces it; before the first there
        // is the fill alone, at the control's size from the start.
        if (!this.shown) {
            this.shown = true;
            this.presenter.present(new Uint16Array(width * height).fill(0x0c0c), width, width, height,
                window.devicePixelRatio || 1);
        }
        try {
            await this.host.store.preload(previewPaths(kind, id), this.host.fetchFile);
            if (request !== this.request) {
                return;
            }
            const graphics = this.host.graphics;
            const pixels = kind === 'structure' ? structurePreviewPixels(graphics, id) : unitPreviewPixels(graphics, id);
            if (pixels !== null) {
                this.presenter.present(pixels, width, width, height, window.devicePixelRatio || 1);
            }
        } catch (error) {
            // The editor would stop on the file: the page shows the reason with the map's.
            if (request === this.request) {
                this.host.failed(error instanceof Error ? error : new Error(String(error)));
            }
        }
    }
}

// IDD_BAR_226: the picture, the player, the hits and the id, the list, "&Special...".
function buildStruct(panel) {
    const picture = ctl(document.createElement('canvas'), SB.PICTURE, { 'aria-label': 'The structure the list has selected' });
    picture.className = 'entity-preview';
    const hits = row(
        field('HP', numberEdit(SB.HP_EDIT, { name: 'HP' })),
        field('ID', readonlyEdit(SB.ID_EDIT, { name: 'ID' })));
    const structureList = list(SB.LIST, 9);
    structureList.setAttribute('aria-label', 'Structures');
    panel.append(
        picture,
        field('Player', combo(SB.COMBO_PLAYERS)),
        hits,
        structureList,
        button(SB.BUTTON_PROPS, 'Special...'),
        text('Left click places the structure, on a structure replaces it with the template, a drag moves it; Shift + left click removes it; the right button makes the structure under it the template.'));
    return picture;
}

// IDD_BAR_227: the kind, &Repop, the picture, the group, the player, the hits, the Logic
// group, the list.
function buildUnit(panel) {
    const kind = document.createElement('div');
    kind.className = 'radios';
    kind.append(radio(UB.RADIO_HUMAN, 'unit-kind', 'Human'), radio(UB.RADIO_MONSTER, 'unit-kind', 'Monster'));
    const picture = ctl(document.createElement('canvas'), UB.PREVIEW, { 'aria-label': 'The unit the list has selected' });
    picture.className = 'entity-preview';
    const unitList = list(UB.LIST, 9);
    unitList.setAttribute('aria-label', 'Units');
    const top = document.createElement('div');
    top.className = 'unit-top';
    top.append(
        column(kind, picture),
        group('Group',
            field('Current', edit(UB.GROUP_EDIT, { name: 'Current group' })),
            field('(Max used)', readonlyEdit(UB.MAX_USED_EDIT, { name: 'Max group used' })),
            field('Unit ID:', readonlyEdit(UB.UNIT_ID_EDIT, { name: 'Unit ID' }))),
        button(UB.BUTTON_REPOP, 'Repop'));
    panel.append(
        top,
        field('Player', combo(UB.COMBO_PLAYERS)),
        row(field('HP', edit(UB.HP_EDIT, { name: 'HP' })), field('MaxHP', edit(UB.MAXHP_EDIT, { name: 'Maximum HP' }))),
        group('Logic',
            check(UB.CHECK_KILL, 'Quest Kill'),
            check(UB.CHECK_INTERSEPT, 'Quest Intersept'),
            check(UB.CHECK_ESCORT, 'Quest Escort'),
            check(UB.CHECK_NO_XP, 'No XP for kill')),
        unitList,
        filterInput(UB.LIST, 'Filter (substring)'),
        text('Left click places the unit, on a unit replaces it with the template, a drag moves it; Shift + left click removes it; the right button makes the unit under it the template, on a free tile the first monster again. -1 hits are the game\'s own count.'));
    return picture;
}

export class EntityPanels {
    // panels: the <section> elements of the side panel; bars: the StructBar and UnitBar the
    // view's tools work with; host: { store, graphics, fetchFile, failed(error), changed() },
    // changed() bringing in step what a bar's handler may have changed in the map.
    constructor(panels, bars, host) {
        this.host = host;
        this.structPanel = panels.struct;
        this.unitPanel = panels.unit;
        const structPicture = buildStruct(this.structPanel);
        const unitPicture = buildUnit(this.unitPanel);
        this.structBinding = new ModelBinding(bars.struct, this.structPanel, () => {
            this.syncSpecialButton();
            host.changed();
        });
        this.unitBinding = new ModelBinding(bars.unit, this.unitPanel, () => host.changed());
        this.specialButton = this.structPanel.querySelector('[data-ctl="' + SB.BUTTON_PROPS + '"]');
        this.syncSpecialButton();
        const structPreview = new PreviewPicture(structPicture, host);
        const unitPreview = new PreviewPicture(unitPicture, host);
        bars.struct.showPreview = (typeId) => structPreview.show('structure', typeId);
        bars.unit.showPreview = (typeId) => unitPreview.show('unit', typeId);
    }

    syncSpecialButton() {
        if (this.specialButton !== null) {
            this.specialButton.disabled = g.structBarHasSettings === 0;
        }
    }

    // The bars' controls as the models hold them now: after a paint of the editor's, which
    // reads the template into the bar (the page calls it wherever the view is brought in step).
    sync() {
        this.structBinding.sync();
        this.unitBinding.sync();
        this.syncSpecialButton();
    }
}
