# The player's data outside the title's folder

Goal: an update can replace the whole title folder, and the saves, songs and imports stay. For a new installation the game
keeps them in a folder of its own on the same drive. **An installation that has its data in the title's folder stays exactly as it
is.** The game never moves, copies or deletes the player's data to get them to another place.

Code: `src/player_data.h` and `.cpp` (the rules), `src/ps5/player_data_ps5.cpp` (what it asks the console). All other code asks
`player_data::Folder()`. Test: `ps5/tests/player-data-test.sh`.

## What belongs to whom

`/app0` is the title's folder as the title sees it, for example `/mnt/usb0/homebrew/PPSA99883`.

| The player's (in the player's folder) | The program's (always in `/app0`) |
|---|---|
| `userdata/`: saves, profile, achievements, scores, playlists, phone PIN, save backups, imports, mods, highways, `cache/` | `eboot.bin`, `sce_sys/`, `sce_module/` |
| `assets/`: the game's files from the disc | `menus.patch`, `phone/` (the phone page and its pictures) |
| `songs/`, `songs-removed/`: Clone Hero songs | `boot.txt`, `boot-last.txt`: notes of the last two starts, written before the folder is known |
| `dlc/`: Xbox 360 packages | `ps5-env.txt`: read before the folder is known |
| `import/`: disc images to install or import | `profile.on`: a switch for tests |
| `ghwor_options.toml`, `ghwor.toml`: settings | `player-data.txt`: which folder was chosen |
| `logs/`, `profile-N.txt`, `radv-shader-cache/` | `stopped/`: the log of a start that stopped (see below) |

## Which folder

`<drive>/ghwor-infinity/<title ID>/`, for example `/mnt/usb0/ghwor-infinity/PPSA99883/`. `<drive>` is the drive that the title
runs from: `/mnt/usb0` to `/mnt/usb7`, `/mnt/ext0`, `/mnt/ext1` or `/data`.

- It is not inside `homebrew/`: programs that look for titles there would walk through all songs.
- The title ID is in the path, so a test title never shares a folder with the real one.

In the folder, `player-data.txt` is the **marker**: the folder is whole and in use. It holds a random number (`id=`) and the place where
the folder was at the last start (`at=`). `/app0/player-data.txt` is the **record**: the place that this title chose, and its number.

## The order

The first line that fits decides. "Data" means: something in `userdata`, `songs`, `songs-removed`, `dlc` or `assets`, or one of the
two settings files.

1. `GHWOR_PLAYER_DATA=<folder>` in `/app0/ps5-env.txt`: that folder. `/app0` means the title's folder.
2. `/app0/player-data.txt`: the place in it.
3. Data in `/app0`: there, as before. **Nothing is written: no marker, no record.** A folder that cannot be listed counts as data.
4. A marker in `ghwor-infinity/<title ID>` on a drive: that folder. This is the start after an update replaced the title's folder. The title's
   own drive comes first.
5. Nothing anywhere, a new installation: a new folder on the title's own drive. The game first makes a folder, writes a file, reads it,
   renames it and deletes it there. The marker is written last. If the title may not write there, or its drive is not known: `/app0`, with a record, so that the
   choice stays.

**A folder of your own choice** (1) is lost when an update replaces `ps5-env.txt`. So the game also puts a marker with `place=<folder>` in
the usual folder on the title's own drive. Rule 4 finds it.

**Drive numbers can change.** When the recorded place is not there, the game looks for the same folder with the same number (`id=`) on the other drives.

## When it stops

The game then shows the reason on the TV, writes it to `/app0/boot.txt` and `/app0/stopped/logs/`, loads nothing and ends. It does not start with an
empty save. It stops when:

- the chosen place is not there: the drive is not connected, or the folder or its marker is gone;
- the chosen place cannot be written;
- the marker has another number than the record: another drive has taken the place;
- a folder has data but no marker: half copied, or not the game's;
- two drives have a folder of this title, neither is the title's own drive, and there is no record;
- `GHWOR_PLAYER_DATA` is not a full path, or is a folder inside `/app0`;
- `GHWOR_PLAYER_DATA` names an empty folder although the data are somewhere else;
- a `player-data.txt` or the title ID cannot be read, and there is no data in `/app0`.

To start again from nothing on purpose: delete `/app0/player-data.txt` and take the old folder away.

## Which drive the title runs from

`/app0` does not say it. The game does this, only for a new installation or a chosen folder:

1. It writes a random number to `/app0/boot.txt`.
2. It asks `_fstatfs` of `/app0` for the folder that is mounted there.
3. It opens `boot.txt` in that folder, and in `homebrew/<title ID>`, `etaHEN/games/<title ID>`, `games/<title ID>` and `<title ID>` of each drive. The one with
   the same number is the title's folder. It is a proof, not a guess: another copy of the title has another number.

It opens single files with a known name. It never lists a drive.

## Files that hold full paths

Clone Hero's `library.txt` and the game's `content_packages.txt` name each file by its full path. So do some others. When a folder is at another place than
its marker says (`at=`), or the marker has no `at=`, the game changes these paths once, at the start, before anything reads them: `/app0/...` and the former
place become the present one. The previous file stays beside it (`.bak`). The marker is changed last, so a start that ends in the middle does it again.

- `userdata/clonehero/`: `library.txt`, `left_out.txt`, `list_names.txt`, `generation.txt`
- `userdata/0000000000000000/41560883/`: `content_packages.txt`, `dlc_library.txt`. When one changes, the song index is made again, as after an import.
- `userdata/import-done.txt`, `userdata/Mods/*/highways.txt`

With the data in `/app0` no file is changed. `ghwor-import` on another computer writes `/app0/...`: after you copy its result into an outside
folder, delete the `at=` line in that folder's `player-data.txt`.

