#!/bin/sh
# package.sh <output folder> [built program]: the zip for the card's root (no game data, no game code)
set -e
[ $# -ge 1 ] || { echo "usage: $0 <output folder> [built program]" >&2; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$HERE/../..; mkdir -p "$1"; OUT=$(cd "$1" && pwd)
BIN=${2:-$ROOT/build/pandory/ultracombo.stripped}; T=$(mktemp -d); S=$T/ultracombo; G=$S/pandory/ultracombo
mkdir -p "$G/licenses" "$S/roms_pandory/scripts"
cp "$BIN" "$G/ultracombo"; cp "$HERE/README.txt" "$G/"; cp "$ROOT/LICENSE" "$G/LICENSE.txt"
(cd "$ROOT/src/third_party" && find . -type f \( -iname 'licen*' -o -iname 'copying*' \)) | while read -r F; do
    cp "$ROOT/src/third_party/$F" "$G/licenses/$(echo "${F#./}" | tr '/' '-' | sed 's/\.txt$//').txt"
done
# miniz has its licence at the end of its header only
sed -n '/Copyright 2013-2014 RAD/,/THE SOFTWARE\./p' "$ROOT/src/third_party/libchdr/deps/miniz-3.1.2/miniz.c" | sed '/^ \*\*\*/q' > "$G/licenses/miniz.txt"
cp "$HERE/ultracombo.sh" "$S/roms_pandory/scripts/"
sed -e 's/^GAME=.*/GAME=ki2; NAME=ultracombo2/' -e '2s/(Killer Instinct)/(Killer Instinct 2)/' "$HERE/ultracombo.sh" > "$S/roms_pandory/scripts/ultracombo2.sh"
chmod 755 "$G/ultracombo" "$S"/roms_pandory/scripts/*.sh; chmod 644 "$G"/*.txt "$G/licenses/"*
rm -f "$OUT/ultracombo.zip"; (cd "$T" && zip -q -r -X "$OUT/ultracombo.zip" ultracombo); rm -rf "$T"
echo "$OUT/ultracombo.zip"
