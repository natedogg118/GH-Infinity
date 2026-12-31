# Install GH: Infinity

## What you need

- A PS5 that runs homebrew titles from a folder (a `homebrew` folder that your homebrew loader shows on the home screen).
- A disc image (`.iso`) of **your own** Xbox 360 disc of Guitar Hero: Warriors of Rock, USA, Europe version. It must be one file, not compressed.
- About 6 GB of free space for the game, and the size of the image while you install.

## First install

### Option A: RecompStore (recommended)

1. Open **RecompStore** on your PS5 and find **[GH: Infinity](https://recompstore.com/game/PPSA99883)** (`PPSA99883`).
2. Install it from RecompStore. The tile **GH: Infinity** shows on the home screen.
3. Continue at **First start and disc setup** below.

### Option B: Manual install

1. Download `GH-Infinity-PS5-v….zip` from the [releases](https://github.com/natedogg118/GH-Infinity/releases). Do not use "Source code".
2. Unpack it on a computer.
3. Copy the folder `PPSA99883` to the `homebrew` folder of your PS5's drive:

   | Drive | Folder |
   |---|---|
   | Internal | `/data/homebrew/PPSA99883/` |
   | M.2 SSD | `/mnt/ext1/homebrew/PPSA99883/` |
   | USB drive | `/mnt/usb0/homebrew/PPSA99883/` |

   `eboot.bin` must be directly in `PPSA99883`. The tests used a USB SSD. The other drives are not tested.
4. Refresh your homebrew list. The tile **GH: Infinity** shows on the home screen.

### First start and disc setup

1. Start **GH: Infinity**. The first screen names the two places for your disc image: a folder on the drive, or the top level of a USB drive.
2. Close the game, copy the disc image to one of these places, and start the game again.
3. Press the button that the screen names. The game copies its files and makes its menus. Leave the PS5 on.
4. The game starts again. On the first start, choose 60 or 120 FPS. Settings, Graphics can change it later.

You can delete the disc image from the PS5 after the game works. Keep your own copy.

## Your files

A new install keeps your saves, songs, imports and settings outside the program's folder, on the same drive:

`<drive>/ghwor-infinity/PPSA99883/`

**Never delete this folder.** The game also makes backups of the saves in it.

## Update

1. Close the game.
2. Update **[GH: Infinity](https://recompstore.com/game/PPSA99883)** (`PPSA99883`) in **RecompStore**, or replace the folder `homebrew/PPSA99883` manually with the new release.
3. Leave `ghwor-infinity` as it is.
4. Start the game.

If the settings folders `userdata` and `assets` are inside your `homebrew/PPSA99883`, you have an install of the old kind. Then copy the new files over the
old ones, and delete nothing.

## The phone page

1. Start the game and open **Quickplay+**. The song list shows an address and a PIN.
2. Open the address on a phone in the same home network, and enter the PIN.

The page uses plain HTTP. Use it only in your own home network, and never open its port to the internet. The page can download songs from
the community site Chorus Encore if you ask it to. The game sends nothing else to the internet.

## Guitars

- **CRKD Gibson Les Paul:** set the switch to P3 and the dial to 1.
- Connect the guitar or its receiver by USB. Press a button on the guitar first, so that it gets your profile.
- **Settings, System, Check the guitar** tests the frets, the strum bar, the whammy bar and the tilt.
- **Settings, System, Import games and songs** adds discs and song packages without a phone.
- **Settings, System, Controller and guitar** shows and changes the buttons, and tests your controller.

## It does not start

- "Another version": the disc image is not the USA, Europe version.
- "Damaged or not complete": copy the image again.
- Start the game once more. After a crash it asks whether you want to report it, and shows a QR code.
- Nothing shows on the TV: the folder `reports` in the game's data may have a file `report-….txt`. It is made to be shared.
- The file `boot.txt` in `PPSA99883` says how far the start came. Do not share it as it is: it can have the name of a song.

## Report a problem

- After a crash or a hang the main menu asks: **Report**, **Not now** or **Do not ask again**.
- You can also open **Settings, System, Report a problem** on the TV, or **Settings, System** on the phone page.
- You see the whole report first. Scan the QR code, or press **Open on GitHub** on the phone page. GitHub opens with the form filled in.
- You need a free GitHub account. **Reports are public**, with your GitHub name. You can change every field before you submit it.
- The report has the game's version, the PS5's firmware, the model numbers of your USB controllers, where the program stopped, a few settings, how long the game ran and what
  you did last in it (for example "song playing 22 s"). It has no PIN, no addresses of your network, no names of users and no files. The name of the song is in it only when you add it.
- The game sends nothing by itself.
