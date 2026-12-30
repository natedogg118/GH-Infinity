# Phone Companion Web App

While GH: Infinity is running, it hosts a mobile-first web interface on your home network at **port `8085`** (`http://<ps5-ip>:8085`).

---

## Connecting

1. Open **Quickplay+** and enter the song list—the on-TV panel displays the **URL**, a **QR code** you can scan with your phone's camera, and a **random PIN**.
2. Enter the PIN on your phone to unlock control.
   - The PIN is stored in `userdata/phone-pin.txt` (delete the file to generate a new PIN).
   - Five wrong PIN attempts lock the page for 60 seconds.
   - The web server uses plain HTTP for local home-network use only.

A persistent status bar at the top of the phone page shows **Now Playing** and the active target frame rate (**60 FPS** or **120 FPS**).

---

## Tabs

### 1. Library
- Browse, search, and filter your entire installed song library (source, genre, year, length, difficulty, stars).
- **Playlists:** Create and manage local playlists (`userdata/clonehero/phone-playlists.txt`).
- **Chorus Encore Downloads:** Search [Chorus Encore](https://enchor.us) directly from your phone and send `.sng` charts straight to the PS5 (`songs/Downloads/`), or upload a `.sng` file from your phone.
  - Overcharts (level 8+, 30+ NPS, or labeled "overchart") are filtered out by default in search results.
  - Newly downloaded songs are converted between songs and added to the running session automatically (up to 64 new songs per session).
- **Remove Songs:** Songs removed via the phone page are safely moved to `songs-removed/` on the next start—never permanently deleted.

### 2. Queue
- View and reorder the live **Quickplay+ queue** while a song is playing.
- Changes are versioned so multiple connected phones never overwrite each other's edits.
- Launch a song or playlist directly from your phone.

### 3. Timing & Guitar
- **Per-Song Hit Timing Report:** Tracks your last 200 songs (`userdata/timing.txt`), measuring early/late hit distribution (35 / 50 / 65 ms grades) on strummed notes at full speed.
- **Calibration Advisor:** Once you have at least 2 recent songs (150+ notes within 25 ms spread) at the same calibration, the page suggests concrete **Audio** and **Video** lag adjustments.
- **Live Guitar Tester:** Displays connected USB guitars, whether a Guitar Check calibration is saved, and lights up each fret, strum, whammy, and tilt input in real time.

### 4. Settings (and Import / Records / Backups)
- **Settings:** Shares the exact same unified settings table as the in-game Settings menu (**Gameplay**, **Highway**, **Stages & Bands**, **Graphics**, **Sound**, **Cheats**, **System**). Changes like **Highway Style** (Default, Black, or Modern) and note colors apply live; restart-required settings are clearly flagged.
- **Import:** Scan `import/` and the root of USB drives (`/mnt/usb0`–`/mnt/usb7`) for Xbox 360 Guitar Hero / Band Hero ISOs and DLC packages, start/cancel background disc conversions, toggle imported games on/off, and delete verified source ISOs once imported.
- **Rewards & Records:** View your profile level, unlocks, statistics, and best scores/stars per instrument and difficulty.
- **Save Backups:** View the last 10 automatic save backups (`userdata/save-backups/`) and queue a verified one-click restore for the next launch.
