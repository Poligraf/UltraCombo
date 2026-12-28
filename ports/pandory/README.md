# UltraCombo on the Pandory DX

RK3128 (4 x Cortex-A7, 1.2 GHz), 256 MB, SDL 2.0.7, 640x480. Killer Instinct and Killer Instinct 2. The package holds no game data and no
code made from it; `make_game.sh` makes those on your PC from your own files.

## Build

    git clone --depth 1 --branch release-2.0.7 https://github.com/libsdl-org/SDL sdl207
    ports/pandory/build.sh sdl207/include /opt/pandorydx          # the program: build/pandory/ultracombo.stripped
    ports/pandory/package.sh dist                                 # dist/ultracombo.zip, for the card's root
    ports/pandory/make_game.sh kinst.zip kinst.chd out            # out/pandory: ROMs, disk image, ki1-code.so
    ports/pandory/make_game.sh kinst2.zip kinst2.chd out          # the same for Killer Instinct 2

    ports/pandory/builder/make-kit.sh dist                        # dist/UltraCombo-builder-windows.zip

The Windows builder (`builder/`) is what Windows users run: it does `make_game.sh` (with the speed profiles given to `make-kit.sh`, if any) inside WSL (Ubuntu) with the toolchain
packed beside it. It installs nothing itself; it shows the command when tools are missing.

`/opt/pandorydx` is a checkout of pandorydx-toolchain (Linaro GCC 6.3.1, the device's libraries).

## What is different from upstream

* **Memory through one window** (`mem_window()`, `REC_WINDOW` in `rec_gen.h`): the console's two RAMs are mapped a second time
  in one 1 GB range of addresses, so a load is a test and an access. Used by code compiled with `-DREC_WINDOW`. Pages are not
  marked dirty this way: no rewind, run-ahead or netplay in this build. Save states write everything and work.
* **Translator** (`recomp.c`): cycles counted in a local; an `ldl`/`ldr` pair becomes one unaligned read.
* **Sound board on its own core** (`dcs.c`): the board gets the same slices and commands in the same order, and the game waits
  only when it asks whether a command has been read and it has not. The samples are the same bit for bit.
* `pandory_frontend.c` replaces `frontend.c`, `video.c`, `shaders.c`, `picker.c`. Threads: display, game, sound board, SDL's audio.
  The game runs on the display's refresh (59.5 Hz, 1% fast, the sound resampled to match) or by the clock (`ULTRACOMBO_VBLANK=0`).

* The disk image is read ahead by a thread of its own (whole for Killer Instinct, 3 MB ahead for the bigger 2), and a save goes
  to memory first and to the card in the background: a slow card does not stop the game.
* The sound is played at 160% of the games' own level (+4 dB; their loudest sample is about a third of full scale), clamped.
  `ULTRACOMBO_VOLUME=100` is the original level.
* The game runs on core 3 and the sound board on core 2, away from the USB interrupts on core 0 (`ULTRACOMBO_PIN=0`: off).

## Controls

| | Player 1 | Player 2 |
|---|---|---|
| Quick, medium, fierce punch | A B C | K L M |
| Quick, medium, fierce kick | D E F | N O P |
| Joystick | arrows | PageUp PageDown Home End |
| Start (coin, then Start) | 1 | 2 |
| Coin | I (or 5) | 9 (or 6) |

1+2 or Start+Select: menu. Start held, then button 1 / 2 / 4: save / load / quit.

## Tests (on the PC, with your own files)

* `tests/unit_test.c`: button map, Start filter, shortcuts, picture placement, volume.
* `make_game.sh ... --profile DIR` uses a recorded profile (6 to 10% less time in the game's code, the same results). To record one,
  compile the translated `gen/*.c` with make_game.sh's flags plus `-fprofile-generate`, from a folder beside `gen` as
  `-c ../gen/x.c -o x.o`, link with `-lgcov -lc`, play it headless under qemu (`--headless FRAMES --script ...`), and put the
  `.gcda` files in `DIR/ki1` or `DIR/ki2`. They belong to one exact translation of your ROMs: keep them to yourself.
* `make_game.sh ... --host`, `tests/build_host.sh PROG`, then `tests/check_buttons.py PROG GAMEDIR STATE [ki2]` (each cabinet button
  against the arcade's button, by the machine's state hash) and `tests/check_scaling.py` (every pixel).
  STATE: `ultracombo-dist --headless 2800 --script "$(cat tools/regress-ki1.txt)" --save-at 2800 FILE`.
* `tests/sound_thread_test.sh`: 24 repeats, slowed board, one core, ThreadSanitizer, 50 starts and stops, a broken build.
