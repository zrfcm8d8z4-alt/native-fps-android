#!/usr/bin/env bash
# Exercise the smoke detector without requiring an Android device.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/bin"
cat > "$tmp/bin/adb" <<'MOCK'
#!/usr/bin/env bash
case "$*" in
  "shell pidof ru.district.game")
    [[ "${SMOKE_SCENARIO:-}" != dead ]] && echo 1234
    ;;
  "logcat -b crash -d")
    [[ "${SMOKE_SCENARIO:-}" != crash ]] || echo "Process: ru.district.game"
    ;;
  "logcat -d -s "*)
    [[ "${SMOKE_SCENARIO:-}" != ready ]] || echo "District: Startup completed in 100 ms"
    ;;
  *) exit 0 ;;
esac
MOCK
printf '#!/usr/bin/env bash\nexit 0\n' > "$tmp/bin/sleep"
chmod +x "$tmp/bin/adb" "$tmp/bin/sleep"
export PATH="$tmp/bin:$PATH"
cd "$tmp"
for scenario in ready crash dead timeout; do
  export SMOKE_SCENARIO="$scenario"
  if bash "$root/tools/android_smoke.sh" > "$tmp/$scenario.log" 2>&1; then
    [[ "$scenario" == ready ]] || { echo "Unexpected success: $scenario"; exit 1; }
  else
    [[ "$scenario" != ready ]] || { cat "$tmp/$scenario.log"; exit 1; }
  fi
done
echo "Android smoke detector scenarios passed"
