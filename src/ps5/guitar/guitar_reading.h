// guitar_reading - a guitar's buttons between its reports and the game's reads. A press lasts 17 ms at least, so that a quick
// strum between two reads is seen. A button let go does not go down again for 10 ms, so that a switch's bounce is not a
// second strum. The first change is never delayed. The same times as the other controllers' (src/startup.cpp:
// hid.sdl.min_press_ms, hid.sdl.debounce_ms). From GHWoR-PS5's rex_guitar.cpp, the bounce added.
#pragma once

#include <array>
#include <chrono>
#include <cstdint>

#include "guitar.h"

namespace gh {

class GuitarReading {
 public:
  using Time = std::chrono::steady_clock::time_point;

  void Update(const GuitarPad& sample, Time now) {
    raw_ = sample;
    Settle(now);
  }

  // Applies the changes that waited. Call it often: each poll and each read.
  void Settle(Time now) {
    using namespace std::chrono_literals;
    for (unsigned i = 0; i < 16; ++i) {
      const uint16_t bit = uint16_t(1u << i);
      const bool want = raw_.buttons & bit, is = shown_ & bit;
      if (want == is) continue;
      // The four low bits are up/down and left/right: the opposite direction ends a press at once.
      const bool opposite = i < 4 && (raw_.buttons & (1u << (i ^ 1)));
      if (changed_[i] != Time{} && now - changed_[i] < (is ? 17ms : 10ms) && !(is && opposite)) continue;
      shown_ ^= bit;
      changed_[i] = now;
      if (want) presses_ |= bit;
    }
  }

  uint16_t buttons() const { return shown_; }
  int16_t whammy() const { return raw_.thumb_rx; }
  int16_t tilt() const { return raw_.thumb_ry; }
  uint16_t TakePresses() {
    const uint16_t presses = presses_;
    presses_ = 0;
    return presses;
  }

 private:
  GuitarPad raw_;
  uint16_t shown_ = 0, presses_ = 0;
  std::array<Time, 16> changed_{};
};

}  // namespace gh
