// ghwor - each player's own colours of the notes, the strike line's buttons and the sustains
// (src/player_gem_colors.cpp, docs/technical/gem-colors.md; with ghwor.player_slots only).
#pragma once

#include <cstdint>

namespace ghwor::player_gem_colors {

// What the scripts need to copy a player's materials, made once at the boot after the notes' colours
// (gem_colors::Apply); nothing with ghwor.player_slots off.
void Prepare(uint8_t* base);
// Whether it was: setup_highway asks for the copies then (src/imported_scripts.cpp).
bool Ready();

// A script reads one of our globals (src/debug_menu.cpp's hook, each global read): true for ours, the component made the
// answer.
bool OnResolve(uint8_t* base, uint32_t component);

// A material being made takes a picture (GHWoRMaterialTextureHook): kept, for a player's copy, for the highway's style.
void OnTexture(uint32_t material, uint32_t sampler, uint32_t picture, uint32_t texture);

// Whether a player (1 to 4) has the Modern highway style now, and a hit's sprites of a lane (0 to 4) given their colour:
// the lit button's, or Star Power's.
bool Modern(uint32_t player);
bool Lefty(uint32_t player);
// `white`: how much of it is white yet, 0 to 1.
void TintHits(uint32_t player, int lane, bool star_power, float white);

// Once a frame on the game's main thread (GHWoRMainFrameHook): a new choice of the colours or of the
// highway's style written into that player's materials.
void OnMainFrame();

}  // namespace ghwor::player_gem_colors
