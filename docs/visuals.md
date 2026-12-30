# Visuals, Shaders & UI Overhaul

GH: Infinity includes major graphical, shader, highway, and menu-design updates tailored for 4K TVs and PS5.

---

## Rendering & Post-Processing Pipeline

- **Native 2560×1440 Internal Resolution:** Renders at 2× resolution (`2560×1440`) on ReXGlue's Xenos Vulkan backend (Mesa RADV).
- **FXAA + 4K Contrast Adaptive Sharpening (CAS):** Frames are edge-smoothed with FXAA and upscaled to 4K with CAS sharpening.
- **Shader Pre-Compilation & Async Shaders:** Previously seen shaders (`userdata/cache/` and `radv-shader-cache/`) are pre-compiled at startup, and new shaders compile asynchronously without stalling gameplay.
- **Texture & Tile Optimizations (SDK):** Large dynamic textures upload only changed tiles, unpack directly into target images without extra copies, and share unified mipmapped image storage.

All post-processing options can be toggled in `ps5-env.txt` (see [docs/console.md](console.md) and [docs/performance.md](performance.md)).

---

## Modern Highway Style (Builds 132–140)

In addition to the **Default** and **Black** highways, GH: Infinity introduces a custom **Modern** highway style (`ps5/highway/*.bin`):

- **Custom Fret Buttons & Notes:** Raised fret buttons with sidewalls, custom note geometry, and distinct Star Power note sizing.
- **Strike-Line Hit Effects:** Custom hit sprites rendered on the button tops with glow, smoke, sparks, and stronger white hit flashes.
- **Controller Lane Labels:** Optional setting to display controller button labels on the lanes from the first moment of a song.
- **Live Switching:** Switch between **Default**, **Black**, and **Modern** highway styles live from the in-game pause menu or the Phone Page without restarting.
- **Lyrics & Progress Bar:** Customize lyrics font, fill color, and outline; adjust highway opacity down to 0%; and view song time over the progress bar.

---

## Redesigned Menus, Start Screen & Branding

Applied locally on-console via `menus.patch` (no copyrighted game assets shipped):

- **Start Screen & Performance Selector:** Custom **GH: Infinity** start screen with an animated 40 FPS flame/burn performance panel (**60 FPS** / **120 FPS**), seamless boot background during DLC scanning, and skipped Xbox 360 intro videos (`ghwor.skip_intro`).
- **Redesigned Song List & Lobby:**
  - Per-game source icons on every song row (preserved when queued).
  - Numeric song ratings, star lines, and game artwork in song details.
  - Glowing lobby cards, custom selection bars, and button hints without dark pills.
  - Ember-orange on-TV Phone Companion panel with an integrated QR code and PIN.
- **PS5 Button Glyphs & Clean Texts:**
  - Custom `buttons_x360.fnt` button glyphs showing both DualSense symbols and guitar controls (frets, strum, knob, D-pad).
  - 104 English UI strings updated to remove Xbox 360 / Xbox LIVE references and placeholder album text.
- **Home Screen Tile & Background:** Custom **GH: Infinity** tile and 3840×2160 BC7 `pic0.dds` background.
