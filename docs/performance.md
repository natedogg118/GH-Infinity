# Performance & Diagnostics

GH: Infinity renders natively at **2560×1440** using ReXGlue's Xenos renderer on Mesa RADV (Vulkan).

---

## 60 Hz vs 120 Hz Mode

You can switch between **60 FPS** and **120 FPS** from the start screen (hold **L1 / Orange**) or in settings.

### Display-Synced Vertical Blank
Instead of drifting on a fixed software timer, the frame pacer waits directly on the PS5 display (`sceVideoOutWaitVblank` with `wsi_videoout_set_flip_rate(1)`), locking frames cleanly to every refresh at 60 Hz or every second refresh at 119.88 Hz.

### 120 FPS Stage Allowlist
At 120 FPS (8.34 ms frame budget at 1440p), Xbox-to-Vulkan command translation (`translate`) is the primary bottleneck—not GPU fillrate or file size. To guarantee smooth gameplay:

- **120 FPS mode:** Only the **51 verified stages** (`src/fast_venues.h`) that hold 120 Hz with ≤ 10 late frames per 10,000 are available in Quickplay+ / Party Play menus and random stage rotation.
- **60 FPS mode:** Every stage (including all 28 heavier stages such as *Metallic Lab*, *Serpent's Stronghold*, *The Monument*, *The Stage of Kings*, *Thorn Fortress*, *The Forum*, etc.) is unlocked and in rotation.
- **Quest mode:** Always keeps its required story stages.

---

## Stability & Runtime Protections

- **Chart Guard (`src/chart_guard.cpp`):** Prevents crashes if a player's note lookup references a note older than the active chart window, safely advancing to the oldest retained note.
- **Deferred Deletions (`src/deferred_deletions.cpp`):** Fixes small-pool memory leaks during long sessions with custom songs by properly recognizing custom song pool regions when retiring materials.
- **Queued Log Sink:** Log writes run on a dedicated background thread (`queued_file_sink.h`) so slow USB storage never stalls gameplay or audio threads.
- **Automatic Save Backups (`src/save_backups.cpp`):** Backs up your saves and custom song scores before each session (`userdata/save-backups/`, keeping the last 10) using atomic renames that survive power loss.
- **Crash & Exit Tracking (`boot-last.txt`):** Every launch logs `[last run]` indicating whether the previous session exited cleanly, crashed (with signal, address, and stack), or was closed externally.

---

## Reading the Logs

Logs are written to `<player-data>/logs/` (plus `/app0/boot.txt` for early startup before the player data folder is resolved):

- `[frames] the song: N frames at 120 Hz, M took two vertical blanks` — Per-song frame pacing summary.
- `[display] 30 s:` — How many refreshes frames stayed on screen over 30 seconds.
- `[stage] stage <id>` — Active venue ID.
- `[guitar N]` — Detected USB guitar, active reader (`USB FS` / `USBD`), and calibration state.
- `[deletions]` — Periodic small-pool usage and retired material count.
- `[last run]` — Exit status of the previous run.
