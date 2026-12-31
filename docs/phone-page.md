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
- **Chorus Encore Downloads:** Search [Chorus Encore](https://enchor.us) directly from your phone and send `.sng` charts straight to the PS5 (`songs/Downloads/`), or upload a `.sng` file or a Rock Band package (RB3 CON, up to 400 MB) from your phone.
  - Overcharts (level 8+, 30+ NPS, or labeled "overchart") are filtered out by default in search results.
  - Newly downloaded songs are converted between songs and added to the running session automatically (up to 64 new songs per session). They show in the game's song list when you leave it and open it again.
- **Remove Songs:** Songs removed via the phone page are safely moved to `songs-removed/` on the next start—never permanently deleted.

### 2. Queue
- View and reorder the live **Quickplay+ queue** while a song is playing.
- Changes are versioned so multiple connected phones never overwrite each other's edits.
- Launch a song or playlist directly from your phone.

### 3. Timing
- **Per-Song Hit Timing Report:** Tracks your last 200 songs (`userdata/timing.txt`), measuring early/late hit distribution (35 / 50 / 65 ms grades) on strummed notes at full speed.
- **Calibration Advisor:** Once you have at least 2 recent songs (150+ notes within 25 ms spread) at the same calibration, the page suggests concrete **Audio** and **Video** lag adjustments.

### 4. Controls
- **PS5 controller:** Choose the button of each note on a picture of the controller, and test every button and both sticks. A change works at once.
- **USB guitar:** Displays connected USB guitars, whether a Guitar Check calibration is saved, and lights up each fret, strum, whammy, and tilt input in real time.
- **Guitar as keyboard:** Choose what each part of a CRKD Les Paul does on dial 9. A change works from the next start.
- **Movement:** Turns the tab's animations on or off for your device.

### 5. Settings (and Import / Records / Backups)
- **Settings:** Shares the exact same unified settings table as the in-game Settings menu (**Gameplay**, **Highway**, **Stages & Bands**, **Graphics**, **Sound**, **Cheats**, **System**). Changes like **Highway Style** (Default, Black, or Modern) and note colors apply live; restart-required settings are clearly flagged.
- **Import:** Scan `import/` and the root of USB drives (`/mnt/usb0`–`/mnt/usb7`) for Xbox 360 Guitar Hero / Band Hero ISOs, DLC packages and Rock Band packages, start/cancel background disc conversions, toggle imported games on/off, and delete verified source ISOs once imported.
- **Rewards & Records:** View your profile level, unlocks, statistics, and best scores/stars per instrument and difficulty.
- **Report a problem:** See the whole report of the last crash or problem, and open it as a filled-in issue on GitHub. Reports there are public.
- **Save Backups:** View the last 10 automatic save backups (`userdata/save-backups/`) and queue a verified one-click restore for the next launch.
