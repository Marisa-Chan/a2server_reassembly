// Little-endian byte access for every binary format of the editor: ALM files, the map snapshot,
// the dumped tables. Pure JS, no DOM: the same code runs in the page and under Node.

export class ByteReader {
    constructor(bytes, pos = 0) {
        this.bytes = bytes;
        this.pos = pos;
        // Set once a read ran past the end of the file, where CFile::Read leaves the target alone.
        this.ended = false;
        this.scratch = new Uint8Array(8);
        this.view = new DataView(this.scratch.buffer);
    }

    // CFile::Read into an existing buffer (count bytes, at targetPos from its start), then
    // advance. The target may be any typed array: the bytes go into its memory as they are.
    readInto(target, count, targetPos = 0) {
        const available = Math.max(0, Math.min(count, this.bytes.length - this.pos));
        if (available > 0) {
            new Uint8Array(target.buffer, target.byteOffset + targetPos, available)
                .set(this.bytes.subarray(this.pos, this.pos + available));
        }
        if (available < count) {
            this.ended = true;
        }
        this.pos += count;
        return available;
    }

    // count bytes in a fresh, zero-filled buffer.
    buffer(count) {
        const out = new Uint8Array(count);
        this.readInto(out, count);
        return out;
    }

    // A scalar of `size` bytes. previous is the value the target field holds now: a read that
    // ends early leaves the unread high bytes of the field alone, as CFile::Read does.
    scalar(size, getter, previous) {
        this.scratch.fill(0);
        if (previous !== undefined && size === 4 && getter === 'getFloat32') {
            this.view.setFloat32(0, previous, true);
        }
        const available = this.readInto(this.scratch, size);
        if (available < size && previous !== undefined && getter !== 'getFloat32') {
            for (let i = available; i < size; i++) {
                this.scratch[i] = (previous >>> (i * 8)) & 0xff;
            }
        }
        return this.view[getter](0, true);
    }

    u8(previous) {
        return this.scalar(1, 'getUint8', previous);
    }

    i8(previous) {
        return this.scalar(1, 'getInt8', previous);
    }

    u16(previous) {
        return this.scalar(2, 'getUint16', previous);
    }

    i16(previous) {
        return this.scalar(2, 'getInt16', previous);
    }

    u32(previous) {
        return this.scalar(4, 'getUint32', previous);
    }

    i32(previous) {
        return this.scalar(4, 'getInt32', previous);
    }

    f32(previous) {
        return this.scalar(4, 'getFloat32', previous);
    }

    // CFile::Seek with CFile::current.
    seek(delta) {
        this.pos += delta;
        if (this.pos < 0) {
            this.pos = 0;
        }
        if (this.pos > this.bytes.length) {
            this.ended = true;
        }
    }
}

export class ByteWriter {
    constructor(capacity = 65536) {
        this.buffer = new ArrayBuffer(capacity);
        this.view = new DataView(this.buffer);
        this.length = 0;
    }

    reserve(extra) {
        if (this.length + extra <= this.buffer.byteLength) {
            return;
        }
        let capacity = this.buffer.byteLength * 2;
        while (capacity < this.length + extra) {
            capacity *= 2;
        }
        const bigger = new ArrayBuffer(capacity);
        new Uint8Array(bigger).set(new Uint8Array(this.buffer, 0, this.length));
        this.buffer = bigger;
        this.view = new DataView(bigger);
    }

    u8(value) {
        this.reserve(1);
        this.view.setUint8(this.length, value & 0xff);
        this.length += 1;
    }

    u16(value) {
        this.reserve(2);
        this.view.setUint16(this.length, value & 0xffff, true);
        this.length += 2;
    }

    i16(value) {
        this.reserve(2);
        this.view.setInt16(this.length, value, true);
        this.length += 2;
    }

    u32(value) {
        this.reserve(4);
        this.view.setUint32(this.length, value >>> 0, true);
        this.length += 4;
    }

    i32(value) {
        this.reserve(4);
        this.view.setInt32(this.length, value | 0, true);
        this.length += 4;
    }

    f32(value) {
        this.reserve(4);
        this.view.setFloat32(this.length, value, true);
        this.length += 4;
    }

    bytes(source) {
        this.reserve(source.length);
        new Uint8Array(this.buffer, this.length, source.length).set(source);
        this.length += source.length;
    }

    toUint8Array() {
        return new Uint8Array(this.buffer, 0, this.length);
    }
}

// strnlen: the length of a fixed char[] field up to its first NUL.
export function textLength(text) {
    let length = 0;
    while (length < text.length && text[length] !== 0) {
        length += 1;
    }
    return length;
}

// The text of a fixed char[] field, one character per byte. The editor's strings are single-byte
// (CP1251); a caller that needs a real decoding does it itself.
export function textToString(text) {
    let out = '';
    const length = textLength(text);
    for (let i = 0; i < length; i++) {
        out += String.fromCharCode(text[i]);
    }
    return out;
}

// strcpy into a fixed char[] field. Whatever followed the old text stays, as in the editor.
export function copyText(target, source) {
    const length = Math.min(textLength(source), target.length - 1);
    for (let i = 0; i < length; i++) {
        target[i] = source[i];
    }
    target[length] = 0;
    return target;
}

// A fixed char[] field from a string, one byte per character code.
export function textFrom(string, capacity) {
    const out = new Uint8Array(capacity);
    const length = Math.min(string.length, capacity - 1);
    for (let i = 0; i < length; i++) {
        out[i] = string.charCodeAt(i) & 0xff;
    }
    return out;
}

// C integer division: truncation toward zero.
export function idiv(a, b) {
    return Math.trunc(a / b);
}
