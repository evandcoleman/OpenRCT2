#!/usr/bin/env bash
# Package the zoo fork as a self-contained, ad-hoc signed OpenRCT2.app plus a zip (D-2016, D-2602).
#
# Uses upstream's MACOS_BUNDLE mechanism (fixup_bundle bundles the prebuilt dylibs, the zoo data is copied
# into Resources by src/openrct2-ui/CMakeLists.txt). The app is universal (arm64 + x86_64) the way upstream's CI makes
# one (scripts/create-macos-universal): each architecture is built on its own with -DARCH=<arch>, the executables are
# merged with lipo, and the dylibs are already universal in upstream's pinned dependency bundle (lib/macos, v41).
# The host architecture's build supplies the bundle (it alone generates g2.dat and the other host-built data); the
# other architectures contribute only their executable. ARCHS="arm64" makes the old single-architecture app.
# The result is slimmed:
#   - dylibs thinned to the one architecture when ARCHS names only one (universal builds keep them fat),
#   - libicudata rebuilt from the same data with locale/collation/break/zone/unit/currency/rbnf items removed (the game
#     only uses ICU for bidi reordering and legacy codepage conversion; the converters are kept),
#   - the large optional music (ride music objects other than the title track, the alternative/cover music packs)
#     and the original (RCT2-park) title sequence left out. Sound effects stay.
# Needs: cmake, ninja, Xcode tools, and Homebrew icu4c (icupkg + genccode; `brew install icu4c`).
# Output: dist/OpenRCT2.app and dist/OpenRCT2-zoo-macos-universal.zip (or -<arch>.zip). Never commit either.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD_DIR:-$ROOT/build-app}"
DIST="$ROOT/dist"
APP="$DIST/OpenRCT2.app"
ARCHS="${ARCHS:-arm64 x86_64}"
HOST_ARCH="$(uname -m)"
case " $ARCHS " in *" $HOST_ARCH "*) PRIMARY="$HOST_ARCH" ;; *) PRIMARY="${ARCHS%% *}" ;; esac
[[ "$ARCHS" == *" "* ]] && LABEL="universal" || LABEL="$ARCHS"
ZIP="$DIST/OpenRCT2-zoo-macos-$LABEL.zip"
MAX_ZIP_BYTES=$((${MAX_ZIP_MB:-64} * 1024 * 1024))
# Upstream pins x86_64 to 10.14, which the current SDK's libc++ rejects (-Werror on its "no longer supported" warning).
DEPLOYMENT_TARGET="${DEPLOYMENT_TARGET:-11.0}"
RUN=""; command -v heavy >/dev/null 2>&1 && RUN="heavy"

ICU_PREFIX="$(brew --prefix icu4c 2>/dev/null || true)"
ICUPKG="$ICU_PREFIX/sbin/icupkg"; GENCCODE="$ICU_PREFIX/sbin/genccode"
[[ -x "$ICUPKG" && -x "$GENCCODE" ]] || { echo "icupkg/genccode missing: brew install icu4c" >&2; exit 1; }

arch_build_dir() { if [[ "$1" == "$PRIMARY" ]]; then echo "$BUILD"; else echo "$BUILD-$1"; fi; }

# The host architecture goes first: its build generates g2/fonts/palettes/tracks.dat by running its own openrct2-cli.
# A foreign architecture cannot run its cli here, and the .dat files do not depend on the architecture, so it is
# configured as a cross-compile (-DCMAKE_SYSTEM_NAME=Darwin), which makes upstream's CMake skip graphics generation;
# only its executable is used.
for ARCH in $PRIMARY ${ARCHS/$PRIMARY/}; do
  DIR="$(arch_build_dir "$ARCH")"
  echo "== configure + build ($ARCH)"
  CROSS=(); [[ "$ARCH" != "$PRIMARY" ]] && CROSS=(-DCMAKE_SYSTEM_NAME=Darwin)
  cmake -S "$ROOT" -B "$DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DMACOS_BUNDLE=ON -DWITH_TESTS=OFF \
    -DARCH="$ARCH" -DCMAKE_OSX_DEPLOYMENT_TARGET="$DEPLOYMENT_TARGET" "${CROSS[@]}" >"$DIR.configure.log" 2>&1 || { tail -20 "$DIR.configure.log"; exit 1; }
  $RUN ninja -C "$DIR" openrct2
done
# D-3801: the bundle's scenario/zoo is filled by a configure-time file(COPY), which only ever adds files, so parks
# retired from data/zoo/scenarios would linger. Clear the folder and copy the shipped parks in again.
ZOO_SCN="$BUILD/OpenRCT2.app/Contents/Resources/scenario/zoo"
cmake --install "$BUILD" >"$BUILD.install.log" 2>&1 || { tail -20 "$BUILD.install.log"; exit 1; }
rm -rf "$ZOO_SCN"; mkdir -p "$ZOO_SCN"; cp "$ROOT"/data/zoo/scenarios/*.park "$ZOO_SCN/"
# The bundle must hold exactly the parks in data/zoo/scenarios.
if ! diff <(cd "$ROOT/data/zoo/scenarios" && ls -1 *.park) <(cd "$ZOO_SCN" && ls -1 *.park); then
  echo "bundled scenario/zoo differs from data/zoo/scenarios" >&2; exit 1
fi

WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT

echo "== stage"
rm -rf "$APP" "$ZIP"; mkdir -p "$DIST"
ditto "$BUILD/OpenRCT2.app" "$APP"
FW="$APP/Contents/Frameworks"; RES="$APP/Contents/Resources"
EXE="$APP/Contents/MacOS/OpenRCT2"; PLIST="$APP/Contents/Info.plist"
if [[ "$ARCHS" == *" "* ]]; then
  EXE_PRIMARY="$WORK/exe-primary"; cp "$EXE" "$EXE_PRIMARY"
  EXES=(); MIN_VERSIONS=()
  for ARCH in $ARCHS; do
    DIR="$(arch_build_dir "$ARCH")"
    if [[ "$ARCH" == "$PRIMARY" ]]; then EXES+=("$EXE_PRIMARY"); else
      # cmake --install ran fixup_bundle on the primary executable only. Do the same for the others: point each
      # @rpath dylib at the bundle's Frameworks and drop the build tree's rpath, or the slice loads from lib/macos.
      FOREIGN="$WORK/exe-$ARCH"; cp "$DIR/OpenRCT2.app/Contents/MacOS/OpenRCT2" "$FOREIGN"
      for dep in $(otool -L "$FOREIGN" | awk '/@rpath\//{print $1}'); do
        install_name_tool -change "$dep" "@executable_path/../Frameworks/${dep#@rpath/}" "$FOREIGN"
      done
      for rp in $(otool -l "$FOREIGN" | awk '/cmd LC_RPATH/{f=1} f&&/ path /{print $2; f=0}'); do
        install_name_tool -delete_rpath "$rp" "$FOREIGN"
      done
      EXES+=("$FOREIGN")
    fi
    MIN_VERSIONS+=("$ARCH" "$(/usr/libexec/PlistBuddy -c 'Print :LSMinimumSystemVersion' "$DIR/OpenRCT2.app/Contents/Info.plist")")
  done
  rm -f "$EXE"; lipo -create "${EXES[@]}" -output "$EXE"
  /usr/libexec/PlistBuddy -c 'Delete :LSMinimumSystemVersionByArchitecture' "$PLIST" 2>/dev/null || true
  /usr/libexec/PlistBuddy -c 'Add :LSMinimumSystemVersionByArchitecture dict' "$PLIST"
  for ((i = 0; i < ${#MIN_VERSIONS[@]}; i += 2)); do
    /usr/libexec/PlistBuddy -c "Add :LSMinimumSystemVersionByArchitecture:${MIN_VERSIONS[i]} string ${MIN_VERSIONS[i + 1]}" "$PLIST"
  done
else
  for f in "$FW"/*.dylib; do
    if [[ "$(lipo -archs "$f")" != "$ARCHS" ]]; then lipo -thin "$ARCHS" "$f" -output "$f.thin" && mv "$f.thin" "$f"; fi
  done
fi

echo "== slim ICU data"
ICUDATA="$(ls "$FW"/libicudata.*.dylib)"; ICU_BASE="$(basename "$ICUDATA")"
ICU_VER="$(echo "$ICU_BASE" | sed -E 's/libicudata\.([0-9]+)\..*/\1/')"
# otool and dd see one Mach-O slice at a time: take the primary architecture's (the data is the same in each).
lipo -thin "$PRIMARY" "$ICUDATA" -output "$WORK/icudata.thin" 2>/dev/null || cp "$ICUDATA" "$WORK/icudata.thin"
OFFSET="$(otool -l "$WORK/icudata.thin" | awk '/sectname __const/{f=1} f&&/offset/{print $2; exit}')"
SIZE="$(otool -l "$WORK/icudata.thin" | awk '/sectname __const/{f=1} f&&/size/{print $2; exit}')"
mkdir -p "$WORK/pkg" "$WORK/c"
dd if="$WORK/icudata.thin" of="$WORK/pkg/icudt${ICU_VER}l.dat" bs=1 skip="$OFFSET" count=$((SIZE)) 2>/dev/null
"$ICUPKG" -l "$WORK/pkg/icudt${ICU_VER}l.dat" >"$WORK/all.txt"
# Drop every locale .res except root/en/en_US and the shared data tables, plus the heavy subtrees.
{ grep -E '^[a-z]+(_[A-Za-z0-9]+)*\.res$' "$WORK/all.txt" \
    | grep -vE '^(root|en|en_US|res_index|pool|supplementalData|zoneinfo64|windowsZones|timezoneTypes|metaZones|keyTypeData|likelySubtags|numberingSystems|dayPeriods|genderList|grammaticalFeatures|plurals|pluralRanges|ordinals|units|currencyNumericCodes|langInfo|icustd|icuver)\.res$' || true
  grep -E '^(curr|zone|region|lang|unit|coll|rbnf|brkitr|translit)/' "$WORK/all.txt"; } >"$WORK/remove.txt"
"$ICUPKG" -r "$WORK/remove.txt" "$WORK/pkg/icudt${ICU_VER}l.dat" >/dev/null
"$GENCCODE" -e "icudt${ICU_VER}" -d "$WORK/c" "$WORK/pkg/icudt${ICU_VER}l.dat" >/dev/null
ARCH_FLAGS=(); for ARCH in $ARCHS; do ARCH_FLAGS+=(-arch "$ARCH"); done
clang "${ARCH_FLAGS[@]}" -O1 -I"$ROOT/lib/macos/include" -dynamiclib "$WORK/c/icudt${ICU_VER}l_dat.c" -o "$ICUDATA" \
  -install_name "@executable_path/../Frameworks/$ICU_BASE" -compatibility_version "${ICU_VER}.0.0" -current_version "${ICU_VER}.2.0"

echo "== prune optional music and the RCT2-park title sequence"
find "$RES/object/official/music" -mindepth 1 -maxdepth 1 ! -name 'openrct2.audio.title.parkobj' -exec rm -rf {} +
rm -f "$RES/assetpack/openrct2.music.alternative.parkap" "$RES/assetpack/openrct2.music.cover.parkap" \
      "$RES/sequence/openrct2.parkseq"
# D-3472: RCT2-mode ride music is the rct2.music.* objects (object/rct2/music), whose tracks read the player's RCT2
# install ($RCT2:DATA/css*.dat). The prune above only touches the OpenMusic objects; fail if it ever reaches these.
[[ "$(ls "$RES"/object/rct2/music/rct2.music.*.json 2>/dev/null | wc -l)" -ge 30 ]] \
  || { echo "rct2.music.* ride music objects missing from the app (RCT2-mode ride music would be silent)" >&2; exit 1; }

echo "== sign + zip"
codesign --force --deep -s - "$APP"
codesign --verify --deep --strict "$APP"
ditto -c -k --keepParent "$APP" "$ZIP"

echo "== verify"
bad=0
for f in "$EXE" "$FW"/*.dylib; do
  if otool -l "$f" | awk '/cmd LC_RPATH/{f=1} f&&/ path /{print $2; f=0}' | grep -E '/opt/homebrew|/usr/local|/Users/'; then echo "build-tree rpath in $f" >&2; bad=1; fi
  for ARCH in $ARCHS; do
    [[ " $(lipo -archs "$f") " == *" $ARCH "* ]] || { echo "$f lacks $ARCH" >&2; bad=1; }
  done
  if otool -L "$f" | grep -v ':$' | grep -E '/opt/homebrew|/usr/local|/Users/'; then echo "external ref in $f" >&2; bad=1; fi
done
[[ $bad -eq 0 ]] || exit 1
BYTES="$(stat -f %z "$ZIP")"
echo "zip: $ZIP ($((BYTES / 1024 / 1024)) MB)"
[[ $BYTES -le $MAX_ZIP_BYTES ]] || { echo "zip exceeds $((MAX_ZIP_BYTES / 1024 / 1024)) MB" >&2; exit 1; }
