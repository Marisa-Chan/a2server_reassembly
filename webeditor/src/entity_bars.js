// The placement bars of editor_bars.cpp without their windows: CStructBar (IDD_BAR_226) and
// CUnitBar (IDD_BAR_227). Their members are what DoDataExchange moves between them and their
// controls (controls.js), their methods are what the controls' notifications call. No DOM:
// the page keeps its elements in step with these.
//
// The bars work on the placement templates of globals.js (g_CurrentUnitTemplate,
// g_CurrentStructTemplate) and, through players_ptr / instances_ptr / groups_ptr, on the map.
import { g, HUMAN, MONSTER } from './globals.js';
import { ButtonControl, ComboBox, DialogModel, EditControl, LB_ERR, ListBox, RadioGroup } from './controls.js';
import { Structure, Unit, newGroupData, toI16 } from './model.js';
import { GroupRepopDialog } from './entity_dialogs.js';
import { PointerInfoDialog, ShopSettingsDialog, TavernQuestsDialog } from './entity_dialogs_scripts.js';
import { fieldString } from './text.js';

// The control ids of IDD_BAR_226.
export const SB = {
    COMBO_PLAYERS: 0x0410,
    HP_EDIT: 0x0411,
    HP_SPIN: 0x0412,
    ID_EDIT: 0x0454,
    LIST: 0x04D9,
    PICTURE: 0x04DA,
    BUTTON_PROPS: 0x052C,
};

// The control ids of IDD_BAR_227.
export const UB = {
    COMBO_PLAYERS: 0x0410,
    GROUP_EDIT: 0x0451,
    UNIT_ID_EDIT: 0x0453,
    GROUP_SPIN: 0x04B2,
    MAX_USED_EDIT: 0x04B3,
    PREVIEW: 0x04D0,
    RADIO_HUMAN: 0x04CD,
    RADIO_MONSTER: 0x04CE,
    LIST: 0x04CF,
    HP_EDIT: 0x04D6,
    MAXHP_EDIT: 0x04D7,
    BUTTON_REPOP: 0x04D8,
    CHECK_KILL: 0x04E4,
    CHECK_INTERSEPT: 0x04E5,
    CHECK_ESCORT: 0x04E6,
    CHECK_NO_XP: 0x04E7,
};

// GetDlgItemInt with signed FALSE: the leading spaces skipped, the digits up to the first
// other character, a value past UINT_MAX read as UINT_MAX, nothing at all as zero.
export function getDlgItemInt(text) {
    let pos = 0;
    while (pos < text.length && ' \t\n\r\f\v'.includes(text[pos])) {
        pos++;
    }
    let value = 0;
    let digits = 0;
    while (pos < text.length && text[pos] >= '0' && text[pos] <= '9') {
        value = value * 10 + (text[pos] - '0');
        digits++;
        pos++;
        if (value > 0xffffffff) {
            return 0xffffffff;
        }
    }
    return digits === 0 ? 0 : value;
}

// The end of CMapEditorApp::InitInstance (editor_app.cpp): the unit template is the first
// monster with nothing of its own, the structure template an object of type 1 with 100 hits.
export function initTemplates() {
    const templateUnit = new Unit();
    const monsters = g.assets.monster_templates;
    if (monsters.length > 0) {
        const first = monsters[0];
        templateUnit.angle = 0;
        templateUnit.server_id = first[MONSTER.server_id];
        templateUnit.type_id = first[MONSTER.type_id];
        templateUnit.face = first[MONSTER.face];
        templateUnit.hp = -1;
        templateUnit.max_hp = -1;
        templateUnit.view_range = first[MONSTER.vision];
        templateUnit.player = null;
        templateUnit.id = 0xffff;
        templateUnit.group_id = 0;
        templateUnit.sack_idx = -1;
        templateUnit.unit_flags = 0;
    }
    g.currentUnitTemplate = templateUnit;

    const templateStruct = new Structure();
    templateStruct.init(0xffff, 1, 0, 0, 0, 0, 0, 0, 100);
    g.currentStructTemplate = templateStruct;
}

// The view range of a human template: (mind + reaction) * 0.04 + 4, cut to the integer.
function humanViewRange(human) {
    return Math.trunc((human[HUMAN.mind] + human[HUMAN.reaction]) * 0.04 + 4.0);
}

export class StructBar extends DialogModel {
    constructor() {
        super({
            [SB.COMBO_PLAYERS]: new ComboBox(),
            [SB.HP_EDIT]: new EditControl(),
            [SB.ID_EDIT]: new EditControl(),
            [SB.LIST]: new ListBox(),
            [SB.BUTTON_PROPS]: new ButtonControl(),
        });
        // The bar exchanges no data with its controls (DoDataExchange only binds the button).
        this.ddx = [];
        // The message map of the bar (editor_bars.cpp).
        this.handlers = {
            [SB.COMBO_PLAYERS]: { selChange: () => this.onSelChangePlayer() },
            [SB.LIST]: { selChange: () => this.onSelChangeStruct() },
            [SB.HP_EDIT]: { change: () => this.onChangeHp(), killFocus: () => this.onKillFocusHp() },
            [SB.BUTTON_PROPS]: { click: () => this.onStructProps() },
        };
        this.players_ptr = null;
        this.instances_ptr = null;
        this.selected_flags_102 = 0;

        // What the page does where the bar calls into its window: show the structure's
        // picture (ReplaceStaticBitmap), open a modal dialog.
        this.showPreview = () => {};
        this.openDialog = async () => false;
    }

    // CStructBar::OnInitDialog (editor: 432f80): the structures of a fixed size, by their
    // descriptions, the description carrying the structure's id.
    onInitDialog() {
        const list = this.controls[SB.LIST];
        const structures = g.assets.structures;
        for (let i = 0; i < structures.length; i++) {
            const info = structures[i];
            if (info !== undefined && info !== null && info.variable_size === 0) {
                list.addString(info.desc_text, info.id);
            }
        }
    }

    // CStructBar::OnSelChangePlayer (editor: 433050)
    onSelChangePlayer() {
        const sel = this.controls[SB.COMBO_PLAYERS].getCurSel();
        if (sel >= 0 && this.players_ptr !== null) {
            g.currentStructTemplate.player = this.players_ptr[sel];
        }
    }

    // CStructBar::OnSelChangeStruct (editor: 433090): the list's item data is the structure's
    // id, and with nothing selected the read is LB_ERR, which the template takes as its type.
    onSelChangeStruct() {
        const list = this.controls[SB.LIST];
        const sel = list.getCurSel();
        const stId = list.getItemData(sel);
        this.updateData(true);
        const structures = g.assets.structures;
        if (stId >= 0 && stId < structures.length) {
            const info = structures[stId];
            if (info !== undefined && info !== null && info.variable_size === 0) {
                this.showPreview(stId);
            }
        }
        g.structBarHasSettings = /Shop|Inn|Usable/.test(list.getText(sel)) ? 1 : 0;
        g.currentStructTemplate.type_id = stId;
    }

    // CStructBar::OnPaint (editor: 433270): the bar shows the template, and a template without
    // a player gets the map's first one.
    paint() {
        this.updateData(true);
        const template = g.currentStructTemplate;
        this.selected_flags_102 = template.hp;
        // SetDlgItemInt(0x0411, hp, FALSE): a negative count of hits shows as its unsigned self.
        this.controls[SB.HP_EDIT].text = String(template.hp >>> 0);
        this.controls[SB.ID_EDIT].text = String(template.id >>> 0);

        const combo = this.controls[SB.COMBO_PLAYERS];
        if (this.players_ptr !== null) {
            combo.resetContent();
            if ((template.player === null || !this.players_ptr.includes(template.player)) && this.players_ptr.length > 0) {
                template.player = this.players_ptr[0];
            }
            for (let i = 0; i < this.players_ptr.length; i++) {
                const player = this.players_ptr[i];
                combo.addString(fieldString(player.name));
                if (template.player === player) {
                    combo.setCurSel(i);
                }
            }
        }

        this.updateData(false);

        const list = this.controls[SB.LIST];
        let lbIdx = 0;
        let itemId = list.getItemData(0);
        while (itemId !== template.type_id && itemId !== LB_ERR) {
            lbIdx++;
            itemId = list.getItemData(lbIdx);
        }

        const structures = g.assets.structures;
        const stId = template.type_id;
        if (stId >= 0 && stId < structures.length) {
            const info = structures[stId];
            if (info !== undefined && info !== null && info.variable_size === 0) {
                this.showPreview(stId);
                list.setCurSel(lbIdx);
                if (lbIdx >= 0) {
                    list.topIndex = lbIdx;
                }
            }
        }
        g.structBarHasSettings = /Shop|Inn|Usable/.test(list.getText(lbIdx)) ? 1 : 0;
    }

    // CStructBar::OnKillFocusHp (editor: 433590): the bar has no exchange to do.
    onKillFocusHp() {
        this.updateData(true);
    }

    // CStructBar::OnChangeHp (editor: 4335a0)
    onChangeHp() {
        this.selected_flags_102 = getDlgItemInt(this.controls[SB.HP_EDIT].text) | 0;
    }

    // CStructBar::OnStructProps (editor: 4335c0): "&Special..." opens the settings of the shop,
    // the inn or the usable pointer the list has selected, by its name. They edit the defaults
    // a structure placed afterwards is given; what the dialog answered is not looked at.
    async onStructProps() {
        const sel = this.controls[SB.LIST].getCurSel();
        if (sel < 0) {
            return;
        }
        const text = this.controls[SB.LIST].getText(sel);
        if (text.includes('Shop')) {
            await this.openDialog('shopsettings', new ShopSettingsDialog());
        }
        if (text.includes('Inn')) {
            await this.openDialog('tavernquests', new TavernQuestsDialog());
        }
        if (text.includes('Usable')) {
            const dialog = new PointerInfoDialog();
            dialog.instances_ptr = this.instances_ptr;
            // DoModal runs OnInitDialog after the member was set.
            dialog.onInitDialog();
            await this.openDialog('pointerinfo', dialog);
        }
    }
}

export class UnitBar extends DialogModel {
    constructor() {
        super({
            [UB.COMBO_PLAYERS]: new ComboBox(),
            [UB.GROUP_EDIT]: new EditControl(),
            [UB.UNIT_ID_EDIT]: new EditControl(),
            [UB.MAX_USED_EDIT]: new EditControl(),
            [UB.RADIO_HUMAN]: new ButtonControl(),
            [UB.RADIO_MONSTER]: new ButtonControl(),
            [UB.LIST]: new ListBox(),
            [UB.HP_EDIT]: new EditControl(),
            [UB.MAXHP_EDIT]: new EditControl(),
            [UB.BUTTON_REPOP]: new ButtonControl(),
            [UB.CHECK_KILL]: new ButtonControl(),
            [UB.CHECK_INTERSEPT]: new ButtonControl(),
            [UB.CHECK_ESCORT]: new ButtonControl(),
            [UB.CHECK_NO_XP]: new ButtonControl(),
        }, [new RadioGroup([UB.RADIO_HUMAN, UB.RADIO_MONSTER])]);
        this.ddx = [
            [UB.HP_EDIT, 'int32', 'edit_hp'],
            [UB.MAXHP_EDIT, 'int32', 'edit_max_hp'],
            [UB.UNIT_ID_EDIT, 'int32', 'edit_unit_id'],
            [UB.RADIO_HUMAN, 'radio', 'radio_unit_kind'],
            [UB.MAX_USED_EDIT, 'int32', 'edit_4b3'],
            [UB.CHECK_ESCORT, 'check', 'flag_bit2'],
            [UB.CHECK_INTERSEPT, 'check', 'flag_bit1'],
            [UB.CHECK_KILL, 'check', 'flag_bit0'],
            [UB.CHECK_NO_XP, 'check', 'flag_bit3'],
            [UB.GROUP_EDIT, 'int32', 'group_id'],
        ];
        // The message map of the bar (editor_bars.cpp).
        this.handlers = {
            [UB.COMBO_PLAYERS]: { selChange: () => this.onSelChangePlayer() },
            [UB.LIST]: { selChange: () => this.onSelChangeUnit() },
            [UB.RADIO_HUMAN]: { click: () => this.onRadioHuman() },
            [UB.RADIO_MONSTER]: { click: () => this.onRadioMonster() },
            [UB.GROUP_EDIT]: { change: () => this.onChangeGroupId() },
            [UB.CHECK_KILL]: { click: () => this.onCheckFlags() },
            [UB.CHECK_INTERSEPT]: { click: () => this.onCheckFlags() },
            [UB.CHECK_ESCORT]: { click: () => this.onCheckFlags() },
            [UB.CHECK_NO_XP]: { click: () => this.onCheckFlags() },
            [UB.BUTTON_REPOP]: { click: () => this.onGroupRepop() },
            [UB.HP_EDIT]: { killFocus: () => this.onKillFocusHp() },
            [UB.MAXHP_EDIT]: { killFocus: () => this.onKillFocusMaxHp() },
        };
        this.players_ptr = null;
        this.edit_hp = 0;
        this.edit_max_hp = 0;
        this.edit_unit_id = 0;
        this.radio_unit_kind = -1;
        this.edit_4b3 = 0;
        this.flag_bit2 = 0;
        this.flag_bit1 = 0;
        this.flag_bit0 = 0;
        this.flag_bit3 = 0;
        this.group_id = 0;
        this.groups_ptr = null;
        this.instances_ptr = null;

        // What the page does where the bar calls into its window: show the unit's picture
        // (MakeUnitPreviewBitmap), open a modal dialog, reach the document of the active view.
        this.showPreview = () => {};
        this.openDialog = async () => false;
        this.activeDocument = () => null;
    }

    // CUnitBar::OnInitDialog (editor: 435700): the template's numbers, and the list of the
    // template's kind: the units with a server id of 100 or more, the item data the template's
    // place in its array.
    onInitDialog() {
        this.players_ptr = null;
        const template = g.currentUnitTemplate;
        this.group_id = template.group_id;
        this.edit_unit_id = template.id;
        this.edit_hp = template.hp;
        this.edit_max_hp = template.max_hp;
        this.radio_unit_kind = (~template.unit_flags >>> 4) & 1;
        this.flag_bit2 = (template.quest_flags >>> 0) >> 2 & 1;
        this.flag_bit1 = (template.quest_flags >>> 0) >> 1 & 1;
        this.flag_bit0 = template.quest_flags >>> 0 & 1;
        this.flag_bit3 = (template.quest_flags >>> 0) >> 3 & 1;

        const list = this.controls[UB.LIST];
        let matchedIdx = 0;
        if (this.radio_unit_kind === 0) {
            g.assets.human_templates.forEach((human, i) => {
                if (human[HUMAN.server_id] >= 100) {
                    const lbIdx = list.addString(human[HUMAN.name], i);
                    if (template.server_id === human[HUMAN.server_id]) {
                        matchedIdx = lbIdx;
                        this.showPreview(human[HUMAN.type_id]);
                    }
                }
            });
        } else {
            g.assets.monster_templates.forEach((monster, i) => {
                if (monster[MONSTER.server_id] >= 100) {
                    const lbIdx = list.addString(monster[MONSTER.name], i);
                    if (template.server_id === monster[MONSTER.server_id]) {
                        matchedIdx = lbIdx;
                        this.showPreview(monster[MONSTER.type_id]);
                    }
                }
            });
        }

        this.updateData(false);
        g.unitBarInitialized = 1;
        list.setCurSel(matchedIdx);
    }

    // CUnitBar::OnSelChangePlayer (editor: 435b30)
    onSelChangePlayer() {
        const sel = this.controls[UB.COMBO_PLAYERS].getCurSel();
        if (sel >= 0 && this.players_ptr !== null) {
            g.currentUnitTemplate.player = this.players_ptr[sel];
        }
    }

    // CUnitBar::OnSelChangeUnit (editor: 435b80): the chosen template fills in the type, the
    // server id and the view range, and the hits while the template has some (-1 says the
    // game's own count).
    onSelChangeUnit() {
        const list = this.controls[UB.LIST];
        const sel = list.getCurSel();
        const tmplIdx = list.getItemData(sel);
        this.updateData(true);
        const template = g.currentUnitTemplate;
        let typeId = 0;
        if (this.radio_unit_kind === 0) {
            const human = g.assets.human_templates[tmplIdx];
            typeId = human[HUMAN.type_id];
            template.type_id = human[HUMAN.type_id];
            template.server_id = human[HUMAN.server_id];
            template.view_range = humanViewRange(human);
            if (this.edit_hp !== -1) {
                this.edit_max_hp = human[HUMAN.health_max];
                this.edit_hp = human[HUMAN.health_max];
                template.max_hp = toI16(human[HUMAN.health_max]);
                template.hp = template.max_hp;
            }
        } else {
            const monster = g.assets.monster_templates[tmplIdx];
            typeId = monster[MONSTER.type_id];
            template.type_id = monster[MONSTER.type_id];
            template.face = monster[MONSTER.face];
            template.server_id = monster[MONSTER.server_id];
            template.view_range = monster[MONSTER.vision];
            if (this.edit_hp !== -1) {
                this.edit_max_hp = monster[MONSTER.health_max];
                this.edit_hp = monster[MONSTER.health_max];
                template.max_hp = toI16(monster[MONSTER.health_max]);
                template.hp = template.max_hp;
            }
        }
        const units = g.assets.units;
        if (typeId < units.length && (units[typeId] !== undefined && units[typeId] !== null)) {
            this.showPreview(typeId);
        }
        this.updateData(false);
    }

    // CUnitBar::OnRadioHuman (editor: 435ea0): the list becomes the humans that have a unit
    // (every human template, whatever its server id), and the first of them the template
    // while the radio buttons reset it.
    onRadioHuman() {
        this.updateData(true);
        const list = this.controls[UB.LIST];
        list.resetContent();
        const template = g.currentUnitTemplate;
        const humans = g.assets.human_templates;
        if (g.unitBarResetOnRadio !== 0) {
            template.unit_flags = (template.unit_flags | 0x10) >>> 0;
            const first = humans[0];
            template.type_id = first[HUMAN.type_id];
            template.server_id = first[HUMAN.server_id];
            template.view_range = humanViewRange(first);
            template.max_hp = -1;
            template.hp = -1;
            this.edit_hp = -1;
            this.edit_max_hp = -1;
        }

        this.updateData(false);

        const units = g.assets.units;
        humans.forEach((human, i) => {
            const typeId = human[HUMAN.type_id];
            if (typeId > 0 && typeId < units.length && units[typeId] !== undefined && units[typeId] !== null) {
                const lbIdx = list.addString(human[HUMAN.name], i);
                if (template.server_id === human[HUMAN.server_id]) {
                    list.setCurSel(lbIdx);
                    this.edit_hp = template.hp;
                    this.edit_max_hp = template.max_hp;
                    this.showPreview(typeId);
                }
            }
        });
    }

    // CUnitBar::OnRadioMonster (editor: 436080)
    onRadioMonster() {
        this.updateData(true);
        const list = this.controls[UB.LIST];
        list.resetContent();
        const template = g.currentUnitTemplate;
        const monsters = g.assets.monster_templates;
        if (g.unitBarResetOnRadio !== 0) {
            template.unit_flags = 0;
            const first = monsters[0];
            template.type_id = first[MONSTER.type_id];
            template.face = first[MONSTER.face];
            template.server_id = first[MONSTER.server_id];
            template.view_range = first[MONSTER.vision];
            template.max_hp = -1;
            template.hp = -1;
            this.edit_hp = -1;
            this.edit_max_hp = -1;
        }

        this.updateData(false);

        const units = g.assets.units;
        monsters.forEach((monster, i) => {
            const typeId = monster[MONSTER.type_id];
            if (typeId > 0 && typeId < units.length && units[typeId] !== undefined && units[typeId] !== null) {
                const lbIdx = list.addString(monster[MONSTER.name], i);
                if (template.server_id === monster[MONSTER.server_id]) {
                    list.setCurSel(lbIdx);
                    this.edit_hp = template.hp;
                    this.edit_max_hp = template.max_hp;
                    this.showPreview(typeId);
                }
            }
        });
    }

    // CUnitBar::OnPaint (editor: 436250): everything shows the template again; a template
    // whose kind the bar was not showing gets the kind's list.
    paint() {
        this.updateData(true);

        const template = g.currentUnitTemplate;
        const combo = this.controls[UB.COMBO_PLAYERS];
        if (this.players_ptr !== null) {
            combo.resetContent();
            if ((template.player === null || !this.players_ptr.includes(template.player)) && this.players_ptr.length > 0) {
                template.player = this.players_ptr[0];
            }
            for (let i = 0; i < this.players_ptr.length; i++) {
                const player = this.players_ptr[i];
                combo.addString(fieldString(player.name));
                if (template.player === player) {
                    combo.setCurSel(i);
                }
            }
        }

        const prevKind = this.radio_unit_kind;
        this.group_id = template.group_id;
        this.edit_unit_id = template.id;
        this.edit_hp = template.hp;
        this.edit_max_hp = template.max_hp;
        this.radio_unit_kind = (~template.unit_flags >>> 4) & 1;
        this.flag_bit2 = (template.quest_flags >>> 0) >> 2 & 1;
        this.flag_bit1 = (template.quest_flags >>> 0) >> 1 & 1;
        this.flag_bit0 = template.quest_flags >>> 0 & 1;
        this.flag_bit3 = (template.quest_flags >>> 0) >> 3 & 1;

        this.updateData(false);

        const list = this.controls[UB.LIST];
        if (this.radio_unit_kind === 0) {
            if (prevKind !== 0) {
                g.unitBarResetOnRadio = 0;
                this.onRadioHuman();
                g.unitBarResetOnRadio = 1;
            }
            for (const human of g.assets.human_templates) {
                if (template.server_id === human[HUMAN.server_id]) {
                    this.showPreview(human[HUMAN.type_id]);
                    const found = list.selectString(human[HUMAN.name]);
                    if (found >= 0) {
                        list.topIndex = found;
                    }
                }
            }
        } else {
            if (this.radio_unit_kind !== prevKind) {
                g.unitBarResetOnRadio = 0;
                this.onRadioMonster();
                g.unitBarResetOnRadio = 1;
            }
            for (const monster of g.assets.monster_templates) {
                if (monster[MONSTER.server_id] >= 100 && template.server_id === monster[MONSTER.server_id]) {
                    this.showPreview(monster[MONSTER.type_id]);
                    const found = list.selectString(monster[MONSTER.name]);
                    if (found >= 0) {
                        list.topIndex = found;
                    }
                }
            }
        }
    }

    // CUnitBar::OnChangeGroupId (editor: 436770)
    onChangeGroupId() {
        if (g.unitBarInitialized !== 0) {
            this.updateData(true);
            g.currentUnitTemplate.group_id = this.group_id;
        }
    }

    // CUnitBar::OnCheckFlags (editor: 4367a0): the four check boxes are the four low bits of
    // quest_flags.
    onCheckFlags() {
        if (g.unitBarInitialized !== 0) {
            this.updateData(true);
            g.currentUnitTemplate.quest_flags =
                (this.flag_bit3 << 3) | (this.flag_bit2 << 2) | (this.flag_bit1 << 1) | this.flag_bit0;
        }
    }

    // CUnitBar::OnGroupRepop (editor: 4367f0): the Group Repop dialog on the group the Group
    // edit names; OK adds the group or changes it, in a transaction of the active view's
    // document.
    async onGroupRepop() {
        if (this.groups_ptr === null) {
            return;
        }
        const groups = this.groups_ptr;
        let idx = 0;
        const count = groups.length;
        while (idx < count) {
            if (groups[idx].group_id === this.group_id) {
                break;
            }
            idx++;
        }

        const dialog = new GroupRepopDialog();
        if (idx < count) {
            const group = groups[idx];
            dialog.flag_repop = (group.flags & 1) !== 0 ? 1 : 0;
            dialog.flag_check = (group.flags & 2) !== 0 ? 1 : 0;
            dialog.flag_quest_kill = (group.flags & 4) !== 0 ? 1 : 0;
            dialog.flag_quest_intercept = (group.flags & 8) !== 0 ? 1 : 0;
            dialog.repop_time = group.repop_time;
            dialog.selected_check_idx = group.instance_id;
        } else {
            dialog.flag_repop = 0;
            dialog.flag_check = 1;
            dialog.flag_quest_kill = 0;
            dialog.flag_quest_intercept = 0;
            dialog.repop_time = 0x78;
            dialog.selected_check_idx = -1;
        }
        dialog.instances_ptr = this.instances_ptr;
        // DoModal shows the members the bar set: OnInitDialog runs after them.
        dialog.onInitDialog();

        if (!(await this.openDialog('grouprepop', dialog))) {
            return;
        }
        const doc = this.activeDocument();
        if (doc !== null) {
            doc.beginUndoTransaction();
        }
        let group;
        if (idx === groups.length) {
            group = newGroupData();
            group.group_id = this.group_id;
            groups.push(group);
        } else {
            group = groups[idx];
        }
        group.instance_id = dialog.selected_check_idx;
        group.repop_time = dialog.repop_time;
        group.flags = (dialog.flag_quest_intercept ? 8 : 0) | (dialog.flag_quest_kill ? 4 : 0) |
            (dialog.flag_check ? 2 : 0) | (dialog.flag_repop ? 1 : 0);
        if (doc !== null) {
            doc.commitUndoTransaction();
        }
    }

    // CUnitBar::OnKillFocusHp (editor: 436a20)
    onKillFocusHp() {
        if (g.unitBarInitialized !== 0) {
            this.updateData(true);
            g.currentUnitTemplate.hp = toI16(this.edit_hp);
        }
    }

    // CUnitBar::OnKillFocusMaxHp (editor: 436a50)
    onKillFocusMaxHp() {
        if (g.unitBarInitialized !== 0) {
            this.updateData(true);
            g.currentUnitTemplate.max_hp = toI16(this.edit_max_hp);
        }
    }
}
