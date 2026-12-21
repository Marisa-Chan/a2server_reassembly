// The dialogs of the entity tools without their windows: the Items Manager and its Select
// Magic (CSackPropsDlg, CSelectMagicDlg: editor_dialogs_items.cpp), the cast-from-structure
// and traps manager effects (CStructEffectDlg, CTileEffectDlg: editor_dialogs_effects.cpp),
// the group repop, music change point and locate dialogs (CGroupRepopDlg, CMusicDlg,
// CFindIdDlg: editor_dialogs_util.cpp). Their members and methods are the C++ ones (see
// controls.js for the controls and the actions). No DOM.
//
// A dialog's ok() is its OnOK and the CDialog::OnOK behind it: true when the dialog closed
// with IDOK, false where MFC's validation kept it open. The handler that opened the dialog
// then goes on as the C++ after DoModal() does. What DoModal is here is dialogHost.open: the
// page shows the dialog and answers when the user closes it, a test plays a script.
import { g, MAGIC_EFFECT_NAMES, MAGIC_TYPE_NAMES, SPELL_NAMES, SPELL_NAMES_WITH_NONE } from './globals.js';
import { ButtonControl, ComboBox, DialogModel, EditControl, ListBox, RadioGroup } from './controls.js';
import { EffectData, newSubItem, setSubValue, setSubW0, setSubW1, subValue, subW0, subW1 } from './model.js';
import { buildItemTree, formatEditorItemName } from './items.js';
import { fieldString } from './text.js';

// What a DoModal() is here: open(tag, dialog) answers whether the dialog closed with OK. The
// default answers Cancel, as an editor without anybody at the desk would leave every dialog.
export const dialogHost = {
    open: async () => false,
};

const toU16 = (value) => value & 0xffff;

// ============================================================================
// CGroupRepopDlg (IDD 286, editor: 42efe0)
// ============================================================================

export const GR = {
    DELAY_EDIT: 0x04DF,
    DELAY_SPIN: 0x04E0,
    CHECK_CHECK: 0x04E1,      // "Random Positions"
    CHECKS_COMBO: 0x04E2,     // the AI instants
    REPOP_CHECK: 0x04E3,      // "Enabled"
    QUEST_KILL_CHECK: 0x04E8,
    QUEST_INTERCEPT_CHECK: 0x04E9,
};

export class GroupRepopDialog extends DialogModel {
    constructor() {
        super({
            [GR.DELAY_EDIT]: new EditControl(),
            [GR.CHECK_CHECK]: new ButtonControl(),
            [GR.CHECKS_COMBO]: new ComboBox(),
            [GR.REPOP_CHECK]: new ButtonControl(),
            [GR.QUEST_KILL_CHECK]: new ButtonControl(),
            [GR.QUEST_INTERCEPT_CHECK]: new ButtonControl(),
        });
        this.ddx = [
            [GR.REPOP_CHECK, 'check', 'flag_repop'],
            [GR.CHECK_CHECK, 'check', 'flag_check'],
            [GR.DELAY_EDIT, 'int32', 'repop_time'],
            [GR.QUEST_INTERCEPT_CHECK, 'check', 'flag_quest_intercept'],
            [GR.QUEST_KILL_CHECK, 'check', 'flag_quest_kill'],
        ];
        this.flag_repop = 0;
        this.flag_check = 0;
        this.repop_time = 0;
        this.flag_quest_intercept = 0;
        this.flag_quest_kill = 0;
        this.instances_ptr = null;
        this.selected_check_idx = -1;
        this.onInitDialog();
    }

    // OnInitDialog (editor: 42f1a0): the members into the controls, then the map's instances in
    // the combo with the chosen one selected. A dialog made with its defaults gets it in the
    // constructor; a bar that sets the members for a group runs it again, as DoModal does.
    onInitDialog() {
        const combo = this.controls[GR.CHECKS_COMBO];
        combo.resetContent();
        this.updateData(false);
        if (this.instances_ptr !== null) {
            this.instances_ptr.forEach((item, idx) => {
                const cbIdx = combo.addString(fieldString(item.name), idx);
                if (idx === this.selected_check_idx) {
                    combo.topIndex = cbIdx;
                    combo.setCurSel(cbIdx);
                }
            });
        }
    }

    // OnOK (editor: 42f290): the chosen check's place in the map's list, -1 for none; then
    // CDialog::OnOK's UpdateData(TRUE).
    ok() {
        const combo = this.controls[GR.CHECKS_COMBO];
        this.selected_check_idx = combo.getItemData(combo.getCurSel());
        return this.updateData(true);
    }
}

// ============================================================================
// CFindIdDlg (IDD 285, editor: 4147c0)
// ============================================================================

export const FI = { ID_EDIT: 0x045B, ID_SPIN: 0x04BE };

export class LocateDialog extends DialogModel {
    constructor() {
        super({ [FI.ID_EDIT]: new EditControl(), [FI.ID_SPIN]: new ButtonControl() });
        this.ddx = [[FI.ID_EDIT, 'int32', 'target_id']];
        this.target_id = 0;
        // OnInitDialog (editor: 4148e0): the spin's range 0..0xFFFF.
    }

    // CDialog::OnOK: UpdateData(TRUE), and the dialog closes.
    ok() {
        return this.updateData(true);
    }
}

// ============================================================================
// CMusicDlg (IDD 295, editor: 42c9f0)
// ============================================================================

export const MU = { MELODIES_LIST: 0x0525, RADIUS_EDIT: 0x0527, RADIUS_SPIN: 0x04BE };

export class MusicDialog extends DialogModel {
    // music_data: the seven ints of a MusicData (a region: x, y, radius, four melodies; or
    // the map's global music).
    constructor(musicData) {
        super({
            // The melodies list is LBS_SORT (rom2me.rc): the names come in as music.ini has
            // them and the box keeps them alphabetically, compared without case.
            [MU.MELODIES_LIST]: new ListBox({ multiple: true, sorted: true }),
            [MU.RADIUS_EDIT]: new EditControl(),
            [MU.RADIUS_SPIN]: new ButtonControl(),
        });
        this.ddx = [[MU.RADIUS_EDIT, 'int32', 'radius']];
        this.radius = 0;
        this.music_data = musicData.slice(0, 7);
        this.handlers = { [MU.MELODIES_LIST]: { selChange: () => this.onSelChangeMelodies() } };

        // OnInitDialog (editor: 42cac0): the melodies of music.ini, the radius, the melodies
        // the data already names (their places in the sorted list: the numbers the map keeps
        // are those places).
        this.radius = this.music_data[2];
        const list = this.controls[MU.MELODIES_LIST];
        for (const name of g.assets.music_melodies) {
            list.addString(name);
        }
        this.updateData(false);
        for (let i = 0; i < 4; i++) {
            if (this.music_data[3 + i] !== -1) {
                list.setSel(this.music_data[3 + i], true);
            }
        }
    }

    // OnSelChangeMelodies (editor: 42cba0): the fifth melody chosen is taken back.
    onSelChangeMelodies() {
        const list = this.controls[MU.MELODIES_LIST];
        if (list.getSelCount() > 4) {
            list.setSel(list.getCurSel(), false);
        }
    }

    // OnOK (editor: 42cbe0): the radius, then the chosen melodies' places, -1 for the rest;
    // CDialog::OnOK's exchange behind them (controls.js says what a bad number does).
    ok() {
        this.updateData(true);
        this.music_data[2] = this.radius;
        this.music_data[3] = -1;
        this.music_data[4] = -1;
        this.music_data[5] = -1;
        this.music_data[6] = -1;
        const selected = this.controls[MU.MELODIES_LIST].getSelItems();
        for (let i = 0; i < 4 && i < selected.length; i++) {
            this.music_data[3 + i] = selected[i];
        }
        return this.updateData(true);
    }
}

// ============================================================================
// CSelectMagicDlg (IDD 280, editor: 417080): the magic of one item of a sack
// ============================================================================

export const SM = {
    TYPE_COMBO: 0x0499,        // the school
    SPELL_COMBO: 0x049A,
    ACTIVE_LIST: 0x049E,       // the modifiers the item has
    ALL_LIST: 0x049B,          // the modifiers there are
    ADD_BUTTON: 0x049C,
    REMOVE_BUTTON: 0x049D,
    MIN_EDIT: 0x049F,
    SPREAD_EDIT: 0x04A0,
    STRENGTH_EDIT: 0x04A1,
    VALUE_EDIT: 0x04A2,
};

export class SelectMagicDialog extends DialogModel {
    // effect is the EffectData the OK writes (EffectData; its damage_min and damage_spread
    // are two words of target_id).
    constructor(effect) {
        super({
            [SM.TYPE_COMBO]: new ComboBox(MAGIC_TYPE_NAMES),
            [SM.SPELL_COMBO]: new ComboBox(SPELL_NAMES_WITH_NONE),
            [SM.ACTIVE_LIST]: new ListBox(),
            [SM.ALL_LIST]: new ListBox(),
            [SM.ADD_BUTTON]: new ButtonControl(),
            [SM.REMOVE_BUTTON]: new ButtonControl(),
            [SM.MIN_EDIT]: new EditControl(),
            [SM.SPREAD_EDIT]: new EditControl(),
            [SM.STRENGTH_EDIT]: new EditControl(),
            [SM.VALUE_EDIT]: new EditControl(),
        });
        this.ddx = [
            [SM.TYPE_COMBO, 'cbindex', 'combo_type1'],
            [SM.SPELL_COMBO, 'cbindex', 'combo_type2'],
            [SM.SPREAD_EDIT, 'uint32', 'edit_damage_spread'],
            [SM.MIN_EDIT, 'uint32', 'edit_damage_min'],
            [SM.STRENGTH_EDIT, 'uint32', 'edit_spell_strength'],
            [SM.VALUE_EDIT, 'int32', 'edit_sub_val'],
        ];
        this.combo_type1 = -1;
        this.combo_type2 = -1;
        this.edit_damage_spread = 0;
        this.edit_damage_min = 0;
        this.edit_spell_strength = 0;
        this.edit_sub_val = 0;
        this.effect_ptr = effect;
        this.handlers = {
            [SM.ACTIVE_LIST]: { selChange: () => this.onSelChangeActive() },
            [SM.ALL_LIST]: { setFocus: () => this.onSetFocusAllList() },
            [SM.ADD_BUTTON]: { click: () => this.onAddSubEffect() },
            [SM.REMOVE_BUTTON]: { click: () => this.onRemoveSubEffect() },
            [SM.VALUE_EDIT]: { killFocus: () => this.onKillFocusValue() },
        };

        // OnInitDialog (editor: 4171f0)
        const all = this.controls[SM.ALL_LIST];
        for (const name of MAGIC_EFFECT_NAMES) {
            all.addString(name);
        }
        const active = this.controls[SM.ACTIVE_LIST];
        for (const sub of effect.sub_items) {
            // What the list box is given is the name the sub-item's first word points at; a
            // word past the names would be read out of the editor's array.
            active.addString(MAGIC_EFFECT_NAMES[subW0(sub)] ?? '');
        }
        this.combo_type1 = effect.type;
        this.edit_damage_min = effect.damage_min;
        this.edit_damage_spread = effect.damage_spread;
        this.combo_type2 = effect.spell_id;
        this.edit_spell_strength = effect.spell_strength;
        this.updateData(false);
    }

    // OnOK (editor: 4172c0): nothing chosen at all keeps the dialog open; the caller then
    // only has Cancel left. The exchange comes first and stops nothing; CDialog::OnOK's own
    // comes only when something was chosen.
    ok() {
        this.updateData(true);
        const effect = this.effect_ptr;
        effect.type = toU16(this.combo_type1);
        effect.damage_min = toU16(this.edit_damage_min);
        effect.damage_spread = toU16(this.edit_damage_spread);
        effect.spell_id = toU16(this.combo_type2);
        effect.spell_strength = toU16(this.edit_spell_strength);
        if (effect.type === 0 && effect.spell_id === 0 && effect.sub_items.length === 0) {
            return false;
        }
        return this.updateData(true);
    }

    // OnSelChangeActive (editor: 417350): the chosen modifier's quantity.
    onSelChangeActive() {
        this.updateData(true);
        const sel = this.controls[SM.ACTIVE_LIST].getCurSel();
        const sub = this.effect_ptr.sub_items[sel];
        if (sub !== undefined) {
            this.edit_sub_val = subValue(sub);
        }
        this.updateData(false);
    }

    // OnAddSubEffect (editor: 417390): the modifier is its place in the list of names.
    onAddSubEffect() {
        this.updateData(true);
        const sel = this.controls[SM.ALL_LIST].getCurSel();
        if (sel !== -1) {
            this.controls[SM.ACTIVE_LIST].addString(MAGIC_EFFECT_NAMES[sel]);
            this.effect_ptr.sub_items.push(newSubItem(sel, this.edit_sub_val & 0xffff, (this.edit_sub_val >>> 16) & 0xffff));
        }
        this.updateData(false);
    }

    // OnRemoveSubEffect (editor: 417570)
    onRemoveSubEffect() {
        const sel = this.controls[SM.ACTIVE_LIST].getCurSel();
        if (sel !== -1) {
            this.controls[SM.ACTIVE_LIST].deleteString(sel);
            this.effect_ptr.sub_items.splice(sel, 1);
        }
    }

    // OnSetFocusAllList (editor: 4175e0)
    onSetFocusAllList() {
        this.controls[SM.ACTIVE_LIST].setCurSel(-1);
    }

    // OnKillFocusValue (editor: 417600): the quantity goes to the chosen modifier.
    onKillFocusValue() {
        this.updateData(true);
        const sel = this.controls[SM.ACTIVE_LIST].getCurSel();
        if (sel !== -1) {
            const sub = this.effect_ptr.sub_items[sel];
            if (sub !== undefined) {
                setSubValue(sub, this.edit_sub_val);
            }
        }
        this.updateData(false);
    }
}

// ============================================================================
// CSackPropsDlg (IDD 279 "Items Manager", editor: 412ed0)
// ============================================================================

export const SP = {
    TREE: 0x048A,
    MONEY_SPIN: 0x04BE,
    ITEMS_LIST: 0x0489,
    WIELDED_CHECK: 0x048D,
    MONEY_EDIT: 0x04CC,
    ADD_BUTTON: 0x040E,
    REMOVE_BUTTON: 0x040F,
    MAGIC_BUTTON: 0x0497,
    UNMAGIC_BUTTON: 0x0498,
};

export class SackPropsDialog extends DialogModel {
    // sack is the SackData the dialog edits (a new one for a new backpack), effects the
    // map's list the item magic goes into.
    constructor(sack, effects) {
        super({
            [SP.MONEY_SPIN]: new ButtonControl(),
            [SP.ITEMS_LIST]: new ListBox(),
            [SP.WIELDED_CHECK]: new ButtonControl(),
            [SP.MONEY_EDIT]: new EditControl(),
            [SP.ADD_BUTTON]: new ButtonControl(),
            [SP.REMOVE_BUTTON]: new ButtonControl(),
            [SP.MAGIC_BUTTON]: new ButtonControl(),
            [SP.UNMAGIC_BUTTON]: new ButtonControl(),
        });
        this.ddx = [
            [SP.MONEY_EDIT, 'int32', 'money'],
            [SP.WIELDED_CHECK, 'check', 'item_flag'],
        ];
        this.item_flag = 0;
        this.money = 0;
        this.sack_ptr = sack;
        this.effects_ptr = effects;
        this.handlers = {
            [SP.ADD_BUTTON]: { click: () => this.onAddItem() },
            [SP.REMOVE_BUTTON]: { click: () => this.onRemoveItem() },
            [SP.WIELDED_CHECK]: { click: () => this.onCheckItemFlag() },
            [SP.ITEMS_LIST]: { selChange: () => this.onSelChangeItem(), dblClick: () => this.onRemoveItem() },
            [SP.MAGIC_BUTTON]: { click: () => this.onAddMagic() },
            [SP.UNMAGIC_BUTTON]: { click: () => this.onRemoveMagic() },
            // OnDblClkTree (editor: 4140b0) and the list's LBN_DBLCLK.
            [SP.TREE]: { dblClick: () => this.onAddItem() },
        };

        // OnInitDialog (editor: 413090)
        this.money = sack.money;
        this.updateData(false);
        this.controls[SP.TREE] = buildItemTree();
        const list = this.controls[SP.ITEMS_LIST];
        for (let i = 0; i < sack.item_ids.length; i++) {
            const displayName = formatEditorItemName(sack.item_ids[i]);
            list.addString(sack.effect_indices[i] === 0 ? displayName : 'Magic ' + displayName);
        }
    }

    // OnAddItem (editor: 413940): the tree's selected item, when it is an item and not a
    // branch. With nothing selected the editor reads an empty name and the item 0.
    onAddItem() {
        this.updateData(true);
        const tree = this.controls[SP.TREE];
        const item = tree.getSelectedItem();
        if (!tree.itemHasChildren(item)) {
            this.controls[SP.ITEMS_LIST].addString(tree.getItemText(item));
            this.sack_ptr.item_flags.push(this.item_flag & 0xffff);
            this.sack_ptr.item_ids.push(tree.getItemData(item));
            this.sack_ptr.effect_indices.push(0);
        }
        this.updateData(false);
    }

    // OnRemoveItem (editor: 413a30)
    onRemoveItem() {
        const list = this.controls[SP.ITEMS_LIST];
        const sel = list.getCurSel();
        if (sel !== -1) {
            list.deleteString(sel);
            this.sack_ptr.item_flags.splice(sel, 1);
            this.sack_ptr.item_ids.splice(sel, 1);
            this.sack_ptr.effect_indices.splice(sel, 1);
        }
        this.updateData(false);
    }

    // OnCheckItemFlag (editor: 413ac0): the "Wielded" box is the chosen item's flag.
    onCheckItemFlag() {
        this.updateData(true);
        const sel = this.controls[SP.ITEMS_LIST].getCurSel();
        if (sel !== -1) {
            this.sack_ptr.item_flags[sel] = this.item_flag & 0xffff;
        }
    }

    // OnSelChangeItem (editor: 413b20)
    onSelChangeItem() {
        const sel = this.controls[SP.ITEMS_LIST].getCurSel();
        const flag = this.sack_ptr.item_flags[sel];
        if (flag !== undefined) {
            this.item_flag = flag;
        }
        this.updateData(false);
    }

    // OnAddMagic (editor: 413b60): an item without magic gets a new effect; one with magic
    // edits a copy that takes the old one's place.
    async onAddMagic() {
        const list = this.controls[SP.ITEMS_LIST];
        const sel = list.getCurSel();
        if (sel === -1) {
            return;
        }
        const sack = this.sack_ptr;
        const effects = this.effects_ptr;
        if (sack.effect_indices[sel] === 0) {
            const effect = new EffectData();
            if (await dialogHost.open('selectmagic', new SelectMagicDialog(effect))) {
                effect.sack_ptr = sack;
                effect.item_idx = sel;
                const idx = effects.push(effect) - 1;
                sack.effect_indices[sel] = idx + 1;
                const text = list.getText(sel);
                list.deleteString(sel);
                list.insertString(sel, 'Magic ' + text);
            }
        } else {
            const effIdx = sack.effect_indices[sel] - 1;
            const copy = effects[effIdx].clone();
            if (await dialogHost.open('selectmagic', new SelectMagicDialog(copy))) {
                effects.splice(effIdx, 1, copy);
            }
        }
    }

    // OnRemoveMagic (editor: 413f70): the effect goes, and the effects behind it move up in
    // the sacks' effect_indices.
    onRemoveMagic() {
        this.updateData(true);
        const list = this.controls[SP.ITEMS_LIST];
        const sel = list.getCurSel();
        const sack = this.sack_ptr;
        const effects = this.effects_ptr;
        if (sel !== -1 && sack.effect_indices[sel] !== 0) {
            const effIdx = sack.effect_indices[sel] - 1;
            sack.effect_indices[sel] = 0;
            effects.splice(effIdx, 1);
            for (let i = effIdx; i < effects.length; i++) {
                const effect = effects[i];
                if (effect.sack_ptr !== null) {
                    effect.sack_ptr.effect_indices[effect.item_idx] = i + 1;
                }
            }
            const text = list.getText(sel);
            list.deleteString(sel);
            list.insertString(sel, text.slice(6));
        }
        this.updateData(false);
    }

    // OnOK (editor: 414080): the money, and CDialog::OnOK's exchange.
    ok() {
        this.updateData(true);
        this.sack_ptr.money = this.money;
        return this.updateData(true);
    }
}

// ============================================================================
// CStructEffectDlg (IDD 284 "Cast from structure", editor: 4337e0)
// ============================================================================

export const SE = {
    RADIUS_SPIN: 0x03EC,
    POWER_SPIN: 0x04BE,
    SPELL_COMBO: 0x04C1,
    OWNER_EDIT: 0x04BD,
    RADIUS_EDIT: 0x04C3,
    POWER_EDIT: 0x04C2,
};

export class StructEffectDialog extends DialogModel {
    constructor(effects, tileX, tileY, ownerId) {
        super({
            [SE.RADIUS_SPIN]: new ButtonControl(),
            [SE.POWER_SPIN]: new ButtonControl(),
            [SE.SPELL_COMBO]: new ComboBox(SPELL_NAMES_WITH_NONE),
            [SE.OWNER_EDIT]: new EditControl(),
            [SE.RADIUS_EDIT]: new EditControl(),
            [SE.POWER_EDIT]: new EditControl(),
        });
        this.ddx = [
            [SE.OWNER_EDIT, 'int32', 'edit_owner_id'],
            [SE.RADIUS_EDIT, 'int32', 'edit_radius'],
            [SE.POWER_EDIT, 'int32', 'edit_power'],
        ];
        this.edit_owner_id = 0;
        this.edit_radius = 0;
        this.edit_power = 0;
        this.effects_ptr = effects;
        this.tile_x = tileX;
        this.tile_y = tileY;
        this.owner_id = ownerId;
        this.effect_idx = -1;

        // OnInitDialog (editor: 433940): the structure's own effect on this tile, if it has
        // one; otherwise a spell of "None" and a scan range of four.
        this.edit_owner_id = ownerId;
        this.edit_radius = 4;
        for (let i = 0; i < effects.length; i++) {
            const effect = effects[i];
            if (effect.x === tileX && effect.y === tileY && effect.type === 4 && effect.target_id === ownerId) {
                this.effect_idx = i;
                this.edit_power = effect.spell_strength;
                this.edit_radius = effect.item_idx;
            }
        }
        this.updateData(false);
        this.controls[SE.SPELL_COMBO].setCurSel(this.effect_idx === -1 ? 0 : effects[this.effect_idx].spell_id);
    }

    // OnOK (editor: 433c10): a spell chosen is cast by the structure; "None" takes the
    // structure's effect away. CDialog::OnOK's exchange ends both ways.
    ok() {
        const sel = this.controls[SE.SPELL_COMBO].getCurSel();
        this.updateData(true);
        const effects = this.effects_ptr;
        if (sel !== 0) {
            let effect;
            if (this.effect_idx === -1) {
                effect = new EffectData();
                effect.type = 4;
                effect.x = this.tile_x;
                effect.y = this.tile_y;
                effect.target_id = this.owner_id;
                this.effect_idx = effects.push(effect) - 1;
            } else {
                effect = effects[this.effect_idx];
            }
            effect.spell_id = toU16(sel);
            effect.spell_strength = toU16(this.edit_power);
            effect.item_idx = this.edit_radius;
            return this.updateData(true);
        }
        if (this.effect_idx !== -1) {
            effects.splice(this.effect_idx, 1);
            for (let i = this.effect_idx; i < effects.length; i++) {
                const effect = effects[i];
                if (effect.sack_ptr !== null) {
                    effect.sack_ptr.effect_indices[effect.item_idx] = i + 1;
                }
            }
        }
        return this.updateData(true);
    }
}

// ============================================================================
// CTileEffectDlg (IDD 282 "Traps Manager", editor: 434920)
// ============================================================================

export const TE = {
    PLACED_LIST: 0x04B6,
    SPELL_COMBO: 0x04C1,
    POWER_SPIN: 0x04BE,
    TARGET_EDIT: 0x04BD,       // "Structure" of the From group
    X1_EDIT: 0x0482,
    Y1_EDIT: 0x04BC,
    POWER_EDIT: 0x04C2,
    TRIGGER_TILE_RADIO: 0x04BF,
    TRIGGER_UNIT_RADIO: 0x04C0, // "Unit" of the To group (1216 in rom2me.rc)
    Y2_EDIT: 0x0484,
    X2_EDIT: 0x0483,
    MODE_TILE_RADIO: 0x04BA,   // "Tile" of the From group
    MODE_STRUCTURE_RADIO: 0x04BB,
    CAST_X_EDIT: 0x0485,
    CAST_Y_EDIT: 0x04C3,
    ADD_BUTTON: 0x04B8,
    REMOVE_BUTTON: 0x04B9,
};

// g_TileEffectPrevSel (editor: 47dd9c): the list item the dialog last loaded into its fields.
let tileEffectPrevSel = -1;

// The six bytes of an effect's sub-item i where the editor would read past its array: zeros.
function subAt(effect, i) {
    return effect.sub_items[i] ?? newSubItem();
}

export class TileEffectDialog extends DialogModel {
    constructor(effects, tileX, tileY, ownerId) {
        super({
            [TE.PLACED_LIST]: new ListBox(),
            [TE.SPELL_COMBO]: new ComboBox(SPELL_NAMES),
            [TE.POWER_SPIN]: new ButtonControl(),
            [TE.TARGET_EDIT]: new EditControl(),
            [TE.X1_EDIT]: new EditControl(),
            [TE.Y1_EDIT]: new EditControl(),
            [TE.POWER_EDIT]: new EditControl(),
            [TE.TRIGGER_TILE_RADIO]: new ButtonControl(),
            [TE.TRIGGER_UNIT_RADIO]: new ButtonControl(),
            [TE.Y2_EDIT]: new EditControl(),
            [TE.X2_EDIT]: new EditControl(),
            [TE.MODE_TILE_RADIO]: new ButtonControl(),
            [TE.MODE_STRUCTURE_RADIO]: new ButtonControl(),
            [TE.CAST_X_EDIT]: new EditControl(),
            [TE.CAST_Y_EDIT]: new EditControl(),
            [TE.ADD_BUTTON]: new ButtonControl(),
            [TE.REMOVE_BUTTON]: new ButtonControl(),
        }, [
            new RadioGroup([TE.TRIGGER_TILE_RADIO, TE.TRIGGER_UNIT_RADIO]),
            new RadioGroup([TE.MODE_TILE_RADIO, TE.MODE_STRUCTURE_RADIO]),
        ]);
        this.ddx = [
            [TE.TARGET_EDIT, 'int32', 'edit_target_id'],
            [TE.X1_EDIT, 'int32', 'edit_area_x1'],
            [TE.Y1_EDIT, 'int32', 'edit_area_y1'],
            [TE.SPELL_COMBO, 'string', 'combo_text'],
            [TE.POWER_EDIT, 'uint32', 'edit_power', [0, 100]],
            [TE.TRIGGER_TILE_RADIO, 'radio', 'radio_trigger'],
            [TE.Y2_EDIT, 'int32', 'edit_area_y2'],
            [TE.X2_EDIT, 'int32', 'edit_area_x2'],
            [TE.MODE_TILE_RADIO, 'radio', 'radio_mode'],
            [TE.CAST_X_EDIT, 'int32', 'edit_cast_x'],
            [TE.CAST_Y_EDIT, 'int32', 'edit_cast_y'],
        ];
        this.edit_target_id = 0;
        this.edit_area_x1 = 0;
        this.edit_area_y1 = 0;
        this.combo_text = '';
        this.edit_power = 0;
        this.radio_trigger = -1;
        this.edit_area_y2 = 0;
        this.edit_area_x2 = 0;
        this.radio_mode = -1;
        this.edit_cast_x = 0;
        this.edit_cast_y = 0;
        this.effects_ptr = effects;
        this.tile_x = tileX;
        this.tile_y = tileY;
        this.owner_id = ownerId;
        this.handlers = {
            [TE.ADD_BUTTON]: { click: () => this.onAddEffect() },
            [TE.PLACED_LIST]: { selChange: () => this.onSelChangeEffect(), dblClick: () => this.onRemoveEffect() },
            [TE.REMOVE_BUTTON]: { click: () => this.onRemoveEffect() },
            // OnDblClkCombo (editor: 435580).
            [TE.SPELL_COMBO]: { dblClick: () => this.onAddEffect() },
        };

        // OnInitDialog (editor: 434b60)
        this.radio_mode = 0;
        this.radio_trigger = 0;
        tileEffectPrevSel = -1;
        this.fillPlacedList(true);
        this.updateData(false);
    }

    // The list of the map's tile effects (those with a place, not of a unit or a structure).
    // The one on the dialog's tile, the last of them if several, fills the fields.
    fillPlacedList() {
        const effects = this.effects_ptr;
        const list = this.controls[TE.PLACED_LIST];
        const combo = this.controls[TE.SPELL_COMBO];
        for (let i = 0; i < effects.length; i++) {
            const effect = effects[i];
            if ((effect.x !== 0 || effect.y !== 0) && effect.type !== 8 && effect.type !== 4) {
                const label = effect.spell_id > 0 ? combo.getLBText(effect.spell_id - 1) : '';
                const lbIdx = list.addString(label);
                list.setItemData(lbIdx, i);
                if (effect.x === this.tile_x && effect.y === this.tile_y) {
                    this.combo_text = label;
                    this.radio_mode = effect.type & 1;
                    this.radio_trigger = effect.type >> 1;
                    this.edit_cast_x = effect.x;
                    this.edit_cast_y = effect.y;
                    this.edit_area_x1 = subW0(subAt(effect, 0));
                    this.edit_area_y1 = subW1(subAt(effect, 0));
                    this.edit_area_x2 = subW0(subAt(effect, 1));
                    this.edit_area_y2 = subW1(subAt(effect, 1));
                    this.edit_power = effect.spell_strength;
                    this.edit_target_id = effect.target_id;
                    list.setCurSel(lbIdx);
                    tileEffectPrevSel = lbIdx;
                }
            }
        }
    }

    // OnAddEffect (editor: 434db0): a new effect at the dialog's tile, with a spell chosen.
    onAddEffect() {
        const combo = this.controls[TE.SPELL_COMBO];
        const sel = combo.getCurSel();
        this.updateData(true);
        if (sel !== -1) {
            const effect = new EffectData();
            effect.spell_id = toU16(sel + 1);
            effect.spell_strength = toU16(this.edit_power);
            this.edit_cast_x = this.tile_x;
            effect.x = this.tile_x;
            this.edit_cast_y = this.tile_y;
            effect.y = this.tile_y;
            this.edit_area_x1 = this.tile_x;
            this.edit_area_y1 = this.tile_y;
            effect.sub_items.push(newSubItem(this.tile_x, this.tile_y, 0));
            this.edit_area_x2 = this.tile_x;
            this.edit_area_y2 = this.tile_y;
            effect.sub_items.push(newSubItem(this.tile_x, this.tile_y, 0));
            effect.type = toU16(this.radio_trigger * 2 + this.radio_mode);
            this.edit_target_id = this.owner_id;
            effect.target_id = this.owner_id;
            const effIdx = this.effects_ptr.push(effect) - 1;
            const list = this.controls[TE.PLACED_LIST];
            const lbIdx = list.addString(this.combo_text);
            list.setItemData(lbIdx, effIdx);
            list.setCurSel(lbIdx);
        }
        this.updateData(false);
    }

    // What the dialog's fields say of an effect.
    storeFields(effect) {
        const combo = this.controls[TE.SPELL_COMBO];
        effect.spell_id = toU16(combo.getCurSel() + 1);
        effect.spell_strength = toU16(this.edit_power);
        effect.x = this.edit_cast_x;
        effect.y = this.edit_cast_y;
        // An effect with fewer than two sub-items keeps what it has: the editor writes past
        // its array there, and nothing of it reaches the file.
        if (effect.sub_items[0] !== undefined) {
            setSubW0(effect.sub_items[0], this.edit_area_x1);
            setSubW1(effect.sub_items[0], this.edit_area_y1);
        }
        if (effect.sub_items[1] !== undefined) {
            setSubW0(effect.sub_items[1], this.edit_area_x2);
            setSubW1(effect.sub_items[1], this.edit_area_y2);
        }
        effect.type = toU16(this.radio_trigger * 2 + this.radio_mode);
        effect.target_id = this.edit_target_id;
    }

    // OnSelChangeEffect (editor: 434f90): the fields go back to the effect they came from,
    // then the chosen effect fills them.
    onSelChangeEffect() {
        const list = this.controls[TE.PLACED_LIST];
        const curSel = list.getCurSel();
        this.updateData(true);
        if (tileEffectPrevSel !== -1) {
            const prevEffect = this.effects_ptr[list.getItemData(tileEffectPrevSel)];
            if (prevEffect !== undefined) {
                this.storeFields(prevEffect);
            }
        }
        const effect = this.effects_ptr[list.getItemData(curSel)];
        if (effect === undefined) {
            return;
        }
        this.combo_text = list.getText(curSel);
        this.radio_mode = effect.type & 1;
        this.radio_trigger = effect.type >> 1;
        this.edit_cast_x = effect.x;
        this.edit_cast_y = effect.y;
        this.edit_area_x1 = subW0(subAt(effect, 0));
        this.edit_area_y1 = subW1(subAt(effect, 0));
        this.edit_area_x2 = subW0(subAt(effect, 1));
        this.edit_area_y2 = subW1(subAt(effect, 1));
        this.edit_power = effect.spell_strength;
        this.edit_target_id = effect.target_id;
        tileEffectPrevSel = curSel;
        this.updateData(false);
    }

    // OnRemoveEffect (editor: 4351c0): the chosen effect goes (the sacks' effect indices
    // behind it move up), and the list is made again.
    onRemoveEffect() {
        this.updateData(true);
        const list = this.controls[TE.PLACED_LIST];
        const effects = this.effects_ptr;
        const sel = list.getCurSel();
        if (sel !== -1) {
            const effIdx = list.getItemData(sel);
            effects.splice(effIdx, 1);
            for (let i = effIdx; i < effects.length; i++) {
                const effect = effects[i];
                if (effect.sack_ptr !== null) {
                    effect.sack_ptr.effect_indices[effect.item_idx] = i + 1;
                }
            }
            tileEffectPrevSel = -1;
        }
        list.resetContent();
        this.fillPlacedList();
        this.updateData(false);
    }

    // OnOK (editor: 435490): the chosen effect takes the fields; then CDialog::OnOK's exchange.
    ok() {
        const list = this.controls[TE.PLACED_LIST];
        const sel = list.getCurSel();
        this.updateData(true);
        if (sel !== -1) {
            const effect = this.effects_ptr[list.getItemData(sel)];
            if (effect !== undefined) {
                this.storeFields(effect);
            }
        }
        return this.updateData(true);
    }
}

