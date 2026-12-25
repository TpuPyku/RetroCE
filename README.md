# RetroCE

NES (Dendy), Sega Mega Drive / Genesis, Master System and Game Gear games on the Lada Vesta head unit (Windows CE 6.0,
ARM, 800×480), a VestaHome add-on («Ретро-игры»). Made for the passengers in the back seats, so it also runs while
driving: it first asks «Вы пассажир?» (are you a passenger?) with a safety note — the driver must not play. One or two
USB gamepads through our own driver **VestaPad.dll** (the first pad plugged in is player 1, the second player 2), or the
touch buttons beside the picture (the steering wheel and its keys are not used). Saves (battery and save states) on
the card.

- Your own games go into a `ROMs` folder on the memory card, USB disk or built-in memory (`\SDMemory\ROMs`,
  `\USBDevice\ROMs`, `\SDMMC\ROMs`): NES (`*.nes`) into `ROMs\NES`, Sega (`*.md`, `*.bin`, `*.gen`, `*.smd`, `*.sms`,
  `*.gg`) into `ROMs\SEGA` (any one level of subfolders works). `tools/get_roms.py` fetches free homebrew games for testing (NES: 240p Test Suite, Thwaite,
  Nova the Squirrel; Mega Drive: 240p Test Suite, Minesweeper-MD, paper-io; Master System: Dragon Blaster) into
  `RetroCE/ROMs/NES`, `RetroCE/ROMs/SEGA` with a `README.txt` (authors, licences, sources); the installer puts them on
  the memory card so people see where ROMs go.
- The games are shown as a library: a tab for each console, six games on the screen in two columns, page arrows at the
  right. With internet each game gets its box art and a short description: box art from
  [libretro-thumbnails](https://github.com/libretro-thumbnails) (GitHub, or its jsDelivr mirror; found by the file's
  No-Intro name, such as `Castlevania (USA).nes`), text from Wikipedia (Russian, or English when there is no Russian
  article; CC BY-SA). For that the games' names are sent to those sites; `online=0` in `RetroCE.ini` turns it off.
  What was found is kept in a `media` folder beside the games and shown without internet too; your own BMP named
  after the game (any size) works as well (`media\<game>.bmp`), and so does your own text (`media\<game>.txt`, UTF-8).
- Gamepad buttons can be changed on screen («Кнопки»: from the game list, or «Кнопки геймпада» in the pause menu):
  tap a console button, press the pad button. For all games (`RetroCE.ini`) or, from a game, for that game only
  (`saves\<game>.pad` beside its saves).
- Gamepads: VestaPad.dll is a HID class driver for the unit's USB stack, any HID gamepad or joystick, up to four at a
  time (two are used; tested layout: PXN-9613, six-button Sega layout from its face and shoulder buttons). RetroCE
  registers it at every start (the unit forgets its registry at boot), so a pad plugged in before RetroCE started has
  to be plugged in again. A pad with a mode switch must be in its DirectInput («D») mode: in XInput («X») it is not a
  HID device and the driver is never asked. How it works: `docs/vestapad.md` (Russian).
- Build: `native\build.bat` (Visual Studio 2005) → `RetroCE\RetroCE.exe`, `RetroCE\RetroMD.exe`,
  `RetroCE\VestaPad.dll` (CE) and `RetroCEPC.exe`, `RetroMDPC.exe` (PC, read real gamepads through Windows HID);
  the Sega core alone: `native\md\build_md.bat`; tests: `native\test_retroce.bat`, `native\quality.bat`.
- How it is made, the cores' patches, the controls: `docs/port.md` (Russian).
- The source archive shipped with the programs (`RetroCE-src.zip`) and the licence files: `python tools/make_src.py`
  after the commit, into the build folder `RetroCE\`.

## Licences: why two programs

RetroCE is three licences in two executables, kept apart on purpose:

- **Our own code** (the window, controls, gamepad reading, sound, the cores' wrappers — the files that say so) is
  **MIT** (`LICENSE-MIT`), so it can be linked with either core.
- **RetroCE.exe** (NES) = our code + [QuickNES](https://github.com/libretro/QuickNES_Core) (libretro, commit
  `26bb785`; the files we use are LGPL-2.1-or-later, emu2413 MIT) + [VestaCore](https://github.com/TpuPyku/VestaCore)
  (GPL-3) + BearSSL (MIT, `third_party/bearssl-0.6`) + stb_image (public domain): the whole program is under the
  **GPL-3** (`LICENSE`). VestaPad.dll is our code + VestaCore `vpad`, GPL-3 as
  well.
- **RetroMD.exe** (Sega) = the same window built without VestaCore + [PicoDrive](https://github.com/irixxxx/picodrive)
  (commit `be3bce4`, C cores FAME/C and CZ80, emu2413). PicoDrive's licence (`native/md/COPYING`) is MAME-style
  **non-commercial** and is not compatible with the GPL, so it cannot share an executable with QuickNES or VestaCore.
  RetroCE.exe starts RetroMD.exe as a separate process for Sega ROMs (window handle and ROM path on the command
  line, log lines back through `WM_COPYDATA`). RetroMD.exe is free of charge and never behind a support key.

## Support the project

RetroCE is free. If you like it:

- give the repository a ⭐ star (the **Star** button at the top of the page) — it helps others find it;
- support the development on [Boosty](https://boosty.to/vesta_home) — voluntary, everything stays free.
