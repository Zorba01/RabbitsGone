# Bug reports and hang diagnostics

If the game hangs, a report shows where.

- **Automatic:** when no picture has been shown for 10 seconds (`WII_RECOMP_HANG_SECONDS`), a report is written once per hang.
- **By hand:** press **F8** in the game, or open the launcher, Settings, **Create bug report**.
- **More detail:** turn on **Verbose log** in the launcher (or set `WII_RECOMP_VERBOSE=1`).

Reports go to `diagnostics\report-<time>\` and a matching `.zip` next to the exe. Share the zip. It holds:

- `report.txt`: version, reason, settings, every game thread with its program counter and call list, and the gaps met.
- `screenshot.bmp`, `log-head.txt` (graphics card), `log-tail.txt`, and your two settings files.

No game data is inside.

Status of the first-level hang: it has not been reproduced here yet. The first report from a hang on your machine is the way to find its cause.
