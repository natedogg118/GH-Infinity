// player_records - the player's rewards, statistics and song records for the phone page (docs/PS5.md). They are in the
// game's save, so a script of ours reads them there (ghwor_records_read, src/imported_scripts.cpp) and hands each value
// over in a few globals.
#pragma once

#include <cstdint>
#include <string>

#include "guest_qb.h"

namespace ghwor::player_records {

uint32_t GlobalsBytes();
void SetGlobals(uint8_t* base, guest_qb::Arena& arena);
/** From the game's read of a global ("$name"): true when it is one of ours that is answered here. */
bool OnResolve(uint8_t* base, uint32_t component);

/** GET /records: what was read last, and a new reading asked for unless one goes on. The phone page's thread. */
std::string Json();

}  // namespace ghwor::player_records
