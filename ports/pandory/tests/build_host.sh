#!/bin/sh
# build_host.sh <output program> [compiler flags]: the Pandory front end for this PC (its SDL2), with the test hooks
set -e
HERE=$(cd "$(dirname "$0")" && pwd); R=$HERE/../../..; OUT=$1; shift; T=$(mktemp -d)
python3 "$R/tools/embed.py" "$T/rec_headers.c" rec_abi_h="$R/src/rec_abi.h" rec_gen_h="$R/src/rec_gen.h" adsp_core_h="$R/src/adsp_core.h"
echo 'const char uc_version[] = "test";' > "$T/version.c"
C=$R/src/third_party/libchdr
L=$(tr '\n' ' ' < "$HERE/../sources.cmake" | sed 's/.*UC_SOURCES//; s/).*//')
for f in $L; do echo "$R/src/$f.c"; done > "$T/list"
printf '%s\n' "$T/rec_headers.c" "$T/version.c" "$HERE/../pandory_frontend.c" "$R/src/third_party/libchdr_all.c" >> "$T/list"
xargs -P 8 -I{} sh -c 'f=$1; t=$2; shift 2; gcc -O2 -g -w -DPANDORY -DUC_TEST "$@" -c "$f" -o "$t/$(basename "$f" .c).o"' _ {} "$T" $(pkg-config --cflags sdl2) \
    -I"$R/src" -I"$HERE/.." -I$C/include -I$C/deps/lzma-26.02/include -I$C/deps/miniz-3.1.2 -I$C/deps/zstd-1.5.7 "$@" < "$T/list"
gcc "$@" -o "$OUT" "$T"/*.o $(pkg-config --libs sdl2) -lm -ldl -lpthread
rm -r "$T"
