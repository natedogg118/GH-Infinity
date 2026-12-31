# A controller's buttons in a song

Settings, System, "Controller buttons in a song" (with pictures and a button test: "Controller and guitar" there, and the phone page's Controls tab): `ghwor.pad_green`, `pad_red`, `pad_yellow`, `pad_blue`, `pad_orange`, `pad_open` and `pad_star`. The defaults are Guitar Hero III's: L2, L1, R1, R2, cross, circle and the whole D-pad.

- **Only in a song.** The menus and a song's pause keep their buttons. The SDK reads the choice only on Guitar Hero III's layout.
- **One button plays one thing** (`Place` in `src/song_buttons.cpp`): what had the button gets the other one's. A player who steps through the buttons moves only the one where they stop.
- **Star Power**: a click of the touch pad always works too (the PS5 keeps the Create button for itself). With "D-pad", a direction that plays a note does not start Star Power.
- **Reset**: square on a row, or "Default buttons" for all seven.
- **How it reaches the driver**: `Apply` writes `hid.sdl.gamepad_song_binds` with the section `*`, which the SDK reads for every controller that has no section of its own. The driver watches the setting, so a change acts at once.
- The whammy bar stays on both sticks. Any direction counts. It has no setting. Both button screens show it.

Tested on the PS5 (30 December 2026, builds 140 and 141): green on R1 and yellow on L2 pressed these lanes, blue on "up" too. The labels of the Modern style followed. The choice was there after a restart, and both resets worked. Not tested: the phone page's rows, two controllers.
