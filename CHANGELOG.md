# Changelog

Every release is listed here, newest first. The version number is in `VERSION`.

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
