# Disc & DLC Imports

GH: Infinity can convert and import your own Xbox 360 *Guitar Hero* and *Band Hero* discs and DLC packages **directly on the PS5** via the Phone Page's **Import** tab—no PC required.

---

## Supported Discs

Place your `.iso` files in `<player-data>/import/` or at the top level of a USB drive (`/mnt/usb0`–`/mnt/usb7`). Discs are identified automatically by their `default.xex` title ID:

| Xbox 360 Disc | Songs | Characters | Stages | Notes |
|---|---:|---:|---:|---|
| **Guitar Hero II** (`415607E7`) | 90 folders (74 + 16 co-op) | — | — | Guitar & bass/rhythm charts; 8.2 GB |
| **Guitar Hero III: Legends of Rock** | 75 folders (73 + 2 co-op) | 75 | — | Converted on-console (~356 s) |
| **Guitar Hero: Aerosmith** | 42 | 154 | — | Includes Joe Perry battle arrangements |
| **Guitar Hero World Tour** | 86 | 9 | ✓ | Full band, venues & motion capture |
| **Guitar Hero: Metallica** | 49 | 16 | ✓ | Includes in-the-round stage handling |
| **Guitar Hero Smash Hits** | 48 | 1 | ✓ | Adds Mario Greendale |
| **Guitar Hero: Van Halen** | 47 | 8 | ✓ | |
| **Guitar Hero 5** | 85 | 21+ | ✓ | |
| **Band Hero** | 65 | 37 | 10 | ~90 s on PS5 |

> [!NOTE]
> **How Imports Work:**
> - Discs convert one at a time on a background thread into `userdata/import-work/<game>/`. Conversion pauses automatically while you are playing a song (but continues during the main menu demo).
> - Canceling an import leaves no partial files behind.
> - Finished imports are activated on the next game restart, and any previous version is moved to `userdata/import-replaced/`.
> - **Toggling Games:** Each imported game can be enabled or disabled from the Import tab without deleting its files (`userdata/import-off/`).
> - **Deleting Source ISOs:** The **Delete image** button appears only after the import is verified and active (`userdata/import-done.txt`).

---

## Xbox 360 DLC Packages

Place Xbox 360 song DLC packages (Content Type 2 for *Warriors of Rock*, *Guitar Hero 5*, *World Tour*, or *Band Hero*) in `import/` or at the top level of a USB drive, then tap **Add** in the Import tab.

- Packages are safely copied to `dlc/` via temporary `.part` files and size-verified.
- Downloadable songs are grouped under their respective game headings in Quickplay+ rather than all lumped together under "Downloadable Content".

---

## Rock Band Packages (RB3 CON)

Xbox 360 packages with Rock Band songs (CON, LIVE or PIRS, for example `.rb3con`) work too. Upload one on the phone page, or place it in `import/` or at the top level of a USB drive and tap **Add**.

- They have guitar, bass and drums, and show under **Rock Band** in the song list.
- Leave the song list and open it again to see a new song.
- Songs with **encrypted audio** cannot play. The page says so and leaves them out.
- The game plays the audio from the package, so it keeps the package in `songs/Downloads/`.

---

## Clone Hero & Rock Band Songs

- Place Clone Hero song folders in `songs/` or download `.sng` packages from Chorus Encore using the Phone Page.
- **Rock Band Headings:** Songs whose `song.ini` specifies a Rock Band `icon` (`rb1`–`rb4`, `tbrb`, `gdrb`, `lrb`, `rbb`, `rbacdc` and DLC variants) are automatically grouped under their corresponding Rock Band game heading in the song list.

---

## Duplicate Song Hiding

When the same song exists across multiple games, GH: Infinity hides lower-priority duplicates in Quickplay+ while keeping live versions, remixes, overcharts, and Guitar Hero II **(Co-op)** arrangements visible. Nothing is deleted—you can toggle this in Settings (`ghwor.hide_duplicate_songs`).

---

## Selecting Imported Characters

Imported characters do not appear on the initial profile creation screen (which shows the 20 base rockers). After creating a profile:
1. Open **Quickplay+** and select your player card in the lobby.
2. Choose **Change Rocker**, then browse by game, rocker, and outfit.
