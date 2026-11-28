# Platforms

| Platform | State |
| --- | --- |
| Windows 10/11 x86-64 | Works (launcher, setup, packaging) |
| Linux x86-64 | The runtime already builds there; launcher and packaging still to do |
| Android | Not started |

## How the code is split

- `recomp/runtime/launcher_settings.c` and `launcher.h`: settings file and how it maps to
  `WII_RECOMP_*` variables. Plain C, works on every system.
- `recomp/runtime/launcher_win.c`: the Windows window. A Linux or Android version is a new
  `launcher_<system>.c` that offers the same `launcher_run()`.
- `recomp/translate/build_file.py`: tables such as `LAUNCHER_SOURCES` pick files per system.
- `recomp/tools/package_windows.py`: Windows packaging. Each system gets its own script.

## Roadmap

1. **Linux**: a launcher window (SDL3 is already linked), `package_linux.py` (AppImage or
   tar), the setup steps with the distribution's package manager.
2. **Android**: the games are translated on a PC, so the app only needs to play a
   ready `.wrd`. Needs an SDL3 activity, touch and gamepad input, and a Vulkan path.
3. Share one launcher UI between systems once a second one exists.

Keep new code free of Windows-only calls outside `*_win.c` files.
