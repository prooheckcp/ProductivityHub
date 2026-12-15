#!/bin/bash
# Regenerates every packaged app icon from the repo's source icon
# (build/icon.png, 1024x1024: the same file electron-builder used).
#
#   macOS    native/packaging/macos/AppIcon.icns
#   Windows  native/packaging/windows/shiba-track.ico (PNG-compressed entries)
#   Linux    native/packaging/linux/icons/hicolor/<N>x<N>/apps/shiba-track.png
#
# macOS only (sips, iconutil). The outputs are committed, so builds on other
# platforms never need to run this.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
src="${1:-$repo/build/icon.png}"
[ -f "$src" ] || { echo "source icon not found: $src" >&2; exit 1; }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

resize() { # <size> <out>
  sips -z "$1" "$1" "$src" --out "$2" >/dev/null
}

# ---- macOS .icns ----
iconset="$work/AppIcon.iconset"
mkdir -p "$iconset"
# macOS gets the artwork in Apple's icon shape; a plain square is drawn shrunk
# inside a grey tile on macOS 26.
clang -fobjc-arc -framework AppKit -framework QuartzCore "$here/macos/tools/shape_icon.m" -o "$work/shape_icon"
"$work/shape_icon" "$src" "$work/shaped.png"
for s in 16 32 128 256 512; do
  sips -z "$s" "$s" "$work/shaped.png" --out "$iconset/icon_${s}x${s}.png" >/dev/null
  sips -z $((s * 2)) $((s * 2)) "$work/shaped.png" --out "$iconset/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$iconset" -o "$here/macos/AppIcon.icns"

# ---- Linux hicolor PNGs ----
for s in 16 24 32 48 64 128 256 512; do
  d="$here/linux/icons/hicolor/${s}x${s}/apps"
  mkdir -p "$d"
  resize "$s" "$d/shiba-track.png"
done

# ---- Windows .ico (PNG entries, Vista and later) ----
ico_pngs=()
for s in 16 24 32 48 64 128 256; do
  resize "$s" "$work/ico_$s.png"
  ico_pngs+=("$work/ico_$s.png")
done
python3 -I - "$here/windows/shiba-track.ico" "${ico_pngs[@]}" <<'PY'
import struct, sys
out, pngs = sys.argv[1], sys.argv[2:]
blobs = [open(p, "rb").read() for p in pngs]
def size(b):  # PNG IHDR width/height
    return struct.unpack(">II", b[16:24])
header = struct.pack("<HHH", 0, 1, len(blobs))
offset = 6 + 16 * len(blobs)
entries, data = b"", b""
for b in blobs:
    w, h = size(b)
    entries += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(b), offset + len(data))
    data += b
open(out, "wb").write(header + entries + data)
PY

echo "icons written under $here"
