<img src="assets/steam/hero_1920x620.png" alt="Rabbits Gone" width="100%">

# Rabbits Gone

**Rabbids Go Home (Wii) on your PC, from your own copy of the game.**

Rabbits Gone turns the game's Wii code into a native Windows program. You bring your own
disc image; nothing from the game is in this repository or in any release.

Current version: **0.2.6** (see [`VERSION`](VERSION) and the [changelog](CHANGELOG.md)).
The version also shows in the launcher and in the game window's title, next to the frame rate.
Developed by **Zorba01**.

> **Status: playable, early.** The launcher, the setup from a disc image, the intro, the
> hardware check and the game run at about 60 fps. Expect rough edges: see "Known issues".

## What you need

- Windows 10 or 11 (64-bit), a Vulkan graphics card, and a processor from Intel Haswell
  or AMD Zen on (AVX2).
- Your own copy of Rabbids Go Home (the European disc, ID `RGWX41`, is the one tested) as
  ISO, RVZ, WBFS, WIA, CISO or GCZ.

## How to use it

1. Download the latest release and unzip it anywhere you can write to.
2. Open `RabbitsGone.exe`. The launcher appears.
3. Pick your disc image (or drop it on the window) and press **Add this game**. The first
   time it offers to install Python and the MSYS2 compiler with winget, then extracts
   the disc, translates and builds the game. It takes a few minutes and runs once.
4. Choose the game and press **Play**.

Hold **Shift** while opening to get the launcher back when "Start the game at once" is on.
Both the launcher and the game window can be resized or maximized; the game keeps its own shape with black bars.

<table>
<tr>
<td width="50%"><img src="docs/images/launcher-library.png" alt="The launcher's Library page"></td>
<td width="50%"><img src="docs/images/launcher-settings.png" alt="The launcher's Settings page"></td>
</tr>
</table>


## Settings

Picture size (internal resolution scale), aspect ratio, vertical sync, fullscreen,
shader cache, volume, audio buffer (60 to 400 ms: raise it if the sound crackles), the
frame rate counter, the remote's attachment (Nunchuk or Classic Controller), save
backups (the newest 10 are kept), the Enhanced Pack (Off, 1080p or 4K; see [docs/enhanced-pack.md](docs/enhanced-pack.md)) and a button for the controls (`controllers.ini`).
They are saved in `launcher-settings.ini` beside the program. Logs go to `logs\`.
Press **F10**, **F1** or **Esc** while playing to open the settings menu inside the game window (Graphics, Audio, Controls, Misc). Use the arrow keys or the mouse; changes are saved to the same file as the launcher. Volume, the frame rate display, fullscreen and the remote's attachment apply at once; settings marked with * apply the next start. **F9** shows or hides the frame rate in the title. The launcher's screen shape also has **Fill**, which stretches the picture over the whole window.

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
| Shake (Nunchuk and Remote) | **Q** (tap or hold) |
| Fullscreen / settings menu / frame rate | F11 / F10, F1 or Esc / F9 |

Rabbids Go Home opens with "Shake the Nunchuk" and "Shake the Wii Remote": press **Q**
a few times, or hold it, until both are OK. Q shakes both on all three axes.
Controllers work through SDL3. Every key can be changed in
`controllers.ini`; see [docs/controls.md](docs/controls.md).

## Steam

Close Steam, open the launcher and press **Add to Steam** on the Library page. It adds a Rabbits Gone shortcut with original artwork (found in `assets/steam/`). Restart Steam to see it.

## Known issues

- The game is slow to load the first time (the 89 MB game library is compiled to native
  code on first start; later starts are faster).
- Sound can still glitch during heavy moments; the audio buffer setting helps. Reports with
  `logs\last-run.log` are welcome.
- Gamepad and Wii Remote pointer emulation are untested on this game.
- Windows only for now. Linux and Android are planned: [docs/platforms.md](docs/platforms.md).

## Building from source

See [docs/windows.md](docs/windows.md). In short: install the MSYS2 CLANG64 tools and
Python, then `python recomp\tools\add_game.py <your image>` and
`python recomp\tools\package_windows.py --game games\<ID>.wrd`.

Releases: [docs/releasing.md](docs/releasing.md).

## Credits and licence

Rabbits Gone is built on **[Wii Recomp](https://github.com/Zontex/wii-recomp)** by Zontex,
and is free software under the **GPL-3.0-or-later** (see `LICENSE`). The launcher design is
inspired by [nebula](https://github.com/keepvaibin/nebula) and
[NSMBWiicompiled](https://github.com/ral1009/NSMBWiicompiled) (both GPL-3.0), with ideas from [Wiicompiled](https://github.com/patchzyy/Wiicompiled) and [NWiiRecomp](https://github.com/BlackLineInteractive/NWiiRecomp). No code was copied from them. Dolphin (GPL-2.0-or-later) is the hardware reference; the code taken from it is listed in CREDITS.md.
Full list: [CREDITS.md](CREDITS.md). The original Wii Recomp readme is kept in
[docs/wii-recomp-readme.md](docs/wii-recomp-readme.md).

Rabbits Gone is a **fan project**, not affiliated with or endorsed by Ubisoft or Nintendo.
"Rabbids" is a Ubisoft trademark. The app icon (two bunny mascots and a shopping cart) is
original artwork, made by `recomp/tools/make_icon.py`, and does not use Ubisoft's characters.
No game data is included or distributed.
