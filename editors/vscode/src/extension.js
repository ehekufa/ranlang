'use strict';

const vscode = require('vscode');
const path = require('node:path');
const fs = require('node:fs');
const { spawn } = require('node:child_process');
const { readMessages, writeMessage } = require('./lsp-wire');
const { completionPrefix, savedByteOffset } = require('./completion');

let stopServer = () => {};

function activate(context) {
    const diagnostics = vscode.languages.createDiagnosticCollection('ran');
    const output = vscode.window.createOutputChannel('Ran Language Server');
    let session;
    let nextRequest = 3;
    const isRan = document => document.languageId === 'ran' && document.uri.scheme === 'file';
    const configuration = () => vscode.workspace.getConfiguration('ran');

    function send(method, params) {
        if (session?.ready && session.child.stdin.writable) {
            writeMessage(session.child.stdin, { method, params });
        }
    }

    function open(document) {
        if (!isRan(document) || document.isDirty || !session?.ready) return;
        const uri = document.uri.toString();
        if (session.opened.has(uri)) return;
        session.opened.add(uri);
        send('textDocument/didOpen', { textDocument: { uri, languageId: 'ran',
            version: document.version, text: document.getText() } });
    }

    function request(method, document, position, token, extra = {}) {
        const current = session;
        if (!current?.ready || !current.child.stdin.writable || (document.isDirty && method !== 'textDocument/completion') || token.isCancellationRequested) {
            return Promise.resolve(null);
        }
        const id = nextRequest++;
        const params = { textDocument: { uri: document.uri.toString() },
            position: { line: position.line, character: position.character }, ...extra };
        return new Promise(resolve => {
            const listener = token.onCancellationRequested(() => {
                current.pending.get(id)?.(null);
                if (session === current) send('$/cancelRequest', { id });
            });
            current.pending.set(id, result => { listener.dispose(); current.pending.delete(id); resolve(result); });
            writeMessage(current.child.stdin, { id, method, params });
        });
    }

    function finishRequests(current) {
        for (const finish of current.pending.values()) finish(null);
    }

    stopServer = () => {
        const current = session;
        session = undefined;
        diagnostics.clear();
        if (current) finishRequests(current);
        if (!current || current.child.exitCode !== null || current.child.killed) return;
        if (current.ready && current.child.stdin.writable) {
            writeMessage(current.child.stdin, { id: 2, method: 'shutdown' });
            const timer = setTimeout(() => current.child.kill(), 1500);
            timer.unref();
            current.child.once('exit', () => clearTimeout(timer));
        } else current.child.kill();
    };

    function start() {
        if (session || !vscode.workspace.isTrusted || !configuration().get('diagnostics', true)) return;
        if (!vscode.workspace.textDocuments.some(isRan)) return;
        const child = spawn(process.execPath, [path.join(context.extensionPath, 'src', 'server.js')], {
            env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' }, windowsHide: true,
            stdio: ['pipe', 'pipe', 'pipe'],
        });
        const current = { child, ready: false, opened: new Set(), pending: new Map() };
        session = current;
        const log = error => output.appendLine(String(error));
        child.on('error', log);
        child.stdin.on('error', log);
        child.stderr.on('data', data => output.append(data.toString()));
        child.on('close', code => {
            finishRequests(current);
            if (session === current) {
                session = undefined;
                diagnostics.clear();
                output.appendLine(`Ran Language Server stopped (${code}).`);
            }
        });
        readMessages(child.stdout, message => {
            if (message.id === 2) {
                writeMessage(child.stdin, { method: 'exit' });
                child.stdin.end();
                return;
            }
            if (session !== current) return;
            if (message.id === 1 && message.result) {
                current.ready = true;
                send('initialized', {});
                for (const document of vscode.workspace.textDocuments) open(document);
            } else if (message.method === 'textDocument/publishDiagnostics') {
                const uri = vscode.Uri.parse(message.params.uri);
                const document = vscode.workspace.textDocuments.find(doc => doc.uri.fsPath === uri.fsPath);
                if (document?.isDirty) return;
                const items = message.params.diagnostics.map(item => {
                    const { start, end } = item.range;
                    const range = new vscode.Range(start.line, start.character, end.line, end.character);
                    const diagnostic = new vscode.Diagnostic(range, item.message, vscode.DiagnosticSeverity.Error);
                    diagnostic.source = item.source;
                    diagnostic.code = item.code;
                    return diagnostic;
                });
                diagnostics.set(document?.uri || uri, items);
            } else if (message.method === 'window/logMessage') log(message.params.message);
            else if (message.id !== undefined) current.pending.get(message.id)?.(message.result ?? null);
        }, error => { log(error); stopServer(); });

        writeMessage(child.stdin, { id: 1, method: 'initialize', params: {
            processId: process.pid,
            capabilities: { general: { positionEncodings: ['utf-16'] } },
            workspaceFolders: (vscode.workspace.workspaceFolders || []).map(folder => ({
                uri: folder.uri.toString(), name: folder.name,
            })),
            initializationOptions: { singularityPath: configuration().get('singularityPath', 'singularity') },
        } });
    }

    const restart = () => { stopServer(); start(); };
    const selector = { language: 'ran', scheme: 'file' };
    context.subscriptions.push(
        vscode.languages.registerCompletionItemProvider(selector, {
            async provideCompletionItems(document, position, token) {
                if (!session?.ready) return undefined;
                const prefix = completionPrefix(document.lineAt(position.line).text, position.character);
                if (prefix === null) return undefined;
                const ranCompletion = { prefix };
                if (document.isDirty) {
                    ranCompletion.savedByteOffset = -1;
                    try {
                        if (fs.statSync(document.uri.fsPath).size <= 262144) {
                            const saved = fs.readFileSync(document.uri.fsPath, 'utf8');
                            ranCompletion.savedByteOffset = savedByteOffset(saved, document.getText(), document.offsetAt(position));
                        }
                    } catch (_) { /* A new unsaved file can still get keyword suggestions. */ }
                }
                const result = await request('textDocument/completion', document, position, token, { ranCompletion });
                if (!result) return undefined;
                const range = new vscode.Range(position.line, position.character - prefix.length,
                    position.line, position.character);
                const items = result.items.map(candidate => {
                    const kind = candidate.kind === 3 ? vscode.CompletionItemKind.Function
                        : candidate.kind === 6 ? vscode.CompletionItemKind.Variable : vscode.CompletionItemKind.Keyword;
                    const item = new vscode.CompletionItem(candidate.label, kind);
                    item.detail = candidate.detail;
                    item.sortText = candidate.sortText;
                    item.range = range;
                    return item;
                });
                return new vscode.CompletionList(items, result.isIncomplete);
            },
        }),
        vscode.languages.registerDefinitionProvider(selector, {
            async provideDefinition(document, position, token) {
                const location = await request('textDocument/definition', document, position, token);
                if (!location) return undefined;
                const { start, end } = location.range;
                return new vscode.Location(vscode.Uri.parse(location.uri),
                    new vscode.Range(start.line, start.character, end.line, end.character));
            },
        }),
        vscode.languages.registerHoverProvider(selector, {
            async provideHover(document, position, token) {
                const hover = await request('textDocument/hover', document, position, token);
                if (!hover) return undefined;
                const contents = new vscode.MarkdownString();
                contents.appendCodeblock(hover.contents.value, 'ran');
                return new vscode.Hover(contents);
            },
        }));
    context.subscriptions.push(diagnostics, output,
        vscode.workspace.onDidOpenTextDocument(document => { if (isRan(document)) { start(); open(document); } }),
        vscode.workspace.onDidSaveTextDocument(document => {
            if (!isRan(document)) return;
            start();
            if (session?.opened.has(document.uri.toString())) {
                send('textDocument/didSave', { textDocument: { uri: document.uri.toString() } });
            } else open(document);
        }),
        vscode.workspace.onDidChangeTextDocument(({ document }) => {
            if (isRan(document) && document.isDirty) diagnostics.delete(document.uri);
        }),
        vscode.workspace.onDidCloseTextDocument(document => {
            const uri = document.uri.toString();
            if (session?.opened.delete(uri)) send('textDocument/didClose', { textDocument: { uri } });
        }),
        vscode.workspace.onDidChangeConfiguration(event => { if (event.affectsConfiguration('ran')) restart(); }),
        vscode.workspace.onDidChangeWorkspaceFolders(restart),
        vscode.workspace.onDidGrantWorkspaceTrust(start));
    start();
}

function deactivate() { stopServer(); }

module.exports = { activate, deactivate };
