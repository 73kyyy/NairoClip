#!/usr/bin/env bash
set -uo pipefail

if [[ "${EDITOR_QA_REFERENCE_VIEWPORT:-0}" == 1 ]]; then
    adb shell wm size 1236x2745 || exit 1
    adb shell wm density 480 || exit 1
    trap 'adb shell wm size reset; adb shell wm density reset' EXIT
fi

# Keep collection inside the emulator action, before it shuts the device down.
gradle -PeditorUiQa=true :editor-ui-qa:connectedDebugAndroidTest --no-daemon --stacktrace
result=$?
mkdir -p ../editor-ui-evidence
adb pull /sdcard/Android/data/com.nairoclip.editor.qa/files/ ../editor-ui-evidence/ || true
adb logcat -d -b crash > ../editor-ui-evidence/crash.log || true
exit "$result"
