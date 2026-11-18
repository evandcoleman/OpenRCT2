#!/usr/bin/env bash
# Smoke-test a packaged OpenRCT2.app on each architecture (D-2602): `--version`, a one-day headless zoo-sim, and a
# short title-screen launch that must still be running after a few seconds with no dyld error. Everything runs under
# a scratch user directory, so nothing is written to ~/Library.
# Usage: tools/zoo/smoke_mac_app.sh [path/to/OpenRCT2.app] [arch...]   (default: dist/OpenRCT2.app, arm64 x86_64)
# Exit: 0 all pass, 1 a check failed, 2 an architecture could not be run here (x86_64 needs Rosetta).
set -uo pipefail
APP="${1:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/dist/OpenRCT2.app}"; shift || true
ARCHS=("$@"); [[ ${#ARCHS[@]} -gt 0 ]] || ARCHS=(arm64 x86_64)
EXE="$APP/Contents/MacOS/OpenRCT2"
GUI_SECONDS="${GUI_SECONDS:-8}"
status=0
for ARCH in "${ARCHS[@]}"; do
  if ! arch "-$ARCH" /usr/bin/true 2>/dev/null; then
    echo "[$ARCH] cannot run on this machine (Rosetta missing?): not tested"; [[ $status -eq 1 ]] || status=2; continue
  fi
  W="$(mktemp -d)"; export ZOO_USER_DATA_PATH="$W"
  run() { arch "-$ARCH" "$EXE" "$@"; }
  if run --version >"$W/version.log" 2>&1; then echo "[$ARCH] --version ok: $(head -1 "$W/version.log")"; else echo "[$ARCH] --version FAILED"; cat "$W/version.log"; status=1; fi
  if run zoo-sim scripted:m1-capybara --days 1 >"$W/sim.log" 2>&1; then echo "[$ARCH] zoo-sim ok"; else echo "[$ARCH] zoo-sim FAILED"; tail -5 "$W/sim.log"; status=1; fi
  arch "-$ARCH" "$EXE" --user-data-path "$W" >"$W/gui.log" 2>&1 & pid=$!
  sleep "$GUI_SECONDS"
  if kill -0 "$pid" 2>/dev/null; then kill "$pid"; wait "$pid" 2>/dev/null; echo "[$ARCH] title screen ran ${GUI_SECONDS}s"
  else wait "$pid"; echo "[$ARCH] title screen exited early (code $?)"; tail -5 "$W/gui.log"; status=1; fi
  if grep -qiE 'dyld|Library not loaded|symbol not found' "$W/version.log" "$W/sim.log" "$W/gui.log"; then echo "[$ARCH] dyld error in logs"; status=1; fi
  rm -rf "$W"
done
exit $status
