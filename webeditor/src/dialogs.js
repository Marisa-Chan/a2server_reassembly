// The editor's dialogs as <dialog> elements: the new map (CNewMapDlg, IDD_NEW_MAP), the light
// settings (CMapPropsDlg, IDD_LIGHT_SETTINGS), the global map settings (CMapInfoDlg,
// IDD_GLOBAL_MAP_SETTINGS), the players with their diplomacy dialog (CPlayersDlg,
// IDD_MODIFY_PLAYER, and CDiplomacyDlg, IDD_DIPLOMACY) and the message box. Each function shows
// its dialog and resolves with what OK gives; what that writes into the map is elsewhere (the
// handlers of tools.js). The texts are the dialogs' own, from rom2me.rc.
import { DiplomacyDialog, fieldString } from './tools.js';
import { MIN_MAP_DIM, MAX_MAP_DIM } from './model.js';

const element = (id) => document.getElementById(id);

// The dialog is filled, shown, and what closed it is resolved: the value of the button that
// was pressed, 'ok' for OK, or '' when it was dismissed (Escape).
//
// Each dialog's form is method=dialog, and the buttons are its submitters: the browser checks
// the fields before it lets a submit through, as the dialog's UpdateData(TRUE) does. The dialog
// is closed here and not left to the close event, which a browser fires from an animation
// frame: a view that gets no frames (the page embedded in another program) would never see it.
function runDialog(dialog, fill) {
    return new Promise((resolve) => {
        dialog.returnValue = '';
        fill();
        const finish = (result) => {
            form.removeEventListener('submit', onSubmit);
            dialog.removeEventListener('cancel', onCancel);
            resolve(result);
        };
        const onSubmit = (event) => {
            const result = event.submitter === null ? '' : event.submitter.value;
            event.preventDefault();
            dialog.close(result);
            finish(result);
        };
        const onCancel = (event) => {
            event.preventDefault();
            dialog.close('');
            finish('');
        };
        const form = dialog.querySelector('form');
        form.addEventListener('submit', onSubmit);
        dialog.addEventListener('cancel', onCancel);
        dialog.showModal();
    });
}

// A message box with its OK (AfxMessageBox).
export function showMessage(text) {
    return runDialog(element('dlg-message'), () => {
        element('message-text').textContent = text;
    });
}

// A map with changes that were not exported is about to go: 'discard' or anything else.
export function discardChangesDialog() {
    return runDialog(element('dlg-discard'), () => {});
}

// CNewMapDlg::OnInitDialog (editor: 42cd80): the five positions of the size slider, the list of
// terrains, and where the controls start (64 x 64, altitude 64, sand, nothing random).
export const NEW_MAP_SIZES = [32, 64, 128, 192, 240];
export const NEW_MAP_TERRAINS = [
    ['Land', 0x14], ['Grass', 0x11], ['Sand', 0x91], ['Savanna', 0xd1], ['Cracks', 0x51], ['Flowers', 0x191],
    ['Rocky', 0x111], ['High Rocks', 0x1d1], ['Water', 0x211],
];

// CNewMapDlg::OnOK (editor: 42cf80) as its result, or null when cancelled.
export async function newMapDialog() {
    const result = await runDialog(element('dlg-new'), () => {
        element('new-size').value = '2';
        element('new-terrain').value = '2';
        element('new-height').value = '64';
        element('new-tiles').checked = false;
        element('new-alts').checked = false;
        updateSliderLabels();
    });
    if (result !== 'ok') {
        return null;
    }
    const size = NEW_MAP_SIZES[Number(element('new-size').value) - 1];
    return {
        width: size,
        height: size,
        defaultTile: NEW_MAP_TERRAINS[Number(element('new-terrain').value)][1],
        defaultHeight: Number(element('new-height').value),
        randomTiles: element('new-tiles').checked,
        randomHeights: element('new-alts').checked,
    };
}

// CMapPropsDlg::OnInitDialog (editor: 414580): the four slider positions the map is at. A
// slider holds what its range allows, as SetPos does. Null when cancelled.
export async function lightSettingsDialog(map) {
    const result = await runDialog(element('dlg-light'), () => {
        // The range input holds the position to its range, as the slider does.
        element('light-sun').value = String(Math.trunc(map.sun_angle * (-57.29577951308232)));
        element('light-bright').value = String(64 - map.darkness);
        element('light-contrast').value = String(map.contrast);
        element('light-time').value = String(Math.trunc(map.time_in_minutes / 15));
        updateSliderLabels();
    });
    if (result !== 'ok') {
        return null;
    }
    return {
        sunPos: Number(element('light-sun').value),
        brightPos: Number(element('light-bright').value),
        contrastPos: Number(element('light-contrast').value),
        timePos: Number(element('light-time').value),
    };
}

// CMapInfoDlg as IDD_GLOBAL_MAP_SETTINGS shows it. The level is shown as the map has it and
// is not typed: OK stores the computed one whatever it says. Null when cancelled.
export async function mapSettingsDialog(map) {
    const result = await runDialog(element('dlg-map'), () => {
        element('map-name').value = fieldString(map.map_name);
        element('map-author').value = fieldString(map.author);
        element('map-rec-players').value = String(map.rec_players);
        element('map-level').textContent = String(map.level);
    });
    if (result !== 'ok') {
        return null;
    }
    return {
        mapName: element('map-name').value,
        author: element('map-author').value,
        recPlayers: Number(element('map-rec-players').value),
    };
}

// Change map size dialog: add (positive) or crop (negative) rows/columns on any side of the
// map within MIN_MAP_DIM..MAX_MAP_DIM total (1..240 playable + 16-tile border). Null on cancel.
export async function resizeMapDialog(map) {
    const topEl = element('resize-top');
    const bottomEl = element('resize-bottom');
    const leftEl = element('resize-left');
    const rightEl = element('resize-right');
    const terrainEl = element('resize-terrain');
    const edgeHeightEl = element('resize-edge-height');
    const heightEl = element('resize-height');
    const nowEl = element('resize-size-now');
    const nextEl = element('resize-size-next');
    const summaryEl = element('resize-summary');
    const warningEl = element('resize-warning');
    const okBtn = element('resize-ok');

    const playW = Math.max(0, map.width - 16);
    const playH = Math.max(0, map.height - 16);

    const parseSide = (input) => {
        const trimmed = input.value.trim();
        if (trimmed === '' || trimmed === '-') {
            return NaN;
        }
        const n = Number(trimmed);
        return Number.isInteger(n) ? n : NaN;
    };

    const formatCropped = (cropped) => {
        const parts = [];
        const push = (n, singular, plural) => {
            if (n > 0) {
                parts.push(n + ' ' + (n === 1 ? singular : plural));
            }
        };
        push(cropped.units, 'unit', 'units');
        push(cropped.structures, 'structure', 'structures');
        push(cropped.backpacks, 'backpack', 'backpacks');
        push(cropped.effects, 'tile effect', 'tile effects');
        push(cropped.music, 'music region', 'music regions');
        return 'Will remove ' + parts.join(', ') + ' outside the new playable area (undoable with Ctrl+Z).';
    };

    const update = () => {
        const top = parseSide(topEl);
        const bottom = parseSide(bottomEl);
        const left = parseSide(leftEl);
        const right = parseSide(rightEl);
        nowEl.textContent = playW + ' \u00d7 ' + playH;

        if (Number.isNaN(top) || Number.isNaN(bottom) || Number.isNaN(left) || Number.isNaN(right)) {
            nextEl.textContent = '\u2014';
            summaryEl.textContent = 'Enter whole tile counts (positive to add, negative to crop).';
            summaryEl.classList.add('error');
            warningEl.hidden = true;
            terrainEl.disabled = true;
            edgeHeightEl.disabled = true;
            heightEl.disabled = true;
            okBtn.disabled = true;
            return;
        }

        const hasAdded = top > 0 || bottom > 0 || left > 0 || right > 0;
        terrainEl.disabled = !hasAdded;
        edgeHeightEl.disabled = !hasAdded;
        heightEl.disabled = !hasAdded || edgeHeightEl.checked;

        const newW = map.width + left + right;
        const newH = map.height + top + bottom;
        const newPlayW = newW - 16;
        const newPlayH = newH - 16;
        const anyDelta = top !== 0 || bottom !== 0 || left !== 0 || right !== 0;
        nextEl.textContent = '\u2192 ' + Math.max(0, newPlayW) + ' \u00d7 ' + Math.max(0, newPlayH);

        if (newW < MIN_MAP_DIM || newH < MIN_MAP_DIM) {
            summaryEl.textContent = 'Playable size must be at least 1 \u00d7 1.';
            summaryEl.classList.add('error');
            warningEl.hidden = true;
            okBtn.disabled = true;
        } else if (newW > MAX_MAP_DIM || newH > MAX_MAP_DIM) {
            summaryEl.textContent = 'Exceeds maximum playable size (240 \u00d7 240).';
            summaryEl.classList.add('error');
            warningEl.hidden = true;
            okBtn.disabled = true;
        } else if (!anyDelta) {
            summaryEl.textContent = 'Enter positive numbers to add or negative numbers to crop.';
            summaryEl.classList.remove('error');
            warningEl.hidden = true;
            okBtn.disabled = true;
        } else {
            summaryEl.textContent = 'Total with border: ' + newW + ' \u00d7 ' + newH + ' (' + MIN_MAP_DIM + '\u2013' +
                MAX_MAP_DIM + ').';
            summaryEl.classList.remove('error');
            const cropped = map.countCroppedAfterResize(top, bottom, left, right);
            if (cropped.total > 0) {
                warningEl.textContent = formatCropped(cropped);
                warningEl.hidden = false;
            } else {
                warningEl.hidden = true;
            }
            okBtn.disabled = false;
        }
    };

    const inputs = [topEl, bottomEl, leftEl, rightEl, edgeHeightEl, heightEl];
    for (const input of inputs) {
        input.addEventListener('input', update);
        input.addEventListener('change', update);
    }

    const result = await runDialog(element('dlg-resize'), () => {
        topEl.value = '0';
        bottomEl.value = '0';
        leftEl.value = '0';
        rightEl.value = '0';
        terrainEl.value = 'edge';
        edgeHeightEl.checked = true;
        heightEl.value = '64';
        update();
    });

    for (const input of inputs) {
        input.removeEventListener('input', update);
        input.removeEventListener('change', update);
    }

    if (result !== 'ok') {
        return null;
    }
    const deltaTop = parseSide(topEl);
    const deltaBottom = parseSide(bottomEl);
    const deltaLeft = parseSide(leftEl);
    const deltaRight = parseSide(rightEl);
    if (Number.isNaN(deltaTop) || Number.isNaN(deltaBottom) || Number.isNaN(deltaLeft) || Number.isNaN(deltaRight) ||
        (deltaTop === 0 && deltaBottom === 0 && deltaLeft === 0 && deltaRight === 0) ||
        map.width + deltaLeft + deltaRight < MIN_MAP_DIM || map.width + deltaLeft + deltaRight > MAX_MAP_DIM ||
        map.height + deltaTop + deltaBottom < MIN_MAP_DIM || map.height + deltaTop + deltaBottom > MAX_MAP_DIM) {
        return null;
    }
    const fillTile = terrainEl.value === 'edge' ? null : NEW_MAP_TERRAINS[Number(terrainEl.value)][1];
    const fillHeight = edgeHeightEl.checked ? null : Math.max(0, Math.min(126, Math.trunc(Number(heightEl.value))));
    return { deltaTop, deltaBottom, deltaLeft, deltaRight, fillTile, fillHeight };
}

// CPlayersDlg: the fields of the active player, the list, and the buttons, on the dialog
// tools.js opened on the document (PlayersDialog); resolves when it is closed. The name field
// takes 31 characters: the editor's limit is 32, one more than the field holds.
export function playersDialog(tools, doc) {
    const dialog = tools.openPlayersDialog(doc);
    const list = element('player-list');
    const name = element('player-name');
    const human = element('player-human');
    const computer = element('player-computer');
    const money = element('player-money');
    const color = element('player-color');
    const quest = element('player-quest');
    const add = element('player-add');
    const remove = element('player-delete');
    const diplomacy = element('player-diplomacy');
    const form = element('player-form');

    const show = () => {
        list.replaceChildren(...dialog.players.map((player, index) => {
            return new Option(fieldString(player.name), String(index));
        }));
        list.value = String(dialog.active);
        name.value = dialog.playerName;
        (dialog.isHuman !== 0 ? human : computer).checked = true;
        money.value = String(dialog.money);
        color.value = String(dialog.colorIdx);
        quest.checked = dialog.flagBit1 !== 0;
    };
    // UpdateData(TRUE): the fields as they stand go into the dialog, skipping invalid numbers
    // so switching players cannot write an out-of-range color index or NaN into another slot.
    const store = () => {
        dialog.isHuman = human.checked ? 1 : 0;
        dialog.flagBit1 = quest.checked ? 1 : 0;
        if (money.value.trim() !== '') {
            const moneyVal = Math.trunc(Number(money.value));
            if (Number.isFinite(moneyVal) && moneyVal >= 0 && moneyVal <= 2147483647) {
                dialog.money = moneyVal;
            }
        }
        if (color.value.trim() !== '') {
            const colorVal = Math.trunc(Number(color.value));
            if (Number.isFinite(colorVal) && colorVal >= 0 && colorVal <= 15) {
                dialog.colorIdx = colorVal;
            }
        }
        dialog.playerName = name.value;
    };
    // OnSelChangePlayer
    const onList = () => {
        store();
        dialog.select(Number(list.value));
        show();
    };
    // OnRadioHuman, OnRadioComputer
    const onHuman = () => {
        dialog.isHuman = 1;
    };
    const onComputer = () => {
        dialog.isHuman = 0;
    };
    // OnAddPlayer
    const onAdd = () => {
        store();
        dialog.addPlayer();
        show();
    };
    // OnDeletePlayer
    const onDelete = () => {
        dialog.deletePlayer();
        show();
    };
    // OnDiplomacy
    const onDiplomacy = async () => {
        store();
        dialog.storeActive(true);
        const sub = new DiplomacyDialog(dialog.players, dialog.active);
        if (await diplomacyDialog(sub) === 'ok') {
            sub.store(dialog.players[dialog.active]);
        }
    };
    list.addEventListener('change', onList);
    human.addEventListener('click', onHuman);
    computer.addEventListener('click', onComputer);
    add.addEventListener('click', onAdd);
    remove.addEventListener('click', onDelete);
    diplomacy.addEventListener('click', onDiplomacy);

    return runDialog(element('dlg-players'), show).then((result) => {
        list.removeEventListener('change', onList);
        human.removeEventListener('click', onHuman);
        computer.removeEventListener('click', onComputer);
        add.removeEventListener('click', onAdd);
        remove.removeEventListener('click', onDelete);
        diplomacy.removeEventListener('click', onDiplomacy);
        // OnOK stores the fields, then the transaction is committed; any other way out is
        // Cancel.
        if (result === 'ok' && form.checkValidity()) {
            store();
            return tools.closePlayersDialog(doc, dialog, true);
        }
        return tools.closePlayersDialog(doc, dialog, false);
    });
}

// CDiplomacyDlg (IDD_DIPLOMACY): a row per player slot with the three relation buttons and
// the vision check box, as the dialog holds them; OK writes them back.
function diplomacyDialog(dialog) {
    return runDialog(element('dlg-diplomacy'), () => {
        element('diplomacy-player').textContent = dialog.playerName;
        const rows = element('diplomacy-rows');
        rows.replaceChildren();
        for (let j = 0; j < 16; j++) {
            const row = document.createElement('div');
            row.className = 'diplomacy-row';
            const label = document.createElement('span');
            label.textContent = dialog.names[j];
            row.appendChild(label);
            for (const relation of [0, 1, 2]) {
                const radio = document.createElement('input');
                radio.type = 'radio';
                radio.name = 'relation-' + j;
                radio.value = String(relation);
                radio.title = ['Enemy', 'Neutral', 'Aliance'][relation];
                radio.checked = dialog.relations[j] === relation;
                radio.dataset.row = String(j);
                row.appendChild(radio);
            }
            const vision = document.createElement('input');
            vision.type = 'checkbox';
            vision.checked = dialog.vision[j] !== 0;
            vision.title = 'Vision';
            vision.dataset.row = String(j);
            row.appendChild(vision);
            rows.appendChild(row);
        }
    }).then((result) => {
        if (result !== 'ok') {
            return result;
        }
        for (const radio of element('dlg-diplomacy').querySelectorAll('input[type=radio]:checked')) {
            dialog.relations[Number(radio.dataset.row)] = Number(radio.value);
        }
        for (const box of element('dlg-diplomacy').querySelectorAll('input[type=checkbox]')) {
            dialog.vision[Number(box.dataset.row)] = box.checked ? 1 : 0;
        }
        return result;
    });
}

function formatQuarterHours(pos) {
    const minutes = Number(pos) * 15;
    return String(Math.trunc(minutes / 60)).padStart(2, '0') + ':' + String(minutes % 60).padStart(2, '0');
}

// The value of a slider is shown behind it: while it is dragged, and as a dialog finds it.
// The third of a row turns the slider's position into what it shows: the size slider's
// positions are the five sizes.
const SLIDERS = [['light-sun', 'light-sun-value', null], ['light-bright', 'light-bright-value', null],
    ['light-contrast', 'light-contrast-value', null], ['light-time', 'light-time-value', formatQuarterHours],
    ['new-height', 'new-height-value', null], ['new-size', 'new-size-value', (pos) => NEW_MAP_SIZES[Number(pos) - 1]]];

function updateSliderLabels() {
    for (const [id, text, show] of SLIDERS) {
        const value = element(id).value;
        element(text).textContent = String(show === null ? value : show(value));
    }
}

export function showSliderValues() {
    for (const [id] of SLIDERS) {
        element(id).addEventListener('input', updateSliderLabels);
    }
    updateSliderLabels();
}
