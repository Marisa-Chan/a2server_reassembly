// The C runtime's rand() and srand(), as the editor uses them (editor_mapdata.cpp): the variant
// of msvcrt that every 32-bit Windows build links. holdrand is 1 at process start, and the editor
// never seeds it, so a session is deterministic.

let holdrand = 1;

export function srand(seed) {
    holdrand = seed | 0;
}

export function rand() {
    holdrand = (Math.imul(holdrand, 214013) + 2531011) | 0;
    return (holdrand >>> 16) & 0x7fff;
}
