// A DialogModel (controls.js) bound to the elements that stand for its controls: an element
// with data-ctl="<control id>" is that control. What the user does to the element is the action
// of DIALOG_ACTIONS on the model (controls.js), and sync() shows the model's controls again:
// what the window shows once the handler ran (UpdateData(FALSE), the handler's own SetCurSel).
// DOM only: no map is touched here.
//
//   <select size="n">             a list box, one selection; with multiple, a multi-select box
//   <select>                      a drop-down list
//   <input type="text"> + <select size="n">   a CBS_SIMPLE combo box: both with the control's
//                                      data-ctl; typing goes to the input, picking to the list
//   <select size="n" data-tree>   a tree view: every item, parents before children, indented
//                                 by its depth (the tree stands expanded); an option's value
//                                 is the item's place in that order and its data-item the
//                                 item's data
//   <input type="text">           an edit; with data-number it takes digits only (ES_NUMBER)
//   <input type="checkbox">       a check box
//   <input type="radio">          a radio button; its name is its group
//   <input type="range">          a track bar
//   <button type="button">        a push button
import { ComboBox, TreeView } from './controls.js';

const ctlId = (element) => Number(element.dataset.ctl);

// ES_NUMBER: the edit takes no character but a digit from the keyboard (a paste is the
// system's, as in Windows).
function digitsOnly(event) {
    if (event.inputType === 'insertText' && event.data !== null && !/^[0-9]+$/.test(event.data)) {
        event.preventDefault();
    }
}

// The depth of a tree item: the roots are 0.
function depth(node) {
    let level = 0;
    for (let item = node; item.parent !== null; item = item.parent) {
        level++;
    }
    return level;
}

// The height of one row in a list box, from its scrolled content when it overflows, its first
// option when laid out, or the box's client height divided by its visible rows.
function optionRowHeight(element) {
    if (element.options.length === 0) {
        return 0;
    }
    if (element.scrollHeight > element.clientHeight && element.clientHeight > 0) {
        return element.scrollHeight / element.options.length;
    }
    const optHeight = element.options[0].getBoundingClientRect().height;
    if (optHeight > 0) {
        return optHeight;
    }
    const contentHeight = element.clientHeight || element.getBoundingClientRect().height;
    if (contentHeight === 0) {
        return 0;
    }
    const rows = Math.max(1, Math.min(element.size || 1, element.options.length));
    return contentHeight / rows;
}

// The place of the item a point of the page is on, from the top of a list box of one-line
// items; with heightOnly, the height of an item (0 when the list is not laid out).
function optionUnder(element, clientY, heightOnly = false) {
    const rowHeight = optionRowHeight(element);
    if (rowHeight <= 0) {
        return 0;
    }
    if (heightOnly) {
        return rowHeight;
    }
    const rect = element.getBoundingClientRect();
    return Math.floor((clientY - rect.top - element.clientTop + element.scrollTop) / rowHeight);
}

function optionIndex(option) {
    return Array.prototype.indexOf.call(option.parentElement.options, option);
}

// The item a mouse event landed on: the <option> target itself when the browser gives it,
// otherwise the row under clientY (ignoring clicks on the scrollbars).
function optionAtEvent(element, event) {
    if (event.target instanceof HTMLOptionElement && event.target.parentElement === element) {
        return optionIndex(event.target);
    }
    const rect = element.getBoundingClientRect();
    if (rect.width > 0 && element.clientWidth > 0 &&
        event.clientX > rect.left + element.clientLeft + element.clientWidth) {
        return -1;
    }
    if (rect.height > 0 && element.clientHeight > 0 &&
        event.clientY > rect.top + element.clientTop + element.clientHeight) {
        return -1;
    }
    return optionUnder(element, event.clientY);
}

export class ModelBinding {
    // change() runs after an action, with what perform() answered: the page brings in step
    // what the handler may have changed elsewhere (the map). showMessage(text), when given,
    // is the editor's message box (AfxMessageBox) for what a handler says while the dialog
    // stays open, one box a message, in their order.
    constructor(model, root, change = () => {}, showMessage = null) {
        this.model = model;
        this.root = root;
        this.change = change;
        this.showMessage = showMessage;
        // The actions run one behind the other, as the messages would; done settles when the
        // last one has.
        this.done = Promise.resolve();
        // What the lists and the tree showed last, by element, and where their top item was.
        this.signatures = new Map();
        this.tops = new Map();
        for (const element of root.querySelectorAll('[data-ctl]')) {
            this.attach(element);
        }
        this.sync();
    }

    control(element) {
        return this.model.controls[ctlId(element)];
    }

    // An action on the control of the id, then everything shown again.
    async act(action, id, ...args) {
        const result = await this.model.perform(action, [String(id), ...args.map(String)]);
        this.sync();
        this.change(result);
        if (this.showMessage !== null) {
            for (const text of this.model.messages.splice(0)) {
                await this.showMessage(text);
            }
            this.focusFailed();
        }
        return result;
    }

    // CDataExchange::Fail: behind the message the focus goes back to the field it was about,
    // its text selected.
    focusFailed() {
        const failed = this.model.failedControl;
        if (failed === null || failed === undefined) {
            return;
        }
        const field = [...this.root.querySelectorAll('[data-ctl="' + failed + '"]')]
            .find((candidate) => candidate.tagName === 'INPUT' && candidate.type === 'text');
        if (field !== undefined) {
            field.focus();
            field.select();
        }
    }

    queue(action, id, ...args) {
        this.done = this.done.then(() => this.act(action, id, ...args));
        return this.done;
    }

    attach(element) {
        const id = ctlId(element);
        if (element.tagName === 'SELECT') {
            if (this.control(element) instanceof TreeView) {
                element.addEventListener('change', () => this.treePick(element));
                element.addEventListener('dblclick', (event) => this.treeDoubleClick(element, event));
            } else if (element.multiple) {
                // A click on an item toggles it and puts the caret on it (LBN_SELCHANGE); the
                // browser is kept from toggling it itself, sync() shows the model's state.
                element.addEventListener('mousedown', (event) => {
                    if (event.target instanceof HTMLOptionElement) {
                        event.preventDefault();
                        this.queue('select', id, optionIndex(event.target));
                    }
                });
                // The keyboard toggles the focused item.
                element.addEventListener('change', () => this.reconcileMultiple(element));
            } else {
                element.addEventListener('change', () => this.queue('select', id, element.selectedIndex));
                element.addEventListener('dblclick', (event) => this.doubleClick(element, event));
            }
        } else if (element.tagName === 'INPUT') {
            switch (element.type) {
                case 'checkbox':
                    element.addEventListener('click', () => this.queue('check', id, element.checked ? 1 : 0));
                    break;
                case 'radio':
                    element.addEventListener('click', () => this.queue('click', id));
                    break;
                case 'range':
                    element.addEventListener('input', () => this.queue('set', id, element.value));
                    break;
                default:
                    if (element.dataset.number !== undefined) {
                        element.addEventListener('beforeinput', digitsOnly);
                    }
                    element.addEventListener('input', () => this.queue('set', id, element.value));
                    element.addEventListener('focus', () => this.queue('focus', id));
                    element.addEventListener('blur', () => this.queue('blur', id));
                    break;
            }
        } else if (element.tagName === 'BUTTON') {
            element.addEventListener('click', () => this.queue('click', id));
        }
    }

    // LBN_DBLCLK, CBN_DBLCLK: the second click of a double-click on an item. A drop-down
    // list's is the item it shows, by then the one the first click picked.
    doubleClick(element, event) {
        const control = this.control(element);
        const clickedIndex = control instanceof ComboBox ? -1 : optionAtEvent(element, event);
        this.done = this.done.then(() => {
            const index = control instanceof ComboBox ? control.curSel : clickedIndex;
            if (index >= 0 && index < element.options.length) {
                return this.act('dblclick', ctlId(element), index);
            }
            return undefined;
        });
        return this.done;
    }

    treeNodes(element) {
        return [...this.control(element).items()];
    }

    // NM_DBLCLK on a tree item.
    treeDoubleClick(element, event) {
        const index = optionAtEvent(element, event);
        const node = index >= 0 ? this.treeNodes(element)[index] : undefined;
        if (node !== undefined && !this.control(element).itemHasChildren(node)) {
            this.queue('dblclick', ctlId(element), node.data);
        }
    }

    // A tree item picked: the selection comes to it.
    treePick(element) {
        const tree = this.control(element);
        const node = this.treeNodes(element)[Number(element.value)];
        if (node !== undefined) {
            this.done = this.done.then(async () => {
                tree.selectItem(node);
                await this.model.notify(ctlId(element), 'selChange');
                this.sync();
                this.change();
            });
        }
        return this.done;
    }

    // What the keyboard toggled in a multi-select box: the one item whose state is not the
    // model's; anything else is put back.
    reconcileMultiple(element) {
        const control = this.control(element);
        const differing = [];
        for (let i = 0; i < element.options.length; i++) {
            if (element.options[i].selected !== control.selected.has(i)) {
                differing.push(i);
            }
        }
        if (differing.length === 1) {
            return this.queue('select', ctlId(element), differing[0]);
        }
        this.done = this.done.then(() => this.sync());
        return this.done;
    }

    // The model's controls into the elements. An element the user is typing in keeps its text
    // when it is what the model holds.
    sync() {
        for (const element of this.root.querySelectorAll('[data-ctl]')) {
            const control = this.control(element);
            if (control === undefined) {
                continue;
            }
            if (element.tagName === 'SELECT') {
                if (control instanceof TreeView) {
                    this.syncTree(element, control);
                } else {
                    this.syncList(element, control);
                }
            } else if (element.tagName === 'INPUT') {
                switch (element.type) {
                    case 'checkbox': {
                        const on = control.getCheck() !== 0;
                        if (element.checked !== on) {
                            element.checked = on;
                        }
                        break;
                    }
                    case 'radio': {
                        const group = this.model.radioGroup(ctlId(element));
                        const on = group !== null && group.getChecked() === group.ids.indexOf(ctlId(element));
                        if (element.checked !== on) {
                            element.checked = on;
                        }
                        break;
                    }
                    case 'range':
                        if (Number(element.value) !== control.pos) {
                            element.value = String(control.pos);
                        }
                        break;
                    default:
                        if (element.value !== control.text) {
                            element.value = control.text;
                        }
                        break;
                }
            }
        }
    }

    syncList(element, control) {
        const rows = control instanceof ComboBox ? control.items.map((text) => ({ text })) : control.items;
        const signature = rows.map((row) => row.text).join('\n');
        if (this.signatures.get(element) !== signature) {
            this.signatures.set(element, signature);
            element.replaceChildren(...rows.map((row) => new Option(row.text, '')));
        }
        if (control.multiple) {
            for (let i = 0; i < element.options.length; i++) {
                const on = control.selected.has(i);
                if (element.options[i].selected !== on) {
                    element.options[i].selected = on;
                }
            }
        } else if (element.selectedIndex !== control.curSel) {
            element.selectedIndex = control.curSel;
        }
        // LB_SETTOPINDEX: the list scrolls to its top item when the handler moved it.
        if (this.tops.get(element) !== control.topIndex) {
            this.tops.set(element, control.topIndex);
            const rowHeight = optionUnder(element, 0, true);
            if (rowHeight > 0) {
                element.scrollTop = control.topIndex * rowHeight;
            }
        }
    }

    syncTree(element, tree) {
        const nodes = [...tree.items()];
        const signature = nodes.map((node) => node.text).join('\n');
        if (this.signatures.get(element) !== signature) {
            this.signatures.set(element, signature);
            element.replaceChildren(...nodes.map((node, index) => {
                const option = new Option('\u00a0\u00a0'.repeat(depth(node)) + node.text, String(index));
                option.dataset.item = String(node.data);
                // A branch is not an item.
                option.className = tree.itemHasChildren(node) ? 'branch' : 'item';
                return option;
            }));
        }
        const selected = nodes.indexOf(tree.selected);
        if (element.selectedIndex !== selected) {
            element.selectedIndex = selected;
        }
    }
}
