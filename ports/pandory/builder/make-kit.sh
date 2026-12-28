#!/bin/sh
# make-kit.sh <output folder> [toolchain checkout] [built program] [profiles]: UltraCombo-builder-windows.zip (no game files)
# profiles: a folder with ki1/ and ki2/ of recorded .gcda counts (make_game.sh --profile); they are packed, never committed.
set -e
[ $# -ge 1 ] || { echo "usage: $0 <output folder> [toolchain checkout] [built program] [profiles]" >&2; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../../.." && pwd); mkdir -p "$1"; OUT=$(cd "$1" && pwd)
SDK=${2:-/opt/pandorydx}; BIN=${3:-$ROOT/build/pandory/ultracombo.stripped}; TC=existing_toolchain_gcc_6.3.1_linaro
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; K=$T/UltraCombo-builder; IN=$T/in
mkdir -p "$K/builder" "$K/roms" "$IN/source" "$IN/sdk" "$IN/package"
(cd "$ROOT" && git ls-files -z | xargs -0 cp --parents -t "$IN/source")
# the compiler, without what C does not need
(cd "$SDK" && tar -cf - --exclude="$TC/share" --exclude='cc1plus*' --exclude='f951*' --exclude='lto1*' --exclude='*gdb*' --exclude='*gfortran*' \
    --exclude='*g++*' --exclude='*c++*' --exclude='libstdc++*' --exclude='libgfortran*' --exclude='libasan*' --exclude='libubsan*' "$TC") | tar -xf - -C "$IN/sdk"
"$HERE/../package.sh" "$T/p" "$BIN" > /dev/null
unzip -q "$T/p/ultracombo.zip" -d "$T/u"; cp -r "$T/u/ultracombo/." "$IN/package/"
PGO=
if [ -n "${4:-}" ]; then
    for G in ki1 ki2; do ls "$4/$G"/*.gcda > /dev/null || exit 1; mkdir -p "$IN/pgo/$G"; cp "$4/$G"/*.gcda "$IN/pgo/$G/"; done
    PGO=pgo
fi
tar -C "$IN" -czf "$K/builder/kit.tar.gz" source sdk package $PGO
cp "$HERE/windows.ps1" "$HERE/windows-run.sh" "$K/builder/"
sed 's/\r*$/\r/' "$HERE/Build UltraCombo (Windows).bat" > "$K/Build UltraCombo (Windows).bat"
sed 's/\r*$/\r/' "$HERE/README.txt" > "$K/README.txt"
printf 'Put kinst.zip + kinst.chd and/or kinst2.zip + kinst2.chd here.\r\n' > "$K/roms/PUT YOUR GAME FILES HERE.txt"
cp "$ROOT/LICENSE" "$K/LICENSE.txt"
rm -f "$OUT/UltraCombo-builder-windows.zip"; (cd "$T" && zip -q -r -X "$OUT/UltraCombo-builder-windows.zip" UltraCombo-builder)
echo "$OUT/UltraCombo-builder-windows.zip"
