#!/usr/bin/env bash
# Package the zoo fork as a self-contained, ad-hoc signed arm64 OpenRCT2.app plus a zip (D-2016).
#
# Uses upstream's MACOS_BUNDLE mechanism (fixup_bundle bundles the prebuilt dylibs, the zoo data is copied
# into Resources by src/openrct2-ui/CMakeLists.txt), then slims the result to fit a <= 50 MB zip:
#   - dylibs thinned to arm64 (the downloaded ones are universal),
#   - libicudata rebuilt from the same data with locale/collation/break/zone/unit/currency/rbnf items removed (the game
#     only uses ICU for bidi reordering and legacy codepage conversion; the converters are kept),
#   - the large optional music (ride music objects other than the title track, the alternative/cover music packs)
#     and the original (RCT2-park) title sequence left out. Sound effects stay.
# Needs: cmake, ninja, Xcode tools, and Homebrew icu4c (icupkg + genccode; `brew install icu4c`).
# Output: dist/OpenRCT2.app and dist/OpenRCT2-zoo-macos-arm64.zip. Never commit either.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD_DIR:-$ROOT/build-app}"
DIST="$ROOT/dist"
APP="$DIST/OpenRCT2.app"
ZIP="$DIST/OpenRCT2-zoo-macos-arm64.zip"
MAX_ZIP_BYTES=$((50 * 1024 * 1024))
RUN=""; command -v heavy >/dev/null 2>&1 && RUN="heavy"

ICU_PREFIX="$(brew --prefix icu4c 2>/dev/null || true)"
ICUPKG="$ICU_PREFIX/sbin/icupkg"; GENCCODE="$ICU_PREFIX/sbin/genccode"
[[ -x "$ICUPKG" && -x "$GENCCODE" ]] || { echo "icupkg/genccode missing: brew install icu4c" >&2; exit 1; }

echo "== configure + build"
cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DMACOS_BUNDLE=ON -DWITH_TESTS=OFF \
  -DCMAKE_OSX_ARCHITECTURES=arm64 >"$BUILD.configure.log" 2>&1 || { tail -20 "$BUILD.configure.log"; exit 1; }
$RUN ninja -C "$BUILD" openrct2
cmake --install "$BUILD" >"$BUILD.install.log" 2>&1 || { tail -20 "$BUILD.install.log"; exit 1; }

echo "== stage"
rm -rf "$APP" "$ZIP"; mkdir -p "$DIST"
ditto "$BUILD/OpenRCT2.app" "$APP"
FW="$APP/Contents/Frameworks"; RES="$APP/Contents/Resources"
for f in "$FW"/*.dylib; do
  if [[ "$(lipo -archs "$f")" != "arm64" ]]; then lipo -thin arm64 "$f" -output "$f.thin" && mv "$f.thin" "$f"; fi
done

echo "== slim ICU data"
ICUDATA="$(ls "$FW"/libicudata.*.dylib)"; ICU_BASE="$(basename "$ICUDATA")"
ICU_VER="$(echo "$ICU_BASE" | sed -E 's/libicudata\.([0-9]+)\..*/\1/')"
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
OFFSET="$(otool -l "$ICUDATA" | awk '/sectname __const/{f=1} f&&/offset/{print $2; exit}')"
SIZE="$(otool -l "$ICUDATA" | awk '/sectname __const/{f=1} f&&/size/{print $2; exit}')"
mkdir -p "$WORK/pkg" "$WORK/c"
dd if="$ICUDATA" of="$WORK/pkg/icudt${ICU_VER}l.dat" bs=1 skip="$OFFSET" count=$((SIZE)) 2>/dev/null
"$ICUPKG" -l "$WORK/pkg/icudt${ICU_VER}l.dat" >"$WORK/all.txt"
# Drop every locale .res except root/en/en_US and the shared data tables, plus the heavy subtrees.
{ grep -E '^[a-z]+(_[A-Za-z0-9]+)*\.res$' "$WORK/all.txt" \
    | grep -vE '^(root|en|en_US|res_index|pool|supplementalData|zoneinfo64|windowsZones|timezoneTypes|metaZones|keyTypeData|likelySubtags|numberingSystems|dayPeriods|genderList|grammaticalFeatures|plurals|pluralRanges|ordinals|units|currencyNumericCodes|langInfo|icustd|icuver)\.res$' || true
  grep -E '^(curr|zone|region|lang|unit|coll|rbnf|brkitr|translit)/' "$WORK/all.txt"; } >"$WORK/remove.txt"
"$ICUPKG" -r "$WORK/remove.txt" "$WORK/pkg/icudt${ICU_VER}l.dat" >/dev/null
"$GENCCODE" -e "icudt${ICU_VER}" -d "$WORK/c" "$WORK/pkg/icudt${ICU_VER}l.dat" >/dev/null
clang -arch arm64 -O1 -I"$ROOT/lib/macos/include" -c "$WORK/c/icudt${ICU_VER}l_dat.c" -o "$WORK/icudt.o"
clang -arch arm64 -dynamiclib -o "$ICUDATA" "$WORK/icudt.o" -install_name "@executable_path/../Frameworks/$ICU_BASE" \
  -compatibility_version "${ICU_VER}.0.0" -current_version "${ICU_VER}.2.0"

echo "== prune optional music and the RCT2-park title sequence"
find "$RES/object/official/music" -mindepth 1 -maxdepth 1 ! -name 'openrct2.audio.title.parkobj' -exec rm -rf {} +
rm -f "$RES/assetpack/openrct2.music.alternative.parkap" "$RES/assetpack/openrct2.music.cover.parkap" \
      "$RES/sequence/openrct2.parkseq"

echo "== sign + zip"
codesign --force --deep -s - "$APP"
codesign --verify --deep --strict "$APP"
ditto -c -k --keepParent "$APP" "$ZIP"

echo "== verify"
bad=0
for f in "$APP/Contents/MacOS/OpenRCT2" "$FW"/*.dylib; do
  if otool -L "$f" | tail -n +2 | grep -E '/opt/homebrew|/usr/local|/Users/'; then echo "external ref in $f" >&2; bad=1; fi
done
[[ $bad -eq 0 ]] || exit 1
BYTES="$(stat -f %z "$ZIP")"
echo "zip: $ZIP ($((BYTES / 1024 / 1024)) MB)"
[[ $BYTES -le $MAX_ZIP_BYTES ]] || { echo "zip exceeds 50 MB" >&2; exit 1; }
