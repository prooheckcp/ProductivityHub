#!/bin/bash
# Builds the shipping Linux packages: a .deb (CPack) and an AppImage (linuxdeploy).
#
#   native/packaging/linux/package.sh [--tests] [--build-dir <dir>] [--no-deb] [--no-appimage]
#
# Output in native/dist/:
#   shiba-track_<version>_<arch>.deb
#   Shiba_Track-<version>-<arch>.AppImage
#
# Needs: CMake, a C++20 compiler, the dev packages listed in
# .github/workflows/native.yml, dpkg-dev (dpkg-shlibdeps) for the .deb, and
# network access the first time (linuxdeploy is downloaded into the build dir
# unless LINUXDEPLOY points at a copy).
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
native="$(cd "$here/../.." && pwd)"
repo="$(cd "$native/.." && pwd)"

tests=0
deb=1
appimage=1
build="$native/build/packaging"
while [ $# -gt 0 ]; do
  case "$1" in
    --tests) tests=1 ;;
    --no-deb) deb=0 ;;
    --no-appimage) appimage=0 ;;
    --build-dir) build="$(mkdir -p "$2" && cd "$2" && pwd)"; shift ;;
    -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done

step() { printf '\n==> %s\n' "$*"; }
fail() { echo "error: $*" >&2; exit 1; }

step "Configure ($build)"
export CCACHE_BASEDIR="$repo"
cmake -S "$native" -B "$build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DSHIBA_RELEASE_IDENTITY=ON \
  -DSHIBA_BUILD_TESTS="$([ "$tests" = 1 ] && echo ON || echo OFF)"

step "Build"
jobs="${JOBS:-3}"
if [ "$tests" = 1 ]; then
  cmake --build "$build" -j"$jobs"
else
  cmake --build "$build" -j"$jobs" --target ShibaTrack
fi

version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
arch="$(uname -m)"
dist="$native/dist"
mkdir -p "$dist"

# Only system libraries plus our libpdfium.so (found through RPATH=$ORIGIN).
step "Check linked libraries"
ldd "$build/app/shiba-track" | tee "$build/ldd.txt"
grep -q 'not found' "$build/ldd.txt" && fail "unresolved libraries"
grep -Eq 'libpdfium\.so => .*/app/libpdfium\.so' "$build/ldd.txt" || fail "libpdfium.so not loaded from the app folder"

if [ "$deb" = 1 ]; then
  step "DEB"
  (cd "$build" && cpack -G DEB -B "$build/cpack")
  debfile="$(ls "$build"/cpack/*.deb | head -n1)"
  dpkg-deb --info "$debfile"
  dpkg-deb --contents "$debfile" | grep -E 'shiba-track(\.desktop)?$|libpdfium\.so$|hicolor/256x256' \
    || fail "package is missing files"
  cp "$debfile" "$dist/"
fi

if [ "$appimage" = 1 ]; then
  step "AppImage"
  appdir="$build/AppDir"
  rm -rf "$appdir"
  DESTDIR= cmake --install "$build" --component shiba --prefix "$appdir/usr"

  linuxdeploy="${LINUXDEPLOY:-$build/tools/linuxdeploy-$arch.AppImage}"
  if [ ! -x "$linuxdeploy" ]; then
    mkdir -p "$(dirname "$linuxdeploy")"
    curl -fsSL -o "$linuxdeploy" \
      "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$arch.AppImage"
    chmod +x "$linuxdeploy"
  fi

  # Our own AppRun: the real executable lives in usr/lib/shiba-track next to
  # libpdfium.so and assets/ (it finds assets through /proc/self/exe).
  cat >"$build/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
export LD_LIBRARY_PATH="$HERE/usr/lib:$HERE/usr/lib/shiba-track${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$HERE/usr/lib/shiba-track/shiba-track" "$@"
EOF
  chmod +x "$build/AppRun"

  # No FUSE on CI runners: run linuxdeploy extracted.
  export APPIMAGE_EXTRACT_AND_RUN=1
  export LINUXDEPLOY_OUTPUT_VERSION="$version"
  export OUTPUT="$dist/Shiba_Track-$version-$arch.AppImage"
  rm -f "$OUTPUT"
  "$linuxdeploy" --appdir "$appdir" \
    --deploy-deps-only "$appdir/usr/lib/shiba-track/shiba-track" \
    --deploy-deps-only "$appdir/usr/lib/shiba-track/libpdfium.so" \
    --desktop-file "$appdir/usr/share/applications/shiba-track.desktop" \
    --icon-file "$here/icons/hicolor/256x256/apps/shiba-track.png" \
    --custom-apprun "$build/AppRun" \
    --output appimage
  [ -f "$OUTPUT" ] || fail "AppImage not written"
fi

step "Done"
ls -lh "$dist"
