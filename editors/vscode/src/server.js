'use strict';

const { execFile } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const { fileURLToPath, pathToFileURL } = require('node:url');
const { readMessages, writeMessage } = require('./lsp-wire');
const { completionPrefix } = require('./completion');

const delay = 150;
const documents = new Map();  // open URI -> entry path (or null for a loose module)
const projects = new Map();   // entry path -> timer, in-flight check and diagnostic
const reported = new Set();
const requests = new Map();
let roots = [];
let compiler = 'singularity';
let stopping = false;

function filePath(uri) {
    try { return fileURLToPath(uri); } catch (_) { return null; }
}

function isFile(filename) {
    try { return fs.statSync(filename).isFile(); } catch (_) { return false; }
}

function readSource(filename) {
    // The compiler caps total input at 256 KiB. Avoid reading an oversized
    // document just to locate its entry or to convert a diagnostic column.
    if (fs.statSync(filename).size > 262144) return '';
    return fs.readFileSync(filename, 'utf8');
}

function hasMain(filename) {
    try {
        const tokens = /\/\/[^\r\n]*|"(?:\\.|[^"\\])*"|(\bfn\s+main\s*\()/g;
        for (const token of readSource(filename).matchAll(tokens)) {
            if (token[1]) return true;
        }
    } catch (_) { /* Compiler checks may race with file removal. */ }
    return false;
}

function contains(root, filename) {
    const relative = path.relative(root, filename);
    return relative !== '..' && !relative.startsWith(`..${path.sep}`) && !path.isAbsolute(relative);
}

function entryFor(uri) {
    const filename = filePath(uri);
    if (!filename || !/\.(rn|rh|rnc)$/i.test(filename)) return null;
    const standalone = /\.rn$/i.test(filename) && isFile(filename);
    if (standalone && hasMain(filename)) return filename;
    const parent = path.dirname(filename);
    const boundary = roots.find(root => contains(root, filename)) || parent;
    let directory = parent;
    for (;;) {
        const candidate = path.join(directory, 'main.rn');
        if (isFile(candidate)) return candidate;
        if (directory === boundary || directory === path.dirname(directory)) break;
        directory = path.dirname(directory);
    }
    return standalone ? filename : null;
}

function notify(method, params) { writeMessage(process.stdout, { method, params }); }

function warn(message) {
    if (reported.has(message)) return;
    if (reported.size >= 30) reported.clear();
    reported.add(message);
    notify('window/logMessage', { type: 2, message });
}

function parseDiagnostic(stderr, entry) {
    for (const row of stderr.split(/\r?\n/)) {
        const match = /^(.+):([1-9]\d*):([1-9]\d*): error: (.+) \(Ran (\d+)\)$/.exec(row);
        if (!match) continue;
        const [, origin, rowText, columnText, message, code] = match;
        let filename = path.resolve(path.dirname(entry), origin);
        // Normalize equivalent paths so an imported file and an open document
        // agree even when the compiler reported `./` segments.
        if (process.platform === 'win32') filename = path.normalize(filename);
        const uri = pathToFileURL(filename).href;
        const line = Number(rowText) - 1;
        const byteColumn = Number(columnText) - 1;
        if (!Number.isSafeInteger(line) || !Number.isSafeInteger(byteColumn)) continue;
        let character = byteColumn;
        let width = 0;
        try {
            const source = readSource(filename).split(/\r?\n/)[line] || '';
            const bytes = Buffer.from(source, 'utf8');
            const prefix = bytes.subarray(0, byteColumn).toString('utf8');
            character = prefix.length;
            width = [...source.slice(character)][0]?.length || 0;
        } catch (_) { /* A source may have disappeared since the check. */ }
        return { uri, diagnostic: { source: 'Ran', code: Number(code), severity: 1, message,
            range: { start: { line, character }, end: { line, character: character + width } } } };
    }
    return null;
}

function publish(uri) {
    if (!uri) return;
    const diagnostics = new Map();
    for (const state of projects.values()) {
        if (state.result?.uri === uri) {
            const diagnostic = state.result.diagnostic;
            diagnostics.set(JSON.stringify(diagnostic), diagnostic);
        }
    }
    notify('textDocument/publishDiagnostics', { uri, diagnostics: [...diagnostics.values()] });
}

function cancel(state) {
    clearTimeout(state.timer);
    state.controller?.abort();
    state.controller = null;
}

function invoke(entry, args, signal, onResult) {
    // Singularity is a Bash launcher. POSIX hosts can use its shebang directly.
    const windows = process.platform === 'win32';
    const executable = windows ? 'bash' : compiler;
    const argv = windows ? [compiler.replace(/\\/g, '/'), ...args] : args;
    execFile(executable, argv, {
        cwd: path.dirname(entry), windowsHide: true, timeout: 12000,
        maxBuffer: 1024 * 1024, signal, env: { ...process.env, CC: 'false' },
    }, onResult);
}

function byteOffset(source, position) {
    const lines = source.split('\n');
    const { line, character } = position;
    if (!Number.isInteger(line) || !Number.isInteger(character) || line < 0 || character < 0 || line >= lines.length) return -1;
    const text = lines[line].replace(/\r$/, '');
    if (character > text.length) return -1;
    let offset = 0;
    for (let i = 0; i < line; ++i) offset += Buffer.byteLength(lines[i]) + 1;
    return offset + Buffer.byteLength(text.slice(0, character));
}

function lspPosition(source, offset) {
    const bytes = Buffer.from(source);
    if (offset > bytes.length) throw new Error('Ran symbol offset is outside its source file');
    const lines = bytes.subarray(0, offset).toString('utf8').split('\n');
    return { line: lines.length - 1, character: lines.at(-1).length };
}

const keywords = ['import', 'fn', 'struct', 'enum', 'let', 'mut', 'if', 'else', 'while', 'for', 'in',
    'return', 'break', 'continue', 'match', 'defer', 'spawn', 'unsafe', 'throws', 'raise', 'try', 'true', 'false'];
const builtins = ['print', 'buffer', 'buffer_len', 'buffer_fill', 'array_len', 'alloc_array', 'free'];

function completionItems(stdout, prefix) {
    const items = new Map();
    function add(label, kind, detail, priority) {
        if (!label.toLowerCase().startsWith(prefix.toLowerCase())) return;
        const key = `${kind}:${label}`;
        if (!items.has(key)) items.set(key, { label, kind, detail, sortText: `${priority}:${label}` });
    }
    for (const row of stdout.split(/\r?\n/)) {
        const [kind, label, detail] = row.split('\t');
        if (!label || (kind !== 'v' && kind !== 'f')) continue;
        add(label, kind === 'v' ? 6 : 3, detail, '0');
    }
    for (const label of builtins) add(label, 3, 'Ran builtin', '1');
    for (const label of keywords) add(label, 14, 'Ran keyword', '2');
    return { isIncomplete: false, items: [...items.values()] };
}

function queryCompletion(id, params) {
    const reply = result => writeMessage(process.stdout, { id, result });
    const filename = filePath(params?.textDocument?.uri);
    if (!filename || !params.position) { reply(null); return; }
    const entry = entryFor(params.textDocument.uri);
    let source = '';
    try { source = readSource(filename); } catch (_) { /* No saved document yet. */ }
    const live = params.ranCompletion;
    const prefix = typeof live?.prefix === 'string' ? live.prefix
        : completionPrefix(source.split(/\r?\n/)[params.position.line] || '', params.position.character);
    if (prefix === null) { reply(null); return; }
    const offset = Number.isInteger(live?.savedByteOffset)
        ? live.savedByteOffset : byteOffset(source, params.position);
    if (!entry || offset < 0 || offset > Buffer.byteLength(source)) { reply(completionItems('', prefix)); return; }
    const controller = new AbortController();
    requests.set(id, controller);
    invoke(entry, ['complete', entry, '--at', filename, String(offset)], controller.signal, (error, stdout) => {
        if (requests.get(id) !== controller || stopping) return;
        requests.delete(id);
        reply(completionItems(error ? '' : stdout, prefix));
    });
}

function querySymbol(id, method, params) {
    const reply = result => writeMessage(process.stdout, { id, result });
    const filename = filePath(params?.textDocument?.uri);
    const entry = filename && entryFor(params.textDocument.uri);
    if (!entry || !params.position) { reply(null); return; }
    let offset;
    try { offset = byteOffset(readSource(filename), params.position); }
    catch (_) { reply(null); return; }
    if (offset < 0) { reply(null); return; }
    const controller = new AbortController();
    requests.set(id, controller);
    invoke(entry, ['symbol', entry, '--at', filename, String(offset)], controller.signal, (error, stdout) => {
        if (requests.get(id) !== controller || stopping) return;
        requests.delete(id);
        if (error || !stdout) { reply(null); return; }
        const [target, start, end, description] = stdout.split('\0');
        if (!target || !/^\d+$/.test(start) || !/^\d+$/.test(end) || !description) { reply(null); return; }
        if (method === 'textDocument/hover') {
            reply({ contents: { kind: 'plaintext', value: description.trim() } });
            return;
        }
        try {
            const destination = path.resolve(path.dirname(entry), target);
            const source = readSource(destination);
            const range = { start: lspPosition(source, Number(start)), end: lspPosition(source, Number(end)) };
            reply({ uri: pathToFileURL(destination).href, range });
        } catch (_) { reply(null); }
    });
}

function check(entry, state) {
    const controller = new AbortController();
    state.controller = controller;
    invoke(entry, ['check', entry], controller.signal, (error, _stdout, stderr) => {
        if (stopping || state.controller !== controller) return;
        state.controller = null;
        const previous = state.result?.uri;
        state.result = error ? parseDiagnostic(stderr, entry) : null;
        if (!state.result && error) {
            if (error.code === 'ENOENT') warn(`Cannot launch Singularity (${compiler}). Install Singularity and set ran.singularityPath if needed.`);
            else warn(`Singularity check: ${stderr.trim().slice(0, 1000) || error.message}`);
        }
        publish(previous);
        if (state.result?.uri !== previous) publish(state.result?.uri);
        // A successful first check still explicitly clears the entry's diagnostics.
        if (!previous && !state.result) publish(pathToFileURL(entry).href);
    });
}

function schedule(entry) {
    if (!entry) return;
    let state = projects.get(entry);
    if (!state) { state = {}; projects.set(entry, state); }
    cancel(state);
    state.timer = setTimeout(() => check(entry, state), delay);
}

function close(uri) {
    const entry = documents.get(uri);
    documents.delete(uri);
    if (entry && ![...documents.values()].includes(entry)) {
        const state = projects.get(entry);
        projects.delete(entry);
        if (state) { cancel(state); publish(state.result?.uri); }
    }
}

function stop() {
    stopping = true;
    for (const state of projects.values()) cancel(state);
    for (const controller of requests.values()) controller.abort();
    requests.clear();
}

function receive(message) {
    const { id, method, params } = message;
    if (method === 'initialize') {
        const folders = params?.workspaceFolders || (params?.rootUri ? [{ uri: params.rootUri }] : []);
        roots = folders.map(folder => filePath(folder.uri)).filter(Boolean).sort((a, b) => b.length - a.length);
        if (typeof params?.initializationOptions?.singularityPath === 'string') {
            compiler = params.initializationOptions.singularityPath || compiler;
        }
        writeMessage(process.stdout, { id, result: {
            capabilities: { positionEncoding: 'utf-16', definitionProvider: true, hoverProvider: true, completionProvider: { resolveProvider: false },
                textDocumentSync: { openClose: true, change: 0, save: true } },
            serverInfo: { name: 'Ran Language Server' },
        } });
    } else if (method === 'shutdown') {
        stop();
        writeMessage(process.stdout, { id, result: null });
    } else if (method === 'exit') {
        const code = stopping ? 0 : 1;
        stop();
        process.exit(code);
    } else if (!stopping && id !== undefined && (method === 'textDocument/definition' || method === 'textDocument/hover')) {
        querySymbol(id, method, params);
    } else if (!stopping && id !== undefined && method === 'textDocument/completion') {
        queryCompletion(id, params);
    } else if (method === '$/cancelRequest') {
        const cancelled = requests.get(params?.id);
        if (cancelled) {
            requests.delete(params.id);
            cancelled.abort();
            writeMessage(process.stdout, { id: params.id, error: { code: -32800, message: 'Request cancelled' } });
        }
    } else if (!stopping && (method === 'textDocument/didOpen' || method === 'textDocument/didSave')) {
        const uri = params.textDocument.uri;
        const entry = entryFor(uri);
        if (documents.get(uri) !== entry) close(uri);
        documents.set(uri, entry);
        schedule(entry);
    } else if (method === 'textDocument/didClose') {
        close(params.textDocument.uri);
    } else if (id !== undefined) {
        writeMessage(process.stdout, { id, error: { code: -32601, message: 'Method not found' } });
    }
}

readMessages(process.stdin, receive, error => {
    console.error(error.message);
    stop();
    process.exit(1);
});
process.stdin.on('end', stop);
