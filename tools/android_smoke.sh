#!/usr/bin/env bash
# Run only on a fresh CI emulator. A successful process alone is insufficient.
set -euo pipefail
mkdir -p smoke-results
collect_diagnostics() {
  adb logcat -d -t 2000 > smoke-results/logcat.txt 2>&1 || true
  adb logcat -b crash -d > smoke-results/crash.txt 2>&1 || true
  adb exec-out screencap -p > smoke-results/screen.png 2>/dev/null || true
}
trap collect_diagnostics EXIT

adb wait-for-device
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am force-stop ru.district.game
adb logcat -c
timeout 30s adb shell am start -W -n ru.district.game/.MainActivity

for attempt in $(seq 1 60); do
  if ! adb shell pidof ru.district.game >/dev/null 2>&1; then
    echo "Game process exited during startup"
    exit 1
  fi
  adb logcat -b crash -d > smoke-results/crash.txt
  if grep -F -e 'Process: ru.district.game' -e '>>> ru.district.game <<<' -e 'Cmdline: ru.district.game' smoke-results/crash.txt >/dev/null; then
    echo "Game crash detected"
    exit 1
  fi
  if adb logcat -d -s 'District:I' '*:S' | grep -F 'Startup completed' >/dev/null; then
    echo "Startup completed after the renderer warmup"
    exit 0
  fi
  sleep 2
done
echo "Renderer startup marker was not observed within 120 seconds"
exit 1
