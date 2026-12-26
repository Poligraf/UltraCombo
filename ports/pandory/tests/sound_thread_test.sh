#!/bin/bash
# Sound thread tests on the PC (playbook 12.14). Needs your own game files; prints PASS/FAIL lines.
#   sound_thread_test.sh DIR   with DIR holding: run.sh (starts a program on the game: PROG WORKDIR FRAMES args...),
#   prog slow broken tsan (builds: normal, -DUC_TEST_SLOW_SOUND=300, -DUC_TEST_BREAK_WAIT, -fsanitize=thread),
#   mod.so modt.so (game modules, modt with rec_dsp.c under -fsanitize=thread), fight.st (a state at frame 2800)
D=$(realpath "$1"); HERE=$(dirname "$(realpath "$0")"); I="$(cat "$HERE/../../../tools/regress-ki1.txt")"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy; W=$(mktemp -d); F=${FRAMES:-3300}; bad=0
one() { # name prog module thread [prefix...]
    local n=$1 p=$2 m=$3 t=$4; shift 4
    env KI2_SOUND_THREAD=$t KI2_NOCHECKPOINT=1 KI2_WAV=o.wav KI2_LOAD_MODULE=$D/$m "$@" timeout 55 $D/run.sh $D/$p $W/$n $F --load $D/fight.st --script "$I" > $W/$n.log 2>&1
    echo "rc=$? $(grep -o 'state hash [0-9a-f]*' $W/$n.log) $(md5sum < $W/$n/o.wav)" > $W/$n.res; }
check() { if [ "$(cat $W/$1.res)" = "$REF" ]; then echo "PASS $1"; else echo "FAIL $1: $(cat $W/$1.res)"; bad=1; fi; }
one ref prog mod.so 0; REF=$(cat $W/ref.res); echo "reference (no thread): $REF"; case $REF in "rc=0 state hash "*) ;; *) echo "FAIL no reference"; exit 1;; esac
for r in 1 2 3 4; do for i in 1 2 3 4 5 6; do one rep$r$i prog mod.so 1 & done; wait; done
for r in 1 2 3 4; do for i in 1 2 3 4 5 6; do cmp -s $W/rep$r$i.res $W/ref.res || check rep$r$i; done; done; echo "24 repeats: $(cat $W/rep*.res | sort -u | wc -l) different result(s)"
one slow slow mod.so 1 & one onecpu prog mod.so 1 taskset -c 0 & one slow1 slow mod.so 1 taskset -c 1 & one broken broken mod.so 1 &
(F=2900; one tsan tsan modt.so 1 TSAN_OPTIONS=halt_on_error=0) & wait
check slow; check onecpu; check slow1
grep -c "WARNING: ThreadSanitizer" $W/tsan.log | sed 's/^/race reports: /'; grep -q "state hash" $W/tsan.log && ! grep -q "WARNING: ThreadS" $W/tsan.log && echo "PASS tsan" || { echo "FAIL tsan"; grep -A12 "WARNING: ThreadS" $W/tsan.log | head -40; tail -n 3 $W/tsan.log; bad=1; }
if [ "$(cat $W/broken.res)" = "$REF" ]; then echo "FAIL the broken build was not noticed"; bad=1; else echo "PASS broken build noticed"; fi
n=0; for r in 1 2 3 4 5; do for i in 1 2 3 4 5 6 7 8 9 10; do (F=$((2801+i)); one ss$r$i prog mod.so 1) & done; wait; done; for f in $W/ss*.res; do grep -q "^rc=0 state" $f && n=$((n+1)); done; [ $n = 50 ] && echo "PASS 50 starts and stops" || { echo "FAIL $n of 50 starts"; bad=1; }
rm -rf "$W"; exit $bad
