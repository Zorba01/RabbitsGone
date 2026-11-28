# Enhanced Pack (design and prototype)

An optional, local-only pack of sharper textures and videos for a game you own. The base game works without it.

## Rules

- **Nothing generated is ever shipped or committed.** Upscaled pictures and videos are derived from the game's own art. The player makes them on their own machine from their own disc. The code is public; the output stays local (`texture-pack/`, `texture-dump/`, `video-pack/` are in `.gitignore`).
- The runtime must run identically with no pack.

## Status

| Part | State |
| --- | --- |
| Texture dump (`WII_RECOMP_TEXTURE_DUMP`) | Working prototype |
| Texture replacement (`WII_RECOMP_TEXTURE_PACK`) | Working prototype |
| Upscale tool (`recomp/tools/make_texture_pack.py`) | Working (Real-ESRGAN if installed, else Lanczos) |
| Launcher "Enhanced Pack" page (Off / 1080p / 4K) and build button | Planned |
| Video (Bink) extraction, upscale and override hook | Planned |

## Texture replacement

Hook: `gx_decode_texture` (`recomp/runtime/gx_texture.c`) calls `gx_texture_pack.c` after decoding a changed texture, so the cost is paid once per texture change, not per draw.

- **Name:** `<width>x<height>_<format>_<hash>.png`. The hash is FNV-1a over every byte of the texture in memory (all mip levels), the format, the size and the palette colours. It does not use the memory address, so names are stable between runs and machines.
- **Dump:** with `WII_RECOMP_TEXTURE_DUMP=<folder>` every texture drawn is written once as a PNG (decoded RGBA, first level). A 70 second boot-to-first-room run wrote about 1000 files.
- **Replace:** with `WII_RECOMP_TEXTURE_PACK=<folder>` a PNG of the same name is drawn instead, at any size (2x, 4x). Smaller mip levels are made with a 2x2 average, so the game's mip settings keep working. UVs are normalised, so size changes need no other change. The first replacement is logged as `texture pack: drawing <file>`.
- Textures that are rendered into (EFB copies) are never replaced. Palette textures with several palettes get one name each.

Verified: a 2x Lanczos, colour-tinted copy of all 1008 dumped textures was drawn in the running game (Nunchuk room), at 60 FPS.

## Making a pack

```
set WII_RECOMP_TEXTURE_DUMP=D:\rg\texture-dump
RabbitsGone.exe games\RGWX41.wrd        # play through what you want covered
python recomp\tools\make_texture_pack.py D:\rg\texture-dump D:\rg\texture-pack --scale 2
set WII_RECOMP_TEXTURE_PACK=D:\rg\texture-pack
```

The pictures can also be read straight from the disc, with no play-through: `recomp/tools/extract_bf.py` reads the game's bigfile archives and `recomp/tools/extract_textures.py` finds the pictures in them (each sits behind a small header, in the Wii's own picture format), decodes them and names them with the same hash the console uses. This covers the 448 different pictures kept with that header (CMPR, I8, 16-bit and RGBA8); on a test run every picture the game drew from the archives got a matching name. Pictures kept in other ways (paletted, video frames, anything built while playing) still need Collect textures.

## Planned: launcher and tiers

Enhanced Pack page in Settings: **Off / 1080p / 4K** (scale 2 / 4 on the game's native 640x480 textures), "Build pack from my disc" with progress, and the chosen pack folder saved in the config as `texture_pack` (already read today: edit it in the settings file). The launcher sets the two variables above when it starts the game.

## Planned: video override

The intro and cutscenes are Bink. Plan: extract from the disc (`.bik` inside the BF archives), upscale with ffmpeg (with an AI filter such as Real-ESRGAN frame by frame, or `scale=...:flags=lanczos` plus `unsharp` as the fallback) to 1080p, or 2160p for 4K, and encode H.264 or VP9 with the original audio. A hook where the game opens a Bink file looks the video up by its disc path in `video-pack/` and plays the replacement through the same output path. Audio stays the game's own so lip sync is kept.

## Risks

- The first run builds the pack slowly (about 1000 textures is quick; the full set and videos can take hours on a GPU).
- Pictures with transparent edges or sharp UI text can upscale badly: add per-texture exclusions.
- Texture names change if the game's data differs (other regions or revisions): packs are per game ID and revision.

## Audio notes that went with this work

- `lwarx`/`stwcx.` are emitted as plain loads and stores (`emit.py`). This is correct because all guest threads run one at a time on a single host thread, so there is no race to guard. Only the audio output runs on another thread, and it talks to the game only through the sample ring (atomic read and write counters with acquire/release ordering).
- Audio output is already on its own thread (SDL stream callback), reading from a ring that the game's AI DMA fills in step with the game clock, with fractional resampling for drift. See `recomp/runtime/audio.c`.

Status (0.2.8): Build pack now reads the pictures from the disc image picked in the launcher, then upscales them with make_texture_pack.py, and shows the estimated and built size. Collect textures still adds what the archives don't hold. Replacing Bink videos is not done yet.
