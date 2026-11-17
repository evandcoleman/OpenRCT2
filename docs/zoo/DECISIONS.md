# Zoo fork — decision log

Append-only. Each entry: what was decided, alternatives considered, why.

## D-001 (2026-11-16) — macOS build uses OpenRCT2's prebuilt dependency dylibs
- **What:** Configure with the default `MACOS_USE_DEPENDENCIES=ON`, which downloads
  `openrct2-libs-v41-universal-macos-dylibs.zip` from github.com/OpenRCT2/Dependencies
  (SHA-256 pinned in CMakeLists.txt) into `lib/macos/` (gitignored). `MACOS_BUNDLE=OFF`
  so `openrct2` builds as a plain executable next to `openrct2-cli`.
- **Alternatives:** Homebrew system libs for everything (`MACOS_USE_DEPENDENCIES=OFF`);
  vcpkg.
- **Why:** It is the upstream-supported macOS path, pins exact library versions
  (incl. GTest, ICU, libzip, duktape), and avoids drift with whatever Homebrew has.
  Only `ninja` (and `googletest`, unused but harmless) were brew-installed.

## D-002 (2026-11-16) — Build-time downloads of OpenRCT2's own open asset packages are allowed
- **What:** `cmake --install` fetches the pinned zips in `assets.json`: objects
  (OpenRCT2/objects), OpenSoundEffects, OpenMusic, title-sequences, and (with tests)
  replays. They land in the install prefix (`build/install/share/openrct2`), never in git.
- **Alternatives:** Vendor them into the repo; skip them entirely.
- **Why:** They are OpenRCT2-authored, openly licensed, version-pinned with SHA-256.
  No RCT1/RCT2 original data is ever downloaded. Vendoring would bloat history and
  complicate later replacement with zoo-specific content.
