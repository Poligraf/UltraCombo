ULTRACOMBO FOR PANDORY DX
Killer Instinct (the 1994 arcade game), recompiled. Upstream: https://github.com/thefixinhixon/UltraCombo

WHAT YOU MUST ADD
The game itself is not in this package, and the program does nothing without it. You need MAME's set "kinst"
(kinst.zip and kinst.chd) and a Linux PC. There, from the source of this port, run once:
    ports/pandory/make_game.sh kinst.zip kinst.chd output
and copy the "pandory" folder from "output" onto the root of the card. It fills <card>/pandory/ultracombo/run/ with
the ROMs, kinst.raw (the disk) and ki1-code.so (the game's code, made from your own files: do not pass it on).
Killer Instinct 2 is not supported by this package.

START
Start "ultracombo" from the scripts list. The arcade board's own start-up takes a while and is slow at first.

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
  ultracombo.log   what happened, with frame timing; make an empty file "nolog" to stop it
  ki1.ini          settings; delete it to go back to the defaults
  saves/           the game's own settings and scores, and save states

SWITCHES (in ultracombo.sh)
  ULTRACOMBO_FRAMESKIP=0               draw every picture
  ULTRACOMBO_SCALE=integer|fit|stretch picture size
  ULTRACOMBO_VBLANK=0                  the arcade's own 58.96 Hz instead of the display's rate
  ULTRACOMBO_PROFILE=1                 frame timing in the log
  ULTRACOMBO_SOUND_THREAD=0            sound on the same core as the game (slower)

SCREENS: 640x480 (2x), 1280x720 (3x), 1024x600 (2x) and 336x240 (1x) show whole pixels. 384x224: not supported (the
picture would have to shrink).

LICENCE: see LICENSE.txt and licenses/. Built with Linaro GCC 6.3.1 against SDL 2.0.7. Not affiliated with the owners of
Killer Instinct.
