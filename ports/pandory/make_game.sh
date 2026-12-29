#!/bin/sh
# make_game.sh <your ROM zip or folder> <your kinst.chd or kinst2.chd> <output folder> [--sdk <toolchain checkout>] [--profile <folder>] [--host]
#
# Makes, on your PC and from your own Killer Instinct or Killer Instinct 2 files (MAME's "kinst" and "kinst2"), what the
# program needs on the device: the game's code translated and compiled for the Pandory DX (ki1-code.so or ki2-code.so), the
# disk as a plain image, and the ROMs. Which game it is comes from the ROMs. Run it once for each game, into the same folder.
# Copy the pandory folder it leaves in the output folder onto the root of the card, over the one from ultracombo.zip.
# What it makes comes from your ROMs: it is for you only, do not pass it on.
# --profile: a folder with ki1/ and ki2/, holding what gcc recorded (.gcda) while a module built with -fprofile-generate
# played the same game: about a tenth faster, the same results. See README.md.
# --host makes ki1-code.so for this PC instead (for the tests in tests/).
# Needs: gcc, make, pkg-config, SDL2 with its headers, python3, unzip, and the pandorydx-toolchain checkout.
set -e
SDK=/opt/pandorydx; HOST=0; N=0; PROFILE=
while [ $# -gt 0 ]; do
    case "$1" in
        --sdk) SDK=$2; shift;;
        --profile) PROFILE=$(cd "$2" && pwd) || exit 1; shift;;
        --host) HOST=1;;
        *) N=$((N + 1)); eval "A$N=\$1";;
    esac
    shift
done
[ $N -eq 3 ] || { sed -n '2,13p' "$0" >&2; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
for T in gcc make pkg-config python3 unzip; do command -v $T >/dev/null || { echo "$T is not installed" >&2; exit 1; }; done
pkg-config --exists sdl2 || { echo "SDL2's development files are not installed" >&2; exit 1; }
[ -e "$A1" ] || { echo "$A1 is not there" >&2; exit 1; }
[ -f "$A2" ] || { echo "$A2 is not there" >&2; exit 1; }
CC=$SDK/existing_toolchain_gcc_6.3.1_linaro/bin/arm-linux-gnueabihf-gcc
CFLAGS="-O2 -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard"
[ $HOST = 0 ] || { CC=gcc; CFLAGS=-O1; }
command -v "$CC" >/dev/null || { echo "$CC is not there: give the toolchain's folder with --sdk" >&2; exit 1; }
CHD=$(cd "$(dirname "$A2")" && pwd)/$(basename "$A2")
mkdir -p "$A3"; OUT=$(cd "$A3" && pwd)/pandory/ultracombo/run
[ $HOST = 0 ] || OUT=$(cd "$A3" && pwd)
mkdir -p "$OUT"
W=$(mktemp -d "$OUT/work.XXXXXX"); trap 'rm -rf "$W"' EXIT; trap 'exit 1' INT TERM HUP

in_set() { if [ -d "$A1" ]; then [ -f "$A1/$1" ]; else unzip -Z1 "$A1" | grep -qx "$1"; fi; }
if in_set ki2-l14.u98; then
    ID=ki2; SET=kinst2; BOOT=ki2-l14.u98
    ROMS="$BOOT ki2_l1.u10 ki2_l1.u11 ki2_l1.u12 ki2_l1.u13 ki2_l1.u33 ki2_l1.u34 ki2_l1.u35 ki2_l1.u36"
else
    ID=ki1; SET=kinst; BOOT=ki-l15d.u98
    ROMS="$BOOT u10-l1 u11-l1 u12-l1 u13-l1 u33-l1 u34-l1 u35-l1 u36-l1"
fi
echo "game: $ID ($SET)"
echo "1/5 the ROMs"
for R in $ROMS; do
    if [ -d "$A1" ]; then cp "$A1/$R" "$OUT/$R" || { echo "$R is not in $A1" >&2; exit 1; }
    else unzip -q -o -j "$A1" "$R" -d "$OUT" || { echo "$R is not in $A1 (the set \"$SET\" of a current MAME has it)" >&2; exit 1; }; fi
done
python3 - "$OUT" $ROMS <<'P'
import sys, zlib
want = {'ki-l15d.u98':0x7b65ca3d,'u10-l1':0xb6cc155f,'u11-l1':0x0b5e05df,'u12-l1':0xd05ce6ad,'u13-l1':0x7d0954ea,
        'u33-l1':0x8bbe4f0c,'u34-l1':0xb2e73603,'u35-l1':0x0aaef4fc,'u36-l1':0x0577bb60,
        'ki2-l14.u98':0x27d0285e,'ki2_l1.u10':0xfdf6ed51,'ki2_l1.u11':0xf9e70024,'ki2_l1.u12':0x2994c199,'ki2_l1.u13':0x3fe6327b,
        'ki2_l1.u33':0x6f4dcdcf,'ki2_l1.u34':0x5db48206,'ki2_l1.u35':0x7245ce69,'ki2_l1.u36':0x8920acbb}
want = {n: want[n] for n in sys.argv[2:]}
bad = [f'{n}: CRC32 {c:08x}, expected {w:08x}' for n, w in want.items() for c in [zlib.crc32(open(f'{sys.argv[1]}/{n}', 'rb').read())] if c != w]
if bad: sys.exit('wrong files:\n  ' + '\n  '.join(bad))
P

echo "2/5 the program for this PC, which reads the game"
make -s -C "$ROOT" -j "$(nproc)" ultracombo-dist > "$W/make.log" 2>&1 || { tail -20 "$W/make.log" >&2; exit 1; }
P=$ROOT/ultracombo-dist
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
# The program must start here, or every later step fails with a message that says nothing ("Exec format error", seen on
# Windows with WSL1). Say what is wrong in plain words and stop.
if ! "$P" --version >/dev/null 2>"$W/self.log"; then
    echo "The program that reads the game was built, but this PC's Linux cannot start it: $(tail -1 "$W/self.log")" >&2
    if grep -qi microsoft /proc/version 2>/dev/null && ! grep -qi wsl2 /proc/version 2>/dev/null; then
        echo "This is WSL1 (Windows' older Linux layer, used when virtualization is switched off). Switch virtualization on in the" >&2
        echo "PC's BIOS/UEFI (Intel VT-x or AMD SVM / \"SVM Mode\"), restart, and run the installer again: it then uses WSL2," >&2
        echo "which can run this program. To make the installer start over: wsl --unregister kiwilaser-build" >&2
    fi
    exit 1
fi

echo "3/5 the disk"
if [ $HOST = 0 ]; then
    "$P" --game $ID --data-dir "$W" --disk "$CHD" --write-raw "$W/$SET.raw" > "$W/raw.log" 2>&1 || { tail -5 "$W/raw.log" >&2; exit 1; }
    mv "$W/$SET.raw" "$OUT/$SET.raw"
fi

echo "4/5 the game's code: read and translate"
mkdir "$W/gen"
(cd "$W" && KI2_NOREC=1 KI2_DUMP_AT=900 "$P" --game $ID --data-dir "$W" --rom "$OUT/$BOOT" --sound "$OUT" --disk "$CHD" \
    --settings "$W/s" --headless 900 > snap.log 2>&1 && [ -s ram0.bin ] &&
 "$P" --game $ID --data-dir "$W" --rom "$OUT/$BOOT" --sound "$OUT" --disk "$CHD" --settings "$W/s" \
    --recomp ram0.bin ram2.bin gen > recomp.log 2>&1) || { tail -5 "$W"/snap.log "$W"/recomp.log >&2; exit 1; }
cp "$ROOT/src/rec_gen.h" "$ROOT/src/rec_abi.h" "$ROOT/src/adsp_core.h" "$W/gen/"

echo "5/5 the game's code: compile (a minute or two)"
set --   # the profile's flags, kept apart from CFLAGS: its folder may have spaces in its name
if [ -n "$PROFILE" ] && [ $HOST = 0 ]; then
    ls "$PROFILE/$ID"/*.gcda >/dev/null || exit 1
    set -- "-fprofile-use=$PROFILE/$ID" -fprofile-correction -Werror=coverage-mismatch
fi
mkdir "$W/obj"; cd "$W/obj"   # gcc finds a function's profile by the object's name and the source's path as given here
for F in ../gen/*.c; do basename "$F" .c; done | xargs -P "$(nproc)" -I{} "$CC" $CFLAGS "$@" -DREC_MODULE -DREC_WINDOW -fPIC -w -fno-strict-aliasing \
    -fno-stack-protector -fvisibility=hidden -I../gen -c ../gen/{}.c -o {}.o || { echo "compiling failed: send the lines above" >&2; exit 1; }
"$CC" -shared -nostdlib -s -o "$OUT/$ID-code.so" *.o -lgcc
cd "$ROOT"
if [ $HOST = 1 ]; then ln -sf "$CHD" "$OUT/$SET.chd"; fi
echo "done: $OUT"
[ $HOST = 1 ] || echo "copy $(dirname "$(dirname "$OUT")") onto the root of the card"
