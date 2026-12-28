KILLER INSTINCT 1 and 2 ON THE PANDORY DX - how to get it running (Windows)

The game is not included. A Windows PC turns YOUR OWN game files into the files the Pandory needs. You do this once.

WHAT YOU NEED
  * A PC with Windows 10 or 11 (Intel or AMD), an internet connection, about 3 GB free.
  * The game files from MAME (not included, and we cannot send them):
        Killer Instinct     kinst.zip   and   kinst.chd
        Killer Instinct 2   kinst2.zip  and   kinst2.chd
    One game is enough.
  * The Pandory's SD card or USB stick, with about 1 GB free for both games.

STEPS
  1. Right-click the downloaded zip and choose "Extract All". Do not run anything from inside the zip.
  2. Put your game files into the "roms" folder.
  3. Double-click "Build UltraCombo (Windows).bat".
     If Windows says it protected your PC: "More info", then "Run anyway".
  4. FIRST TIME ONLY, two things may happen:
       a) It offers to install WSL/Ubuntu (Windows' own Linux). Answer Y. Restart Windows if asked. Ubuntu asks you to
          make up a user name and a password (nothing shows while you type the password). Close Ubuntu, do step 3 again.
       b) It says a few tools are missing and shows one line starting with "sudo apt". Open "Ubuntu" from the Start menu,
          paste that line there (right-click pastes), press Enter, type your password. When it has finished, close Ubuntu
          and do step 3 again.
  5. Wait until it says DONE. A folder opens with two folders in it: "pandory" and "roms_pandory".
  6. Copy BOTH folders onto the top level of the Pandory's SD card or USB stick. If Windows asks, merge the folders.
     Eject the card properly.
  7. On the Pandory, start "ultracombo" (Killer Instinct) or "ultracombo2" (Killer Instinct 2) from the scripts list.
     The arcade board's own start-up is slow for the first 15 seconds. That is normal.

BUTTONS
  Buttons 1 2 3 = punches, 4 5 6 = kicks. Start puts in a coin and starts. Both Start buttons together = menu (Quit is
  the last entry). The volume knob sets the volume.

IF IT DOES NOT WORK
  Take a picture or copy of the whole black window and send it with your report. "wrong files" means the zip is not the
  set of a current MAME.

WHAT STAYS ON YOUR PC
  The "output" folder (delete it after copying if you like) and Ubuntu with its tools. The files made from your games are
  for you only: do not pass them on.
