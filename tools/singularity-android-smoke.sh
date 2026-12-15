#!/usr/bin/env bash
# Requires a booted Android device or emulator selected by adb.
set -euo pipefail
if [[ $# != 1 ]]; then
    printf 'Usage: %s <singularity-example.apk>\n' "$0" >&2
    exit 2
fi
adb install -r "$1"
adb shell am force-stop dev.ran.aot
adb shell am start -W -n dev.ran.aot/.MainActivity
work=$(mktemp -d)
remote=/data/local/tmp/singularity-aot-ui.xml
cleanup() { rm -rf -- "$work"; adb shell rm -f "$remote" >/dev/null 2>&1 || :; }
trap cleanup EXIT
for ((attempt=0; attempt<10; ++attempt)); do
    if adb shell uiautomator dump "$remote" >/dev/null && adb pull "$remote" "$work/ui.xml" >/dev/null && python3 - "$work/ui.xml" <<'PY'
import sys
import xml.etree.ElementTree as ET
texts = [node.attrib.get('text', '') for node in ET.parse(sys.argv[1]).iter('node')]
expected = ('Singularity Android AOT', 'step/undo/redo demo', '41', '42', 'Привет, Android!', 'Exit status: 0')
sys.exit(not any(all(line in text.splitlines() for line in expected) for text in texts))
PY
    then
        printf 'OK: Android displayed the native Ran output and exit status.\n'
        exit 0
    fi
    sleep 1
done
if [[ -f $work/ui.xml ]]; then cat -- "$work/ui.xml" >&2; fi
adb logcat -d -t 200 >&2 || :
exit 1
