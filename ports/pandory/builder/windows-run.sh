#!/bin/bash
# Run by windows.ps1 inside WSL: the kit is unpacked on the Linux side (much faster than on the Windows drive), built there,
# the result copied back beside the kit, and the Linux copy removed. windows-run.sh KIT_FOLDER ROM_FOLDER (WSL paths)
set -u
WINKIT=$1; ROMS=$2
W=$(mktemp -d "$HOME/ultracombo-builder.XXXXXX") || exit 1
trap 'rm -rf "$W"' EXIT
trap 'exit 1' INT TERM HUP
echo "Unpacking the builder ..."
tar -xzf "$WINKIT/builder/kit.tar.gz" -C "$W" || exit 1
bash "$W/source/ports/pandory/builder/build-games.sh" "$W" "$ROMS"
RC=$?
if [ -d "$W/output" ]; then
    echo "Copying the result back to Windows (large files; a few minutes) ..."
    mkdir -p "$WINKIT/output" && cp -r "$W/output/." "$WINKIT/output/" || { echo "the copy failed: is the drive full?"; RC=1; }
fi
exit $RC
