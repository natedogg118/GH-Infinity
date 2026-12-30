// ghwor - the highway's style: the game's buttons, notes and long notes (Classic) or our own (Modern), each player's own
// (src/highway_style.cpp, docs/technical/highway-style.md).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ghwor::highway_style {

// One material of a player's copies (src/player_gem_colors.cpp).
struct Part {
  uint32_t material;
  uint32_t definition;  // the key of the definition it was made from
  int lane;             // 0 green to 4 orange, 5 the open note
  bool hammer, tap;     // of a hammer-on's or a tap note's material
  int effect = 0;       // of a hit's sprites: kEffects' place, from 1
};
struct Look {
  bool modern = false;
  bool labels = false;  // the controller's buttons on the lanes
  bool lefty = false;   // the highway turned around
  std::array<uint8_t, 5> buttons{};  // the lanes' (song_buttons::kButtons)
  bool operator==(const Look&) const = default;
};

// The materials of a hit's sprites (src/highway_hits.cpp), a copy of kEffectMaterial for each lane: our names for them.
inline constexpr const char* kEffects[] = {"ghwor_fx_glow", "ghwor_fx_smoke0", "ghwor_fx_smoke1", "ghwor_fx_spark"};
inline constexpr const char* kEffectMaterial = "Mat_Particle_Smoke01a";  // additive, one picture and a colour
// A material's colour (m_psPass0MaterialColor).
uint32_t ColorOf(const uint8_t* base, uint32_t material);  // where it is; 0 without one
void Tint(uint8_t* base, uint32_t color, float r, float g, float b);
// The raised button's wall, which gets the lane's colour after Apply.
inline constexpr const char* kNeckMaterial = "Mat_NB_Neck";

// A material that has no colour to choose, but a picture that Modern changes: copied for each player too.
bool NeedsCopy(uint32_t material_name);
// Whether a definition is the layer that only a hammer-on (or a tap note) has.
bool IsHammerPass(uint32_t definition);
bool IsTapPass(uint32_t definition);

// A copy being made takes a picture (GHWoRMaterialTextureHook): which one, for which sampler.
void Taken(uint32_t material, uint32_t sampler, uint32_t picture, uint32_t texture);
// The look put on a player's copies, after their colours are written. The game's main thread.
void Apply(uint8_t* base, const std::vector<Part>& parts, const Look& look);

// A material's shader parameter by its name (sub_8254A6B0); 0 when it has none.
uint32_t FindParameter(const uint8_t* base, uint32_t material, uint32_t name);

}  // namespace ghwor::highway_style
