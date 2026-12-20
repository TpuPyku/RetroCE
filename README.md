# RetroCE

NES (Dendy) games on the Lada Vesta head unit (Windows CE 6.0, ARM, 800×480), a VestaHome add-on. Made for the
passengers in the back seats, so it also runs while driving: it first asks «Вы пассажир?» (are you a passenger?) with
a safety note — the driver must not play. A USB gamepad through our own driver **VestaPad.dll**, or the touch
buttons beside the picture (the steering wheel and its keys are not used). Saves (battery and save states) on the card.

- Emulator core: [QuickNES](https://github.com/libretro/QuickNES_Core) (Shay Green's Nes_Emu, libretro fork,
  commit `26bb785`), GPL-2 / LGPL-2.1+ — see `LICENSE`. Integer only, fast on the unit's ARM.
- No games come with it: put your own `*.nes` files into a `ROMs` folder on the memory card or USB disk
  (`\SDMemory\ROMs`, `\USBDevice\ROMs`, one level of subfolders). `tools/get_roms.py` fetches three free homebrew
  games for testing (240p Test Suite, Thwaite, Nova the Squirrel).
- Gamepad: VestaPad.dll is a HID class driver for the unit's USB stack, any HID gamepad or joystick (tested layout:
  PXN-9613). RetroCE registers it at every start (the unit forgets its registry at boot), so a pad plugged in before
  RetroCE started has to be plugged in again. How it works: `docs/vestapad.md` (Russian).
- Build: `native\build.bat` (Visual Studio 2005) → `RetroCE\RetroCE.exe`, `RetroCE\VestaPad.dll` (CE) and
  `RetroCE\RetroCEPC.exe` (PC, reads a real gamepad through Windows HID); tests: `native\test_retroce.bat`.
- How it is made, the core's patch, the controls: `docs/port.md` (Russian).

## Support the project

RetroCE is free. If you like it:

- give the repository a ⭐ star (the **Star** button at the top of the page) — it helps others find it;
- support the development on [Boosty](https://boosty.to/vesta_home) — voluntary, everything stays free.
