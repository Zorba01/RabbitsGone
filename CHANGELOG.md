# Changelog

Every release is listed here, newest first. The version number is in `VERSION`.

## 0.3.2

- Audio: a larger adaptive buffer stops the short sound dropouts.
- Debug builds can list the game's script objects (WII_RECOMP_EMIT_TRACE=80116004).

## 0.3.1

- Mouse fix: a connected gamepad (including Steam's virtual pad) no longer overrides the mouse pointer every frame.
- New bug reports: press F8 in the game, or use Settings, Create bug report in the launcher. If the game stops showing pictures for 10 seconds, a report is made by itself. It is saved as `diagnostics\report-*.zip` and holds thread positions, gaps, log, settings, GPU and a screenshot. No game data.
- New "Verbose log" setting in the launcher.
- `recomp/tools/mouse_check.py` checks the mouse at several window sizes before each release.

## 0.3.0

- Picture size goes up to 6x the Wii's (about 4K).
- New anti-aliasing setting (2x, 4x): the game is drawn larger and shrunk to the window.
- New texture sharpness setting (anisotropic filtering, 2x to 16x). It skips pictures without mipmaps so the opening logo and videos stay right.
- Both are in the launcher and the in-game menu.
- The Enhanced Pack is removed from the launcher, settings and docs. Texture replacement stays only as a hidden developer hook.

## 0.2.12

- Texture packs made for Dolphin work too: a picture is also looked up as `tex1_<w>x<h>_<hash>_<format>.png` by its xxHash64. docs/enhanced-pack.md lists what was found about existing packs (none for this game).

## 0.2.11

- The README is rewritten: a centred banner, badges, and the pictures on their own lines so they no longer cover the text.
- Textures are read from the whole disc ahead of time, as before, and the launcher now says what it knows. New `recomp/tools/texture_coverage.py` measures how much of what the game draws the disc scan already holds (on the test disc about 40 of 160 static pictures in the first minute; the rest are made while playing or sit in files the scan doesn't read yet). Collect textures now skips pictures drawn every frame (screen copies, video frames), so a run dumps 71 pictures instead of 1146.
- docs/enhanced-pack.md has the measured numbers and says plainly that shaders are collected as the game draws, not worked out in advance.

## 0.2.10

- The in-game settings menu now scales with the window: it takes up to nine tenths of the window at any size (small, large, maximised, fullscreen) and its mouse hit areas follow.
- The mouse works in the game again: moving it points the remote, left and right buttons are A and B. The pointer is now measured against the picture, not the black bars, so it stays accurate when the window is resized.

## 0.2.9

- Building an Enhanced Pack now shows a progress bar at the bottom of the Settings page, with the step ("Step 1 of 2: reading pictures from the disc"), a percentage and the time left. The launcher window is a little taller to fit it.
- The game window paints a "Rabbits Gone" loading screen with a bar and the stage until the first picture is drawn. On a fast start this lasts a fraction of a second, so it is mostly seen on slow computers.
- Adding a game (disc extraction and build) already showed a bar in the launcher; that is unchanged. Shader compiling happens while you play and has no bar yet, and updates are not built yet, so neither has one.

## 0.2.8

- Build pack now reads the game's pictures straight from your disc image (no play-through needed): new tools extract_bf.py and extract_textures.py open the game's bigfile archives and name each picture the way the game does. Tested: the game draws a rebuilt picture in place of the original. About 450 pictures are covered; the rest still come from Collect textures.

## 0.2.7

- A settings menu inside the game window (F10, F1 or Esc): Graphics, Audio, Controls and Misc pages, used with the keyboard or mouse. Changes are saved and most apply at once, so the launcher no longer has to be opened.
- New Fill screen shape that stretches the picture over the whole window.
- The launcher can collect textures while you play and build an Enhanced Pack from them, showing the estimated and built size. Video replacement is not done yet.
- README pictures no longer cover the text.

## 0.2.6

- The launcher and the game window can be resized or maximized. The game keeps its own shape with black bars.
- The launcher has an Enhanced Pack choice (Off, 1080p, 4K).
- README with artwork and launcher pictures.

## 0.2.5

- Texture pack prototype: WII_RECOMP_TEXTURE_DUMP and WII_RECOMP_TEXTURE_PACK, make_texture_pack.py, and docs/enhanced-pack.md. Packs are made locally from your own game and never shipped.
- New `texture_pack = <folder>` setting in the launcher's settings file turns a pack on.

## 0.2.4

- Redesigned launcher: dark and gold theme, hero banner, sidebar (Library, Settings, About), large Play button, version and 'Developed by Zorba01'.
- 'Add to Steam' button writes a non-Steam shortcut (close Steam first) and installs original artwork (grid, hero, logo, icon).
- Original Steam artwork set in assets/steam/ (generated by recomp/tools/make_artwork.py).
- Fewer clicks at the start of the intro: sound now fades in and out around any gap.
- Older releases renamed to Rabbits Gone.

## 0.2.3

- Renamed the project to Rabbits Gone (`RabbitsGone.exe`, `dist\RabbitsGone`, new window title).
- Holding Q now gives one clean, fading shake pulse; key repeat no longer retriggers it.
- New gold-and-dark badge icon (original design).
- Smoother audio: drift is corrected by gentle resampling instead of skipping samples.

## 0.2.2

- Q now shakes the Wii Remote on all three axes for longer, so the "Shake the Wii Remote" check of the intro passes (verified in game, both rows OK).
- The window title shows the version next to the frame rate ("Rabbits Gone 0.2.2 - 60 FPS").
- Sound: when the game's thread is held up, the audio clock now waits up to half the audio buffer (at least 40 ms) before skipping time, and the program runs at above normal priority.
- New original app icon (two bunny mascots and a shopping cart), built into the exe, launcher and game window. "Developed by Zorba01" shows in the launcher.
- README updated; it says plainly that this is a fan project.

## 0.2.1

- The frame rate shows in the window title ("Rabbits Gone - 60 FPS"); F9 or the settings turn it off.
- Fewer audio crackles: the sound buffer is now a setting (60 to 400 ms, 150 by default) in the launcher and `WII_RECOMP_AUDIO_BUFFER`.
- Settings open with F1 or F10 while playing. Volume, the frame rate display and fullscreen now apply to the running game as soon as you save; the rest next start.
- Checkbox labels in the settings are readable on the dark theme.

## 0.2.0

- Fixed the black screen and the five-second stall in Rabbids Go Home: the game paces the graphics chip with FIFO breakpoints, so the launcher now builds it with `--fifo-breakpoints` and `--virtual-input`. The game now reaches its hardware check and language menu.
- A darker launcher with a game card for each installed game.
- Press F10 while playing to open the settings window; `RabbitsGone.exe --settings` opens it too.
- The Q key now shakes the Nunchuk as well as the Remote, so the "Shake the Nunchuk" hardware check passes; hold Q to keep shaking.
- The Nunchuk stick is now on W A S D by default (the arrows stay the D-pad). Keys and controller are written up in `docs/controls.md`.

## 0.1.0

First version.

- Standalone `RabbitsGone.exe` built on Wii Recomp, with its own name, window title and folders.
- A native launcher: pick or drop a disc image, set it up with a progress bar and log, then press Play.
- Settings: picture size, aspect ratio, vertical sync, fullscreen, shader cache, volume, remote attachment, save backups, start at once.
- Windows package script and a feasibility report for Rabbids Go Home.
- Known: the game stalls after a few frames with nothing drawn.
