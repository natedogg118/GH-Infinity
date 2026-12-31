// ghwor - what the controllers send, for the phone page's button test (pad_state.cpp).
#pragma once

#include <cstdint>
#include <string>

namespace ghwor::ps5 {

struct PadNow {
  int pads = 0;                    // connected
  uint32_t buttons = 0, seen = 0;  // held or pressed since the last read, and pressed since ForgetPads
  int left = 0, right = 0;         // the sticks, in percent
};
/** All controllers together. The first call starts to watch them. The bits: song_buttons::kButtons, a click of the touch pad (BACK), Options. */
PadNow ReadPads();
std::string PadJson();
/** No button counts as pressed before now. */
void ForgetPads();

}  // namespace ghwor::ps5
