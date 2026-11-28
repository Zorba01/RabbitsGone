# RabbidsGone

**Rabbids Go Home (Wii) on your PC, from your own copy of the game.**

RabbidsGone turns the game's Wii code into a native Windows program. You bring your own
disc image; nothing from the game is in this repository or in any release.

Current version: see [`VERSION`](VERSION) and the [changelog](CHANGELOG.md).

> **Status: early.** The launcher, the setup from a disc image and the settings work.
> The game itself builds and starts, but stops after a few frames with nothing drawn
> yet. It is not playable. See "Known issues".

## What you need

- Windows 10 or 11 (64-bit), a Vulkan graphics card, and a processor from Intel Haswell
  or AMD Zen on (AVX2).
- Your own copy of Rabbids Go Home (the European disc, ID `RGWX41`, is the one tested) as
  ISO, RVZ, WBFS, WIA, CISO or GCZ.

## How to use it

1. Download the latest release and unzip it anywhere you can write to.
2. Open `RabbidsGone.exe`. The launcher appears.
3. Pick your disc image (or drop it on the window) and press **Add this game**. The first
   time it offers to install Python and the MSYS2 compiler with winget, then extracts
   the disc, translates and builds the game. It takes a few minutes and runs once.
4. Choose the game and press **Play**.

Hold **Shift** while opening to get the launcher back when "Start the game at once" is on.

## Settings

Picture size (internal resolution scale), aspect ratio, vertical sync, fullscreen,
shader cache, volume, the remote's attachment (Nunchuk or Classic Controller), save
backups (the newest 10 are kept) and a button for the controls (`controllers.ini`).
They are saved in `launcher-settings.ini` beside the program. Logs go to `logs\`.
Press **F1** or **F10** while playing to open the settings window; **F9** shows or hides the frame rate in the title. Volume, the frame rate display and fullscreen apply to the running game when you save; other settings apply the next start.

## Controls

The program simulates a Wii Remote with a Nunchuk (attached by default).

| Wii control | Key or mouse |
| --- | --- |
| Pointer | Mouse |
| A / B | Enter / Backspace |
| Nunchuk stick | W A S D |
| C / Z | C / Z |
| D-pad | Arrow keys |
| 1 / 2, + / -, Home | 1 / 2, = / -, H |
| Shake (Nunchuk and Remote) | **Q** (hold it) |
| Fullscreen / settings | F11 / F10 |

Rabbids Go Home opens with "Shake the Nunchuk" and "Shake the Wii Remote": hold **Q**
until both are OK. Controllers work through SDL3. Every key can be changed in
`controllers.ini`; see [docs/controls.md](docs/controls.md).

## Known issues

- The game is slow to load and runs at about 30 fps for now.
- Gamepad and Wii Remote pointer emulation are untested on this game.
- Windows only for now. Linux and Android are planned: [docs/platforms.md](docs/platforms.md).

## Building from source

See [docs/windows.md](docs/windows.md). In short: install the MSYS2 CLANG64 tools and
Python, then `python recomp\tools\add_game.py <your image>` and
`python recomp\tools\package_windows.py --game games\<ID>.wrd`.

Releases: [docs/releasing.md](docs/releasing.md).

## Credits and licence

RabbidsGone is built on **[Wii Recomp](https://github.com/Zontex/wii-recomp)** by Zontex,
and is free software under the **GPL-3.0-or-later** (see `LICENSE`). The launcher design is
inspired by [nebula](https://github.com/keepvaibin/nebula) and
[NSMBWiicompiled](https://github.com/ral1009/NSMBWiicompiled). No code was copied from them.
Full list: [CREDITS.md](CREDITS.md). The original Wii Recomp readme is kept in
[docs/wii-recomp-readme.md](docs/wii-recomp-readme.md).

Not affiliated with Nintendo or Ubisoft. No game data is included or distributed.
