# The launcher's settings inside the game

**What it is.** A menu over the whole window with many of the launcher's settings, in the launcher's look and words. It opens:
- with **START + BACK held together for a second**, on any screen and with any controller, a guitar too;
- with **F1** on the keyboard;
- from the game's own **Options**, its first item ("Ultimate Edition").

A small card in the window's top right corner says so ("Settings · START + BACK") on every screen the menu opens on, the pause
included, but not over a song being played. Its button fills while the two are held.

| Section | What it has | When a change applies |
|---|---|---|
| Highway | picture and its darkening, scale, width, length, perspective, opacity, note effects. **Not in a song:** its pause has [the highway's own menu](ingame-menu.md) (BACK) | from the next song |
| Gameplay | the hit window's preset and Custom's values, the hit window drawn, sustain leniency, lyrics, [the song's time](song-time.md) | at once (the lyrics' switch and size, outside a pause, at the next song); the band drawn at the next start |
| Sound | the game's mixer: a volume for each part (the song's parts 5 to 10, the others 0 to 10), the microphone's EQ. Not its Dolby switch | at once |
| Cheats | a switch for each of the game's cheats, no codes. **Not in a song** | from the next song, the two unlocks at once |
| Songs' bands | Custom Settings' Special Characters | from the next song |
| Graphics | bloom, color, grain, vignette, depth of field, motion blur; the venue's frame rate, antialiasing, shadows, ambient occlusion, texture detail, anisotropic filtering | the effects at once, the rest at the next start |

Up and down choose a section, green goes into its rows and red back; LB and RB change the section. In a row, left and right
change it (green holds it for a guitar's strum bar), and blue puts the default back. The card at the right says what the row does
and when it applies.

It is for what is everyone's. What each player chooses for themselves is in [their panel](player-slots.md).

**In a song** the game is paused first, by its own START, and closing the menu leaves its pause menu. It does not open in a song
online with others (it does not stop there), while something loads, or in a moment that cannot be paused. In Party Play the songs
go on behind it. If a song starts loading (another player chose one, online), it closes.

**How it works.**
- The SDK's part is the game menu (`rex::ui::GameMenuConfig`) with sections and with two buttons
  (`IUISystem::SetSettingsMenu`). START waits up to 0.12 s for BACK before the game reads it, because the game acts on it; BACK waits
  too, except while a song plays, where it is Star Power. One of them let go sooner goes first to what opens or answers at
  the press (the pause's [highway menu](ingame-menu.md) with BACK, the invite card with START), then to the game. A button
  still held as a dialog closes is no press at all until released: the START that accepts the on-screen keyboard was handed to
  the song list, and chose the first song of a [search](song-search.md).
- `src/settings_menu.cpp` makes the rows from the launcher's own tables (`launcher/game.h`) and texts (`launcher/game.cpp`,
  the launcher's `texts.cpp`), compiled into the game as well. So a row says the same in both, in the five languages.
- Changes are written into `ghwor_options.toml` as the menu closes, and the launcher reads it again after the game.
- What the renderer reads only as it starts is written and not touched in the running game.
- Two of the game's scripts change (`src/imported_scripts.cpp`): `ui_create_options` gets the item, and the main menu's way to Party
  Play waits while the menu is open.

- Sound and Cheats are the game's own values, in its save and its players' info. Our script `ghwor_set_watch` reads them when the
  menu opens (`$ghwor_set_ask`) and sets what a row marked in `$ghwor_set_todo`. Leaving Options saves them, as the game does for
  every option. A change made with the shortcut is saved from the main menu as soon as it is on top (`ghwor_set_save`,
  `ghwor_set_save_now`, build 85). A cheat with `save_persistent_state` (Air Instruments) is shown from the save
  (`ghwor_set_saved_cheat`, build 86): the game sets its own value only as a player joins, so until then it always says off. The game's mixer and Input Cheats are in Options only with `ghwor.settings_menu = false`.

**Limits.** With DLSS or FSR 3.1 the antialiasing's row is not shown (it is theirs, chosen in the launcher). The resolution, the
upscaler, the frame rate, sound, controllers, profiles and imports are the launcher's.

**How to turn it off.** `ghwor.settings_menu = false` in `ghwor.toml`: no menu, no item, and START reaches the game at once.
