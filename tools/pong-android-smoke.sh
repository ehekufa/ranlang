#!/usr/bin/env bash
# Drive the real icon, graphics options and paddle on an Android emulator.
set -euo pipefail
if [[ $# != 2 ]]; then printf 'Usage: %s <pong.apk> <screenshots-directory>\n' "$0" >&2; exit 2; fi
app=dev.ran.pong
mkdir -p -- "$2"
cleanup() {
    local status=$1 folder=$2 detail
    set +e
    if (( status != 0 )); then
        adb exec-out screencap -p > "$folder/failed-device.png" || true
        detail=$(adb logcat -d -s 'RanPong:V' 'AndroidRuntime:E' 'vulkan:W' | tail -35)
        detail="$detail"$'\n'"$(adb shell dumpsys window | grep -E 'mCurrentFocus=|mFocusedApp=' || true)"
        detail=${detail: -2800}
        detail=${detail//%/%25}
        detail=${detail//$'\r'/%0D}
        detail=${detail//$'\n'/%0A}
        printf '::error title=Ran Pong emulator diagnostics::%s\n' "$detail"
    fi
    adb shell am force-stop "$app" >/dev/null 2>&1 || true
    adb shell wm size reset >/dev/null 2>&1 || true
}
trap 'cleanup "$?" "$2"' EXIT
adb install -r "$1"
adb shell wm size 600x1000
adb shell settings put secure immersive_mode_confirmations confirmed
adb shell input keyevent 82
adb logcat -c
adb shell am start -W -n "$app/.MainActivity"

wait_frame() {
    local expected=$1 log line
    for ((i=0; i<35; ++i)); do
        log=$(adb logcat -d -s 'RanPong:V' 'AndroidRuntime:E')
        line=$(printf '%s\n' "$log" | grep -F 'frame scene=' | tail -1 || true)
        if [[ $line =~ $expected && $line =~ viewport=([0-9]+),([0-9]+),([0-9]+),([0-9]+) ]]; then
            read -r x y w h <<< "${BASH_REMATCH[*]:1}"
            printf '%s\n' "$line"
            return 0
        fi
        if [[ $log == *'FATAL EXCEPTION'* ]]; then break; fi
        sleep 1
    done
    printf 'Expected frame %s\n%s\n' "$expected" "$log" >&2
    local detail
    detail=$(printf '%s\n' "$log" | grep -E 'RanPong|Caused by|Exception|FATAL' | tail -15 || true)
    detail="$detail"$'\n'"$(adb shell dumpsys window | grep -E 'mCurrentFocus=|mFocusedApp=' || true)"
    detail=${detail//%/%25}
    detail=${detail//$'\r'/%0D}
    detail=${detail//$'\n'/%0A}
    printf '::error title=Ran Pong frame not observed::Expected %s. %s\n' "$expected" "$detail"
    return 1
}
tap() { adb shell input tap "$((x + $1 * w / 320))" "$((y + $2 * h / 180))"; }
capture() {
    local name=$1 px=$2 py=$3 rgb=$4 result
    for ((i=0; i<5; ++i)); do
        adb exec-out screencap -p > "$scratch" 2>/dev/null || true
        if result=$(/usr/bin/python3 - "$scratch" "$((x + px*w/320))" "$((y + py*h/180))" "$rgb" 2>&1 <<'PY'
from PIL import Image
import sys
path, x, y, rgb = sys.argv[1:]
with Image.open(path) as image:
    actual = image.convert('RGB').getpixel((int(x), int(y)))
expected = bytes.fromhex(rgb)
def linear_to_srgb(byte):
    v = byte / 255
    return round(255 * (12.92 * v if v < 0.0031308 else 1.055 * v**(1/2.4) - 0.055))
srgb = tuple(map(linear_to_srgb, expected))
if min(max(abs(a - b) for a, b in zip(actual, ref)) for ref in (expected, srgb)) > 3:
    sys.exit(f'expected {tuple(expected)} or {srgb}, got {actual} at {(x, y)}')
PY
        ); then mv -- "$scratch" "$gallery/$name.png"; return; fi
        sleep 1
    done
    mv -- "$scratch" "$gallery/failed-$name.png"
    result=${result//$'\n'/ }
    printf '::error title=Ran Pong screenshot mismatch::%s / viewport=%d,%d,%d,%d / %s\n' "$name" "$x" "$y" "$w" "$h" "$result" >&2
    pixel_failures=$((pixel_failures + 1))
}
gallery=$2
scratch=$gallery/.pending.png
pixel_failures=0
wait_frame 'scene=0 renderer=(Vulkan|OpenGL)'
capture 01-menu 283 25 4a4059
tap 293 25
wait_frame 'scene=2 renderer=(Vulkan|OpenGL)'
tap 234 104
wait_frame 'scene=2 renderer=OpenGL fallback=false'
capture 02-opengl-settings 252 98 d0bcff
tap 160 104
wait_frame 'scene=2 renderer=(Vulkan fallback=false|OpenGL fallback=true)'
# The settings option must work on Vulkan-capable emulators. On a driver that
# cannot initialize, verify the visible fallback instead of pretending it ran.
if adb logcat -d -s 'RanPong:I' | grep 'frame scene=2 renderer=' | tail -1 | grep -q 'renderer=Vulkan'; then
    capture 03-vulkan-settings 181 98 d0bcff
    if [[ ${PONG_REQUIRE_VULKAN:-0} == 1 ]]; then
        adb logcat -d -s 'RanPong:I' | grep -F 'Vulkan RGBA frame verified'
    fi
    result="Emulator verified Vulkan-rendered game pixels and OpenGL ES"
else
    capture 03-vulkan-fallback 181 98 d0bcff
    result="Emulator verified OpenGL ES fallback; Vulkan was not available"
    if [[ ${PONG_REQUIRE_VULKAN:-0} == 1 ]]; then
        printf 'Vulkan was required but initialization failed\n' >&2
        exit 1
    fi
fi
tap 24 20
wait_frame 'scene=0 renderer=(Vulkan|OpenGL)'
tap 79 116
wait_frame 'scene=1 renderer=(Vulkan|OpenGL)'
adb shell input swipe "$((x + 40 * w / 320))" "$((y + 42 * h / 180))" \
    "$((x + 40 * w / 320))" "$((y + 140 * h / 180))" 700
adb logcat -d -s 'RanPong:I' | grep -F 'paddle moved'
# Center line is drawn by the graphics backend and remains static during play.
capture 04-game 160 58 4a4059
(( pixel_failures == 0 ))
printf '::notice title=Ran Pong graphics::%s\n' "$result"
printf 'Ran Pong Android: gear, renderer selection, gameplay and rendered pixels verified\n'
