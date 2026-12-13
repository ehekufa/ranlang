#!/usr/bin/env bash
# Run under Xvfb with a real Raylib 5.5 dev install and xdotool on PATH.
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <installed-singularity>\n' "$0" >&2; exit 2; fi
sdk=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
work=$(mktemp -d)
pid=
cleanup() {
    if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
    rm -rf -- "$work"
}
trap cleanup EXIT
cd "$work"
mkdir 'clean Raylib project'
cd 'clean Raylib project'
export ALSA_CONFIG_PATH=$PWD/alsa.conf LIBGL_ALWAYS_SOFTWARE=1
printf 'pcm.!default { type null }\n' > alsa.conf
cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf demo.ttf
python3 - <<'PY'
import struct, wave, zlib

def chunk(tag, data):
    return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))

with open('tile.png', 'wb') as out:
    out.write(b'\x89PNG\r\n\x1a\n')
    out.write(chunk(b'IHDR', struct.pack('>IIBBBBB', 4, 4, 8, 2, 0, 0, 0)))
    out.write(chunk(b'IDAT', zlib.compress((b'\0' + bytes([0, 255, 0]) * 4) * 4)))
    out.write(chunk(b'IEND', b''))
with wave.open('tone.wav', 'wb') as out:
    out.setparams((1, 2, 44100, 0, 'NONE', 'not compressed'))
    out.writeframes(b'\0\0' * 4410)
PY
cat > main.rn <<'RN'
import "std:raylib";

fn main() {
    if ray_open(0, 96, "bad", 60) || !ray_should_close() || ray_end() { return; }
    if !ray_open(128, 96, "Ran Raylib smoke", 60) { return; }
    defer ray_close();
    let tile = ray_load_texture("tile.png");
    let font = ray_load_font("demo.ttf");
    let sound = ray_load_sound("tone.wav");
    if tile == 0 || font == 0 || sound == 0 || ray_load_texture("missing.png") != 0 { return; }
    if !ray_play_sound(sound) || ray_play_sound(tile) || ray_key_down(-1) { return; }
    if !ray_begin(169090815) || ray_begin(0) || ray_drop(tile) { return; }
    if !ray_rectangle(32, 16, 20, 20, 4278190335) || !ray_texture(tile, 8, 8, 4294967295) { return; }
    if !ray_text("Ran", 8, 48, 14, 4294967295) || !ray_font_text(font, "Raylib", 8, 68, 18, 4294967295) { return; }
    if !ray_capture("frame.raw") || !ray_end() { return; }
    if !ray_drop(tile) || ray_drop(tile) { return; }
    if !ray_begin(169090815) || ray_texture(tile, 8, 8, 4294967295) || !ray_end() { return; }
    let mut frame = 0;
    let mut key = ray_key_pressed();
    while frame < 300 && key != 262 && !ray_should_close() {
        ray_begin(169090815);
        ray_end();
        key = ray_key_pressed();
        frame = frame + 1;
    }
    if key == 262 { print("raylib bridge: ok"); }
}
RN
CC=false "$sdk" check . >/dev/null
if "$sdk" check . --with-raylib > error 2>&1; then exit 1; fi
grep -Fq -- '--with-raylib is supported once, for build or run' error
if "$sdk" build . --with-raylib --target android-arm64 > error 2>&1; then exit 1; fi
grep -Fq -- '--with-raylib supports desktop platforms only' error
"$sdk" build . --with-raylib -o 'ray program' >/dev/null
./'ray program' > log 2>&1 &
pid=$!
if ! window=$(timeout 12s xdotool search --sync --onlyvisible --name '^Ran Raylib smoke$'); then
    cat log >&2
    exit 1
fi
xdotool windowfocus --sync "$window"
xdotool key Right
if ! wait "$pid"; then cat log >&2; exit 1; fi
pid=
grep -Fx 'raylib bridge: ok' log || { cat log >&2; exit 1; }
python3 - <<'PY'
from pathlib import Path
raw = Path('frame.raw').read_bytes()
assert len(raw) == 128 * 96 * 4, len(raw)
def pixel(x, y):
    index = (y * 128 + x) * 4
    return tuple(raw[index:index+4])
assert pixel(0, 0) == (10, 20, 30, 255), pixel(0, 0)
assert pixel(9, 9) == (0, 255, 0, 255), pixel(9, 9)
assert pixel(40, 24) == (255, 0, 0, 255), pixel(40, 24)
for lo, hi in ((48, 63), (68, 90)):
    assert any(min(pixel(x, y)[:3]) >= 190 for y in range(lo, hi) for x in range(8, 80)), (lo, hi)
print('OK: native Raylib window, key event, textures, fonts, audio and frame pixels.')
PY
