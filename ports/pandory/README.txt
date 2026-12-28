ULTRACOMBO FOR PANDORY DX
Killer Instinct and Killer Instinct 2 (the arcade games), recompiled. Upstream: https://github.com/thefixinhixon/UltraCombo

WHAT YOU MUST ADD
The game itself is not in this package, and the program does nothing without it. You need MAME's "kinst" (kinst.zip and
kinst.chd) and/or "kinst2" (kinst2.zip and kinst2.chd), and a PC to turn them into the files for the card.

  WINDOWS: download UltraCombo-builder-windows.zip from the page this came from, extract it, put your files into its
  "roms" folder and double-click "Build UltraCombo (Windows).bat". Its README.txt has every step. When it says DONE, copy
  the two folders in "output" ("pandory" and "roms_pandory") onto the top level of the card. They include this program.

  LINUX: from the source of this port:
      ports/pandory/make_game.sh kinst.zip kinst.chd output
      ports/pandory/make_game.sh kinst2.zip kinst2.chd output
  and copy the "pandory" folder from "output" onto the top level of the card.

Either way <card>/pandory/ultracombo/run/ ends up with the ROMs, kinst.raw / kinst2.raw (the disks, 125 and 436 MB) and
ki1-code.so / ki2-code.so (the games' code, made from your own files: do not pass it on).

START
Start "ultracombo" (Killer Instinct) or "ultracombo2" (Killer Instinct 2) from the scripts list. The arcade board's own start-up takes a while and is slow at first.

CONTROLS                     Player 1        Player 2
  Quick, medium, fierce punch  A  B  C         K  L  M     (buttons 1 2 3)
  Quick, medium, fierce kick   D  E  F         N  O  P     (buttons 4 5 6)
  Joystick                     arrows          PageUp PageDown Home End
  Start (also puts in a coin)  1               2
  Select: a coin               I               9
  Menu                         both Start buttons together, or Start + Select
  Hold Start, then             button 1: save   button 2: load   button 4: quit
In the menu: joystick moves and changes, button 1 chooses, Start or Select closes. "Quit" is the last entry.
The volume knob sets the volume.

FILES IT MAKES (in pandory/ultracombo)
  ultracombo.log, ultracombo2.log   only while a file called "debug" is there: what happened, with frame timing
  ki1.ini, ki2.ini settings; delete it to go back to the defaults
  saves/           the game's own settings and scores, and save states

SWITCHES (in ultracombo.sh and ultracombo2.sh)
  ULTRACOMBO_VOLUME=160                how loud, in percent of the games' own level (160 is the normal setting)
  ULTRACOMBO_FRAMESKIP=0               draw every picture
  ULTRACOMBO_SCALE=integer|fit|stretch picture size
  ULTRACOMBO_VBLANK=0                  the arcade's own 58.96 Hz instead of the display's rate
  ULTRACOMBO_PROFILE=1                 frame timing in the log
  ULTRACOMBO_PIN=0                     let the system choose the cores
  ULTRACOMBO_SOUND_THREAD=0            sound on the same core as the game (slower)

SCREENS: 640x480 (2x), 1280x720 (3x), 1024x600 (2x) and 336x240 (1x) show whole pixels. 384x224: not supported (the
picture would have to shrink).

LICENCE: see LICENSE.txt and licenses/. Built with Linaro GCC 6.3.1 against SDL 2.0.7. Not affiliated with the owners of
Killer Instinct.
