<p align="center">
  <img src="docs/images/emblem.jpg" width="320" alt="GH: Infinity">
</p>

<h1 align="center">GH: Infinity</h1>

<p align="center">
  <a href="https://recompstore.com/game/PPSA99883"><img alt="Get it on RecompStore" src="https://img.shields.io/badge/Get%20it%20on-RecompStore-0070D1?style=for-the-badge&logo=playstation&logoColor=white"></a>
  <a href="https://github.com/natedogg118/GH-Infinity/releases/latest"><img alt="Download for PS5" src="https://img.shields.io/github/v/release/natedogg118/GH-Infinity?style=for-the-badge&label=Download%20for%20PS5&color=ff6a1a&logo=github&logoColor=white"></a>
</p>
<p align="center">
  <a href="https://github.com/natedogg118/GH-Infinity/releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/natedogg118/GH-Infinity/total?style=for-the-badge&label=Downloads&color=30363d"></a>
  <a href="https://github.com/ElGuslml/rexglue-sdk"><img alt="Powered by ReXGlue" src="https://img.shields.io/badge/Powered%20by-ReXGlue-AC162C?style=for-the-badge&logo=vulkan&logoColor=white"></a>
  <a href="https://github.com/ElGuslml/GHWoR-Ultimate-Edition"><img alt="Based on GHWoR: Ultimate Edition" src="https://img.shields.io/badge/Based%20on-GHWoR%3A%20Ultimate%20Edition-2f6b45?style=for-the-badge&logo=github"></a>
</p>
<p align="center">
  <a href="https://ko-fi.com/natedogg118"><img alt="Ko-fi: support me" src="https://img.shields.io/badge/Ko--fi-Support%20me-FF5E5B?style=for-the-badge&logo=kofi&logoColor=white"></a>
</p>

<p align="center">
  🎸 <b>Play GH: Infinity natively on your PS5.</b><br>
  An unofficial PS5 homebrew port inspired by and built upon <a href="https://github.com/ElGuslml">ElGuslml</a>'s <a href="https://github.com/ElGuslml/GHWoR-Ultimate-Edition">GHWoR: Ultimate Edition</a>, running at 1440p up to 120 Hz via <a href="https://github.com/ElGuslml/rexglue-sdk">ReXGlue</a> and Xenos Vulkan (RADV).
</p>

> [!IMPORTANT]
> **Bring your own game files.** This repository and its releases contain **no** game assets, disc images (`.iso`), original executables (`default.xex`), music, charts, or installed game data.
> - You must provide your own compatible Xbox 360 copy of *Guitar Hero: Warriors of Rock* (and any optional Guitar Hero / Band Hero discs or DLC you wish to import).
> - On first launch, the title extracts and patches your own disc image locally on the PS5 using `menus.patch`.
> - This project is not affiliated with or endorsed by Activision, Neversoft, or Microsoft.

---

## Key Features

- **Native 1440p @ 60 / 120 Hz on PS5 (`PPSA99883`)**:
  - Display-synced vertical blank (`sceVideoOutWaitVblank`) and RADV Vulkan presentation.
  - Toggle between **60 FPS** and **120 FPS** directly from the start screen (hold L1 / Orange) or settings. At 120 FPS, only the 51 verified stages that hold 120 Hz are included in rotation; at 60 FPS, all stages are available.
- **First-Run On-Console Disc Setup**:
  - Drop your *Warriors of Rock* Xbox 360 `.iso` into the `import/` folder or the root of a USB drive and set up the game straight from the PS5 screen—no PC launcher required.
- **On-Console Game & DLC Importer**:
  - Import songs, characters, and stages from **Guitar Hero II** (90 song folders incl. co-op), **Guitar Hero III** (75 song folders + 75 characters), **Aerosmith**, **World Tour**, **Metallica**, **Smash Hits**, **Van Halen**, **Guitar Hero 5**, and **Band Hero**, plus Xbox 360 DLC packages, Rock Band packages (RB3 CON) and Clone Hero `.sng` charts. New songs show in the song list without a restart.
- **Real USB Guitars, DualSense & KEYJAM**:
  - Direct PS5 USB guitar driver supporting 17 USB IDs (CRKD Gibson Les Paul in P3/dial 1, PlayStation RIFFMASTER, Gibson SG, Kramer, wired Xbox 360 Xplorer, and more) with analog whammy bar and tilt.
  - Built-in on-TV **Guitar Check** calibration wizard and per-user saved calibration.
  - **Import screen** on the TV: add discs and song packages with the controller, without a phone.
  - **Controller and guitar screens** on the TV and the phone page: choose your buttons on pictures of your controller or guitar, and test every button.
  - **DualSense** support using the Guitar Hero III fret layout, plus **touchpad-free** navigation across all menus (Triangle / Yellow fret).
- **Problem reports**: after a crash the game asks, shows the whole report, and opens a prefilled GitHub issue on your phone. It sends nothing by itself.
- **Phone Companion Web App (Port `8085`)**:
  - Mobile-first web UI (**Library**, **Queue**, **Rewards**, **Records**, **Timing**, **Controls**, **Import**, **Settings**) protected by a local PIN and accessible via QR code.
  - Live song queue, Chorus Encore search & download, per-song hit-timing & calibration advice, Rewards & Records, Save Backups & Restore, and live settings.
- **Visual Overhaul & Modern Highway Style**:
  - **2560×1440** internal rendering with **FXAA** edge smoothing, **4K Contrast Adaptive Sharpening (CAS)**, async shader compilation, and changed-tile-only texture uploads.
  - Brand-new **Modern** highway style (custom raised buttons, notes, Star Power visuals, hit glow/smoke/sparks, and controller lane labels), **Black** highway option, customizable lyrics (font, color, outline), and live switching.
  - Redesigned **GH: Infinity** UI: animated 40 FPS start-screen performance panel, glowing lobby cards, per-game song icons, numeric ratings, PS5 DualSense/guitar button glyphs, and an on-TV QR code phone panel.
- **Stability & Data Protection**:
  - **Chart Guard**, **Deferred Deletions**, **Duplicate Song Hiding**, **Automatic Save Backups**, and **External Player Data** (`<drive>/ghwor-infinity/PPSA99883/`) so title updates never overwrite your saves or songs.
- **Clean Offline Experience**:
  - Dead online services (Shop, Xbox LIVE Party, Leaderboards, Facebook/Twitter prompts, GH Tracks) are cleanly removed from menus.

---

## Documentation

| Guide | Covers |
|---|---|
| [Install, step by step](docs/INSTALL.md) | The release package, the first start, updates |
| [Release notes](docs/RELEASE-NOTES.md) | What is new in version 1.3.0 and what is not tested |
| [Console Installation & Data](docs/console.md) | Requirements, first-run Disc Setup, updating safely, external player data folder, `ps5-env.txt` |
| [Guitars & Controls](docs/guitars.md) | Supported USB guitars, CRKD Les Paul (P3 & KEYJAM), DualSense layout, the button screens and tests, Guitar Check calibration, touchpad-free controls |
| [Phone Companion App](docs/phone-page.md) | Connecting via QR/PIN, Library & Queue, Chorus Encore downloads, Timing advisor, Controls, Rewards/Records, Settings & Backups |
| [Disc & DLC Imports](docs/imports.md) | Supported Xbox 360 discs, GH II & GH III on-console conversion, DLC packages, Rock Band packages (RB3 CON), Clone Hero `.sng`, storage |
| [Visuals, Shaders & UI Overhaul](docs/visuals.md) | 1440p + FXAA + 4K CAS pipeline, Modern highway style, redesigned menus, PS5 glyphs & branding |
| [Performance & Diagnostics](docs/performance.md) | 1440p @ 60/120 Hz, display-synced vblank, 51 verified 120 FPS stages, Chart Guard, Deferred Deletions, logs |
| [Architecture](docs/architecture.md) | How the PS5 port differs from Windows/NativeXRenderer, ReXGlue + RADV, `menus.patch`, Modern highway style |
| [Building from Source](docs/BUILDING.md) | Linux build environment, LLVM/LLD & PS5 Payload SDK setup, `ps5/build.sh`, `ghwor-import`, and host tests |

---

## Quick Start

1. **Install GH: Infinity (`PPSA99883`) on your PS5** — pick one:
   - **RecompStore (recommended):** Open **RecompStore** on your PS5, find **[GH: Infinity](https://recompstore.com/game/PPSA99883)** (`PPSA99883`), and install it directly on the console. RecompStore also handles future updates cleanly without touching your saves or songs.
   - **Manual install:** Download the latest `GH-Infinity-PS5-v….zip` from [GitHub Releases](https://github.com/natedogg118/GH-Infinity/releases/latest) and copy `PPSA99883` to your PS5 homebrew location (for example `/mnt/usb0/homebrew/PPSA99883/`).
2. **Provide your *Warriors of Rock* Xbox 360 ISO**: place it in `<player-data>/import/` or at the top level of a USB drive (`/mnt/usb0`–`/mnt/usb7`).
3. **Launch GH: Infinity** from the PS5 home screen and follow the on-screen **Disc Setup** prompt.
4. **Connect a guitar or DualSense**, calibrate audio/video lag once, and optionally open the **Phone Page** shown in the song list (`http://<ps5-ip>:8085`).

See [docs/INSTALL.md](docs/INSTALL.md) and [docs/console.md](docs/console.md) for full details, storage recommendations, and how updates preserve your data.

---

## Testing Status (PS5 Hardware)

To be upfront about what has been verified on real hardware (tested on one PS5):

### Tested on PS5
- **Single-player gameplay** at 1440p (60 Hz and 120 Hz), including 51 verified 120 FPS stages, Clone Hero songs, save backups/restore, and the Phone Companion app.
- **DualSense controller** (GH III layout, menus, and touchpad-free Triangle navigation in Party Play).
- **1 real USB guitar:** **CRKD Gibson Les Paul** in **P3 mode (dial 1)** via both **USB cable** and **2.4 GHz wireless receiver** (including whammy bar and tilt), plus **PC / KEYJAM mode (dial 9)**.
- **On-console Disc Setup** (base *Warriors of Rock* ISO) and on-console **Import tab** for **Guitar Hero II**, **Guitar Hero III**, and **Band Hero** discs.
- **Controller and guitar screens** (1.1.0): every page, a button swap, the reset, and the controller test with all 16 buttons and both sticks.
- **Import screen on the TV** (1.2.0): one Rock Band package, scanned, added and converted without a phone.
- **Problem reports** (1.3.0): a forced crash and a forced hang, the question at the next start, the QR code, and the prefilled GitHub form.
- **Rock Band packages** (1.1.0): one package with one song, converted, shown in the list without a restart, and played.
- **First install from the release package**, with its own player-data folder.

### Not Yet Tested on PS5
- **Local multiplayer (2+ players):** simultaneous guitars/controllers, second player panel, and multiplayer Quickplay.
- **Other USB guitars:** PlayStation RIFFMASTER, CRKD Gibson SG, Kramer, wired Xbox 360 Xplorer, and other PS3/PS4/PS5 models (implemented and host-tested, not verified on console).
- **Drums and vocals / microphones.**
- **The new screens with a real guitar**, and Rock Band packages with more than one song.
- **Full on-TV Guitar Check** calibration steps with a real guitar (only the opening screen was checked on console; steps are host-tested).
- **Hot-plugged USB flash drives** (host-tested; an external USB SSD is tested on console).

> [!NOTE]
> **Use of AI:** AI coding agents (Claude and Gemini) were used extensively in developing this PS5 port, its build/import tooling, host tests, and documentation. All changes are reviewed, built, and tracked in Git, with real-hardware verification noted above.

---

## Credits & Inspiration

A huge thank you to **[Gustavo Garcia (ElGuslml)](https://github.com/ElGuslml)** and all contributors to **[GHWoR: Ultimate Edition](https://github.com/ElGuslml/GHWoR-Ultimate-Edition)**, which served as the foundation and primary inspiration for **GH: Infinity**.

- **[GHWoR: Ultimate Edition](https://github.com/ElGuslml/GHWoR-Ultimate-Edition)** — Copyright © 2026 Gustavo Garcia and contributors
- **[GXNova Launcher](https://github.com/ElGuslml/GXNovaLauncher)** — Disc & character/stage/song importers
- **[NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer)** — Rendering architecture and feature queries
- **[ReXGlue](https://github.com/ElGuslml/rexglue-sdk)** & **[rexglue-sdk-ps5](https://github.com/renan-marcel/rexglue-sdk-ps5)** — Static recompilation runtime & PS5 Prospero port
- **[GHWoR-PS5](https://github.com/gangouskhan/GHWoR-PS5)** — USB guitar reader, Guitar Check flow, and GH II MIDI rules

If you enjoy **GH: Infinity**, you can support this port at [ko-fi.com/natedogg118](https://ko-fi.com/natedogg118) and the original project at [ko-fi.com/elguslml](https://ko-fi.com/elguslml).

## License

- **License:** GNU General Public License v3.0 ([LICENSE](LICENSE)) with additional terms ([ADDITIONAL-TERMS.md](ADDITIONAL-TERMS.md)).
- **Attribution & Third-Party Notices:** [AUTHORS.md](AUTHORS.md) · [CREDITS.md](CREDITS.md) · [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) · [CONTRIBUTING.md](CONTRIBUTING.md)
