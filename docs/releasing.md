# Releasing

Every update is a versioned release (`vX.Y.Z`) with notes taken from `CHANGELOG.md`.

1. Put the new number in `VERSION`, then run `python recomp/tools/set_version.py`
   (it updates `recomp/runtime/version.h`; `--check` verifies they match).
2. Add a section for it at the top of `CHANGELOG.md`.
3. Update the repo description if it changed: `gh repo edit Zorba01/RabbitsGone --description "..."`.
4. Build and try it: `python recomp\tools\add_game.py <ID>`, then
   `python recomp\tools\package_windows.py` and open `dist\RabbitsGone\RabbitsGone.exe`.
   Then run `python recomp\tools\mouse_check.py` on a desktop (about 90 seconds, leave the mouse alone). Also run `python recomp\tools\smoke_start.py dist\RabbitsGone` with a .wrd copied in: it fails if the build crashes at start.
5. Make sure no game data is in the folder you will upload (no `.wrd`, no disc files).
6. Commit, then `git tag vX.Y.Z` and `git push origin vX.Y.Z`.
7. The "Release" workflow checks the version and creates the GitHub release with the
   notes. Upload the Windows zip to it with `gh release upload`.
