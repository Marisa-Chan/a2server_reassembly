// The dialogs of the entity tools as <dialog> elements: the Items Manager (CSackPropsDlg,
// IDD_ITEMS_MANAGER), Select Magic (CSelectMagicDlg, IDD_SELECT_MAGIC), the Traps Manager
// (CTileEffectDlg, IDD_TRAPS_MANAGER), Cast from structure (CStructEffectDlg,
// IDD_CAST_FROM_STRUCTURE), Group Repop (CGroupRepopDlg, IDD_GROUP_REPOP), Music Change
// point (CMusicDlg, IDD_MUSIC_CHANGE_POINT), Locate Unit/Structure (CFindIdDlg,
// IDD_LOCATE_OBJECT), and the scripting ones (entity_dialogs_scripts.js): the Trigger Manager
// (CTriggersDlg, IDD_TRIGGER_MANAGER), the Check and Instance Managers (CCheckManagerDlg,
// CInstanceManagerDlg), Shop Setup and its Shapes & Materials (CShopSettingsDlg,
// CShopMaterialsDlg), Tavern Quests (CTavernQuestsDlg) and Usable Pointer info
// (CPointerInfoDlg). The captions and the controls' texts are rom2me.rc's; what the controls
// do is the models' (entity_dialogs.js, entity_dialogs_scripts.js), bound to the elements by
// bindings.js. The scripting dialogs have no Cancel button in the editor either: Escape is
// their cancel, as a dialog's always is.
//
// EntityDialogs.open is what DoModal is for these (dialogHost.open of entity_dialogs.js):
// the dialog shows modally, and the promise answers whether OK closed it.
import { ModelBinding } from './bindings.js';
import { FI, GR, MU, SE, SM, SP, TE } from './entity_dialogs.js';
import { MA, OP_TEXTS, SHOP_SHELF_BUTTONS, TR, TRIGGER_CHECKS, TQ, PI } from './entity_dialogs_scripts.js';
import { button, caption, check, column, columns, combo, edit, field, filterInput, group, list, menu, numberEdit, okButton,
    cancelButton, radio, readonlyEdit, row, simpleCombo, text, tree } from './layout.js';

// IDD_ITEMS_MANAGER: the tree of the items, ">> Add to list >>" over "<< Delete from list <<",
// the list of the sack's under them, the money, Wielded, magic.
function buildSackProps() {
    const items = list(SP.ITEMS_LIST, 14);
    items.setAttribute('aria-label', 'The sack\'s items');
    const addRemove = column(button(SP.ADD_BUTTON, '>> Add to list >>'), button(SP.REMOVE_BUTTON, '<< Delete from list <<'));
    const top = columns('items',
        column(tree(SP.TREE, 20), filterInput(SP.TREE, 'Filter (substring)')),
        column(addRemove, items),
        column(menu(okButton())));
    const magic = menu(button(SP.MAGIC_BUTTON, 'Add/Modify Magic'), button(SP.UNMAGIC_BUTTON, 'Delete Magic'));
    const bottom = columns('items-bottom',
        group('Money', edit(SP.MONEY_EDIT, { name: 'Money' })),
        column(check(SP.WIELDED_CHECK, 'Wielded')),
        column(magic));
    return [top, bottom];
}

// IDD_SELECT_MAGIC (rom2me.rc): the item's own modifiers are the list on the left, under "Current
// Modifiers" (0x49E, at x 5), all of them the list on the right, under "Modifiers List" (0x49B,
// at x 115), and "< Add <" between them takes the one chosen on the right into the left one.
function buildSelectMagic() {
    const active = list(SM.ACTIVE_LIST, 9);
    active.setAttribute('aria-label', 'The item\'s modifiers');
    const all = list(SM.ALL_LIST, 9);
    all.setAttribute('aria-label', 'Modifiers to choose from');
    const minMax = columns('two',
        field('Min', edit(SM.MIN_EDIT, { name: 'Minimum damage' })),
        field('Max', edit(SM.SPREAD_EDIT, { name: 'Maximum damage' })));
    const damage = group('Damage', combo(SM.TYPE_COMBO), minMax);
    const spell = group('Spell', combo(SM.SPELL_COMBO), field('Skill', edit(SM.STRENGTH_EDIT, { name: 'Skill' })));
    return columns('magic',
        column(caption('Current Modifiers'), active),
        column(
            button(SM.ADD_BUTTON, '< Add <'),
            field('Quantity', edit(SM.VALUE_EDIT, { name: 'Quantity' })),
            button(SM.REMOVE_BUTTON, 'Delete')),
        column(caption('Modifiers List'), all),
        column(menu(okButton(), cancelButton()), damage, spell));
}

// IDD_TRAPS_MANAGER: the placed traps, "&<<" over ">&>" between the lists, the spell, where it
// is cast and on what.
function buildTileEffect() {
    const placed = list(TE.PLACED_LIST, 10);
    placed.setAttribute('aria-label', 'Placed Traps');
    const position = group('Trigger Position',
        columns('two',
            field('X', edit(TE.CAST_X_EDIT, { name: 'Cast position X' })),
            field('Y', edit(TE.CAST_Y_EDIT, { name: 'Cast position Y' }))));
    // In each group the radio stands at the left of its row and the edits at its right, as in
    // the resource.
    const from = group('From',
        row(radio(TE.MODE_TILE_RADIO, 'trap-from', 'Tile'),
            columns('two', edit(TE.X1_EDIT, { name: 'From X' }), edit(TE.Y1_EDIT, { name: 'From Y' }))),
        row(radio(TE.MODE_STRUCTURE_RADIO, 'trap-from', 'Structure'), edit(TE.TARGET_EDIT, { name: 'From structure id' })));
    const to = group('To',
        row(radio(TE.TRIGGER_TILE_RADIO, 'trap-to', 'Tile'),
            columns('two', edit(TE.X2_EDIT, { name: 'To X' }), edit(TE.Y2_EDIT, { name: 'To Y' }))),
        radio(TE.TRIGGER_UNIT_RADIO, 'trap-to', 'Unit'));
    // The two buttons stand between the lists, one over the other, a little under their top
    // (x 75, y 45 and 65 of the resource).
    const movers = column(button(TE.ADD_BUTTON, '<<'), button(TE.REMOVE_BUTTON, '>>'));
    movers.classList.add('movers');
    const variations = list(TE.SPELL_COMBO, 10);
    variations.setAttribute('aria-label', 'Possible Variations');
    return columns('traps',
        column(caption('Placed Traps'), placed),
        movers,
        column(caption('Possible Variations'), variations),
        column(position, from, to, field('Spell Power', edit(TE.POWER_EDIT, { name: 'Spell power' }))),
        column(menu(okButton())));
}

// IDD_CAST_FROM_STRUCTURE
function buildStructEffect() {
    const spells = list(SE.SPELL_COMBO, 10);
    spells.setAttribute('aria-label', 'Select Spell');
    const right = column(
        menu(okButton()),
        group('Structure ID', readonlyEdit(SE.OWNER_EDIT, { name: 'Structure id' })),
        group('Spell Power', edit(SE.POWER_EDIT, { name: 'Spell power' })),
        group('Scan Range', edit(SE.RADIUS_EDIT, { name: 'Scan range' })));
    return columns('cast', column(caption('Select Spell'), spells), right);
}

// IDD_GROUP_REPOP
function buildGroupRepop() {
    const checks = combo(GR.CHECKS_COMBO);
    checks.setAttribute('aria-label', 'AI instant');
    const head = row(
        field('Repop Delay', numberEdit(GR.DELAY_EDIT, { name: 'Repop delay' })),
        menu(okButton(), cancelButton()));
    head.className = 'row dialog-head';
    const logic = group('Logic',
        check(GR.CHECK_CHECK, 'Random Positions'),
        check(GR.QUEST_KILL_CHECK, 'Quest Kill Group'),
        check(GR.QUEST_INTERCEPT_CHECK, 'Quest Intersept Group'));
    const instant = group('AI Instant', checks, check(GR.REPOP_CHECK, 'Enabled'));
    // One under the other, as in the resource: the delay, "Logic", "AI Instant".
    return [head, logic, instant];
}

// IDD_MUSIC_CHANGE_POINT
function buildMusic() {
    const melodies = list(MU.MELODIES_LIST, 10, { multiple: '' });
    melodies.setAttribute('aria-label', 'Melodies');
    const right = column(menu(okButton(), cancelButton()), group('Radius', numberEdit(MU.RADIUS_EDIT, { name: 'Radius' })));
    return columns('music', melodies, right);
}

// IDD_LOCATE_OBJECT
function buildLocate() {
    return [
        group('Locate ID', numberEdit(FI.ID_EDIT, { name: 'Locate id' })),
        menu(okButton(), cancelButton()),
    ];
}

// IDD_CHECK_MANAGER "Check manager" and IDD_INSTANCE_MANAGER "Instance Manager": the types, the
// defined ones over a simple combo box (the name typed in its edit), and the parameters of the
// one shown: its editable parameters in their order, a read-only name and a value each.
function buildManager(kind) {
    const isCheck = kind === 'check';
    const types = list(MA.LIST_TEMPLATES, 14);
    types.setAttribute('aria-label', isCheck ? 'Check types' : 'Instance types');
    const defined = simpleCombo(MA.COMBO_ITEMS, 11);
    defined.querySelector('input').setAttribute('aria-label', isCheck ? 'The check\'s name' : 'The instance\'s name');
    const parameters = [];
    for (let slot = 0; slot < 10; slot++) {
        parameters.push(row(
            readonlyEdit(MA.LABEL_FIRST + slot, { 'aria-label': 'Parameter ' + (slot + 1) }),
            edit(MA.VALUE_FIRST + slot, { 'aria-label': 'Value ' + (slot + 1) })));
    }
    // "&Add new" over "D&elete", half the column wide, "&Done!" at the right of the first, as
    // in the resource.
    const addRemove = column(button(MA.ADD, 'Add new'), button(MA.REMOVE, 'Delete'));
    addRemove.classList.add('half');
    const done = menu(okButton('Done!'));
    return columns('manager',
        column(caption(isCheck ? 'Check types' : 'Instance types'), types),
        column(caption(isCheck ? 'Defined Checks' : 'Defined Instances'), defined),
        column(row(addRemove, done),
            button(MA.VALIDATE, isCheck ? 'Validate Checks' : 'Validate Instances'),
            group('Parameters', ...parameters, check(MA.RUN_ONCE, 'Execute once'))));
}

// IDD_TRIGGER_MANAGER: the triggers over a simple combo box (their names typed in its edit),
// the three checks with the boxes that turn them on and their operators, the four instance
// slots, and the two managers.
function buildTriggers() {
    const names = simpleCombo(TR.COMBO_TRIGGERS, 7);
    names.querySelector('input').setAttribute('aria-label', 'Trigger name');
    const instances = list(TR.LIST_INSTANCES, 8);
    instances.setAttribute('aria-label', 'Instances');
    const slots = [];
    for (let k = 0; k < 4; k++) {
        const put = button(TR.SET_INST_FIRST + k, '>>');
        put.setAttribute('aria-label', 'Put the chosen instance in slot ' + (k + 1));
        const clear = button(TR.CLEAR_INST_FIRST + k, 'X');
        clear.setAttribute('aria-label', 'Take the instance out of slot ' + (k + 1));
        slots.push(row(put, edit(TR.INST_NAME_FIRST + k, { 'aria-label': 'Instance slot ' + (k + 1) }), clear));
    }
    const checks = TRIGGER_CHECKS.map(([enable, first, second, ops], n) => {
        const on = check(enable, '');
        on.querySelector('input').setAttribute('aria-label', 'Check ' + (n + 1) + ' on');
        const group_ = 'trigger-op-' + n;
        // Three pairs as they stand in the editor: "=" and "!=", ">" and ">=", "<" and "<=".
        const operators = columns('ops',
            column(radio(ops[0], group_, OP_TEXTS[0]), radio(ops[1], group_, OP_TEXTS[1])),
            column(radio(ops[2], group_, OP_TEXTS[2]), radio(ops[4], group_, OP_TEXTS[4])),
            column(radio(ops[3], group_, OP_TEXTS[3]), radio(ops[5], group_, OP_TEXTS[5])));
        return row(text(n === 0 ? 'If' : 'And'), on, column(combo(first), combo(second)), group('Check eq', operators));
    });
    // "&Done" at the right of the row, as in the editor. The last row of the first column is as
    // in the resource: "Manage Checks" under the checks' lists and "Run Once" under their
    // operators; "Manage Instances" is at the bottom of its column, under the instances.
    const done = okButton('Done');
    done.style.marginLeft = 'auto';
    const closer = row(button(TR.CHECK_MANAGER, 'Manage Checks'), check(TR.RUN_ONCE, 'Run Once'));
    closer.classList.add('closer');
    const right = column(
        row(button(TR.ADD, 'Add'), button(TR.DELETE, 'Delete'), done),
        group('Instance', ...slots, instances),
        button(TR.INSTANCE_MANAGER, 'Manage Instances'));
    right.classList.add('fill');
    return columns('triggers',
        column(caption('Trigger Name'), names,
            group('Checks', ...checks),
            closer),
        right);
}

// kShopMatCtrlIds' boxes with the words of IDD_SHOP_MATERIALS "Shop Materials/Shapes/Types".
const SHOP_MATERIALS = [
    [0x4F7, 'Iron'], [0x4F8, 'Bronse'], [0x4F9, 'Steel'], [0x4FA, 'Silver'], [0x4FB, 'Gold'], [0x4FC, 'Mithrill'],
    [0x4FD, 'Adamantium'], [0x4FE, 'Meteoric'], [0x4FF, 'Wood'], [0x500, 'Magic Wood'], [0x501, 'Leather'],
    [0x502, 'Hard Leather'], [0x503, 'Dragon Leather'], [0x504, 'Crystal'], [0x505, 'None!'],
];
const SHOP_TYPES = [[0x506, 'Weapons'], [0x507, 'Armors'], [0x508, 'Shields'], [0x509, 'Clothers'], [0x50A, 'Staffs'],
    [0x50B, 'Other...']];
const SHOP_SHAPES = [[0x52A, 'Common'], [0x524, 'Uncommon'], [0x525, 'Rare'], [0x526, 'Very Rare'], [0x527, 'Elven'],
    [0x528, 'Bad'], [0x529, 'Good']];
const SHOP_EXTRA = [[0x50C, 'Common'], [0x50D, 'Magic']];

const boxes = (entries) => entries.map(([id, label]) => check(id, label));

// IDD_SHOP_SETUP: a group per shelf — the two prices, the most items, the single type — and
// the button of its Shapes & Materials.
function buildShopSettings() {
    const shelves = SHOP_SHELF_BUTTONS.map((buttonId, shelf) => {
        const base = buttonId - 4;
        return group('Shelf ' + (shelf + 1),
            field('Min. Price', edit(base, { 'aria-label': 'Shelf ' + (shelf + 1) + ' minimum price' })),
            field('Max. Price', edit(base + 1, { 'aria-label': 'Shelf ' + (shelf + 1) + ' maximum price' })),
            field('Max Items', edit(base + 2, { 'aria-label': 'Shelf ' + (shelf + 1) + ' most items' })),
            field('Single-Type', edit(base + 3, { 'aria-label': 'Shelf ' + (shelf + 1) + ' single type' })),
            button(buttonId, 'Shapes & Materials ' + (shelf + 1)));
    });
    const buttons = menu(okButton());
    buttons.style.justifyContent = 'flex-end';
    return [columns('shelves', ...shelves), buttons];
}

// IDD_SHOP_MATERIALS: the materials; the types over the shapes; OK and Cancel over "Allowed
// Extra", which is at the bottom as in the resource.
function buildShopMaterials() {
    const right = column(menu(okButton(), cancelButton()), group('Allowed Extra', ...boxes(SHOP_EXTRA)));
    right.classList.add('fill');
    return columns('materials',
        column(group('Allowed Materials', ...boxes(SHOP_MATERIALS))),
        column(group('Allowed Types', ...boxes(SHOP_TYPES)), group('Allowed Shapes', ...boxes(SHOP_SHAPES))),
        right);
}

// IDD_TAVERN_QUESTS: the "On!" boxes are the check boxes of their groups.
function buildTavernQuests() {
    const items = list(TQ.ITEMS, 7);
    items.setAttribute('aria-label', 'Delivery items');
    const buttons = menu(okButton());
    buttons.style.justifyContent = 'flex-end';
    return column(
        group('Kill \'em All!', check(TQ.HUMANS, 'Humans'), check(TQ.MONSTERS, 'Monsters'), check(TQ.UNDEADS, 'Undeads/Necro')),
        group('Raise Dead', check(TQ.RAISE_DEAD_ON, 'On!')),
        group('Delivery Item', items, check(TQ.DELIVERY_ON, 'On!')),
        buttons);
}

// IDD_USABLE_POINTER "Usable Pointer info": the instances of the map, and whether the instance is on.
function buildPointerInfo() {
    const instancesList = list(PI.CHECKS, 7);
    instancesList.setAttribute('aria-label', 'Instances');
    const ok = okButton('Ok');
    ok.style.marginLeft = 'auto';
    return column(instancesList, row(check(PI.INSTANCE_ON, 'Instance ON'), ok));
}

const LAYOUTS = {
    sackprops: { caption: 'Items Manager', build: buildSackProps },
    selectmagic: { caption: 'Select Magic', build: buildSelectMagic },
    tileeffect: { caption: 'Traps Manager', build: buildTileEffect },
    structeffect: { caption: 'Cast from structure', build: buildStructEffect },
    grouprepop: { caption: 'Group Repop', build: buildGroupRepop },
    music: { caption: 'Music Change point', build: buildMusic },
    locate: { caption: 'Locate Unit/Structure', build: buildLocate },
    triggers: { caption: 'Trigger Manager', build: buildTriggers },
    checkmanager: { caption: 'Check manager', build: () => buildManager('check') },
    instancemanager: { caption: 'Instance Manager', build: () => buildManager('instance') },
    shopsettings: { caption: 'Shop Setup', build: buildShopSettings },
    shopmaterials: { caption: 'Shop Materials/Shapes/Types', build: buildShopMaterials },
    tavernquests: { caption: 'Tavern Quests', build: buildTavernQuests },
    pointerinfo: { caption: 'Usable Pointer info', build: buildPointerInfo },
};

export class EntityDialogs {
    // showMessage(text) is the editor's message box (AfxMessageBox).
    constructor(showMessage) {
        this.showMessage = showMessage;
    }

    // Whether a dialog of the tag is here (the later milestones' are not).
    has(tag) {
        return LAYOUTS[tag] !== undefined;
    }

    // dialogHost.open: true when OK closed the dialog.
    async open(tag, dialog) {
        const layout = LAYOUTS[tag];
        if (layout === undefined) {
            return false;
        }
        const element = document.createElement('dialog');
        element.className = 'dlg entity-dialog';
        element.dataset.tag = tag;
        element.addEventListener('contextmenu', (event) => {
            if (!(event.target instanceof HTMLInputElement && (event.target.type === 'text' || event.target.type === 'search')) &&
                !(event.target instanceof HTMLTextAreaElement)) {
                event.preventDefault();
            }
        });
        const form = document.createElement('form');
        // A layout is one element or a list of them.
        const body = layout.build();
        form.append(caption(layout.caption), ...(Array.isArray(body) ? body : [body]));
        element.append(form);
        document.body.append(element);
        // What a handler says while the dialog stays open (the managers' Validate) comes up
        // as the editor's message boxes do, one box a message.
        const binding = new ModelBinding(dialog, form, () => {}, (message) => this.showMessage(message));

        let done = false;
        const accepted = await new Promise((resolve) => {
            const finish = (value) => {
                if (done) {
                    return;
                }
                done = true;
                form.removeEventListener('submit', onSubmit);
                element.removeEventListener('cancel', onCancel);
                element.close();
                resolve(value);
            };
            // The default button: OnOK, and CDialog::OnOK's UpdateData(TRUE) behind it. Where
            // that fails, MFC's message box comes and the dialog stays; the dialog's own OnOK
            // may keep it open without a word.
            const onSubmit = async (event) => {
                event.preventDefault();
                if (done) {
                    return;
                }
                // Pressing Enter while focused in an edit control submits without blurring it;
                // blur first so killFocus handlers (e.g. Select Magic's Quantity) commit first.
                if (document.activeElement instanceof HTMLInputElement && form.contains(document.activeElement)) {
                    document.activeElement.blur();
                }
                const buttons = [...form.querySelectorAll('button')];
                for (const button of buttons) {
                    button.disabled = true;
                }
                await binding.done;
                if (done) {
                    return;
                }
                const result = await dialog.perform('ok', []);
                if (result.closed) {
                    finish(true);
                    return;
                }
                binding.sync();
                // What MFC shows it shows: a box a message, in their order.
                for (const text of dialog.messages.splice(0)) {
                    await this.showMessage(text);
                }
                if (!done) {
                    // CDataExchange::Fail: the focus goes back to the field the message was about.
                    binding.focusFailed();
                }
                if (!done) {
                    for (const button of buttons) {
                        button.disabled = false;
                    }
                }
            };
            // Escape and the Cancel button are OnCancel.
            const onCancel = (event) => {
                event.preventDefault();
                finish(false);
            };
            form.addEventListener('submit', onSubmit);
            element.addEventListener('cancel', onCancel);
            for (const button of form.querySelectorAll('button[value=cancel]')) {
                button.addEventListener('click', () => finish(false));
            }
            element.showModal();
        });
        element.remove();
        return accepted;
    }
}
