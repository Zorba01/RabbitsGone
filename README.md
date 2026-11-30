<div align="center">

<img src="assets/steam/hero_1920x620.png" alt="Rabbits Gone" width="800">

# Rabbits Gone

**Rabbids Go Home (Wii) on your PC, from your own copy of the game.**

[![Release](https://img.shields.io/github/v/release/Zorba01/RabbitsGone?color=e8b53a)](https://github.com/Zorba01/RabbitsGone/releases/latest)
[![Licence: GPL-3.0](https://img.shields.io/badge/licence-GPL--3.0-blue)](LICENSE)
[![Platform: Windows](https://img.shields.io/badge/platform-Windows%2010%2F11-informational)](docs/windows.md)

</div>

## What it is

Rabbits Gone turns the game's Wii code into a native Windows program (a static
recompilation). You bring your own disc image; nothing from the game is in this repository
or in any release. Developed by **Zorba01**.

> **Status: experimental, not playable yet.** The game starts, shows the intros, the lab
> and the cutscenes up to the start of the cart ride, but **level 1 does not work**. See
> [Current status and known issues](#current-status-and-known-issues).

## Features

- A launcher that adds your disc image, builds the game once and starts it.
- Resizable windows, fullscreen, screen shapes 4:3, 16:9 and Fill.
- An in-game settings menu (F10) that applies changes at once.
- Keyboard, mouse and gamepad (SDL3) controls with a simulated Wii Remote and Nunchuk.
- Sharper pictures: picture size up to 6x the Wii's (about 4K), anti-aliasing and anisotropic filtering.
- A button that adds the game to Steam with original artwork.

## Requirements

- Windows 10 or 11 (64-bit), a Vulkan graphics card, and a processor from Intel Haswell
  or AMD Zen on (AVX2).
- Your own copy of Rabbids Go Home (the European disc, ID `RGWX41`, is the one tested) as
  ISO, RVZ, WBFS, WIA, CISO or GCZ.

## Install and set up

1. Download the latest zip from the [releases page](https://github.com/Zorba01/RabbitsGone/releases/latest) and unzip it anywhere you can write to.
2. Open `RabbitsGone.exe`. The launcher appears.
3. Pick your disc image (or drop it on the window) and press **Add this game**. The first
   time it offers to install Python and the MSYS2 compiler with winget, then reads the
   disc, translates and builds the game. It takes a few minutes and runs once; a progress
   bar shows where it is.
4. Choose the game and press **Play**.

Hold **Shift** while opening to get the launcher back when "Start the game at once" is on.

<p align="center">
  <img src="docs/images/launcher-library.png" alt="The launcher's Library page" width="720">
</p>

<p align="center">
  <img src="docs/images/launcher-settings.png" alt="The launcher's Settings page" width="720">
</p>

## Controls

The program simulates a Wii Remote with a Nunchuk (attached by default).

| Wii control | Key or mouse |
| --- | --- |
| Pointer | Mouse |
| A / B | Enter / Backspace (or left / right mouse button) |
| Nunchuk stick | W A S D |
| C / Z | C / Z |
| D-pad | Arrow keys |
| 1 / 2, + / -, Home | 1 / 2, = / -, H |
| Shake (Nunchuk and Remote) | **Q** (tap or hold) |
| Fullscreen / settings menu / frame rate | F11 / F10, F1 or Esc / F9 |

Rabbids Go Home opens with "Shake the Nunchuk" and "Shake the Wii Remote": press **Q**
a few times, or hold it, until both are OK. Every key can be changed in `controllers.ini`;
see [docs/controls.md](docs/controls.md).

## Settings

Picture size (resolution scale), screen shape, vertical sync, fullscreen, shader cache,
volume, audio buffer (60 to 400 ms: raise it if the sound crackles), the frame rate
counter, the remote's attachment (Nunchuk or Classic Controller), save backups (the
newest 10 are kept), anti-aliasing and texture sharpness. They are saved in `launcher-settings.ini`
beside the program. Logs go to `logs\`.

Press **F10**, **F1** or **Esc** while playing to open the settings menu inside the game
window. Settings marked with * apply the next start; the rest apply at once.

## Picture quality

- **Picture size:** 1x to 6x the Wii's 640x480. 6x is about 4K; it needs a strong graphics card.
- **Anti-aliasing (2x, 4x):** the game is drawn larger and shrunk to the window, which smooths edges. It raises the picture size up to the 6x limit.
- **Texture sharpness (2x to 16x):** anisotropic filtering for textures seen at a slant, such as floors. Pictures without mipmaps, like the opening logo and the videos, are left alone because forcing it there breaks them.

## Steam

Close Steam, open the launcher and press **Add to Steam** on the Library page. It adds a
Rabbits Gone shortcut with original artwork (found in `assets/steam/`). Restart Steam to
see it.

## Current status and known issues

This is an early, experimental project. Please do not expect a finished game.

**What works**

- The launcher, the setup from your disc image, and starting the game.
- The intros, the hardware check, the menus, the lab and the cutscenes up to the start of
  the cart ride, at about 60 fps.

**What does not work**

- **Level 1 is not playable.** The 3D world is not drawn correctly (a night sky and black
  ground instead of the dim alley), the level's script never starts the ride, and the
  "Hold A to accelerate" prompt never appears. Dolphin runs the same disc correctly, so the
  fault is in this port. The search is recorded in [docs/NIGHT-LOG.md](docs/NIGHT-LOG.md).
- Nothing past the start of level 1 has been seen.

**Other caveats**

- The first start is slow (the game's program is compiled to native code once); later
  starts are faster.
- Sound can drop out for a moment when the game stalls while loading.
- Input can feel late on some machines. Gamepad and Wii Remote pointer emulation are only
  lightly tested.
- Some graphics glitches remain, for example in the space scene of the intro.
- Only the European disc (`RGWX41`) has been tried.

Bug reports with `logs\last-run.log` are welcome, and so is help with level 1.

## Building from source

See [docs/windows.md](docs/windows.md). In short: install the MSYS2 CLANG64 tools and
Python, then `python recomp\tools\add_game.py <your image>` and
`python recomp\tools\package_windows.py --game games\<ID>.wrd`.
Releases: [docs/releasing.md](docs/releasing.md).

## Roadmap

- Linux and Android: [docs/platforms.md](docs/platforms.md).
- A faster anti-aliasing pass (FXAA or MSAA) than drawing larger.
- Fixing the remaining graphics and audio glitches.

See the [changelog](CHANGELOG.md) for what each version changed.

## Credits and licence

Rabbits Gone is built on **[Wii Recomp](https://github.com/Zontex/wii-recomp)** by Zontex (GPL-3.0),
and is free software under the **GPL-3.0-or-later** (see [`LICENSE`](LICENSE)). The launcher
design is inspired by [nebula](https://github.com/keepvaibin/nebula) and
[NSMBWiicompiled](https://github.com/ral1009/NSMBWiicompiled) (both GPL-3.0), with ideas
from [Wiicompiled](https://github.com/patchzyy/Wiicompiled) and
[NWiiRecomp](https://github.com/BlackLineInteractive/NWiiRecomp). No code was copied from
them. Dolphin (GPL-2.0-or-later) is the hardware reference; the code taken from it is
listed in [CREDITS.md](CREDITS.md). The original Wii Recomp readme is kept in
[docs/wii-recomp-readme.md](docs/wii-recomp-readme.md).

## Legal

Rabbits Gone is a **fan project**, not affiliated with or endorsed by Ubisoft or Nintendo.
"Rabbids" is a Ubisoft trademark. The artwork and app icon are original and do not use
Ubisoft's characters, logos or key art. No game data is included or distributed: you need
your own copy of the game.
