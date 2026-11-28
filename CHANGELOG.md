# Changelog

Every release is listed here, newest first. The version number is in `VERSION`.

## Unreleased

- Fixed the black screen and the five-second stall in Rabbids Go Home: the game paces the graphics chip with FIFO breakpoints, so the launcher now builds it with `--fifo-breakpoints` and `--virtual-input`. The Ubisoft logo now appears.

## 0.1.0

First version.

- Standalone `RabbidsGone.exe` built on Wii Recomp, with its own name, window title and folders.
- A native launcher: pick or drop a disc image, set it up with a progress bar and log, then press Play.
- Settings: picture size, aspect ratio, vertical sync, fullscreen, shader cache, volume, remote attachment, save backups, start at once.
- Windows package script and a feasibility report for Rabbids Go Home.
- Known: the game stalls after a few frames with nothing drawn.
