#!/bin/bash
# build-games.sh KIT ROM_FOLDER: KIT holds source/, sdk/ and package/ (the program and its launchers); the files for the
# card end up in KIT/output. Every game found in ROM_FOLDER is made: kinst.zip + kinst.chd, kinst2.zip + kinst2.chd.
# It installs nothing: when tools are missing it shows the command that installs them.
set -u
KIT=$(cd "$1" && pwd) || exit 1; ROMS=$(cd "$2" && pwd) || exit 1

missing() {
    for T in gcc make pkg-config python3 unzip; do command -v $T >/dev/null || return 0; done
    ! pkg-config --exists sdl2
}
if missing; then
    echo
    echo "ONE-TIME STEP: a few free tools are missing in Ubuntu."
    echo "  1. Open \"Ubuntu\" from the Windows Start menu."
    echo "  2. Copy the line below, paste it there (right-click pastes), press Enter, type your Ubuntu password:"
    echo
    echo "sudo apt update && sudo apt install -y gcc make libc6-dev pkg-config libsdl2-dev python3 unzip"
    echo
    echo "  3. When it has finished, close Ubuntu and double-click \"Build UltraCombo (Windows).bat\" again."
    exit 1
fi

has() { unzip -Z1 "$1" 2>/dev/null | grep -qx "$2"; }
Z1=; Z2=
while IFS= read -r Z; do
    if has "$Z" ki-l15d.u98; then Z1=$Z; elif has "$Z" ki2-l14.u98; then Z2=$Z; fi
done < <(find "$ROMS" -type f -iname '*.zip')
C1=$(find "$ROMS" -type f -iname 'kinst.chd' | head -1)
C2=$(find "$ROMS" -type f -iname 'kinst2.chd' | head -1)

N=0; BAD=0
PGO=; [ -d "$KIT/pgo" ] && PGO=--profile   # recorded speed profiles, when the kit has them
game() { # name zip chd set launcher
    if [ -z "$2" ] && [ -z "$3" ]; then echo "$1: no files, left out"; return 1; fi
    if [ -z "$2" ]; then echo "$1: $4.zip is missing, or is not MAME's current \"$4\" set"; BAD=1; return 1; fi
    if [ -z "$3" ]; then echo "$1: $4.chd is missing"; BAD=1; return 1; fi
    echo; echo "== $1: making the game's files (several minutes) =="
    if sh "$KIT/source/ports/pandory/make_game.sh" "$2" "$3" "$KIT/output" --sdk "$KIT/sdk" $PGO ${PGO:+"$KIT/pgo"}; then N=$((N + 1)); return 0; fi
    echo "$1 FAILED"; BAD=1; return 1
}
DROP=
game "Killer Instinct" "$Z1" "$C1" kinst || DROP="$DROP ultracombo.sh"
game "Killer Instinct 2" "$Z2" "$C2" kinst2 || DROP="$DROP ultracombo2.sh"
if [ $N = 0 ]; then rm -rf "$KIT/output"; echo; echo "Nothing was made. README.txt lists the files that are needed."; exit 1; fi
cp -r "$KIT/package/." "$KIT/output/"
for L in $DROP; do rm -f "$KIT/output/roms_pandory/scripts/$L"; done
echo; echo "Made $N game(s)."
exit $BAD
