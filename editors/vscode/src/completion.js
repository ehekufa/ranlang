'use strict';

function completionPrefix(line, character) {
    const before = line.slice(0, character);
    let string = false;
    for (let i = 0; i < before.length; ++i) {
        const c = before[i];
        if (string && c === '\\') ++i;
        else if (c === '"') string = !string;
        else if (!string && c === '/' && before[i + 1] === '/') return null;
    }
    if (string) return null;
    const prefix = /[\p{L}\p{N}\p{M}_]*$/u.exec(before)[0];
    const lead = before.slice(0, before.length - prefix.length);
    return /(?:\.|::)\s*$/.test(lead) ? null : prefix;
}

// The server type-checks the saved source. Translate the live cursor across
// an unsaved replacement/insertion without writing that text to disk.
function savedByteOffset(saved, live, cursor) {
    let head = 0;
    while (head < saved.length && head < live.length && saved[head] === live[head]) ++head;
    let savedTail = saved.length;
    let liveTail = live.length;
    while (savedTail > head && liveTail > head && saved[savedTail - 1] === live[liveTail - 1]) {
        --savedTail;
        --liveTail;
    }
    const anchor = cursor <= head ? cursor : cursor >= liveTail ? savedTail + cursor - liveTail : head;
    return Buffer.byteLength(saved.slice(0, anchor));
}

module.exports = { completionPrefix, savedByteOffset };
