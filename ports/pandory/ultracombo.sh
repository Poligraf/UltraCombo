#!/bin/sh
# UltraCombo (Killer Instinct) for Pandory DX. Lives in <card>/roms_pandory/scripts/; the program is in <card>/pandory/ultracombo/.
BIN_NAME="ultracombo"
GAME=ki1; NAME=ultracombo   # ultracombo2.sh is this script for Killer Instinct 2
GAME_DIR=""
for DIR in \
    "/media/usb0/pandory/ultracombo" \
    "/media/sdcard/pandory/ultracombo" \
    "/mnt/sdcard/pandory/ultracombo" \
    "/media/mmcblk1p1/pandory/ultracombo"
do
    if [ -x "${DIR}/${BIN_NAME}" ]; then GAME_DIR="$DIR"; break; fi
done
if [ -z "$GAME_DIR" ]; then echo "ERROR: Could not find ${BIN_NAME}" >&2; exit 1; fi
cd "$GAME_DIR" || exit 1
for GOV in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    echo performance > "$GOV" 2>/dev/null
done
# No log normally. While a file called "debug" is in the game folder, <name of this script>.log is written there, with frame timing.
LOG=/dev/null; PROFILE=0
if [ -e "${GAME_DIR}/debug" ]; then LOG="${GAME_DIR}/${NAME}.log"; PROFILE=1; fi
echo "governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)" > "$LOG"
echo "stack limit: $(ulimit -s), $(grep -E 'MemAvailable|MemFree' /proc/meminfo 2>/dev/null | head -1)" >> "$LOG"
# Sound: the stock sound setup, then the stock card; SDL's "default" can be busy.
[ -x /usr/bin/av_config_hp.sh ] && /usr/bin/av_config_hp.sh --set-playback internal >/dev/null 2>&1
amixer cset name='Playback Path' 'HP' >/dev/null 2>&1
AUDIODEV=internal; export AUDIODEV
HOLD=""
for P in $(fuser /dev/snd/pcmC*p 2>/dev/null); do
    case "$P" in *[!0-9]*) continue;; esac
    HOLD="$HOLD $P($(cat "/proc/$P/comm" 2>/dev/null))"
done
echo "audio: /tmp/alsa_device.cfg = $(cat /tmp/alsa_device.cfg 2>/dev/null), AUDIODEV=$AUDIODEV, card held by:${HOLD:- nobody}" >> "$LOG"
# The cabinet's knob sets the volume. The program plays the games at 160% of their own level, which is low.
echo "volume: mixer at $(amixer cget name='Master Playback Volume' 2>/dev/null | sed -n 's/.*: values=//p')" >> "$LOG"
set -- ./"$BIN_NAME" --game $GAME --data-dir "$GAME_DIR" "$@"
# ULTRACOMBO_VOLUME=100 is the games' own level, 160 what is used without it (0 to 400; much more than 250 distorts).
# ULTRACOMBO_FRAMESKIP=0 draws every frame.
# ULTRACOMBO_SCALE=integer, fit or stretch overrides the menu's picture size.
# ULTRACOMBO_VBLANK=0 runs at the arcade's own 58.96 Hz by the clock, instead of on the display's refresh (59.5 Hz).
HOME="$GAME_DIR" \
ULTRACOMBO_PROFILE=$PROFILE \
    "$@" >> "$LOG" 2>&1
EXIT_CODE=$?
echo "${BIN_NAME} exit code: $EXIT_CODE (128 + n: killed by signal n)" >> "$LOG"
unset BIN_NAME GAME NAME GAME_DIR DIR GOV LOG PROFILE HOLD P
exit "$EXIT_CODE"
