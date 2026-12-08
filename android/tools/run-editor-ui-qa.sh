#!/usr/bin/env bash
set -uo pipefail

# Keep collection inside the emulator action, before it shuts the device down.
gradle -PeditorUiQa=true :editor-ui-qa:connectedDebugAndroidTest --no-daemon --stacktrace
result=$?
mkdir -p ../editor-ui-evidence
adb pull /sdcard/Android/data/com.nairoclip.editor.qa/files/ ../editor-ui-evidence/ || true
adb logcat -d -b crash > ../editor-ui-evidence/crash.log || true
exit "$result"
