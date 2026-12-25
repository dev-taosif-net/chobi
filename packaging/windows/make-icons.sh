#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Redraws the Windows artwork from the logo: chobi.ico (chobi.exe, installer) and the two
# installer pictures. The results are committed; run this only when the logo changes.
# Needs rsvg-convert, ImageMagick 7 and, for the .ico, Python 3.
set -euo pipefail
cd "$(dirname "$0")"

logo=../linux/io.github.dev_taosif_net.Chobi.svg
tmp="$(mktemp -d ./tmp.XXXXXX)"  # relative: Windows tools read it too
trap 'rm -rf "$tmp"' EXIT

# Up to 32 px the logo gets a heavier frame and fills more of the square, or the frame blurs
# into the background. Same numbers as theme::paintLogo().
cat > "$tmp/small.svg" <<'SVG'
<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128" viewBox="0 0 128 128">
  <rect x="6" y="12" width="116" height="104" rx="20" fill="#1f2937" stroke="#0ea5a4" stroke-width="11"/>
  <path d="M52 38 L92 64 L52 90 Z" fill="#f59e0b" stroke="#f59e0b" stroke-width="5" stroke-linejoin="round"/>
</svg>
SVG

sizes=(16 20 24 32 40 48 64 96 128 256)
for s in "${sizes[@]}"; do
  if (( s <= 32 )); then svg="$tmp/small.svg"; else svg="$logo"; fi
  rsvg-convert -w "$s" -h "$s" "$svg" -o "$tmp/$s.png"
  magick "$tmp/$s.png" -depth 8 "RGBA:$tmp/$s.rgba"
done

# Plain 32-bit bitmaps, PNG only for 256 px: old readers of .ico files know nothing newer.
python3 - "$tmp" chobi.ico "${sizes[@]}" <<'PY'
import struct, sys
from pathlib import Path

tmp, out, sizes = Path(sys.argv[1]), Path(sys.argv[2]), [int(s) for s in sys.argv[3:]]
images = []
for s in sizes:
    if s == 256:
        images.append((tmp / f"{s}.png").read_bytes())
        continue
    rgba = (tmp / f"{s}.rgba").read_bytes()
    rows = [rgba[y * s * 4:(y + 1) * s * 4] for y in reversed(range(s))]
    pixels = b"".join(bytes((r[i + 2], r[i + 1], r[i], r[i + 3])) for r in rows for i in range(0, s * 4, 4))
    mask = bytes((s + 31) // 32 * 4 * s)
    images.append(struct.pack("<IiiHHIIiiII", 40, s, s * 2, 1, 32, 0, len(pixels), 0, 0, 0, 0) + pixels + mask)
offset = 6 + 16 * len(sizes)
data = struct.pack("<HHH", 0, 1, len(sizes))
for s, image in zip(sizes, images):
    data += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(image), offset)
    offset += len(image)
out.write_bytes(data + b"".join(images))
PY

# Installer pictures, at twice Inno Setup's base sizes (164x314 and 55x55) for high-DPI screens.
rsvg-convert -w 200 -h 200 "$logo" -o "$tmp/large.png"
magick -size 328x628 gradient:'#15222c-#101922' \
  \( -size 700x700 radial-gradient:'rgba(23,148,141,0.55)-rgba(23,148,141,0)' \) \
  -geometry +10-330 -composite "$tmp/large.png" -geometry +64+190 -composite \
  -alpha off -type TrueColor BMP3:installer-large.bmp
rsvg-convert -w 110 -h 110 "$logo" -o "$tmp/header.png"
magick -size 110x110 xc:white "$tmp/header.png" -composite -alpha off -type TrueColor \
  BMP3:installer-small.bmp
