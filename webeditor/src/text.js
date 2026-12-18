// The editor's char[] text fields: CP1251, one byte to a character, ended by a NUL.

// CP1251, the editor's ANSI code page, as an encoding table built from the decoder.
const CP1251_ENCODE = (() => {
    const decoder = new TextDecoder('windows-1251');
    const table = new Map();
    for (let byte = 0; byte < 256; byte++) {
        const text = decoder.decode(new Uint8Array([byte]));
        if (text.length === 1 && text.charCodeAt(0) !== 0xfffd && !table.has(text)) {
            table.set(text, byte);
        }
    }
    return table;
})();

// A string as the editor stores it: one byte per character in CP1251, a character the code
// page lacks becoming '?' (the default character of WideCharToMultiByte).
export function encodeCp1251(text) {
    const bytes = new Uint8Array(text.length);
    for (let i = 0; i < text.length; i++) {
        bytes[i] = CP1251_ENCODE.has(text[i]) ? CP1251_ENCODE.get(text[i]) : 0x3f;
    }
    return bytes;
}

// The text of a char[] field up to its NUL.
export function fieldString(field) {
    let length = 0;
    while (length < field.length && field[length] !== 0) {
        length++;
    }
    return new TextDecoder('windows-1251').decode(field.subarray(0, length));
}

// strcpy(field, text): the text and its NUL, and whatever the field held behind that stays.
export function strcpyText(field, text) {
    const bytes = encodeCp1251(text);
    if (bytes.length >= field.length) {
        throw new RangeError('the text is longer than the field');
    }
    field.set(bytes);
    field[bytes.length] = 0;
}

// strcpy(field, text) where the text is what a control shows: the text of a field (bytes.js
// textToString, one character code to a byte) or what the user typed. A character under 0x100
// is that byte, so a name taken out of a field goes back as it was; another is CP1251, or '?'
// where the code page has it not. A text as long as the field is cut where it ends, where the
// editor would write past it.
export function strcpyShown(field, text) {
    const length = Math.min(text.length, field.length - 1);
    for (let i = 0; i < length; i++) {
        const code = text.charCodeAt(i);
        field[i] = code < 0x100 ? code : (CP1251_ENCODE.get(text[i]) !== undefined ? CP1251_ENCODE.get(text[i]) : 0x3f);
    }
    field[length] = 0;
}
