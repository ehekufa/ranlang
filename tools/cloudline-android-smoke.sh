#!/usr/bin/env bash
set -euo pipefail
if [[ $# < 1 || $# > 2 ]]; then printf 'Usage: %s <game.apk> [screenshot-directory]\n' "$0" >&2; exit 2; fi
app=dev.ran.neonvault
immersive=$(adb shell settings get secure immersive_mode_confirmations | tr -d '\r')
cleanup() {
    adb shell am force-stop "$app" >/dev/null 2>&1 || true
    adb shell wm size reset >/dev/null 2>&1 || true
    if [[ $immersive == null ]]; then
        adb shell settings delete secure immersive_mode_confirmations >/dev/null 2>&1 || true
    else
        adb shell settings put secure immersive_mode_confirmations "$immersive" >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT
adb install -r "$1"
# Check a tablet-shaped viewport, not just the original 16:9 buffer.
adb shell wm size 600x1000
adb shell input keyevent 82
# A fresh emulator shows the system's first-use fullscreen tutorial on top
# of the game. Acknowledge it before launch, then restore the setting on exit.
adb shell settings put secure immersive_mode_confirmations confirmed
adb logcat -c
adb shell am start -W -n "$app/.VaultActivity"

wait_log() {
    for ((i=0; i<30; ++i)); do
        local log
        log=$(adb logcat -d -s 'raylib:I' 'CloudlineUI:I' 'AndroidRuntime:E')
        if [[ $log == *"$1"* ]]; then printf '%s\n' "$1"; return 0; fi
        if [[ $log == *'FATAL EXCEPTION'* ]]; then break; fi
        sleep 1
    done
    printf '%s\nMissing Android game log: %s\n' "$log" "$1" >&2
    if [[ ${GITHUB_ACTIONS:-} == true ]]; then
        local detail
        detail=$( { adb shell dumpsys window | grep -E 'mCurrentFocus=|mFocusedApp=' || true; printf '%s\n' "$log" | grep -F CLOUDLINE | tail -20; } )
        detail=${detail//%/%25}
        detail=${detail//$'\r'/%0D}
        detail=${detail//$'\n'/%0A}
        printf '::error title=Missing Android game log (%s)::%s\n' "$1" "$detail"
    fi
    return 1
}
wait_log 'CLOUDLINE: ready tracks=2 art=3 viewport=1000x600'
wait_log 'CLOUDLINE: vector HUD'
line=$(adb logcat -d -s 'CloudlineUI:I' | grep -F 'CLOUDLINE: vector HUD' | tail -1)
pattern='sky=([0-9]+),([0-9]+) lantern=([0-9]+),([0-9]+) menu=([0-9]+),([0-9]+) move=([0-9]+),([0-9]+) jump=([0-9]+),([0-9]+)'
[[ $line =~ $pattern ]]
read -r sky_x sky_y lantern_x lantern_y menu_x menu_y move_x move_y jump_x jump_y <<< "${BASH_REMATCH[*]:1}"
if (( sky_x < 40 || lantern_y < 100 || jump_x < 200 )); then
    printf '::error title=Invalid Android game viewport::%s\n' "$line"
    exit 1
fi
sleep 2
press_until() {
    local x=$1 y=$2 event=$3 status=0
    adb shell input touchscreen motionevent DOWN "$x" "$y"
    wait_log "$event" || status=$?
    adb shell input touchscreen motionevent UP "$x" "$y"
    return "$status"
}
tap_until() {
    adb shell input touchscreen tap "$1" "$2"
    wait_log "$3"
}
capture() {
    local name=$1 dir=${2:-}
    [[ -n $dir ]] || return 0
    mkdir -p -- "$dir"
    # The HUD and the GLES surface are composited independently. Wait for both
    # layers; an all-flat background plus a few vector controls is much smaller
    # than the actual backgrounds at the fixed landscape test dimensions.
    for ((n=0; n<8; ++n)); do
        adb exec-out screencap -p > "$dir/$name.png"
        if (( $(wc -c < "$dir/$name.png") > 95000 )); then return 0; fi
        sleep 1
    done
    local detail
    detail=$(adb logcat -d -s 'CloudlineUI:I' 'raylib:I' | grep -Ei 'display:|screen size|render size|EGL|viewport|CLOUDLINE' | tail -20)
    detail=${detail//%/%25}
    detail=${detail//$'\r'/%0D}
    detail=${detail//$'\n'/%0A}
    printf '::error title=Android game surface did not render (%s)::%s\n' "$name" "$detail"
    return 1
}
capture 01-worlds "${2:-}"
tap_until "$sky_x" "$sky_y" 'CLOUDLINE: HUD scene=1 from=0'
capture 02-skybound "${2:-}"
# Jump at the spawn before holding forward: on a fast emulator the held
# movement can run off the starting platform while the log check sleeps.
press_until "$jump_x" "$jump_y" 'CLOUDLINE: jumped scene=1'
press_until "$move_x" "$move_y" 'CLOUDLINE: moved scene=1'
tap_until "$menu_x" "$menu_y" 'CLOUDLINE: HUD scene=0 from=1'
tap_until "$lantern_x" "$lantern_y" 'CLOUDLINE: HUD scene=2 from=0'
capture 03-lantern-run "${2:-}"
press_until "$jump_x" "$jump_y" 'CLOUDLINE: jumped scene=2'
