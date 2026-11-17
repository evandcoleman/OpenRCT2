#!/usr/bin/env bash
# Build models, render, verify and package every asset in art/zoo/assets.txt, then write the contact sheet.
# Run from the repository root. Deterministic: same inputs -> same PNGs and object.json.
set -euo pipefail
cd "$(dirname "$0")/../.."

BLENDER="${BLENDER:-/Applications/Blender.app/Contents/MacOS/Blender}"
ART=art/zoo
BUILD=build/zoo-art
OBJECTS=data/zoo/objects
TRUTH=test/tests/testdata/zoo/sprite-truth
declare_ids() {
  case "$1" in
    capybara) echo zoo.animal.capybara ;;
    zookeeper) echo zoo.peep_animations.zookeeper ;;
    fence_wood) echo zoo.wall.fence_wood ;;
    water_trough) echo zoo.scenery_small.water_trough ;;
    enrichment_log) echo zoo.scenery_small.enrichment_log ;;
    *) echo "unknown asset $1" >&2; exit 1 ;;
  esac
}

ASSETS=$(grep -v '^#' "$ART/assets.txt" | grep -v '^$')

# 0. calibration cube (must pass before any asset)
python3 -I tools/zoo-art/verify_sprites.py --calibrate

# 1. models (.blend). Saved .blend bytes are not reproducible (Blender embeds timestamps), so a committed
#    .blend is only rebuilt with REBUILD=1 (after editing models/<asset>.py) or when it is missing.
#    SKIP_BUILD=1 never builds.
if [ -z "${SKIP_BUILD:-}" ]; then
  TO_BUILD=""
  for asset in $ASSETS; do
    if [ -n "${REBUILD:-}" ] || [ ! -f "$ART/$asset.blend" ]; then TO_BUILD="$TO_BUILD $asset"; fi
  done
  if [ -n "$TO_BUILD" ]; then
    # shellcheck disable=SC2086
    "$BLENDER" -b -P tools/zoo-art/build_models.py -- --out "$ART" $TO_BUILD >/dev/null; rm -f "$ART"/*.blend1
  fi
fi

for asset in $ASSETS; do
  id=$(declare_ids "$asset")
  rm -rf "${BUILD:?}/$asset"
  "$BLENDER" -b "$ART/$asset.blend" -P tools/zoo-art/render_sprites.py -- \
    --spec "$ART/$asset.sprite.json" --out "$BUILD/$asset/" >/dev/null
  python3 -I tools/zoo-art/package_parkobj.py "$BUILD/$asset/" --object "$ART/$asset.object.json" --out "$OBJECTS/$id/"
  case "$id" in
    zoo.animal.*)
      # ground truth for the in-engine anchor test (test/tests/zoo/ZooSpriteAnchorTests.cpp)
      python3 -I tools/zoo-art/export_sprite_truth.py "$BUILD/$asset/manifest.json" --out "$TRUTH/$id.json" ;;
  esac
done

python3 -I tools/zoo-art/verify_sprites.py --objects "$OBJECTS" "$BUILD"/*/manifest.json
python3 -I tools/zoo-art/contact_sheet.py --objects "$OBJECTS" --renders "$BUILD" --out docs/zoo/screenshots/art-contact-sheet.png

if grep -r --include='*.json' '"\$' "$OBJECTS"; then
  echo "FAIL: \$-prefixed reference in open objects" >&2
  exit 1
fi
echo "make_all: OK"
