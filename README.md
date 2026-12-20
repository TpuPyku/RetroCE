# RetroCE

NES (Dendy), Sega Mega Drive / Genesis, Master System and Game Gear games on the Lada Vesta head unit (Windows CE 6.0,
ARM, 800×480), a VestaHome add-on («Ретро-игры»). Made for the passengers in the back seats, so it also runs while
driving: it first asks «Вы пассажир?» (are you a passenger?) with a safety note — the driver must not play. One or two
USB gamepads through our own driver **VestaPad.dll** (the first pad plugged in is player 1, the second player 2), or the
touch buttons beside the picture (the steering wheel and its keys are not used). Saves (battery and save states) on
the card.

- No games come with it: put your own ROMs (`*.nes`, `*.md`, `*.bin`, `*.gen`, `*.smd`, `*.sms`, `*.gg`) into a
  `ROMs` folder on the memory card or USB disk (`\SDMemory\ROMs`, `\USBDevice\ROMs`, one level of subfolders); one
  list for all consoles. `tools/get_roms.py` fetches free homebrew games for testing (NES: 240p Test Suite, Thwaite,
  Nova the Squirrel; Mega Drive: 240p Test Suite, Minesweeper-MD, paper-io; Master System: Dragon Blaster).
- Gamepads: VestaPad.dll is a HID class driver for the unit's USB stack, any HID gamepad or joystick, up to four at a
  time (two are used; tested layout: PXN-9613, six-button Sega layout from its face and shoulder buttons). RetroCE
  registers it at every start (the unit forgets its registry at boot), so a pad plugged in before RetroCE started has
  to be plugged in again. How it works: `docs/vestapad.md` (Russian).
- Build: `native\build.bat` (Visual Studio 2005) → `RetroCE\RetroCE.exe`, `RetroCE\RetroMD.exe`,
  `RetroCE\VestaPad.dll` (CE) and `RetroCEPC.exe`, `RetroMDPC.exe` (PC, read real gamepads through Windows HID);
  the Sega core alone: `native\md\build_md.bat`; tests: `native\test_retroce.bat`, `native\quality.bat`.
- How it is made, the cores' patches, the controls: `docs/port.md` (Russian).

## Licences: why two programs

RetroCE is three licences in two executables, kept apart on purpose:

- **Our own code** (the window, controls, gamepad reading, sound, the cores' wrappers — the files that say so) is
  **MIT** (`LICENSE-MIT`), so it can be linked with either core.
- **RetroCE.exe** (NES) = our code + [QuickNES](https://github.com/libretro/QuickNES_Core) (libretro, commit
  `26bb785`; the files we use are LGPL-2.1-or-later, emu2413 MIT) + [VestaCore](https://github.com/TpuPyku/VestaCore)
  (GPL-3): the whole program is under the **GPL-3** (`LICENSE`). VestaPad.dll is our code + VestaCore `vpad`, GPL-3 as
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
