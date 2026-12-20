// The elements that stand for the Win32 controls of the editor's bars and dialogs (see
// bindings.js for how a model is bound to them). An element made here carries data-ctl, the
// id of the control it is, and an id of its own for its label. DOM only.
let nextId = 0;

// attributes are set as they are given; data-number marks an edit that takes digits only.
export function ctl(element, id, attributes = {}) {
    element.dataset.ctl = String(id);
    element.id = 'ctl-' + id.toString(16) + '-' + nextId++;
    for (const [name, value] of Object.entries(attributes)) {
        element.setAttribute(name, value);
    }
    return element;
}

// An edit control. attributes.name, when given, is its accessible name.
export function edit(id, attributes = {}) {
    return ctl(document.createElement('input'), id, { type: 'text', autocomplete: 'off', spellcheck: 'false', ...attributes });
}

// An edit with ES_NUMBER.
export function numberEdit(id, attributes = {}) {
    return edit(id, { 'data-number': '', inputmode: 'numeric', ...attributes });
}

// A read-only edit (ES_READONLY).
export function readonlyEdit(id, attributes = {}) {
    return edit(id, { readonly: '', ...attributes });
}

// A list box of size rows.
export function list(id, size, attributes = {}) {
    return ctl(document.createElement('select'), id, { size: String(size), ...attributes });
}

// A tree view, its items in one list (bindings.js).
export function tree(id, size) {
    return list(id, size, { 'data-tree': '' });
}

// A client-side substring filter bound to a list or tree control (bindings.js).
export function filterInput(targetId, placeholder = 'Filter') {
    const input = document.createElement('input');
    input.type = 'search';
    input.className = 'list-filter';
    input.dataset.filterFor = String(targetId);
    input.placeholder = placeholder;
    input.setAttribute('aria-label', placeholder);
    input.autocomplete = 'off';
    input.spellcheck = false;
    return input;
}

// A drop-down list.
export function combo(id) {
    return ctl(document.createElement('select'), id);
}

// A CBS_SIMPLE combo box (controls.js ComboBox, editable): an edit over its list, both
// standing for the one control — the element typed into is the edit, the one an item is picked
// from is the list (bindings.js finds both by data-ctl).
export function simpleCombo(id, rows) {
    const box = document.createElement('div');
    box.className = 'simple-combo';
    box.append(
        ctl(document.createElement('input'), id, { type: 'text', autocomplete: 'off', spellcheck: 'false' }),
        ctl(document.createElement('select'), id, { size: String(rows) }));
    return box;
}

export function button(id, text) {
    const element = ctl(document.createElement('button'), id, { type: 'button' });
    element.textContent = text;
    return element;
}

// A check box with its text.
export function check(id, text) {
    const label = document.createElement('label');
    label.className = 'check';
    label.append(ctl(document.createElement('input'), id, { type: 'checkbox' }), document.createTextNode(text));
    return label;
}

// A radio button of a group with its text; name is the group's.
export function radio(id, name, text) {
    const label = document.createElement('label');
    label.className = 'check';
    const box = ctl(document.createElement('input'), id, { type: 'radio', name });
    box.value = String(id);
    label.append(box, document.createTextNode(text));
    return label;
}

// A label with a text of its own, for a control that has none.
export function named(element, text) {
    element.setAttribute('aria-label', text);
    return element;
}

// A row with a label in front of one or more controls; the label is for the first.
export function field(labelText, ...controls) {
    const row = document.createElement('div');
    row.className = 'field';
    const label = document.createElement('label');
    label.textContent = labelText;
    if (controls[0].id !== undefined && controls[0].id !== '') {
        label.htmlFor = controls[0].id;
    }
    row.append(label, ...controls);
    return row;
}

// A row of controls without labels.
export function row(...children) {
    const element = document.createElement('div');
    element.className = 'row';
    element.append(...children);
    return element;
}

// A group box (BS_GROUPBOX) with its legend.
export function group(legendText, ...children) {
    const element = document.createElement('fieldset');
    const legend = document.createElement('legend');
    legend.textContent = legendText;
    element.append(legend, ...children);
    return element;
}

// A text of its own: a caption, or a static label above a list.
export function caption(text) {
    const element = document.createElement('p');
    element.className = 'caption';
    element.textContent = text;
    return element;
}

// A plain static text.
export function text(value) {
    const element = document.createElement('p');
    element.textContent = value;
    return element;
}

// Columns of the given class (style.css): each child is a column.
export function columns(className, ...children) {
    const element = document.createElement('div');
    element.className = 'columns ' + className;
    element.append(...children);
    return element;
}

export function column(...children) {
    const element = document.createElement('div');
    element.className = 'column';
    element.append(...children);
    return element;
}

// The buttons at the end of a dialog.
export function menu(...buttons) {
    const element = document.createElement('menu');
    element.append(...buttons);
    return element;
}

// The OK button: the form's submit, so Enter is OK, the dialog's default button.
export function okButton(label = 'OK') {
    const element = document.createElement('button');
    element.type = 'submit';
    element.value = 'ok';
    element.textContent = label;
    return element;
}

// The Cancel button.
export function cancelButton() {
    const element = document.createElement('button');
    element.type = 'button';
    element.value = 'cancel';
    element.textContent = 'Cancel';
    return element;
}
