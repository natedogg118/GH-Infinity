# Architecture

GH: Infinity adapts **GHWoR: Ultimate Edition** (originally targeting Windows with NativeXRenderer/DiligentCore) to run natively on the PlayStation 5 (`PPSA99883`).

---

## Windows vs PS5 Differences

| Subsystem | Windows (Upstream) | PS5 (GH: Infinity) |
|---|---|---|
| **Renderer** | NativeXRenderer (DiligentCore) | ReXGlue Xenos Vulkan renderer on Mesa RADV (`src/ps5/native_x_renderer_stub.cpp` stubs NativeXRenderer queries) |
| **Launcher** | RecompLauncher desktop app | None—replaced by on-console **Disc Setup**, the **Import screen** on the TV, **Phone Page Import**, and optional `ghwor-import` CLI |
| **Thread Waits** | Win32 events and timers | ReXGlue portable events (`src/thread_waits.cpp`) |
| **Input** | XInput / GameInput / SDL3 | DualSense (`sdl3`), custom PS5 USB guitar driver (`guitar`, 17 IDs via USB FS), and `libSceKeyboard` (KEYJAM) |
| **Menus & Assets** | Modified files shipped with launcher | `menus.patch` applied on-console to the user's own extracted disc files on first run or update |
| **Executable** | `GHWoR.exe` | Native PS5 ELF `eboot.bin` (`PPSA99883`), linked with `ps5/link-title.sh` |

---

## Key Port Subsystems

- **Modern Highway Style (Builds 132–140):** Custom highway renderer assets (`ps5/highway/*.bin`) with custom raised buttons, Star Power notes, strike-line hit sprites (glow, smoke, sparks), lane labels, and live switching from the Phone Page or pause menu.
- **Unified Settings Table (`src/settings_table.cpp`):** Single source of truth driving both the in-game Settings menu and the Phone Page's Settings tab (`Gameplay`, `Highway`, `Stages & Bands`, `Graphics`, `Sound`, `Cheats`, `System`), plus `game.*` bindings into game scripts.
- **On-Console Menu Patching (`src/ps5/menu_patch.cpp`):** Applies `menus.patch` against the user's own extracted `assets/` so no copyrighted game assets are distributed in builds.
- **External Player Data (`src/player_data.cpp`, `src/ps5/player_data_ps5.cpp`):** Resolves `<drive>/ghwor-infinity/PPSA99883/` via `_fstatfs` and `boot.txt` verification without ever recursively walking USB drives.
- **Offline Menu Cleanup:** Removes dead Xbox LIVE Shop, Facebook/Twitter sharing, Leaderboards, Galleries, and GH Tracks entries from scripts (`src/imported_scripts.cpp`) while keeping local Song Records, Statistics, Practice, and Rocker Creator.
