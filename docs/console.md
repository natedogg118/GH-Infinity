# Console Installation & Data Layout

GH: Infinity runs as a directory-style native PS5 homebrew title (`PPSA99883`). You can install and update it directly on your PS5 via **[RecompStore](https://recompstore.com/game/PPSA99883)** (recommended) or download the release zip manually from [GitHub Releases](https://github.com/natedogg118/GH-Infinity/releases/latest).

---

## Requirements

- A jailbroken PS5 capable of launching directory-style native apps (for example via `/mnt/usb0/homebrew/PPSA99883/` or internal `/data/`).
- Your own Xbox 360 *Guitar Hero: Warriors of Rock* disc image (`.iso`, tested with the USA retail release).
- **Storage:**
  - ~6 GiB for the base *Warriors of Rock* installation.
  - ~28 GiB total if you plan to keep and import all 9 optional Guitar Hero / Band Hero discs (you can safely remove the `.iso` files after verifying the imports).
  - External USB SSD (e.g., `/mnt/usb0`) is recommended for fast installs and plenty of song storage.

---

## First-Run Disc Setup

No PC installer is needed. On first launch, when no `assets/` are present yet:

1. Copy your *Warriors of Rock* Xbox 360 `.iso` into:
   - `<player-data>/import/`, **or**
   - the top level (root) of any connected USB drive (`/mnt/usb0` through `/mnt/usb7`).
2. Launch **GH: Infinity** from the PS5 home screen.
3. The on-TV **Setup Screen** detects the disc image and prompts you to start installation.
4. Once extracted, the console automatically applies `menus.patch` to generate the GH: Infinity menus locally—no copyrighted game files are ever shipped in the release package.
5. The disc's executable check is written last, so if an installation is interrupted, the next launch resumes cleanly.

---

## Updating Safely & External Player Data

For new installations, GH: Infinity separates **program files** from **player data** so you can replace the entire `PPSA99883` title folder during an update without losing saves, songs, or imports.

### Where Data Lives

`<drive>/ghwor-infinity/PPSA99883/` (for example `/mnt/usb0/ghwor-infinity/PPSA99883/`), placed on the same drive the title runs from (`/mnt/usb0`–`/mnt/usb7`, `/mnt/ext0`, `/mnt/ext1`, or `/data`). Keeping it outside `homebrew/` prevents homebrew launchers from scanning thousands of song files.

| Program Folder (`/app0`) — replaced on update | Player Data Folder — preserved across updates |
|---|---|
| `eboot.bin`, `sce_sys/`, `sce_module/` | `assets/` (extracted base game files) |
| `menus.patch`, `phone/`, `highway/` | `userdata/` (saves, profiles, scores, playlists, phone PIN, save backups, imports, mods, highways, `cache/`) |
| `boot.txt`, `boot-last.txt`, `stopped/` | `songs/`, `songs-removed/`, `dlc/`, `import/` |
| `ps5-env.txt`, `player-data.txt`, `profile.on` | `ghwor_options.toml`, `ghwor.toml`, `logs/`, `profile-N.txt`, `radv-shader-cache/` |

### Existing In-Title Installations

If an older installation already has its `userdata/`, `songs/`, `dlc/`, or `assets/` inside `/app0`, GH: Infinity leaves it there untouched and never moves or deletes your files behind your back.

### Safety Checks on Launch

GH: Infinity uses a `player-data.txt` marker (`id=` and `at=`) to verify your data folder. If the expected drive is disconnected, cannot be written, or has a mismatched marker, the game **stops immediately** and shows the reason on-screen (and in `/app0/boot.txt`) rather than starting with an empty save.

If you move your external folder to a different drive or USB port number, the game automatically detects the matching `id=` marker and rewrites full paths in `library.txt`, `content_packages.txt`, `dlc_library.txt`, `import-done.txt`, and `highways.txt` (keeping `.bak` copies).

### Updating the Title

1. Close **GH: Infinity** completely (note: if the game is suspended behind the PS5 home screen, close it first).
2. Update **[GH: Infinity](https://recompstore.com/game/PPSA99883)** in **RecompStore**, or replace the `PPSA99883` title folder manually with the new release.
3. Launch the game—your external `ghwor-infinity/PPSA99883/` folder is automatically detected and re-linked, and any updated `menus.patch` is applied at startup.

---

## Optional `ps5-env.txt` Overrides

A PS5 title does not receive standard OS environment variables, so `ps5-env.txt` in `/app0` (and optionally in the player data folder) provides key-value overrides (`NAME=value`, lines starting with `#` are ignored):

| Variable | Example / Default | Purpose |
|---|---|---|
| `GHWOR_PLAYER_DATA` | `/mnt/usb0/ghwor-infinity/PPSA99883` | Pin a custom player data folder (`/app0` forces in-title storage) |
| `REX_GHWOR_FRAME_RATE` | `60` or `120` | Override target frame rate at startup |
| `REX_HID_DRIVERS` | `sdl3,guitar` (set `sdl3` to disable USB guitar driver) | Select active HID input drivers |
| `REX_GPU_VBLANK_FOLLOWS_DISPLAY` | `true` (`false` disables display-synced vblank) | Toggle `sceVideoOutWaitVblank` sync |
| `REX_GHWOR_DEFERRED_DELETIONS` | `true` (`false` uses legacy behavior) | Toggle small-pool deferred deletions |
