# Release notes

## 1.3.0

Build 161. New since 1.2.0 (build 155):

**Problem reports**

- After a crash or a hang, the main menu asks whether you want to report it: Report, Not now, or Do not ask again.
- You see the whole report first. A QR code on the TV or the phone page opens GitHub with the form filled in. You submit it with your own free account.
- Also at any time: Settings, System, "Report a problem", on the TV and on the phone page.
- The game sends nothing by itself. Reports on GitHub are public. A report has no PIN, no addresses of your network, no names of users and no files. The name of the song is in it only when you add it.
- Without internet, the report is a text file in the folder `reports` of the game's data.

**Not tested yet:** "Do not ask again", the question after a failed import, and the question before the game loads, after a crash at the start.

**Update:** close the game and replace the folder `homebrew/PPSA99883`, or update in RecompStore. Never delete the folder `ghwor-infinity`: it has your saves and songs. If the folders
`userdata` and `assets` are inside `PPSA99883`, copy the new files over the old ones and delete nothing.

## 1.2.0

Build 155. New since 1.1.0 (build 153):

**Import screen on the TV**

- Settings, System, "Import games and songs" imports your discs and song packages in the game, with the controller. You need no phone and no network.
- It lists the disc images, Xbox 360 song packages and Rock Band packages in the `import` folder and at the top level of USB drives, and the games that you imported.
- Scan again, add new packages, import a disc, cancel. It shows the progress and the reason when something does not work.
- Without files, it says where to put them.

**Corrections**

- Imports also work when the phone page is off.

**Only on the phone page:** delete a disc image, discard an import, turn an imported game on or off.

**Not tested yet:** a disc import that is started from the new screen (packages are tested), the new screen with a real guitar, imports with the phone page off, and all that 1.1.0 names below.

**Update:** close the game and replace the folder `homebrew/PPSA99883`, or update in RecompStore. Never delete the folder `ghwor-infinity`: it has your saves and songs. If the folders
`userdata` and `assets` are inside `PPSA99883`, copy the new files over the old ones and delete nothing.

## 1.1.0

Build 153. New since 1.0.0 (build 143):

**Controller and guitar screens**

- New screens with pictures, on the TV (Settings, System, "Controller and guitar") and on the phone page (tab "Controls").
- Choose the button for each colour, the open note and Star Power. If another note has the button, the two swap.
- A test for all 16 buttons and both sticks of a controller, and one for a USB guitar.
- The screens show that both sticks are the whammy bar.
- Choose what each part of a CRKD Les Paul does in keyboard mode (dial 9).
- A little movement in the game's style. The phone page has a button that turns it off.

**Songs**

- Rock Band packages for the Xbox 360 (RB3 CON, for example `.rb3con`), from the phone page or the Import tab. Guitar, bass and drums.
- New songs show in the song list without a restart. Leave the list and open it again. The first own song of all, or the first song of some games, still needs a restart.

**Corrections**

- The texts name the touch pad, not Create: the PS5 keeps the Create button for itself.

**Not possible:** Rock Band songs with encrypted audio. The page says so and leaves them out.

**Not tested yet:** the new screens with a real guitar, a Rock Band package with more than one song, and all that 1.0.0 names below.

**Update:** close the game and replace the folder `homebrew/PPSA99883`, or update in RecompStore. Never delete the folder `ghwor-infinity`: it has your saves and songs. If the folders
`userdata` and `assets` are inside `PPSA99883`, copy the new files over the old ones and delete nothing.

## 1.0.0

The first public release (build 143), from GHWoR: Ultimate Edition 2.5.0.

**The game**

- Guitar Hero: Warriors of Rock on a PS5, at 60 or 120 FPS and 2560x1440, enlarged to 4K.
- It installs from your own disc image on the PS5.
- New menus, title screen and loading picture.
- At 120 FPS, only the stages that held it in the tests can be chosen.
- Backups of the saves.

**Songs**

- Imports on the PS5: Guitar Hero II, III, Aerosmith, World Tour, Metallica, Smash Hits, Van Halen, 5 and Band Hero.
- Xbox 360 song packages and Clone Hero songs, with a heading for each game.

**Controllers**

- USB guitars with whammy bar and tilt, and a check for them.
- Highway style: Classic, or Modern with your controller's buttons on the notes.
- Your own buttons for the lanes, the open note and Star Power.

**The phone page**

- Settings, songs, imports, records and rewards.

**Not in this version:** online play, the shop, the galleries, GH Studio, drums and vocals for the songs of Guitar Hero II, III and Aerosmith.

**Not tested yet:** two or more players, drums, a microphone, guitars other than the CRKD Gibson Les Paul, the import of Aerosmith's songs on a PS5, an install on
the internal drive or an M.2 drive, and any PS5 other than the developer's.

**You need** your own Xbox 360 disc image. This package has the recompiled program code. It has no songs, no charts and no original game files.

## Support

- The original project, Gustavo Garcia: [ko-fi.com/elguslml](https://ko-fi.com/elguslml)
- This port, natedogg118: [ko-fi.com/natedogg118](https://ko-fi.com/natedogg118)
