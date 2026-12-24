// The scripting of the Logic tool and the settings of the buildings, without their windows:
// the Trigger Manager with its Check and Instance Managers (CTriggersDlg, CCheckManagerDlg,
// CInstanceManagerDlg: editor_dialogs_scripts.cpp), the Shop Setup and its Shapes & Materials
// (CShopSettingsDlg, CShopMaterialsDlg: editor_dialogs_items.cpp), the Tavern Quests and the
// Usable Pointer info (CTavernQuestsDlg, CPointerInfoDlg: editor_dialogs_util.cpp). Their
// members and methods are the C++ ones (controls.js has the controls and the actions). No DOM.
//
// The shop, the inn and the pointer edit the defaults a structure placed afterwards is given
// (g_DefaultShop, g_DefaultInn, g_DefaultPointer: globals.js), as the editor's do; what is on
// the map already stays. The defaults are in no undo history there, nor here.
import { g } from './globals.js';
import { ButtonControl, ComboBox, DialogModel, EditControl, ListBox, RadioGroup, cAtoi } from './controls.js';
import { copyText } from './bytes.js';
import { dialogHost } from './entity_dialogs.js';
import { newLogicItem, newTriggerEntry } from './model.js';
import { formatEditorItemName } from './items.js';
import { fieldString, strcpyShown } from './text.js';

// IsEditableParamName (editor_dialogs_scripts.cpp): "Const" and "<None>" stand for no
// parameter the user fills in.
function isEditableParamName(name) {
    const text = fieldString(name);
    return text !== 'Const' && text !== '<None>';
}

// LogicItem::LogicItem(const LogicItem&) (editor: 402590): the strings by strcpy — what the
// new one holds behind their NULs is the heap's in the editor, zeros here — and the ints.
function copyLogicItem(source) {
    const copy = newLogicItem();
    copyText(copy.name, source.name);
    copy.type_id = source.type_id;
    for (let i = 0; i < 10; i++) {
        copy.values[i] = source.values[i];
        copy.param_types[i] = source.param_types[i];
        copyText(copy.param_names[i], source.param_names[i]);
    }
    copy.id = source.id;
    copy.run_once = source.run_once;
    return copy;
}

// A TriggerEntry assigned to another: all of it, the name's 128 bytes with what is behind
// its NUL.
function copyTriggerEntry(source) {
    const copy = newTriggerEntry();
    copy.name.set(source.name);
    copy.ints = source.ints.slice();
    return copy;
}

// A template of assets.json (the INI's record as the oracle's asset-dump wrote it) as the
// LogicItem the editor holds it by.
const templateItems = new WeakMap();
function templateItem(template) {
    let item = templateItems.get(template);
    if (item === undefined) {
        item = newLogicItem();
        strcpyShown(item.name, template.name);
        for (let i = 0; i < 10; i++) {
            strcpyShown(item.param_names[i], template.param_names[i]);
            item.values[i] = template.values[i];
            item.param_types[i] = template.param_types[i];
        }
        item.type_id = template.type_id;
        item.run_once = template.run_once;
        templateItems.set(template, item);
    }
    return item;
}

// ============================================================================
// The Check Manager (IDD 277) and the Instance Manager (IDD 272): the same window and the
// same code, the templates listed and the word of the message apart.
// ============================================================================

export const MA = {
    LIST_TEMPLATES: 0x0455,
    COMBO_ITEMS: 0x04AD,         // combo_checks / combo_instances, a CBS_SIMPLE combo box
    RUN_ONCE: 0x0472,
    ADD: 0x049C,
    REMOVE: 0x049D,
    VALIDATE: 0x04C4,
    LABEL_FIRST: 0x045B,         // ten read-only edits: a parameter's name
    VALUE_FIRST: 0x0467,         // ten edits: the parameter's value
};

class ManagerDialog extends DialogModel {
    constructor(templates, word) {
        const controls = {};
        for (let slot = 0; slot < 10; slot++) {
            controls[MA.LABEL_FIRST + slot] = new EditControl();
            controls[MA.VALUE_FIRST + slot] = new EditControl();
        }
        controls[MA.LIST_TEMPLATES] = new ListBox();
        controls[MA.COMBO_ITEMS] = new ComboBox([], true);
        controls[MA.RUN_ONCE] = new ButtonControl();
        super(controls);
        this.templates = templates;
        this.word = word;
        // DoDataExchange (editor: 401150 / 430c10)
        this.ddx = [
            [MA.RUN_ONCE, 'check', 'check_run_once'],
            [MA.COMBO_ITEMS, 'string', 'combo_text'],
        ];
        // The message maps (editor_dialogs_scripts.cpp)
        this.handlers = {
            [MA.ADD]: { click: () => this.onAdd() },
            [MA.REMOVE]: { click: () => this.onRemove() },
            [MA.LIST_TEMPLATES]: { selChange: () => this.onSelChangeTemplate(), dblClick: () => this.onAdd() },
            [MA.COMBO_ITEMS]: {
                selChange: () => this.onSelChangeItem(),
                editChange: () => this.onEditChangeCombo(),
                dblClick: () => this.onRemove(),
            },
            [MA.VALIDATE]: { click: () => this.onValidate() },
        };
        // The constructors (editor: 401000 / 430b30). current is a LogicItem the default
        // constructor left: its id is the stack's there.
        this.check_run_once = 0;
        this.combo_text = '';
        this.items_ptr = null;
        this.map_ptr = null;
        this.initial_sel = -1;
        this.group_id = 0;
        this.obj_id = 0;
        this.tile_x = 0;
        this.tile_y = 0;
        this.current = newLogicItem();
    }

    // SetDlgItemText(0x45B + slot) and (0x467 + slot): the parameter slots of the Parameters
    // box, cleared, or filled with the item's editable parameters in their order.
    clearSlots() {
        for (let slot = 0; slot < 10; slot++) {
            this.controls[MA.LABEL_FIRST + slot].text = '';
            this.controls[MA.VALUE_FIRST + slot].text = '';
        }
    }

    showSlots(item) {
        let slot = 0;
        for (let p = 0; p < 10; p++) {
            if (isEditableParamName(item.param_names[p])) {
                this.controls[MA.LABEL_FIRST + slot].text = fieldString(item.param_names[p]);
                this.controls[MA.VALUE_FIRST + slot].text = String(item.values[p]);
                slot++;
            }
        }
    }

    // GetDlgItemText of every slot: the parameter whose name is the slot's label takes atoi of
    // the slot's value; with editableOnly, only a parameter the user fills in.
    storeSlots(item, editableOnly) {
        for (let slot = 0; slot < 10; slot++) {
            const label = this.controls[MA.LABEL_FIRST + slot].text;
            const value = this.controls[MA.VALUE_FIRST + slot].text;
            for (let p = 0; p < 10; p++) {
                if ((!editableOnly || isEditableParamName(item.param_names[p])) &&
                    fieldString(item.param_names[p]) === label) {
                    item.values[p] = cAtoi(value);
                }
            }
        }
    }

    // OnInitDialog (editor: 4011c0 / 430c80): the templates, the items, and the one first
    // selected loaded into the fields.
    onInitDialog() {
        const list = this.controls[MA.LIST_TEMPLATES];
        for (const template of this.templates) {
            // The template as the LogicItem the editor keeps it by: its name a char[] field.
            const item = templateItem(template);
            list.addString(fieldString(item.name), item.type_id);
        }
        const combo = this.controls[MA.COMBO_ITEMS];
        combo.limit(0x3F);
        this.items_ptr.forEach((item, listIdx) => {
            const cbIdx = combo.addString(fieldString(item.name));
            if (listIdx === this.initial_sel) {
                this.current.type_id = item.type_id;
                this.current.id = item.id;
                this.current.run_once = item.run_once;
                copyText(this.current.name, item.name);
                let slot = 0;
                for (let p = 0; p < 10; p++) {
                    copyText(this.current.param_names[p], item.param_names[p]);
                    this.current.param_types[p] = item.param_types[p];
                    this.current.values[p] = item.values[p];
                    if (isEditableParamName(item.param_names[p])) {
                        this.controls[MA.LABEL_FIRST + slot].text = fieldString(item.param_names[p]);
                        this.controls[MA.VALUE_FIRST + slot].text = String(item.values[p]);
                        slot++;
                    }
                }
            }
            combo.setItemData(cbIdx, item.type_id);
        });
        this.check_run_once = this.current.run_once;
        this.updateData(false);
        if (this.initial_sel !== -1) {
            combo.setCurSel(this.initial_sel);
        }
    }

    // OnAddCheck / OnAddInstance (editor: 4016a0 / 4314e0): the fields as they stand become a
    // new item at the end, with the next id, and it is the one selected.
    onAdd() {
        this.updateData(true);
        strcpyShown(this.current.name, this.combo_text);
        this.storeSlots(this.current, true);
        this.current.run_once = this.check_run_once;
        this.current.id = this.items_ptr.length < 1 ? 1 : this.items_ptr[this.items_ptr.length - 1].id + 1;
        this.items_ptr.push(copyLogicItem(this.current));
        const combo = this.controls[MA.COMBO_ITEMS];
        combo.resetContent();
        let count = 0;
        for (const item of this.items_ptr) {
            combo.addString(fieldString(item.name), item.type_id);
            count++;
        }
        this.updateData(false);
        combo.setCurSel(count - 1);
    }

    // OnRemoveCheck / OnRemoveInstance (editor: 401970 / 431d00): the item that was loaded
    // into the fields goes, and the one before it in the list is shown.
    onRemove() {
        const combo = this.controls[MA.COMBO_ITEMS];
        const curSel = combo.getCurSel();
        this.updateData(true);
        this.items_ptr.slice().forEach((item, idx) => {
            if (item.id === this.current.id) {
                this.items_ptr.splice(this.items_ptr.indexOf(item), 1);
                combo.deleteString(idx);
            }
        });
        this.updateData(false);
        if (curSel > 0) {
            combo.setCurSel(curSel - 1);
        }
        this.onSelChangeItem();
    }

    // OnEditChangeCombo (editor: 431cc0)
    onEditChangeCombo() {
        this.updateData(true);
        strcpyShown(this.current.name, this.combo_text);
    }

    // OnSelChangeTemplate (editor: 401ab0 / 431140): a template chosen: its name, and its
    // parameters with what the click gave — the group, the object, the tile.
    onSelChangeTemplate() {
        this.clearSlots();
        const list = this.controls[MA.LIST_TEMPLATES];
        const sel = list.getCurSel();
        const tmpl = templateItem(this.templates[sel]);
        this.current.type_id = tmpl.type_id;
        copyText(this.current.name, tmpl.name);
        let valCtrl = 0;
        for (let p = 0; p < 10; p++) {
            copyText(this.current.param_names[p], tmpl.param_names[p]);
            this.current.param_types[p] = tmpl.param_types[p];
            this.current.values[p] = tmpl.values[p];
            if (isEditableParamName(tmpl.param_names[p])) {
                this.controls[MA.VALUE_FIRST + valCtrl - 12].text = fieldString(tmpl.param_names[p]);
                let value = tmpl.values[p];
                const ptype = tmpl.param_types[p];
                if (ptype === 2) {
                    value = this.group_id;
                }
                if (ptype === 4 || ptype === 9) {
                    value = this.obj_id | 0;
                }
                if (ptype === 5) {
                    value = this.tile_x | 0;
                }
                if (ptype === 6) {
                    value = this.tile_y | 0;
                }
                this.controls[MA.VALUE_FIRST + valCtrl].text = String(value);
                valCtrl++;
            }
        }
        this.combo_text = fieldString(tmpl.name);
        this.check_run_once = 1;
        this.updateData(false);
    }

    // OnSelChangeCheck / OnSelChangeInstance (editor: 401e40 / 4317a0): the fields go back
    // into the item they came from, then the one chosen is loaded into them.
    onSelChangeItem() {
        const combo = this.controls[MA.COMBO_ITEMS];
        const list = this.controls[MA.LIST_TEMPLATES];
        const sel = combo.getCurSel();
        this.updateData(true);
        this.items_ptr.forEach((item, idx) => {
            if (item.id === this.current.id) {
                copyText(item.name, this.current.name);
                combo.deleteString(idx);
                combo.insertString(idx, fieldString(this.current.name));
                this.storeSlots(item, true);
                item.run_once = this.check_run_once;
            }
        });
        this.clearSlots();
        this.items_ptr.forEach((item, idx) => {
            if (idx === sel) {
                this.current.type_id = item.type_id;
                this.current.id = item.id;
                this.check_run_once = item.run_once;
                this.current.run_once = item.run_once;
                copyText(this.current.name, item.name);
                this.combo_text = fieldString(item.name);
                let slot = 0;
                for (let p = 0; p < 10; p++) {
                    copyText(this.current.param_names[p], item.param_names[p]);
                    this.current.param_types[p] = item.param_types[p];
                    this.current.values[p] = item.values[p];
                    if (isEditableParamName(item.param_names[p])) {
                        this.controls[MA.LABEL_FIRST + slot].text = fieldString(item.param_names[p]);
                        this.controls[MA.VALUE_FIRST + slot].text = String(item.values[p]);
                        slot++;
                    }
                }
            }
        });
        this.updateData(false);
        combo.setCurSel(sel);
        // The list of templates shows the template the item was made from: the one of its type
        // and first parameter's type, for a type-7 parameter the one with the same value.
        this.templates.forEach((template, t) => {
            if (template.type_id === this.current.type_id && this.current.param_types[0] === template.param_types[0] &&
                (this.current.param_types[0] !== 7 || this.current.values[0] === template.values[0])) {
                list.setCurSel(t);
            }
        });
    }

    // OnValidate (editor: 402360 / 431e40): every parameter standing for a unit is looked up;
    // each one the map has not is a message box, then the count.
    onValidate() {
        let errCount = 0;
        for (const item of this.items_ptr) {
            for (let p = 0; p < 10; p++) {
                const ptype = item.param_types[p];
                if ((ptype === 4 || ptype === 9) && item.values[p] < 10000 &&
                    this.map_ptr.findObjectById(item.values[p] >>> 0) === null) {
                    this.messages.push('Error: Unresolved unit ID=' + item.values[p] + ' in ' + this.word +
                        ' [' + fieldString(item.name) + ']');
                    errCount++;
                }
            }
        }
        this.messages.push('Done, ' + errCount + ' errors found.');
    }
}

export class CheckManagerDialog extends ManagerDialog {
    constructor() {
        super(g.assets.check_templates, 'check');
    }

    // OnOK (editor: 4014c0): into every item of the id the fields came from.
    ok() {
        this.updateData(true);
        const combo = this.controls[MA.COMBO_ITEMS];
        this.items_ptr.forEach((item, idx) => {
            if (item.id === this.current.id) {
                copyText(item.name, this.current.name);
                combo.deleteString(idx);
                combo.insertString(idx, fieldString(this.current.name));
                this.storeSlots(item, false);
                item.run_once = this.check_run_once;
            }
        });
        return true;
    }
}

export class InstanceManagerDialog extends ManagerDialog {
    constructor() {
        super(g.assets.instant_templates, 'instance');
    }

    // OnOK (editor: 430f80): into the first item of the id.
    ok() {
        this.updateData(true);
        const found = this.items_ptr.find((item) => item.id === this.current.id);
        if (found !== undefined) {
            copyText(found.name, this.current.name);
            this.storeSlots(found, false);
            found.run_once = this.check_run_once;
        }
        return true;
    }
}

// ============================================================================
// CTriggersDlg (IDD 273 "Trigger Manager", editor: 414910)
// ============================================================================

export const TR = {
    COMBO_TRIGGERS: 0x047B,      // a CBS_SIMPLE combo box: the trigger's name over the list
    LIST_INSTANCES: 0x04A6,
    CHECK1_A: 0x0476,
    CHECK1_B: 0x0478,
    CHECK2_A: 0x047A,
    CHECK2_B: 0x047D,
    CHECK3_A: 0x047E,
    CHECK3_B: 0x0480,
    ENABLE1: 0x0481,
    ENABLE2: 0x0482,
    ENABLE3: 0x0483,
    RUN_ONCE: 0x0472,
    INSTANCE_MANAGER: 0x04A8,
    CHECK_MANAGER: 0x04AB,
    ADD: 0x04A4,
    DELETE: 0x04A5,
    INST_NAME_FIRST: 0x0492,
    SET_INST_FIRST: 0x048E,      // >> into slots 0..3 (0x048E..0x0491)
    CLEAR_INST_FIRST: 0x0496,    // X of slots 0..3 (0x0496..0x0499)
    OP1_FIRST: 0x050E,           // = != > < >= <=
    OP2_FIRST: 0x047C,
    OP3_FIRST: 0x047F,
};

// The radio groups as rom2me.rc has them (the WS_GROUP buttons and what follows each in its
// order): DDX_Radio counts the buttons of the group from the first. The texts are "=", "!=",
// ">", "<", ">=", "<=".
const OP1_IDS = [0x050E, 0x050F, 0x0510, 0x0511, 0x0512, 0x0513];
const OP2_IDS = [0x047C, 0x0515, 0x0516, 0x0517, 0x0518, 0x0519];
const OP3_IDS = [0x047F, 0x051B, 0x051C, 0x051D, 0x051E, 0x051F];
export const OP_TEXTS = ['=', '!=', '>', '<', '>=', '<='];

const CHECK_COMBOS = [TR.CHECK1_A, TR.CHECK1_B, TR.CHECK2_A, TR.CHECK2_B, TR.CHECK3_A, TR.CHECK3_B];

// The three checks of the Trigger Manager as the page lays them out: the box that turns the
// check on, the two combos and the six radios of its operator.
export const TRIGGER_CHECKS = [
    [TR.ENABLE1, TR.CHECK1_A, TR.CHECK1_B, OP1_IDS],
    [TR.ENABLE2, TR.CHECK2_A, TR.CHECK2_B, OP2_IDS],
    [TR.ENABLE3, TR.CHECK3_A, TR.CHECK3_B, OP3_IDS],
];

// The places of TriggerEntry's ints (TRIGGER_INTS of model.js).
const CHECK_A = [0, 2, 4];
const CHECK_B = [1, 3, 5];
const INST = [6, 7, 8, 9];
const OP = [10, 11, 12];
const RUN_ONCE = 13;

// g_TriggerNameDirty (editor: 4a36b4)
let triggerNameDirty = 0;

export class TriggersDialog extends DialogModel {
    constructor() {
        const controls = {};
        controls[TR.COMBO_TRIGGERS] = new ComboBox([], true);
        controls[TR.LIST_INSTANCES] = new ListBox();
        for (const id of CHECK_COMBOS) {
            controls[id] = new ComboBox();
        }
        for (const id of [TR.ENABLE2, TR.ENABLE3, TR.ENABLE1, TR.RUN_ONCE]) {
            controls[id] = new ButtonControl();
        }
        for (let k = 0; k < 4; k++) {
            controls[TR.INST_NAME_FIRST + k] = new EditControl();
        }
        for (const id of [...OP1_IDS, ...OP2_IDS, ...OP3_IDS]) {
            controls[id] = new ButtonControl();
        }
        super(controls, [new RadioGroup(OP1_IDS), new RadioGroup(OP2_IDS), new RadioGroup(OP3_IDS)]);
        // DoDataExchange (editor: 414c10)
        this.ddx = [
            [TR.COMBO_TRIGGERS, 'wintext', 'trigger_name'],
            [TR.ENABLE2, 'check', 'enable_check2'],
            [TR.ENABLE3, 'check', 'enable_check3'],
            [TR.ENABLE1, 'check', 'enable_check1'],
            [TR.INST_NAME_FIRST, 'string', ['inst_names', 0]],
            [TR.INST_NAME_FIRST + 1, 'string', ['inst_names', 1]],
            [TR.INST_NAME_FIRST + 2, 'string', ['inst_names', 2]],
            [TR.INST_NAME_FIRST + 3, 'string', ['inst_names', 3]],
            [TR.RUN_ONCE, 'check', 'check_run_once'],
            [TR.OP1_FIRST, 'radio', 'radio_op1'],
            [TR.OP2_FIRST, 'radio', 'radio_op2'],
            [TR.OP3_FIRST, 'radio', 'radio_op3'],
        ];
        // The message map
        this.handlers = {
            [TR.INSTANCE_MANAGER]: { click: () => this.onInstanceManager() },
            [TR.CHECK_MANAGER]: { click: () => this.onCheckManager() },
            [TR.COMBO_TRIGGERS]: { editChange: () => this.onEditChangeTrigger(), selChange: () => this.onSelChangeTrigger() },
            [TR.ADD]: { click: () => this.onAddTrigger() },
            [TR.DELETE]: { click: () => this.onDeleteTrigger() },
            [TR.CHECK1_A]: { selChange: () => this.onSelChangeCheck(1) },
            [TR.CHECK1_B]: { selChange: () => this.onSelChangeCheck(1) },
            [TR.CHECK2_A]: { selChange: () => this.onSelChangeCheck(2) },
            [TR.CHECK2_B]: { selChange: () => this.onSelChangeCheck(2) },
            [TR.CHECK3_A]: { selChange: () => this.onSelChangeCheck(3) },
            [TR.CHECK3_B]: { selChange: () => this.onSelChangeCheck(3) },
        };
        for (let k = 0; k < 4; k++) {
            this.handlers[TR.SET_INST_FIRST + k] = { click: () => this.setInstSlotFromList(k) };
            this.handlers[TR.CLEAR_INST_FIRST + k] = { click: () => this.onClearInst(k) };
        }
        // The constructor (editor: 414910)
        this.trigger_name = '';
        this.enable_check2 = 0;
        this.enable_check3 = 0;
        this.enable_check1 = 0;
        this.inst_names = ['', '', '', ''];
        this.check_run_once = 0;
        this.radio_op1 = -1;
        this.radio_op2 = -1;
        this.radio_op3 = -1;
        this.checks_ptr = null;
        this.instances_ptr = null;
        this.triggers_ptr = null;
        this.map_ptr = null;
        this.active_trigger_idx = 0;
        this.tile_x = 0;
        this.tile_y = 0;
        this.obj_id = 0;
        this.group_id = 0;
        this.current = newTriggerEntry();
    }

    // SaveCurrentFields: the checks on the window into current; a check that is not enabled
    // is none, and keeps no operator.
    saveCurrentFields() {
        const ints = this.current.ints;
        for (let n = 0; n < 3; n++) {
            if (this['enable_check' + (n + 1)] === 0) {
                ints[CHECK_A[n]] = 0;
                ints[CHECK_B[n]] = 0;
            } else {
                ints[CHECK_A[n]] = this.controls[CHECK_COMBOS[n * 2]].getItemData(this.controls[CHECK_COMBOS[n * 2]].getCurSel());
                ints[CHECK_B[n]] = this.controls[CHECK_COMBOS[n * 2 + 1]].getItemData(this.controls[CHECK_COMBOS[n * 2 + 1]].getCurSel());
                ints[OP[n]] = this['radio_op' + (n + 1)];
            }
        }
    }

    // PopulateCheckCombos: every check in the six lists, with its id; the ones current names
    // are selected (of two of one id, the last).
    populateCheckCombos() {
        const combos = CHECK_COMBOS.map((id) => this.controls[id]);
        const ints = this.current.ints;
        const wanted = [ints[0], ints[1], ints[2], ints[3], ints[4], ints[5]];
        for (const item of this.checks_ptr) {
            for (let c = 0; c < 6; c++) {
                const index = combos[c].addString(fieldString(item.name), item.id);
                if (item.id === wanted[c]) {
                    combos[c].setCurSel(index);
                }
            }
        }
    }

    resetCheckCombos() {
        for (const id of CHECK_COMBOS) {
            this.controls[id].resetContent();
        }
    }

    // SetInstSlotFromList (the >> buttons)
    setInstSlotFromList(slot) {
        const list = this.controls[TR.LIST_INSTANCES];
        const sel = list.getCurSel();
        this.updateData(true);
        if (sel !== -1) {
            const item = this.instances_ptr[sel];
            this.current.ints[INST[slot]] = item.id;
            this.inst_names[slot] = fieldString(item.name);
        }
        this.updateData(false);
    }

    // OnInitDialog (editor: 414da0). It runs where DoModal would, after the caller set the
    // pointers: the Logic tool's left button calls it before dialogHost.open.
    onInitDialog() {
        triggerNameDirty = 0;
        const triggers = this.triggers_ptr;
        if (triggers.length < 1) {
            this.current.ints.fill(0);
            this.current.ints[RUN_ONCE] = 1;
        } else {
            this.current = copyTriggerEntry(triggers[0]);
            this.active_trigger_idx = 0;
        }
        const list = this.controls[TR.LIST_INSTANCES];
        for (const item of this.instances_ptr) {
            for (let k = 0; k < 4; k++) {
                if (item.id === this.current.ints[INST[k]]) {
                    this.inst_names[k] = fieldString(item.name);
                }
            }
            list.addString(fieldString(item.name), item.type_id);
        }
        const ints = this.current.ints;
        this.enable_check1 = (ints[0] === 0 && ints[1] === 0) ? 0 : 1;
        this.enable_check2 = (ints[2] === 0 && ints[3] === 0) ? 0 : 1;
        this.enable_check3 = (ints[4] === 0 && ints[5] === 0) ? 0 : 1;
        this.check_run_once = ints[RUN_ONCE];
        this.radio_op1 = ints[OP[0]];
        this.radio_op2 = ints[OP[1]];
        this.radio_op3 = ints[OP[2]];
        this.updateData(false);
        this.trigger_name = fieldString(this.current.name);
        this.populateCheckCombos();
        const combo = this.controls[TR.COMBO_TRIGGERS];
        combo.limit(0x7F);
        for (const trigger of triggers) {
            combo.addString(fieldString(trigger.name));
        }
        combo.setCurSel(this.active_trigger_idx);
    }

    // OnOK (editor: 4151e0): the window into the trigger shown, if there is one.
    ok() {
        this.updateData(true);
        this.saveCurrentFields();
        strcpyShown(this.current.name, this.trigger_name);
        this.current.ints[RUN_ONCE] = this.check_run_once;
        if (this.triggers_ptr.length !== 0) {
            this.triggers_ptr[this.active_trigger_idx] = copyTriggerEntry(this.current);
        }
        return true;
    }

    // OnInstanceManager (editor: 4153b0)
    async onInstanceManager() {
        this.updateData(true);
        this.saveCurrentFields();
        strcpyShown(this.current.name, this.trigger_name);
        const dialog = new InstanceManagerDialog();
        dialog.items_ptr = this.instances_ptr;
        dialog.map_ptr = this.map_ptr;
        dialog.initial_sel = this.controls[TR.LIST_INSTANCES].getCurSel();
        dialog.tile_x = this.tile_x;
        dialog.tile_y = this.tile_y;
        dialog.group_id = this.group_id;
        dialog.obj_id = this.obj_id;
        dialog.onInitDialog();
        await dialogHost.open('instancemanager', dialog);
        const list = this.controls[TR.LIST_INSTANCES];
        list.resetContent();
        this.inst_names = ['', '', '', ''];
        for (const item of this.instances_ptr) {
            for (let k = 0; k < 4; k++) {
                if (item.id === this.current.ints[INST[k]]) {
                    this.inst_names[k] = fieldString(item.name);
                }
            }
            list.addString(fieldString(item.name), item.type_id);
        }
        this.updateData(false);
        this.resetCheckCombos();
        this.populateCheckCombos();
    }

    // OnClearInst0..3 (editor: 415a80, 415c00, 415c30, 415c60); OnSetInst0..3 (editor:
    // 415a10, 415ab0, 415b20, 415b90) are SetInstSlotFromList, in the message map above.
    onClearInst(slot) {
        this.current.ints[INST[slot]] = 0;
        this.updateData(true);
        this.inst_names[slot] = '';
        this.updateData(false);
    }

    // OnCheckManager (editor: 415c90)
    async onCheckManager() {
        this.updateData(true);
        this.saveCurrentFields();
        strcpyShown(this.current.name, this.trigger_name);
        const dialog = new CheckManagerDialog();
        dialog.items_ptr = this.checks_ptr;
        dialog.map_ptr = this.map_ptr;
        dialog.tile_x = this.tile_x;
        dialog.tile_y = this.tile_y;
        dialog.obj_id = this.obj_id;
        dialog.group_id = this.group_id;
        dialog.onInitDialog();
        await dialogHost.open('checkmanager', dialog);
        this.updateData(false);
        this.resetCheckCombos();
        this.populateCheckCombos();
    }

    // OnEditChangeTrigger (editor: 416150)
    onEditChangeTrigger() {
        this.updateData(true);
        strcpyShown(this.current.name, this.trigger_name);
        triggerNameDirty = 1;
    }

    // OnAddTrigger (editor: 4161a0): the window as it stands becomes a new trigger at the
    // end, and it is the one shown.
    onAddTrigger() {
        this.updateData(true);
        this.saveCurrentFields();
        this.current.ints[RUN_ONCE] = this.check_run_once;
        this.active_trigger_idx = this.triggers_ptr.push(copyTriggerEntry(this.current)) - 1;
        const combo = this.controls[TR.COMBO_TRIGGERS];
        combo.addString(fieldString(this.current.name));
        this.updateData(false);
        combo.setCurSel(this.active_trigger_idx);
    }

    // OnSelChangeTrigger (editor: 4163a0): the trigger shown goes back, and the one chosen
    // comes up. An instance the chosen one names that is no more is dropped from it.
    onSelChangeTrigger() {
        const combo = this.controls[TR.COMBO_TRIGGERS];
        const triggers = this.triggers_ptr;
        const newSel = combo.getCurSel();
        this.updateData(true);
        this.saveCurrentFields();
        this.current.ints[RUN_ONCE] = this.check_run_once;
        if (this.active_trigger_idx < triggers.length) {
            triggers[this.active_trigger_idx] = copyTriggerEntry(this.current);
        }
        if (triggerNameDirty !== 0) {
            combo.deleteString(this.active_trigger_idx);
            combo.insertString(this.active_trigger_idx, fieldString(this.current.name));
            triggerNameDirty = 0;
        }
        this.current = copyTriggerEntry(triggers[newSel]);
        this.active_trigger_idx = newSel;
        this.resetCheckCombos();
        this.inst_names = ['', '', '', ''];
        const found = [false, false, false, false];
        for (const item of this.instances_ptr) {
            for (let k = 0; k < 4; k++) {
                if (this.current.ints[INST[k]] === item.id) {
                    this.inst_names[k] = fieldString(item.name);
                    found[k] = true;
                }
            }
        }
        for (let k = 0; k < 4; k++) {
            if (!found[k] && this.current.ints[INST[k]] !== 0) {
                this.current.ints[INST[k]] = 0;
            }
        }
        this.showTrigger();
    }

    // OnDeleteTrigger (editor: 4169f0): the trigger shown goes; the one before it is shown,
    // and with none left the fields keep what they had.
    onDeleteTrigger() {
        const triggers = this.triggers_ptr;
        if (triggers.length <= 0) {
            return;
        }
        triggers.splice(this.active_trigger_idx, 1);
        this.controls[TR.COMBO_TRIGGERS].deleteString(this.active_trigger_idx);
        if (this.active_trigger_idx > 0) {
            this.active_trigger_idx -= 1;
        }
        if (triggers.length > 0) {
            this.current = copyTriggerEntry(triggers[this.active_trigger_idx]);
        }
        this.resetCheckCombos();
        this.inst_names = ['', '', '', ''];
        for (const item of this.instances_ptr) {
            for (let k = 0; k < 4; k++) {
                if (this.current.ints[INST[k]] === item.id) {
                    this.inst_names[k] = fieldString(item.name);
                }
            }
        }
        this.showTrigger();
    }

    // What OnSelChangeTrigger and OnDeleteTrigger end with: the checks on the window, the
    // lists filled again, the trigger shown selected.
    showTrigger() {
        const ints = this.current.ints;
        this.enable_check1 = (ints[0] === 0 && ints[1] === 0) ? 0 : 1;
        this.enable_check2 = (ints[2] === 0 && ints[3] === 0) ? 0 : 1;
        this.enable_check3 = (ints[4] === 0 && ints[5] === 0) ? 0 : 1;
        this.trigger_name = fieldString(this.current.name);
        this.check_run_once = ints[RUN_ONCE];
        this.radio_op1 = ints[OP[0]];
        this.radio_op2 = ints[OP[1]];
        this.radio_op3 = ints[OP[2]];
        this.updateData(false);
        this.populateCheckCombos();
        this.controls[TR.COMBO_TRIGGERS].setCurSel(this.active_trigger_idx);
    }

    // OnSelChangeCheck1..3 (editor: 416e90, 416eb0, 416ed0): choosing a check turns it on.
    onSelChangeCheck(check) {
        this.updateData(true);
        this['enable_check' + check] = 1;
        this.updateData(false);
    }
}

// ============================================================================
// CShopMaterialsDlg (IDD 290 "Shop Materials/Shapes/Types", editor: 4324a0)
// ============================================================================

// kShopMatCtrlIds and kShopMatBits (editor_dialogs_items.cpp): the thirty check boxes and the
// bit of the shelf's mask each stands for.
const SHOP_MAT_CTRL_IDS = [
    0x4FD, 0x4F8, 0x4F7, 0x504, 0x503, 0x4FB, 0x502, 0x501, 0x500, 0x4FE,
    0x4FC, 0x505, 0x507, 0x509, 0x50B, 0x508, 0x50A, 0x506, 0x4FA, 0x4F9,
    0x50C, 0x50D, 0x4FF, 0x52A, 0x524, 0x525, 0x526, 0x527, 0x528, 0x529,
];
const SHOP_MAT_BITS = [
    6, 1, 0, 13, 12, 4, 11, 10, 9, 7,
    5, 14, 24, 25, 26, 23, 27, 22, 3, 2,
    28, 29, 8, 15, 16, 17, 18, 19, 20, 21,
];

export class ShopMaterialsDialog extends DialogModel {
    constructor(mask = 0) {
        const controls = {};
        for (const id of SHOP_MAT_CTRL_IDS) {
            controls[id] = new ButtonControl();
        }
        super(controls);
        this.flags = new Array(30).fill(0);
        this.mask = mask >>> 0;
        // DoDataExchange (editor: 432560)
        this.ddx = SHOP_MAT_CTRL_IDS.map((id, i) => [id, 'check', ['flags', i]]);
        this.onInitDialog();
    }

    // OnInitDialog (editor: 432780)
    onInitDialog() {
        for (let i = 0; i < 30; i++) {
            this.flags[i] = (this.mask >>> SHOP_MAT_BITS[i]) & 1;
        }
        this.updateData(false);
    }

    // OnOK (editor: 432930)
    ok() {
        this.updateData(true);
        let out = 0;
        for (let i = 0; i < 30; i++) {
            out |= this.flags[i] << SHOP_MAT_BITS[i];
        }
        this.mask = out >>> 0;
        return true;
    }
}

// ============================================================================
// CShopSettingsDlg (IDD 287 "Shop Setup", editor: 431f50)
// ============================================================================

// kShopSettingsCtrlIds and kShopSettingsDataIdx: the sixteen edits, and the place in the
// default shop's data each one is.
const SHOP_SETTINGS_CTRL_IDS = [
    0x4EE, 0x4F8, 0x502, 0x507,
    0x4ED, 0x4F7, 0x501, 0x506,
    0x4EC, 0x4F6, 0x500, 0x505,
    0x4F9, 0x4EF, 0x503, 0x508,
];
const SHOP_SETTINGS_DATA_IDX = [
    12, 13, 14, 15,
    8, 9, 10, 11,
    4, 5, 6, 7,
    17, 16, 18, 19,
];

export const SHOP_SHELF_BUTTONS = [0x04F0, 0x04FA, 0x0504, 0x0509];

export class ShopSettingsDialog extends DialogModel {
    constructor() {
        const controls = {};
        for (const id of SHOP_SETTINGS_CTRL_IDS) {
            controls[id] = new EditControl();
        }
        for (const id of SHOP_SHELF_BUTTONS) {
            controls[id] = new ButtonControl();
        }
        super(controls);
        this.values = new Array(16).fill(0);
        // DoDataExchange (editor: 431ff0)
        this.ddx = SHOP_SETTINGS_CTRL_IDS.map((id, i) => [id, 'uint32', ['values', i]]);
        // OnShelf0Materials..OnShelf3Materials (editor: 432120, 4321a0, 432220, 4322a0)
        this.handlers = {};
        SHOP_SHELF_BUTTONS.forEach((id, shelf) => {
            this.handlers[id] = { click: () => this.onShelfMaterials(shelf) };
        });
        // OnInitDialog (editor: 432320)
        for (let i = 0; i < 16; i++) {
            this.values[i] = g.defaultShop.data[SHOP_SETTINGS_DATA_IDX[i]] >>> 0;
        }
        this.updateData(false);
    }

    // A shelf's Shapes & Materials: the dialog on the shelf's mask; what it leaves is the
    // shelf's, on OK as on Cancel (the mask it came with).
    async onShelfMaterials(shelf) {
        const dialog = new ShopMaterialsDialog(g.defaultShop.data[shelf] >>> 0);
        await dialogHost.open('shopmaterials', dialog);
        g.defaultShop.data[shelf] = dialog.mask | 0;
    }

    // OnOK (editor: 4323e0): the sixteen edits are the default shop's numbers, and
    // CDialog::OnOK's exchange comes behind them (controls.js says what a bad number does).
    ok() {
        this.updateData(true);
        for (let i = 0; i < 16; i++) {
            g.defaultShop.data[SHOP_SETTINGS_DATA_IDX[i]] = this.values[i] | 0;
        }
        return this.updateData(true);
    }
}

// ============================================================================
// CTavernQuestsDlg (IDD 288 "Tavern Quests", editor: 433d10)
// ============================================================================

export const TQ = {
    ITEMS: 0x04F8,
    DELIVERY_ON: 0x04F9,      // flag_bit1
    HUMANS: 0x04F2,           // flag_bit4
    MONSTERS: 0x04F3,         // flag_bit5
    UNDEADS: 0x04F4,          // flag_bit6
    RAISE_DEAD_ON: 0x04FA,    // flag_bit2
};

export class TavernQuestsDialog extends DialogModel {
    constructor() {
        super({
            // The items list is LBS_SORT: the names come in by item id and the box keeps them
            // alphabetically.
            [TQ.ITEMS]: new ListBox({ sorted: true }),
            [TQ.DELIVERY_ON]: new ButtonControl(),
            [TQ.HUMANS]: new ButtonControl(),
            [TQ.MONSTERS]: new ButtonControl(),
            [TQ.UNDEADS]: new ButtonControl(),
            [TQ.RAISE_DEAD_ON]: new ButtonControl(),
        });
        // DoDataExchange (editor: 433db0)
        this.ddx = [
            [TQ.DELIVERY_ON, 'check', 'flag_bit1'],
            [TQ.HUMANS, 'check', 'flag_bit4'],
            [TQ.MONSTERS, 'check', 'flag_bit5'],
            [TQ.UNDEADS, 'check', 'flag_bit6'],
            [TQ.RAISE_DEAD_ON, 'check', 'flag_bit2'],
        ];
        // The constructor (editor: 433d10)
        this.flag_bit1 = 0;
        this.flag_bit4 = 0;
        this.flag_bit5 = 0;
        this.flag_bit6 = 0;
        this.flag_bit2 = 0;
        // OnInitDialog (editor: 433e40): the flags of the default inn, and every item whose
        // server name has "Quest" in it, by id, the inn's delivery item selected.
        const flags = g.defaultInn.flags >>> 0;
        this.flag_bit1 = (flags >>> 1) & 1;
        this.flag_bit2 = (flags >>> 2) & 1;
        this.flag_bit4 = (flags >>> 4) & 1;
        this.flag_bit5 = (flags >>> 5) & 1;
        this.flag_bit6 = (flags >>> 6) & 1;
        this.updateData(false);
        const list = this.controls[TQ.ITEMS];
        for (const [itemId, serverName] of g.assets.item_names) {
            if (serverName !== null && serverName.includes('Quest')) {
                const index = list.addString(formatEditorItemName(itemId), itemId);
                if ((g.defaultInn.delivery_item_id >>> 0) === itemId) {
                    list.setCurSel(index);
                }
            }
        }
    }

    // OnOK (editor: 433fd0): the five boxes are the flags' bits 1, 2, 4, 5 and 6; the others
    // are gone. No item selected leaves -1.
    ok() {
        this.updateData(true);
        g.defaultInn.flags = (this.flag_bit6 << 6) | (this.flag_bit5 << 5) | (this.flag_bit4 << 4) |
            (this.flag_bit2 << 2) | (this.flag_bit1 << 1);
        const list = this.controls[TQ.ITEMS];
        g.defaultInn.delivery_item_id = list.getItemData(list.getCurSel());
        return true;
    }
}

// ============================================================================
// CPointerInfoDlg (IDD 289 "Usable Pointer info", editor: 4371d0)
// ============================================================================

export const PI = { CHECKS: 0x04F5, INSTANCE_ON: 0x04F6 };

export class PointerInfoDialog extends DialogModel {
    constructor() {
        super({ [PI.CHECKS]: new ListBox(), [PI.INSTANCE_ON]: new ButtonControl() });
        // DoDataExchange (editor: 437260)
        this.ddx = [[PI.INSTANCE_ON, 'check', 'usable_flag']];
        // The constructor (editor: 4371d0)
        this.usable_flag = 0;
        this.instances_ptr = null;
    }

    // OnInitDialog (editor: 4372a0): run where DoModal would, after the bar set instances_ptr.
    onInitDialog() {
        this.usable_flag = g.defaultPointer.flags;
        this.updateData(false);
        const list = this.controls[PI.CHECKS];
        if (this.instances_ptr !== null) {
            this.instances_ptr.forEach((item, idx) => {
                const index = list.addString(fieldString(item.name), idx);
                if (idx === g.defaultPointer.instance_id) {
                    list.topIndex = index;
                    list.setCurSel(index);
                }
            });
        }
    }

    // OnOK (editor: 437370): the chosen instance's place, -1 with none; the box is the flags.
    ok() {
        this.updateData(true);
        const list = this.controls[PI.CHECKS];
        g.defaultPointer.instance_id = list.getItemData(list.getCurSel());
        g.defaultPointer.flags = this.usable_flag;
        return true;
    }
}
