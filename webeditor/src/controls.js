// The Win32 controls the editor's dialogs and bars are made of, as plain objects: what their
// handlers read and write through UpdateData and the control messages. No DOM: the page keeps
// its own elements in step with these, the tests drive these alone.
//
// Of the list boxes of rom2me.rc the object bar's (IDD_BAR_185), the Music Change point's
// melodies (IDD_MUSIC_CHANGE_POINT) and the Tavern Quests' items (IDD_TAVERN_QUESTS) are
// sorted (LBS_SORT); the other boxes the dialogs below use keep the order their strings came
// in, so an index a dialog reads from one is an index into what it filled it from — where it
// is sorted, the place in the sorted box is what the map keeps. compareText is that order:
// the case-insensitive one of CompareString (NORM_IGNORECASE), the order of the lower-cased
// strings for the ASCII names it holds.

export const LB_ERR = -1;
export const CB_ERR = -1;

export function compareText(a, b) {
    const left = a.toLowerCase();
    const right = b.toLowerCase();
    return left < right ? -1 : (left > right ? 1 : 0);
}

// A list box. sorted is LBS_SORT, multiple is LBS_MULTIPLESEL. curSel is the caret item (what
// LB_GETCURSEL reports); with multiple selection the selected items are in selected.
export class ListBox {
    constructor({ sorted = false, multiple = false } = {}) {
        this.items = [];
        this.sorted = sorted;
        this.multiple = multiple;
        this.selected = new Set();
        this.curSel = LB_ERR;
        this.topIndex = 0;
    }

    getCount() {
        return this.items.length;
    }

    // LB_ADDSTRING: a sorted box puts the string behind the ones it compares equal to.
    addString(text, data = 0) {
        let index = this.items.length;
        if (this.sorted) {
            index = this.items.findIndex((item) => compareText(text, item.text) < 0);
            if (index < 0) {
                index = this.items.length;
            }
        }
        this.items.splice(index, 0, { text, data });
        if (index <= this.curSel) {
            this.curSel++;
        }
        return index;
    }

    // LB_INSERTSTRING: no sorting.
    insertString(index, text, data = 0) {
        this.items.splice(index, 0, { text, data });
        if (index <= this.curSel) {
            this.curSel++;
        }
        return index;
    }

    // LB_DELETESTRING: the selection behind the deleted item moves up with the items.
    deleteString(index) {
        this.items.splice(index, 1);
        if (this.multiple) {
            const moved = new Set();
            for (const i of this.selected) {
                if (i < index) {
                    moved.add(i);
                } else if (i > index) {
                    moved.add(i - 1);
                }
            }
            this.selected = moved;
        }
        if (index < this.curSel) {
            this.curSel--;
        } else if (index === this.curSel) {
            this.curSel = LB_ERR;
        }
    }

    // LB_RESETCONTENT
    resetContent() {
        this.items = [];
        this.selected = new Set();
        this.curSel = LB_ERR;
    }

    getText(index) {
        return index >= 0 && index < this.items.length ? this.items[index].text : '';
    }

    getItemData(index) {
        return index >= 0 && index < this.items.length ? this.items[index].data : LB_ERR;
    }

    setItemData(index, data) {
        this.items[index].data = data;
    }

    getCurSel() {
        return this.curSel;
    }

    // LB_SETCURSEL: -1 selects nothing. It sends no notification.
    setCurSel(index) {
        if (this.multiple) {
            if (index >= 0) {
                this.selected.add(index);
            }
            this.curSel = index;
            return;
        }
        this.curSel = index;
    }

    // LB_SETSEL of a multiple-selection box.
    setSel(index, on) {
        if (index < 0) {
            this.selected = on ? new Set(this.items.keys()) : new Set();
            return;
        }
        if (on) {
            this.selected.add(index);
        } else {
            this.selected.delete(index);
        }
    }

    getSelCount() {
        return this.multiple ? this.selected.size : (this.curSel === LB_ERR ? 0 : 1);
    }

    // LB_GETSELITEMS: the selected items in list order.
    getSelItems() {
        return this.multiple ? [...this.selected].sort((a, b) => a - b) : (this.curSel === LB_ERR ? [] : [this.curSel]);
    }

    // LB_SELECTSTRING: the first item that starts with the text, compared without case, from
    // the item after first (-1 is the start); it becomes the selection. Returns LB_ERR when
    // nothing matches (the selection is then unchanged).
    selectString(text, first = -1) {
        const index = this.findString(text, first);
        if (index >= 0 && !this.multiple) {
            this.curSel = index;
        }
        return index;
    }

    // LB_FINDSTRING: a prefix match without case.
    findString(text, first = -1) {
        const prefix = text.toLowerCase();
        for (let i = first + 1; i < this.items.length; i++) {
            if (this.items[i].text.toLowerCase().startsWith(prefix)) {
                return i;
            }
        }
        return LB_ERR;
    }
}

// A combo box: a drop-down list (CBS_DROPDOWNLIST) by default, whose window text is the string
// it has selected; with editable, one with an edit control of its own (CBS_SIMPLE or
// CBS_DROPDOWN), where the text typed is one thing and the selection in the list another. What
// Windows keeps between the two was measured on a real combo box, not read:
//   CB_SETCURSEL, or a string picked from the list: the selection, and the edit shows it;
//   an index the list has not: nothing changes; -1: no selection and an empty edit;
//   text typed: the edit's, and no selection, whatever it says;
//   CB_SELECTSTRING: the first string that starts with the text, compared without case, in the
//   edit; none (or an empty text): nothing changes;
//   CB_DELETESTRING of the selected string: no selection and an empty edit; of one before it:
//   the selection moves up; the edit never changes;
//   CB_INSERTSTRING before the selection or at it: the selection moves down;
//   CB_RESETCONTENT: nothing left, the edit empty; CB_ADDSTRING selects nothing.
export class ComboBox {
    constructor(strings = [], editable = false) {
        this.items = editable ? [] : strings.slice();
        this.data = [];
        this.curSel = CB_ERR;
        this.topIndex = 0;
        this.editable = editable;
        this.text = '';
        // EM_LIMITTEXT's default: what the user may type.
        this.limitText = 0x7ffffffe;
    }

    addString(text, data = 0) {
        this.items.push(text);
        this.data.push(data);
        return this.items.length - 1;
    }

    resetContent() {
        this.items = [];
        this.data = [];
        this.curSel = CB_ERR;
        this.text = '';
    }

    getItemData(index) {
        return index >= 0 && index < this.items.length ? this.data[index] : CB_ERR;
    }

    setItemData(index, data) {
        this.data[index] = data;
    }

    getCount() {
        return this.items.length;
    }

    getLBText(index) {
        return index >= 0 && index < this.items.length ? this.items[index] : '';
    }

    getCurSel() {
        return this.curSel;
    }

    // CB_SETCURSEL.
    setCurSel(index) {
        if (index >= this.items.length) {
            return CB_ERR;
        }
        this.curSel = index;
        if (this.editable) {
            this.text = index >= 0 ? this.items[index] : '';
        }
        return index;
    }

    // CB_SELECTSTRING from the start of the list.
    selectString(text) {
        if (text === '') {
            return CB_ERR;
        }
        const prefix = text.toLowerCase();
        const index = this.items.findIndex((item) => item.toLowerCase().startsWith(prefix));
        if (index >= 0) {
            this.setCurSel(index);
        }
        return index;
    }

    // CB_DELETESTRING. A string the list has not is CB_ERR and changes nothing.
    deleteString(index) {
        if (index < 0 || index >= this.items.length) {
            return CB_ERR;
        }
        this.items.splice(index, 1);
        this.data.splice(index, 1);
        if (index === this.curSel) {
            this.curSel = CB_ERR;
            if (this.editable) {
                this.text = '';
            }
        } else if (index < this.curSel) {
            this.curSel--;
        }
        return this.items.length;
    }

    // CB_INSERTSTRING: the new string has no item data of its own; anywhere else than in the
    // list it goes to the end.
    insertString(index, text) {
        const at = index < 0 || index >= this.items.length ? this.items.length : index;
        this.items.splice(at, 0, text);
        this.data.splice(at, 0, 0);
        if (this.curSel >= at) {
            this.curSel++;
        }
        return at;
    }

    // EM_LIMITTEXT.
    limit(length) {
        this.limitText = length;
    }

    // What the user types into the edit: as many characters as EM_LIMITTEXT allows, and no
    // selection in the list any more.
    typeText(text) {
        this.text = text.slice(0, this.limitText);
        this.curSel = CB_ERR;
    }

    // WM_GETTEXT: the edit's text, or for a drop-down list the string it has selected.
    getWindowText() {
        return this.editable ? this.text : this.getLBText(this.curSel);
    }

    // WM_SETTEXT: the edit takes the text and the list keeps its selection; a drop-down list
    // selects the string.
    setWindowText(text) {
        if (this.editable) {
            this.text = text;
            return;
        }
        this.selectString(text);
    }
}

// An edit control: its text.
export class EditControl {
    constructor(text = '') {
        this.text = text;
    }
}

// A track bar (msctls_trackbar32): its range, and TBM_GETPOS. TBM_SETPOS keeps to the range.
export class SliderControl {
    constructor(min = 0, max = 100) {
        this.min = min;
        this.max = max;
        this.pos = 0;
    }

    setPos(pos) {
        this.pos = Math.min(this.max, Math.max(this.min, Math.trunc(pos)));
    }
}

// A check box or a radio button: BST_CHECKED is 1.
export class ButtonControl {
    constructor() {
        this.check = 0;
    }

    getCheck() {
        return this.check;
    }

    setCheck(value) {
        this.check = value;
    }
}

// A group of automatic radio buttons: clicking one checks it and unchecks the others.
export class RadioGroup {
    // ids in tab order, each a key of the dialog's controls.
    constructor(ids) {
        this.ids = ids;
        this.checked = -1;
    }

    click(index) {
        this.checked = index;
    }

    getChecked() {
        return this.checked;
    }

    setChecked(index) {
        this.checked = index;
    }
}

// A tree view (SysTreeView32). A node is { text, data, children, parent }; the roots have
// parent null. selected is the item TVM_GETNEXTITEM with TVGN_CARET reports, null with none.
export class TreeView {
    constructor() {
        this.roots = [];
        this.selected = null;
    }

    // CTreeCtrl::InsertItem with TVI_LAST: behind the parent's last child.
    insertItem(text, parent) {
        const node = { text, data: 0, children: [], parent };
        (parent === null ? this.roots : parent.children).push(node);
        return node;
    }

    // CTreeCtrl::ItemHasChildren. No item is an item without children.
    itemHasChildren(node) {
        return node !== null && node.children.length !== 0;
    }

    // CTreeCtrl::DeleteItem: what was inside it is no longer selected.
    deleteItem(node) {
        const siblings = node.parent === null ? this.roots : node.parent.children;
        siblings.splice(siblings.indexOf(node), 1);
        for (let item = this.selected; item !== null; item = item.parent) {
            if (item === node) {
                this.selected = null;
            }
        }
    }

    getItemText(node) {
        return node === null ? '' : node.text;
    }

    getItemData(node) {
        return node === null ? 0 : node.data;
    }

    setItemData(node, data) {
        node.data = data;
    }

    getSelectedItem() {
        return this.selected;
    }

    selectItem(node) {
        this.selected = node;
    }

    // Every item, parents before their children.
    *items() {
        const walk = function* (node) {
            yield node;
            for (const child of node.children) {
                yield* walk(child);
            }
        };
        for (const root of this.roots) {
            yield* walk(root);
        }
    }

    findByData(data) {
        for (const node of this.items()) {
            if (node.data === data) {
                return node;
            }
        }
        return null;
    }
}

// What DDX_Text reads an integer as (MFC's _AfxSimpleScanEx, as sscanf " %ld" reads): the
// text's leading whitespace, a sign and digits; whatever follows is ignored; no digit at all
// is the failure that brings "Please enter an integer." A sign on an unsigned value negates
// it, as %u does.
export function scanInt(text, { unsigned = false } = {}) {
    let pos = 0;
    while (pos < text.length && ' \t\n\r\f\v'.includes(text[pos])) {
        pos++;
    }
    let negative = false;
    if (pos < text.length && (text[pos] === '-' || text[pos] === '+')) {
        negative = text[pos] === '-';
        pos++;
    }
    let value = 0;
    let digits = 0;
    while (pos < text.length && text[pos] >= '0' && text[pos] <= '9') {
        value = (value * 10 + (text[pos] - '0')) >>> 0;
        pos++;
        digits++;
    }
    if (digits === 0) {
        return null;
    }
    if (unsigned) {
        return negative ? (-value) >>> 0 : value;
    }
    return negative ? -value | 0 : value | 0;
}

export const INTEGER_PROMPT = 'Please enter an integer.';

// The CRT's atoi: blanks, a sign, digits; what does not start so is 0.
export function cAtoi(text) {
    const match = /^[ \t\n\r\f\v]*([+-]?[0-9]+)/.exec(text);
    return match === null ? 0 : Number(match[1]) | 0;
}

// What the user can do to a dialog, named for the scripts and the page's bindings alike. A
// dialog's handlers table says which of its methods a control's notification calls:
//   { [control id]: { click, change, selChange, setFocus, killFocus } }
//     click       BN_CLICKED of a button, a check box or a radio button
//     change      EN_CHANGE of an edit
//     selChange   LBN_SELCHANGE of a list box, CBN_SELCHANGE of a drop-down list
//     setFocus, killFocus   EN_SETFOCUS, EN_KILLFOCUS of an edit, LBN_SETFOCUS of a list
//     dblClick    LBN_DBLCLK of a list box, CBN_DBLCLK of a drop-down list, NM_DBLCLK of a
//                 tree view
// The actions, as words of a script line:
//   set <id> <text...>          types into an edit (then its EN_CHANGE)
//   select <id> <index>         chooses a list or drop-down item (a multiple-selection list
//                               toggles the item); then the selection-change notification
//   selectname <id> <text...>   LB_SELECTSTRING / CB_SELECT_STRING: the first item that
//                               starts with the text
//   click <id>                  a button; a check box changes its state; a radio button
//                               checks itself and unchecks its group
//   check <id> <0|1>            clicks the check box when its state is not that
//   item <id> <data>            a tree view: selects the item holding that data
//   dblclick <id> <index | data>  a double-click on a list item, a drop-down item or a tree
//                               item: what the first of the two clicks does (the selection
//                               comes to the item), then the double-click
//   focus <id> / blur <id>      the focus comes to or leaves the control
//   ok / cancel                 the buttons
// perform() answers { closed, accepted }.
export const DIALOG_ACTIONS = ['set', 'select', 'selectname', 'click', 'check', 'item', 'dblclick', 'focus', 'blur',
    'ok', 'cancel'];

// The base of the dialogs below (CDialog + DoDataExchange): controls by id, members by name,
// the DDX table and UpdateData going both ways along it (updateData has the kinds), handlers by
// control id and message, and one perform() for every message a control or a button sends.
export class DialogModel {
    constructor(controls, radioGroups = []) {
        this.controls = controls;
        this.radioGroups = radioGroups;
        this.ddx = [];
        this.handlers = {};
        this.messages = [];
        // The control the last failed exchange was about, null after one that took.
        this.failedControl = null;
    }

    control(id) {
        return this.controls[id];
    }

    radioGroup(id) {
        return this.radioGroups.find((group) => group.ids.includes(id)) || null;
    }

    // What a control's notification calls, when the dialog has a handler for it.
    notify(id, kind) {
        const handlers = this.handlers[id];
        return handlers !== undefined && handlers[kind] !== undefined ? handlers[kind].call(this) : undefined;
    }

    // The DDX table, both ways as DoDataExchange goes (MFC 14's dlgdata.cpp). A row is
    // [control id, kind, member, range?]; a member is a name, or [name, index] for an array's
    // element. The kinds are the DDX macros:
    //   int32, uint32   DDX_Text of an edit; range, when given, is [min, max] of the DDV_MinMax
    //                   that follows it
    //   string          DDX_Text of an edit, or DDX_CBString of a combo box: on load the first
    //                   string that starts with the member is selected (CB_SELECTSTRING), and
    //                   where there is none the window takes the member as its text
    //   wintext         DDX_Text of a CString on a combo box: the window text, set with
    //                   SetWindowText on load, the list keeping its selection
    //   cbindex         DDX_CBIndex
    //   check           DDX_Check; a member out of 0..2 is made 0 on load, as MFC does
    //   radio           DDX_Radio of the group that starts at the control: -1 with none checked
    // updateData(true) returns false where MFC would show a message and fail: INTEGER_PROMPT for
    // text that is not an integer and for a drop-down list with nothing chosen, "Please enter an
    // integer between 0 and 100." for a number out of its range; failedControl is then the control
    // the message was about (MFC sets the focus back to it).
    // A failure stops nothing of the handler's: MFC catches it in CWnd::UpdateData (measured on
    // MFC 14), which returns FALSE and lets the handler go on with the members as the rows before
    // the failing one left them. Only CDialog::OnOK looks: a dialog's own OnOK is written as
    // UpdateData(TRUE); <what it stores>; CDialog::OnOK();, so a bad number brings the message,
    // the stores all the same, the message a second time, and the dialog stays open.
    updateData(save) {
        for (const row of this.ddx) {
            const [id, kind, member] = row;
            const control = this.controls[id];
            const holder = Array.isArray(member) ? this[member[0]] : this;
            const field = Array.isArray(member) ? member[1] : member;
            if (save) {
                if (kind === 'int32' || kind === 'uint32') {
                    const value = scanInt(control.text, { unsigned: kind === 'uint32' });
                    if (value === null) {
                        this.messages.push(INTEGER_PROMPT);
                        this.failedControl = id;
                        return false;
                    }
                    holder[field] = value;
                    if (row[3] !== undefined && (value < row[3][0] || value > row[3][1])) {
                        this.messages.push('Please enter an integer between ' + row[3][0] + ' and ' + row[3][1] + '.');
                        this.failedControl = id;
                        return false;
                    }
                } else if (kind === 'string' || kind === 'wintext') {
                    holder[field] = control instanceof ComboBox ? control.getWindowText() : control.text;
                    // DDV_MaxChars behind the DDX_Text.
                    if (row[3] !== undefined && holder[field].length > row[3]) {
                        this.messages.push('Please enter no more than ' + row[3] + ' characters.');
                        this.failedControl = id;
                        return false;
                    }
                } else if (kind === 'cbindex') {
                    const sel = control.getCurSel();
                    if (sel === CB_ERR) {
                        this.messages.push(INTEGER_PROMPT);
                        this.failedControl = id;
                        return false;
                    }
                    holder[field] = sel;
                } else if (kind === 'check') {
                    holder[field] = control.getCheck();
                } else if (kind === 'radio') {
                    holder[field] = this.radioGroup(id).getChecked();
                }
            } else {
                if (kind === 'int32') {
                    control.text = String(holder[field]);
                } else if (kind === 'uint32') {
                    control.text = String(holder[field] >>> 0);
                } else if (kind === 'string') {
                    if (control instanceof ComboBox) {
                        if (control.selectString(holder[field]) === CB_ERR) {
                            control.setWindowText(holder[field]);
                        }
                    } else {
                        control.text = holder[field];
                    }
                } else if (kind === 'wintext') {
                    control.setWindowText(holder[field]);
                } else if (kind === 'cbindex') {
                    control.setCurSel(holder[field] >= 0 && holder[field] < control.getCount() ? holder[field] : CB_ERR);
                } else if (kind === 'check') {
                    if (holder[field] < 0 || holder[field] > 2) {
                        holder[field] = 0;
                    }
                    control.setCheck(holder[field]);
                } else if (kind === 'radio') {
                    this.radioGroup(id).setChecked(holder[field]);
                }
            }
        }
        // A load moves no focus: the control a save failed on stays the one it was.
        if (save) {
            this.failedControl = null;
        }
        return true;
    }

    // One action of the kinds DIALOG_ACTIONS names. args are words.
    async perform(action, args) {
        const id = args.length > 0 ? Number(args[0]) : -1;
        const control = this.controls[id];
        const rest = args.slice(1).join(' ');
        switch (action) {
            case 'set': {
                if (control instanceof SliderControl) {
                    control.setPos(Number(rest));
                    await this.notify(id, 'scroll');
                    return { closed: false, accepted: false };
                }
                if (control instanceof ComboBox && control.editable) {
                    // Text typed into the edit of a combo box: CBN_EDITCHANGE.
                    control.typeText(rest);
                    await this.notify(id, 'editChange');
                    return { closed: false, accepted: false };
                }
                // An edit takes its text at once, and says it changed.
                control.text = rest;
                await this.notify(id, 'change');
                return { closed: false, accepted: false };
            }
            case 'select': {
                const index = Number(rest);
                if (control instanceof ListBox) {
                    if (control.multiple) {
                        if (index >= 0 && index < control.getCount()) {
                            control.setSel(index, !control.selected.has(index));
                        }
                        control.curSel = index;
                    } else {
                        control.setCurSel(index);
                    }
                } else {
                    control.setCurSel(index);
                }
                await this.notify(id, 'selChange');
                return { closed: false, accepted: false };
            }
            case 'selectname': {
                if (control instanceof ListBox) {
                    control.selectString(rest);
                } else {
                    control.selectString(rest);
                }
                await this.notify(id, 'selChange');
                return { closed: false, accepted: false };
            }
            case 'dblclick': {
                // The first of the two clicks selects the item, as a single click would; the
                // second, on the item selected now, only double-clicks.
                if (control instanceof TreeView) {
                    const node = control.findByData(Number(rest));
                    if (node !== null) {
                        control.selectItem(node);
                    }
                } else {
                    const index = Number(rest);
                    if (control.getCurSel() !== index) {
                        control.setCurSel(index);
                        await this.notify(id, 'selChange');
                    }
                }
                await this.notify(id, 'dblClick');
                return { closed: false, accepted: false };
            }
            case 'click': {
                await this.clickControl(id);
                return { closed: false, accepted: false };
            }
            case 'check': {
                const wanted = Number(rest) !== 0;
                if (control.getCheck() !== (wanted ? 1 : 0)) {
                    await this.clickControl(id);
                }
                return { closed: false, accepted: false };
            }
            case 'item': {
                const node = control.findByData(Number(rest));
                if (node !== null) {
                    control.selectItem(node);
                }
                return { closed: false, accepted: false };
            }
            case 'focus': {
                await this.notify(id, 'setFocus');
                return { closed: false, accepted: false };
            }
            case 'blur': {
                await this.notify(id, 'killFocus');
                return { closed: false, accepted: false };
            }
            case 'ok': {
                return { closed: await this.ok(), accepted: true };
            }
            case 'cancel': {
                return { closed: true, accepted: false };
            }
            default:
                throw new RangeError('unknown dialog action ' + action);
        }
    }

    // A click: a check box changes its state, a radio button checks itself and unchecks the
    // rest of its group, and the button's BN_CLICKED goes to the dialog.
    async clickControl(id) {
        const control = this.controls[id];
        const group = this.radioGroup(id);
        if (group !== null) {
            group.click(group.ids.indexOf(id));
        } else if (control instanceof ButtonControl) {
            control.setCheck(control.getCheck() === 0 ? 1 : 0);
        }
        await this.notify(id, 'click');
    }
}
