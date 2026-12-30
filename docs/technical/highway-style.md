# The highway's style: Classic and Modern

`ghwor.lane_style` (settings: Highway, "Highway style"; also in the highway's menu of a song's pause and on the phone page). `classic` is the game's own look and the default. `modern` has flat buttons with the controller's labels, notes of the same shape, long notes and hits to match. A change acts at once, also in a song.

- **Pictures**: all are our own drawings. `ps5/highway/make.py <out>` makes `ps5/highway/modern.bin` (174 pictures, BC3 with mip levels, 0.7 MB packed, 14.8 MB in the game's memory). It needs Pillow, numpy and etcpak. The file is read at the first song that needs it. A game that stays on Classic does not read it.
- **How they get into the game** (`src/highway_style.cpp`): the game's materials of the strike line, the notes and the tails get our pictures in place of theirs. The game's own pictures stay in memory, so Classic is back at once. The colors are the player's note colors (`src/player_gem_colors.cpp`).
- **Hits** (`src/highway_hits.cpp`): the glow, the smoke and the sparks of a hit are the game's own sprites, made again in the strike line. A button that is held shows its whole top in color.
- **Labels**: a lane shows the button that plays it (`src/song_buttons.h`), only while a controller plays. A guitar has none.
- **Speed** at 120 FPS and 1440p on the PS5, with Remote Play running: 24,000 frames with 1 late one.

Two faults came up with it, both in the input code of the SDK (`src/hid/merge.cpp`, `input_system.cpp`):

- The labels were missing at a song's start, because a keyboard guitar at rest counted as the device in the player's hands.
- **Long notes were out of tune.** The PS5's idle keyboard guitar reports its whammy bar at -32768. That was merged into the controller's stick, so every long note was bent. In a song only the devices on the player's own layout are merged now.
