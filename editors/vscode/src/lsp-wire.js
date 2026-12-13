'use strict';

// LSP over stdio uses byte counts, not JavaScript string lengths.
function writeMessage(stream, message) {
    const body = Buffer.from(JSON.stringify({ jsonrpc: '2.0', ...message }), 'utf8');
    stream.write(`Content-Length: ${body.length}\r\n\r\n`);
    stream.write(body);
}

function readMessages(stream, onMessage, onError) {
    let pending = Buffer.alloc(0);
    let length = null;
    let failed = false;
    stream.on('data', chunk => {
        if (failed) return;
        pending = Buffer.concat([pending, chunk]);
        try {
            for (;;) {
                if (length === null) {
                    const end = pending.indexOf('\r\n\r\n');
                    if (end < 0 && pending.length <= 8192) return;
                    if (end < 0 || end > 8192) throw new Error('Invalid LSP header');
                    const header = pending.subarray(0, end).toString('ascii');
                    const match = /^Content-Length: *(\d+) *$/im.exec(header);
                    length = match && Number(match[1]);
                    if (!length || length > 8 * 1024 * 1024) throw new Error('Invalid LSP message length');
                    pending = pending.subarray(end + 4);
                }
                if (pending.length < length) return;
                const message = JSON.parse(pending.subarray(0, length).toString('utf8'));
                pending = pending.subarray(length);
                length = null;
                onMessage(message);
            }
        } catch (error) {
            failed = true;
            onError(error);
        }
    });
}

module.exports = { readMessages, writeMessage };
