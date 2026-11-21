#!/usr/bin/env bash
# Run every zoo UI tour in open mode with the sprite audit on (M15, D-2501), one report per tour.
#
#   tools/zoo-art/run_audit_tours.sh OUT_DIR [tour ...]      (default: m2 m8 m9 m10 m11 m12 m13 m14 m15 m20 m21b m21c m22a m22b m23 m24)
#
# Writes OUT_DIR/audit/audit-<tour>.json and each tour's screenshots to OUT_DIR/<tour>/. The art is read from the
# repo copy (ZOO_G1_OPEN_PATH), so a regenerated set is what the walk sees. Exit status is the number of tours
# that failed. Run it under `heavy`, in the background: it plays every tour in turn.
set -uo pipefail
cd "$(dirname "$0")/../.."

OUT="${1:?usage: run_audit_tours.sh OUT_DIR [tour ...]}"
shift
TOURS=("$@")
DEFAULT_TOURS=(m2 m8 m9 m10 m11 m12 m13 m14 m15 m20 m21b m21c m22a m22b m23 m24)
OUT="$(mkdir -p "$OUT" && cd "$OUT" && pwd)"
mkdir -p "$OUT/audit"
# ZOO_TOUR_RCT2=<RCT2 install> plays the same tours with the real RCT2 data instead, for side-by-side review only
# (D-2308: those captures stay local and never feed a generator).
RCT2_PATH="${ZOO_TOUR_RCT2:-}"
if [ -z "$RCT2_PATH" ]; then
  export ZOO_NO_RCT2=1 ZOO_G1_OPEN_PATH="$PWD/data/zoo/g1-open"
else
  [ -f "$RCT2_PATH/Data/g1.dat" ] || { echo "no Data/g1.dat under $RCT2_PATH"; exit 1; }
  unset ZOO_NO_RCT2 ZOO_G1_OPEN_PATH
fi

# The default set skips m22a under RCT2 data: it builds the zoo carousel, which RCT2 mode hides beside RCT2's own
# (D-3471), so the ride is disabled there by design. Name it on the command line to run it anyway.
if [ ${#TOURS[@]} -eq 0 ]; then
  for tour in "${DEFAULT_TOURS[@]}"; do
    [ -n "$RCT2_PATH" ] && [ "$tour" = m22a ] && continue
    TOURS+=("$tour")
  done
fi

user_dir() { # dir: a user data directory, pointed at the RCT2 install in RCT2 mode
  mkdir -p "$1"
  [ -z "$RCT2_PATH" ] || printf '[general]\ngame_path = "%s"\n' "$RCT2_PATH" >"$1/config.ini"
}
DUCKWEED=data/zoo/scenarios/duckweed-common.park

sim() { # scenario days save
  user_dir "$OUT/user-sim"
  ZOO_USER_DATA_PATH="$OUT/user-sim" build/openrct2-cli zoo-sim "scripted:$1" --days "$2" --seed 1 \
    --save-park "$3" --out /dev/null
}

walk() { # tour park
  local tour="$1"; shift
  local user="$OUT/user-$tour" name="$tour"
  [ "$tour" = m2 ] && name=""   # the m2 walk is the default tour
  user_dir "$user"
  ZOO_USER_DATA_PATH="$user" build/openrct2 scan-objects >/dev/null 2>&1
  ZOO_USER_DATA_PATH="$user" ZOO_SPRITE_AUDIT="$OUT/audit/audit-$tour.json" ZOO_UI_SHOWCASE="$OUT/$tour" \
    ZOO_UI_SHOWCASE_TOUR="$name" build/openrct2 "$@" >"$OUT/$tour.log" 2>&1
}

failed=0
for tour in "${TOURS[@]}"; do
  case "$tour" in
    m2)  sim m1-capybara 20 "$OUT/m2.park" && walk m2 "$OUT/m2.park" ;;
    m8|m11|m13|m15|m20|m22a|m22b) walk "$tour" "$DUCKWEED" ;;
    m9)  sim m9-breeding 120 "$OUT/d120.park" && walk m9 "$OUT/d120.park" ;;   # pregnancy and juveniles are real
    m10|m14|m21b|m21c|m23|m24) sim m1-control 1 "$OUT/m10-base.park" && walk "$tour" "$OUT/m10-base.park" ;;
    m12) walk m12 ;;
    *) echo "unknown tour $tour"; false ;;
  esac
  status=$?
  echo "tour $tour exit $status"
  [ $status -eq 0 ] || failed=$((failed + 1))
done
echo "done: $failed tour(s) failed"
exit $failed
