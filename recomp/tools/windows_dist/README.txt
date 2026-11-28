Rabbits Gone
===========

Rabbits Gone plays Rabbids Go Home (Wii) on a Windows PC, from your own copy of the game.
It is built on Wii Recomp (https://github.com/Zontex/wii-recomp), and is free software
under the GPL-3.0-or-later. This folder holds no game data.

What you need
-------------
- Windows 10 or 11, 64-bit, with a Vulkan graphics card and a processor from Intel's
  Haswell or AMD's Zen on.
- Your own copy of the game as an ISO, RVZ or WBFS file.
- Once, to turn that copy into a game this program can play:
  * Python 3 (https://www.python.org, tick "Add python.exe to PATH")
  * MSYS2 (winget install MSYS2.MSYS2), then in an MSYS2 CLANG64 window:
    pacman -S --needed mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-lld mingw-w64-clang-x86_64-ninja mingw-w64-clang-x86_64-glfw mingw-w64-clang-x86_64-sdl3 mingw-w64-clang-x86_64-vulkan-headers mingw-w64-clang-x86_64-vulkan-loader mingw-w64-clang-x86_64-shaderc

Set up (once)
-------------
Double-click RabbitsGone.exe. The launcher opens: pick your disc image (or drop it on the
window) and press "Add this game". It installs Python and the MSYS2 compiler with winget
if they are missing (it asks first), then extracts the disc, translates the game and
builds it, which takes a few minutes, and leaves games\<game ID>.wrd. "Add Game.cmd" does
the same without the window.

Play
----
Open RabbitsGone.exe, choose the game and press Play. The Settings tab holds the picture
size, aspect ratio, vertical sync, fullscreen, shader cache, volume and the remote's
attachment, and opens controllers.ini for the controls. You can also drag a .wrd file
onto RabbitsGone.exe, or start it from a terminal with the .wrd as its argument.

Keys: Enter is A, the arrows are the D-pad, the mouse points; see recomp\README.md for
the rest. controllers.ini (made on the first run) sets the controls. F11 or Alt+Enter
is full screen. Saves go to the saves folder here.

Problems
--------
Run RabbitsGone.exe from a terminal to see its messages. Lines starting "gap:" name
something the game used that isn't built yet; please report them.
