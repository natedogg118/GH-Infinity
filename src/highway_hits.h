// ghwor - the Modern highway style's hits: smoke, a glow and sparks on the strike line, in the place of the game's flames
// for a player with that style (src/highway_hits.cpp, docs/technical/highway-style.md).
#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

namespace ghwor::highway_hits {

// NoteFX's parameters (sub_821E63A8), their places at the highway's scale already: true when this hit is ours to draw.
bool Hit(const uint8_t* base, uint32_t params, bool star_power);
// A held note's lanes begin or end (WhammyFXOn and WhammyFXOff's pattern): true when they are ours to draw.
bool Hold(uint32_t player, uint32_t pattern, bool on);
// A frame of a player's highway: the sprites of the script ghwor_hits_make moved. r1: the hook's.
void Frame(PPCRegister& r1, uint32_t highway);

}  // namespace ghwor::highway_hits
