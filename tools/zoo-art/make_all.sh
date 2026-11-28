#!/usr/bin/env bash
# Build models, render, verify and package every asset in art/zoo/assets.txt (or only the assets named as
# arguments), then write the contact sheet.
# Run from the repository root. Deterministic: same inputs -> same PNGs and object.json.
set -euo pipefail
cd "$(dirname "$0")/../.."

BLENDER="${BLENDER:-/Applications/Blender.app/Contents/MacOS/Blender}"
ART=art/zoo
BUILD=build/zoo-art
OBJECTS=data/zoo/objects
TRUTH=test/tests/testdata/zoo/sprite-truth
FIXTURE_OBJECTS=test/tests/testdata/zoo/objects
declare_ids() {
  python3 -I -c 'import sys; sys.path.insert(0, "tools/zoo-art"); import zoo_common as zc; print(zc.ASSET_IDS[sys.argv[1]])' "$1"
}

ASSETS=$(grep -v '^#' "$ART/assets.txt" | grep -v '^$')
# Optional asset names (M14): rebuild, render and package only those. Verification still covers every render in
# $BUILD, and the test fixtures are only rebuilt by a full run.
if [ $# -gt 0 ]; then
  for asset in "$@"; do
    if ! printf '%s\n' $ASSETS | grep -qx "$asset"; then echo "make_all: unknown asset $asset" >&2; exit 2; fi
  done
  ASSETS="$*"
  FILTERED=1
fi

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
  # the pipeline kind (animal, peep, flatride, vehicle, ...) from the spec; a flat ride or a vehicle (M22) has its own
  # image table and no sign truth
  kind=$(python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1]))["kind"])' "$ART/$asset.sprite.json")
  if [ "$kind" = icon ]; then
    # window icons (M24b) are merged into their target objects, which keep everything else: no template, no zooms
    python3 -I tools/zoo-art/package_parkobj.py "$BUILD/$asset/" --object /dev/null --out "$OBJECTS/$id/"
    continue
  fi
  package=$(python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1])).get("package", "template"))' "$ART/$asset.sprite.json")
  if [ "$package" = merge ]; then
    # an exhibit house (M26, D-3746, spec "package": "merge") has no template: its images merge into its theme object,
    # which track A's object data owns, or into art/zoo/staged/<id>/ while that object does not exist
    # (zoo_common.merge_target); the house's display icons (`house_icons`, after it in assets.txt) merge back after its
    # images. No zoom sprites.
    python3 -I tools/zoo-art/package_parkobj.py "$BUILD/$asset/" --merge --out "$OBJECTS/$id/"
    python3 -I tools/zoo-art/house_guards.py export "$BUILD/$asset/" --out "test/tests/testdata/zoo/sign-truth/$id.json"
    continue
  fi
  # zoom-1 and zoom-2 sprites from the zoom-0 renders (D-2004); a no-op for assets without `zoomSprites`
  python3 -I tools/zoo-art/zoom_sprites.py render "$BUILD/$asset/" --spec "$ART/$asset.sprite.json"
  python3 -I tools/zoo-art/package_parkobj.py "$BUILD/$asset/" --object "$ART/$asset.object.json" --out "$OBJECTS/$id/"
  case "$kind:$id" in
    *:zoo.animal.*)
      # ground truth for the in-engine anchor test (test/tests/zoo/ZooSpriteAnchorTests.cpp)
      python3 -I tools/zoo-art/export_sprite_truth.py "$BUILD/$asset/manifest.json" --out "$TRUTH/$id.json"
      # the dung pile is drawn, not rendered: appended after the rendered frames (D-1408)
      python3 -I tools/zoo-art/make_dung.py "$OBJECTS/$id/"
      # fliers get a ground-shadow mask after the dung pile (M21c, D-3127); a no-op for every other species
      python3 -I tools/zoo-art/make_shadow.py "$OBJECTS/$id/" ;;
    wall:zoo.wall.encounter_kiosk)
      # where each image's sign glyph and field land, for the readability guard (test_kiosk_guards.py, M23b)
      python3 -I tools/zoo-art/kiosk_guards.py export "$BUILD/$asset/" --out "test/tests/testdata/zoo/sign-truth/$id.json" ;;
    building:*)
      # where each view's sign glyph and field land, for the readability guard (test_aquarium_guards.py, M24c); the
      # building's packaging drops the tank icons, so `aquarium_icons` (after it in assets.txt) merges them back
      python3 -I tools/zoo-art/aquarium_guards.py export "$BUILD/$asset/" --out "test/tests/testdata/zoo/sign-truth/$id.json" ;;
    flatride:*|vehicle:*) ;;  # M22a carousel, M22b monorail cars: the guards read the packaged object
    *:zoo.ride.*)
      # where each view's sign glyph and field land, for the readability guard (test_stall_guards.py, M20)
      python3 -I tools/zoo-art/stall_guards.py export "$BUILD/$asset/" --out "test/tests/testdata/zoo/sign-truth/$id.json" ;;
  esac
  # zoom images go after everything else, the dung pile included (D-2010)
  python3 -I tools/zoo-art/zoom_sprites.py package "$BUILD/$asset/" --out "$OBJECTS/$id/"
done

# 2. test fixtures (D-2012): the same pipeline into the test data, never into the shipped objects
FIXTURES="remap_cube"
if [ -n "${FILTERED:-}" ]; then FIXTURES=""; fi
for fixture in $FIXTURES; do
  id=$(python3 -I -c 'import sys; sys.path.insert(0, "tools/zoo-art"); import zoo_common as zc; print(zc.FIXTURE_IDS[sys.argv[1]])' "$fixture")
  if [ -z "${SKIP_BUILD:-}" ] && { [ -n "${REBUILD:-}" ] || [ ! -f "$ART/fixtures/$fixture.blend" ]; }; then
    "$BLENDER" -b -P tools/zoo-art/build_models.py -- --out "$ART/fixtures" "$fixture" >/dev/null; rm -f "$ART"/fixtures/*.blend1
  fi
  rm -rf "${BUILD:?}/$fixture"
  "$BLENDER" -b "$ART/fixtures/$fixture.blend" -P tools/zoo-art/render_sprites.py -- \
    --spec "$ART/fixtures/$fixture.sprite.json" --out "$BUILD/$fixture/" >/dev/null
  python3 -I tools/zoo-art/package_parkobj.py "$BUILD/$fixture/" --object "$ART/fixtures/$fixture.object.json" \
    --out "$FIXTURE_OBJECTS/$id/"
done

# the award icons (D-3561) are drawn, not rendered: images 2.. of the care scenery group, after its own two
python3 -I tools/zoo-art/make_award_icons.py --objects "$OBJECTS"

# which staged images go to which object, in order (M26: house art packaged before its theme object exists)
python3 -I tools/zoo-art/staged_manifest.py --objects "$OBJECTS"

python3 -I tools/zoo-art/verify_sprites.py --objects "$OBJECTS" "$BUILD"/*/manifest.json
python3 -I tools/zoo-art/contact_sheet.py --objects "$OBJECTS" --renders "$BUILD" --out docs/zoo/screenshots/art-contact-sheet.png \
  --only capybara zookeeper vet fence_wood water_trough enrichment_log
python3 -I tools/zoo-art/contact_sheet.py --objects "$OBJECTS" --renders "$BUILD" --out docs/zoo/screenshots/m5-art-contact-sheet.png --compact \
  --only flamingo giant_tortoise meerkat zebra bush tall_grass rock tree fence_gate fence_steel fence_rope fence_stone fence_bamboo
python3 -I tools/zoo-art/contact_sheet.py --objects "$OBJECTS" --renders "$BUILD" --out docs/zoo/screenshots/m20-stall-contact-sheet.png --compact \
  --only stall_food stall_drink stall_toilets stall_info stall_first_aid stall_gift

if grep -r --include='*.json' '"\$' "$OBJECTS"; then
  echo "FAIL: \$-prefixed reference in open objects" >&2
  exit 1
fi
echo "make_all: OK"
