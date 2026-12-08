#!/bin/bash
# Builds the shipping macOS app and DMG.
#
#   native/packaging/macos/package.sh [--universal] [--tests] [--smoke]
#                                     [--build-dir <dir>] [--no-dmg]
#
#   --universal   arm64 + x86_64 in one binary (Electron shipped one DMG per arch)
#   --tests       also build the test executables (CI runs ctest on the same tree)
#   --smoke       launch the packaged app once in screenshot mode on an empty
#                 scratch data folder and check it writes a PNG
#   --build-dir   default native/build/packaging
#   --no-dmg      stop after signing the .app
#
# Output:
#   <build-dir>/stage/Shiba Track.app   release bundle (com.shibatracker.app,
#                                       claims shibatrack://), ad-hoc signed
#   native/dist/Shiba Track-<version>-<arch>.dmg
#
# The staged bundle claims the shibatrack:// scheme, so it is unregistered from
# LaunchServices on exit: it must never compete with the installed app.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
native="$(cd "$here/../.." && pwd)"
repo="$(cd "$native/.." && pwd)"
lsregister=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister

universal=0
tests=0
smoke=0
dmg=1
build="$native/build/packaging"
while [ $# -gt 0 ]; do
  case "$1" in
    --universal) universal=1 ;;
    --tests) tests=1 ;;
    --smoke) smoke=1 ;;
    --no-dmg) dmg=0 ;;
    --build-dir) build="$(mkdir -p "$2" && cd "$2" && pwd)"; shift ;;
    -h|--help) sed -n '2,20p' "$0"; exit 0 ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done

app_name="Shiba Track"
stage="$build/stage"
app="$stage/$app_name.app"
dist="$native/dist"

unregister() {
  # Never leave a shibatrack:// claimant registered (see header).
  [ -d "$app" ] && "$lsregister" -u "$app" >/dev/null 2>&1 || true
  [ -d "$build/app/$app_name.app" ] && "$lsregister" -u "$build/app/$app_name.app" >/dev/null 2>&1 || true
}
trap unregister EXIT

step() { printf '\n==> %s\n' "$*"; }
fail() { echo "error: $*" >&2; exit 1; }

# ---- configure + build ----
step "Configure ($build)"
export CCACHE_BASEDIR="$repo"
archs="$(uname -m)"
[ "$universal" = 1 ] && archs="arm64;x86_64"
cmake -S "$native" -B "$build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DSHIBA_RELEASE_IDENTITY=ON \
  -DSHIBA_BUILD_TESTS="$([ "$tests" = 1 ] && echo ON || echo OFF)" \
  -DCMAKE_OSX_ARCHITECTURES="$archs"

step "Build"
jobs="${JOBS:-3}"
if [ "$tests" = 1 ]; then
  cmake --build "$build" -j"$jobs"
else
  cmake --build "$build" -j"$jobs" --target ShibaTrack
fi

version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
[ -n "$version" ] || fail "could not read the project version"
arch_label="$([ "$universal" = 1 ] && echo universal || uname -m)"

# ---- stage ----
step "Stage $app"
rm -rf "$stage"
mkdir -p "$stage"
ditto "$build/app/$app_name.app" "$app"
"$lsregister" -u "$build/app/$app_name.app" >/dev/null 2>&1 || true

exe="$app/Contents/MacOS/$app_name"
pdfium="$app/Contents/Frameworks/libpdfium.dylib"
[ -x "$exe" ] || fail "missing executable"
[ -f "$pdfium" ] || fail "missing Frameworks/libpdfium.dylib"
[ -f "$app/Contents/Resources/AppIcon.icns" ] || fail "missing Resources/AppIcon.icns"
[ -d "$app/Contents/Resources/assets/locales" ] || fail "missing Resources/assets"

plist="$app/Contents/Info.plist"
bundle_id="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$plist")"
scheme="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleURLTypes:0:CFBundleURLSchemes:0' "$plist" 2>/dev/null || true)"
[ "$bundle_id" = "com.shibatracker.app" ] || fail "bundle id is $bundle_id (expected com.shibatracker.app)"
[ "$scheme" = "shibatrack" ] || fail "shibatrack URL scheme missing from Info.plist"

# Drop the build-tree rpaths CMake may add for the imported PDFium; keep only
# @executable_path/../Frameworks.
# (otool lists each arch of a universal binary; one -delete_rpath covers all.)
rpaths() { otool -l "$1" | awk '/LC_RPATH/{getline; getline; print $2}' | sort -u; }
while IFS= read -r rp; do
  [ -z "$rp" ] && continue
  [ "$rp" = "@executable_path/../Frameworks" ] && continue
  install_name_tool -delete_rpath "$rp" "$exe"
done < <(rpaths "$exe")
rpaths "$exe" | grep -qx '@executable_path/../Frameworks' || \
  install_name_tool -add_rpath '@executable_path/../Frameworks' "$exe"

step "Strip local symbols"
strip -S -x "$exe"

# ---- library check: only system libraries plus our libpdfium ----
step "Check linked libraries"
check_deps() { # <binary> <allowed-extra-regex>
  local bad
  # Dependency lines start with a tab (fat files add a header line per arch).
  bad="$(otool -L "$1" | grep $'^\t' | awk '{print $1}' | sort -u \
    | grep -Ev '^(/usr/lib/|/System/Library/)' | grep -Ev "$2" || true)"
  [ -z "$bad" ] || fail "$(basename "$1") links non-system libraries: $bad"
}
check_deps "$exe" '^@rpath/libpdfium\.dylib$'
check_deps "$pdfium" '^@rpath/libpdfium\.dylib$|^\./libpdfium\.dylib$'
others="$(find "$app/Contents" -type f \( -name '*.dylib' -o -name '*.so' \) ! -path "$pdfium")"
[ -z "$others" ] || fail "unexpected libraries in the bundle: $others"
otool -L "$exe" | grep -E 'pdfium|curl'
echo "rpath: $(rpaths "$exe" | tr '\n' ' ')"
lipo -archs "$exe"

# ---- ad-hoc signature (same as the Electron afterPack hook) ----
step "Ad-hoc sign"
codesign --force --deep --sign - --timestamp=none "$app"
codesign --verify --deep --strict --verbose=2 "$app"

if [ "$smoke" = 1 ]; then
  step "Smoke test: screenshot mode from the packaged bundle"
  scratch="$(mktemp -d)"
  mkdir -p "$scratch/userData"
  SHIBA_USER_DATA_DIR="$scratch/userData" SHIBA_HEARTBEAT_PORT=0 SHIBA_SCREENSHOT="$scratch/shot.png" \
    "$exe" -ApplePersistenceIgnoreState YES >"$scratch/log.txt" 2>&1 || { cat "$scratch/log.txt"; fail "app exited with an error"; }
  "$lsregister" -u "$app" >/dev/null 2>&1 || true
  [ -s "$scratch/shot.png" ] || { cat "$scratch/log.txt"; fail "no screenshot written"; }
  echo "screenshot: $(sips -g pixelWidth -g pixelHeight "$scratch/shot.png" | tail -2 | awk '{print $2}' | tr '\n' 'x' | sed 's/x$//')"
  rm -rf "$scratch"
fi

[ "$dmg" = 1 ] || { echo "app: $app"; exit 0; }

# ---- DMG: the app plus an /Applications link ----
step "DMG"
mkdir -p "$dist"
dmg_path="$dist/$app_name-$version-$arch_label.dmg"
dmg_src="$build/dmg-src"
rm -rf "$dmg_src"
mkdir -p "$dmg_src"
ditto "$app" "$dmg_src/$app_name.app"
ln -s /Applications "$dmg_src/Applications"
rm -f "$dmg_path"
hdiutil create -quiet -volname "$app_name" -srcfolder "$dmg_src" -fs HFS+ -format UDZO -ov "$dmg_path"
"$lsregister" -u "$dmg_src/$app_name.app" >/dev/null 2>&1 || true
rm -rf "$dmg_src"

step "Verify DMG"
mnt="$(mktemp -d)"
hdiutil attach -quiet -readonly -nobrowse -noautoopen -mountpoint "$mnt" "$dmg_path"
detach() { hdiutil detach -quiet "$mnt" 2>/dev/null || hdiutil detach -quiet -force "$mnt" || true; rmdir "$mnt" 2>/dev/null || true; }
ok=1
[ -d "$mnt/$app_name.app" ] || { echo "app missing in DMG" >&2; ok=0; }
[ "$(readlink "$mnt/Applications")" = "/Applications" ] || { echo "Applications link missing in DMG" >&2; ok=0; }
touch "$mnt/.write-test" 2>/dev/null && { echo "DMG is writable" >&2; rm -f "$mnt/.write-test"; ok=0; }
codesign --verify --deep --strict "$mnt/$app_name.app" || ok=0
"$lsregister" -u "$mnt/$app_name.app" >/dev/null 2>&1 || true
detach
[ "$ok" = 1 ] || fail "DMG verification failed"

step "Done"
echo "app: $app ($(du -sh "$app" | cut -f1))"
echo "dmg: $dmg_path ($(du -h "$dmg_path" | cut -f1))"
