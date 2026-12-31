# How the PS5 port works

For people who change the code. To install or build, read [INSTALL.md](INSTALL.md) and [BUILDING.md](BUILDING.md).

| Part | Windows | PS5 |
|---|---|---|
| Renderer | NativeXRenderer | ReXGlue's Xenos renderer on Vulkan (Mesa's RADV, linked into the title). `src/ps5/native_x_renderer_stub.cpp` stands in for NativeXRenderer. |
| Launcher | GXNova Launcher | None. Its importers are linked into the game. |
| Thread waits | Win32 events and timers | ReXGlue's portable events (`src/thread_waits.cpp`) |
| Program | `.exe` | Title `PPSA99883`, linked by `ps5/link-title.sh` |

Paths below are in the player's folder ([PS5-player-data.md](PS5-player-data.md)), except where they begin with `/app0`, the title's folder.

## First start

`src/game_setup.h`, `src/ps5/game_setup.cpp`, `src/setup_screen.cpp`. Without the game's files the title shows a setup screen. It reads the player's disc
image (`src/ps5/iso.h`) and writes the disc's program last, so a stopped installation goes on at the next start.

**The menus are made on the console** (`src/ps5/menu_patch.cpp`): `/app0/menus.patch` has this port's menus as changes to the disc's own files. A new version of
the patch is applied at the next start. `ps5/menus/make-patch.py` describes the format.

## Imported content

`src/game_import.cpp` (the queue and the page's requests) and `src/ps5/game_convert.cpp` (the launcher's importers).

1. The disc is known by the title number of its `default.xex`.
2. An import works in `userdata/import-work/<game>/`, on a thread of its own, and waits while a song plays.
3. The next start puts it in place. The version that it replaces goes to `userdata/import-replaced/`.
4. "Delete image" appears only when the import from that image is in place.

`src/ps5/gh2_songs.cpp` makes Guitar Hero II's songs, `src/ps5/gh3_songs.cpp` those of Guitar Hero III and Aerosmith, whose discs have the same format.
`ps5/import/` also builds the importer as a program for Linux.

## The phone page

`src/phone_server.cpp` is the web server, on port 8085. `src/phone_page.cpp` is the game's side, `ps5/phone/index.html` the page. It is plain HTTP, for a
home network. The PIN is random, in `userdata/phone-pin.txt`: delete the file to change it. Five wrong PINs lock the page for a minute. The log
never has the PIN. The phone asks Chorus Encore for songs, and the PS5 downloads the chosen chart from `files.enchor.us`. No other host is asked.

## The start screen

`src/performance_panel.h`: 60 or 120 FPS, with the pack's own pictures. The choice is saved.

## Only tested stages at 120 FPS

`src/fast_venues.h` lists the stages that hold 120 FPS. All others are locked at 120 FPS and free at 60 FPS. To add one: play at least 3 songs and 25,000 frames on it
at 120 FPS and 1440p, with at most 10 late frames in 10,000. The Quest keeps its own stages.

## Picture and shaders

The game is drawn at 2560x1440, smoothed (FXAA) and enlarged to 4K with contrast adaptive sharpening. Shaders of earlier starts are compiled before the
game draws, so keep `userdata/cache` and `radv-shader-cache`. The display runs at 119.88 Hz.

`ps5/driver/0001-completion-and-loss.patch` changes how the Vulkan driver waits for the graphics chip and reports a loss.

## Real guitars

`src/ps5/guitar/` reads USB guitars itself, because the PS5 gives a title no guitar as a controller. It never writes to a device. 17 USB IDs are known
(`guitar_name` in `guitar.cpp`). `REX_HID_DRIVERS=sdl3` in `/app0/ps5-env.txt` turns it off. The log has a line `[guitar N]` for each guitar.
`src/ps5/ps5_keyboard.cpp` is for guitars that play as a USB keyboard.

## The guitar check

`guitar_setup.*` has the steps, `guitar_screen.*` the screen. A setup is saved in `userdata/guitars/`, one for each user of the PS5 and each model. The file has the console's
local number of the user, never a name. The report is `logs/guitar-check-<vid>-<pid>.txt`.

## The controller and guitar screens

`src/ps5/controls_screen.cpp` draws them on the TV with Dear ImGui, from the pictures `ps5/phone/tv-*`. `tv-lit.jpg` has the lit parts at the same places as `tv-plain.jpg`.
The phone page's Controls tab is the same in HTML, with `ps5/phone/ctl-*`. `phone_server.cpp` lists its pictures. A phone keeps them for a week, so a changed picture needs a new name.
`src/ps5/pad_state.cpp` (`GET /api/pad`) gives the controllers' buttons, `GET /api/guitar` the guitars. The PS5 keeps the Create button for itself, so SDL's "Back" is a click of the touch pad.
The buttons are in [technical/controller-buttons.md](technical/controller-buttons.md).

## The Import screen on the TV

Settings, System, "Import games and songs" (`src/ps5/import_screen.cpp`), only from the main menu. There is no second importer: a thread of the screen asks `game_import::Handle` what the phone page asks, and `song_manager::Handle` for `/jobs`, the songs added since the start. So the thread that draws never waits for a drive. The importers also start with `ghwor.phone_page = false`, and wait while a song plays. `src/ps5/stone_screen.h` has the drawing that this screen and the controller screens share.

## Problem reports

`src/problem_report.cpp` makes the report from an allow list: it never copies text of a log. `src/ps5/problem_watch.cpp` notices a crash, a failed start, a hang (30 s without a frame) and a failed import. `src/ps5/report_screen.cpp` asks and shows the QR code. `ps5/where.py <symbols> <report>` names the functions of a report's addresses, with the linked program of the same build (`ps5-link/link/llvm-pie.elf`). The field ids of `.github/ISSUE_TEMPLATE/report.yml` are part of the address that the game makes: do not rename them. Tests: `ps5/tests/problem-report-test.sh` and `qr-code-test.sh`.

## Rock Band packages

`src/song_import.h`, `src/ps5/song_import.cpp`. A package goes to `songs/Downloads/<name>/<name>.rb3con` and stays there, because the game plays its audio from it. A song of it is
`<package>/<its key>` in `library.txt`. Audio is encrypted when the first number of its `.mogg` is not 10. `ps5/tests/rock-band-package-test.sh <package>` tests it on a computer.

## New songs without a restart

When the song list opens, `songlist_create` runs `ghwor_new_songs` before the list is built. It asks `$ghwor_new_song` (`src/phone_page.cpp`) for each new song and sets its first tags.
`clonehero_songs::ListNew` puts the song into the list of its source. A song without tags stays out, because its end would crash the game. The sources "Clone Hero" and "Rock Band"
always have a list. A first song of another source shows under "Clone Hero" until the next start.

## Controllers without a touch pad

Nothing needs a click of the touch pad. TRIANGLE opens the highway's menu in a song's pause, and TRIANGLE held opens a player's panel on the main menu.

## Things to know about a PS5 title

- `libSceMouse` is null until `sceSysmoduleLoadModule(0x00A9)`.
- A title gets no environment variables. `src/ps5/ps5_title.cpp` reads `/app0/ps5-env.txt`.
- The host stack of a thread is taken from the title's flexible memory as a whole. The port uses 4 MiB for a guest thread.
- `lstat` and `fcntl` on a socket answer "Permission denied". `stat` works.
- The console copies the tile's name and pictures when the title is registered. The home screen's background needs `sce_sys/pic0.dds` (BC7, 3840x2160, DX10 header), which `ps5/pic0dds.py` makes.
- LLD 20 imports the driver's absent weak functions, and the converter then fails. The title is linked with LLD 18.
