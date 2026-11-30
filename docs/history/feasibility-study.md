# Rabbids Go Home (Europe): feasibility study

A look at whether this repository can be the base for a native PC port of *Rabbids Go
Home* (Wii, European Rev 1), where each player brings their own copy of the game. Nothing
from the disc is in the repository: the study read an image kept outside it, and only
numbers and names are quoted here.

**Short answer:** yes, and it's a better starting point than it looks. The translator
already turns the game's main program and its relocatable code module into C without
errors. What's left is runtime work (graphics details, the Wii Remote, a first full build
and run), not translator work.

## 1. What the repository already does

This is Zontex's Wii Recomp: a whole Wii rebuilt as native software, not a port of one game.

| Area | State |
| --- | --- |
| Translator (`recomp/translate/`) | PowerPC to C from the program's entry point, no symbols needed. `--all-code` sweeps for code reached through tables built at run time. System functions are found by instruction hashes. An interpreter runs anything missed and logs it, so the next build translates it. |
| Code modules | `.rso` modules are translated ahead of time. `.rel` modules (OSLink) are not yet: they run on the interpreter (`cpu.code_loaded_at_run_time_rel_oslink`, partial). |
| Graphics (GX) | Full command-stream model, colour stages (TEV) as Vulkan shaders, EFB copies, shader cache. Vulkan only (GLFW window, MoltenVK on Mac). A few rows in `hardware_inventory.md` are partial or missing: lines and points, copy filters, field mask, copy Y scale. |
| CPU | Float and paired-single instructions are partial (status flags and rounding details), no self-modifying code (`icbi`), no game-defined BAT maps, no DSI/ISI or trap handling. |
| Sound | The AX mixer, with a DSP accelerator and low-level DSP code. Output through SDL3. |
| OS and IOS | Threads (own scheduler per platform), disc (DI), files, storage, Bluetooth, USB, network stubs. |
| Input | Simulated Wii Remote (pointer, Nunchuk, Classic Controller, MotionPlus, Balance Board), keyboard, mouse and SDL3 controllers, optional real remotes over Bluetooth. |
| Platforms | macOS, Raspberry Pi 5, and Windows 10/11 and Linux x86-64 (needs an x86-64-v3 processor; see `docs/windows.md`). |
| Windows gaps | Network (`net_win.c` reports no link), real Wii Remotes (`remote_link_win.c` reads none, so the simulated one is used), hand-over between titles. |
| Tools | `add_game.py` does the whole path from an image to a `.wrd`. `scene_bench.py`, `perf_run.py`, GX recordings (`.dff`) measure graphics work. |
| Quality bar | Nothing fails silently: a missing feature logs `gap: <id>` and `WII_RECOMP_GAPS_STRICT=1` stops at the first one. |

Gaps relative to a commercial game: no list of tested titles yet, the `.rel` path,
Windows remotes, and the audio and graphics edge cases above, all of which a first run of
this game will show by name.

Not found in the repo: any enhancement layer (higher internal resolution is there as
`--scale`, but no texture replacement, widescreen hacks, mod loader or hooks).

## 2. The test disc

Read from `Rabbids Go Home (Europe) (En,Fr,De,Es,It,Nl,Sv,No,Da) (Rev 1).rvz` (an NKit2
RVZ made from the Redump ISO). Extracted with the repo's pinned nodtool (checksum
verified) to a folder outside the repo; the 4.7 GB image passed `--validate`.

- **Game ID:** `RGWX41` (X = Ubisoft's code range, `41` = Ubisoft Europe), disc 0, revision 1,
  Wii magic present, not a GameCube disc.
- **Size:** 4,699,979,776 bytes as ISO. 180 files, 2.37 GB, mostly three big archives
  (`RGH.BF` 1.06 GB, `RGH.wii.sns.BF` 764 MB for sound, `RGH.$hd$.bik.BF` 434 MB of Bink video),
  137 `.tpl` textures, 29 `.arc` menu archives (HOME button, per language), 5 `.csv`.
- **Code on the disc:** `sys/main.dol` (5,805,344 bytes), `files/Ai2CppWiiFinal.rso`
  (6,623,296 bytes, the game's own logic), and two files that matter a lot:
  `files/LynWiiRetail.elf` (9.8 MB) and `LynWiiRetail.sel` (44 KB). The ELF is the
  **retail build with its full symbol table** (48,427 symbols, 22,944 functions), and the
  `.sel` lists the program's exports for the RSO. This is rare and very helpful: function
  and library names are free, and a matching decompilation is realistic if ever wanted.

### main.dol

| Section | Address | Size |
| --- | --- | --- |
| `.init` | 0x80004000 | 0x2360 |
| `.text` | 0x8001f340 | 0x4e1f80 (5.1 MB) |
| extab / extabindex | 0x80006360 / 0x80012f60 | 0xcc00 / 0xc3e0 |
| `.ctors` / `.dtors` | 0x805012c0 / 0x805014e0 | 0x220 / 0x20 |
| `.rodata` | 0x80501500 | 0x29600 |
| `.data` | 0x8052ab00 | 0x5ee40 |
| `.sdata` / `.sdata2` | 0x806c1ca0 / 0x806c4b20 | 0x1840 / 0x22a0 |
| `.bss` | 0x80589940 | 0x13d498 |

Entry point `0x80005f90`. Built with Metrowerks CodeWarrior (the ELF has `.mwcats.text`),
and the DOL's sections match the ELF exactly.

### Modules

There are no `.rel` files. The one relocatable module is `Ai2CppWiiFinal.rso`: 17 sections,
the game's gameplay, sound manager and world code (its strings are Ubisoft engine
messages like `SND_MUSIC_MANAGER`, `WOL error`, `ITEM_Ball`). It imports the main
program's functions by the names in the `.sel`. That is the kind the repo already
translates ahead of time, so the `.rel` gap doesn't apply to this game.

### Libraries the game uses

From the SDK version strings in the DOL (`<< RVL_SDK - ... >>`), the symbol table and a
count of named functions:

| Library | Functions named | Notes |
| --- | --- | --- |
| OS, DVD, NAND, ARC, MEM, IPC, EXI, SI, ES, CX | 122, 50, 48, 11, 12, 10, 15, 7, 11, 2 | Core; all covered by the runtime. |
| GX | 164 | Used directly, no engine abstraction in between. |
| VI | 198 | Video setup. |
| AX, AI, DSP | 72, 9, 9 | The AX mixer, so sound runs on the repo's AX model. Plus a `SND_*` layer (82). |
| WPAD, KPAD, WUD, BTE, WENC | 42, 13, 20, 2, 1 | Wii Remote through KPAD. |
| HBM | 40 | The HOME button menu (the `.arc` files). |
| NWC24, NET, IP | 77, 48, 4 | Network and WiiConnect24 code, linked in. Online parts are not needed to play. |
| SC | 491 | System configuration and settings. |
| Bink | about 79 | Bink video decoder, compiled into the game's code. |

No PAD (GameCube controller) library is linked. Statically linked third-party code:
Bink (RAD Game Tools) and a Ubisoft in-house engine ("Lyn"). No Havok, Wwise or FMOD
signs.

### Translator trial

`emit.py main.dol <temp>/gen --all-code --profile` ran in 23 seconds with no errors:

- DOL: **26,570 functions** in 178 files (the symbol table has 22,944 named ones, so
  `--all-code` finds more, which is expected from vtable code).
- `Ai2CppWiiFinal.rso`: **19,915 functions** in 133 files, found automatically.
- `LynWiiRetail.sel`: 898 of 898 exports land on functions the translator found.
- A handful of calls from the module to the program are placed only at run time
  (names such as `NOX_ActorLinearVelocitySet_C`), which the runtime resolves.
- Not yet translated: 27 spots, left to the interpreter.

C compilation, linking and a first run were **not** done: no clang/MSYS2 is installed on
the study machine. That is the first milestone below.

## 3. Disc image formats

`recomp/tools/extract_disc.py` hands everything to the pinned nodtool
(`v2.0.0-alpha.12`, hash-checked, Windows x86-64 build included).

| Format | Handled by the repo | Notes |
| --- | --- | --- |
| ISO | Yes | |
| RVZ | Yes | The test disc. Read and validated. |
| WBFS | Yes | |
| Extracted folder (`sys/` and `files/`) | Yes | `add_game.py` takes it. |
| WIA, CISO, GCZ, TGC | Not by the repo's wording, but nodtool reads them | nodtool's README lists ISO (GCM), WIA/RVZ, WBFS and CISO (both with NKit 2), GCZ, TGC and NFS (Wii U Virtual Console, read-only). `extract_disc.py` and the docs only name ISO, RVZ and WBFS, and nothing was tested on WIA, CISO or GCZ samples. |
| NFS | Different kind of source | Wii U VC images: nodtool takes `content/hif_000000.nfs`, which is not a Wii disc. |
| WAD | No | A channel package, not a disc. `prepare_title.py` makes titles from NAND, not from WADs. |

What's needed so any user image is recognised:

1. Identify by magic bytes, not by file extension: `RVZ\x01`, `WIA\x01`, `WBFS`, `CISO`,
   GCZ `0xB10BC001`, and a plain ISO (Wii magic `0x5d1c9ea3` at 0x18, GameCube
   `0xc2339f3d` at 0x1c).
2. Pass everything nodtool supports through (`nodtool extract`), accept those extensions
   in `extract_disc.py`/`add_game.py`, test with a sample of each, and report a clear
   message for the rest.
3. For anything nodtool doesn't read, tell the user to convert it to ISO first.
4. Keep the existing `--validate` check and fail early if the game ID isn't known to
   work. For this title the ID is `RGWX41`; the other regions (`RGW?`) are expected to
   share the same translator path, but have not been looked at.
5. Dual-layer and scrubbed images (NKit) work through nodtool; shrunk NKit `.iso` files
   without RVZ headers need checking.

## 4. Roadmap

Milestones, in order. Each should end with a measurement, as the repo's rules ask.

1. **First full build.** Install MSYS2 CLANG64 as in `docs/windows.md`, run
   `add_game.py` on the RVZ. Fix whatever the translator and compiler turn up (compile
   time, size of the generated C, the 27 untranslated spots). Output: a `.wrd` that boots
   to the first logo with `gap:` lines listed.
2. **Boot to the title screen.** Work through the `gap:` log, the CPU float/paired
   single details, the DVD and archive access (`*.BF` files are read through DVD
   async calls, 1 GB at a time), Bink video playback through the game's own decoder.
3. **Playable first level.** Fix the GX gaps this game's draw calls show. Make the
   simulated remote and Nunchuk drive the game; see risk 1.
4. **Controls.** Keyboard and gamepad mapping for pointer, shake and tilt, and the
   sensor-bar-free aim; real Wii Remotes on Windows are an optional second step
   (`remote_link_win.c`).
5. **Performance.** Profile run (`--profile`, `scene_bench.py`) and hold a steady 60 fps
   (the Wii game runs at that or 30 fps; confirm with the frame log).
6. **Audio quality.** Check the AX voices, the `SND_*` layer and the 764 MB sound archive
   against a reference, including all nine languages.
7. **Distribution and rules.** A game "profile" file with the ID, scale and settings.
   No game data in the repo (already covered by `.gitignore`: `*.rvz *.iso *.wbfs
   extracted/ *.wrd games/`).
8. **Enhancements and mods** (after it plays): resolution (exists as `--scale`),
   widescreen and field of view, texture replacement keyed by hash, an optional
   mod-hook layer on the symbols from the ELF names, and a graphics option beyond
   Vulkan only if it's wanted.

## 5. Risks

1. **Motion controls.** The game uses KPAD pointing and motion (waving, shaking, the
   Rabbids' mini-games and the HOME menu). The runtime simulates a remote and Nunchuk
   with keyboard and mouse, which suits pointer games, but accelerometer actions need a
   mapping (a key, a stick flick, or a gamepad gyro through SDL3). It's the biggest
   effect on how it feels to play, and can't be settled without trying it.
2. **A custom engine.** It's Ubisoft's own, with 19,915 functions in the module and a
   lot of run-time-built tables. `--all-code` and the interpreter fallback cover the
   tables, but any code that is only reached at run time costs a hitch the first time. The
   profile runs fix that over a few play-throughs.
3. **Graphics.** The runtime's GX gaps are listed by name, and this game's effects
   (a Wii game that uses indirect textures, the EFB, bloom-style copies) may hit the
   partial rows. The choice of Vulkan is already made by the repo; it is a good one for
   shader-based enhancements, because the Wii's fixed-function stages already become
   shaders. A second API (D3D, OpenGL) isn't worth it before the game plays.
4. **Size and speed of a build.** 46,000 functions of C is a long compile (several minutes
   on 8 cores for a game this size) and the first run without a profile can hitch.
5. **A young codebase.** The Windows port is new, has no list of tested games and is
   marked experimental in places. Expect to fix things in the runtime, and to keep
   upstream (`Zontex/wii-recomp`) merged in.
6. **Licence and data.** GPL-3.0 code, no Nintendo or Ubisoft data in the repository:
   the user supplies a disc. The retail ELF on the disc is a convenience for the
   translator but must never be committed or redistributed.
7. **Unknowns that weren't measured:** the first compile and run, the other regional
   builds (the study only looked at the European Rev 1), and real Wii Remote support on
   Windows.

## 6. Method and reproducibility

Everything was read-only toward the game data. The image was read in place and extracted
to a temporary folder outside the repo, along with the nodtool binary and a few small
analysis scripts; none of it is committed. The `.gitignore` already covers images,
extracted folders, `.wrd` files and builds.
