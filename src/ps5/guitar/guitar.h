// From GHWoR-PS5 v1.1.1 by gangouskhan (https://github.com/gangouskhan/GHWoR-PS5), GPL-3.0 with this project's additional
// terms. Changes for this port are marked "this port".
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace gh {

// The low five bits of each bank are green, red, yellow, blue, orange.
// Keep the original readings for Fret Test. PlayStation axes are unsigned
// bytes. XUSB already supplies the signed axes the game expects.
struct GuitarState {
  uint8_t frets = 0;
  uint8_t solo_frets = 0;
  int16_t whammy = 0;
  int16_t tilt = 0;
  bool xusb_axes = false;
  bool up = false;
  bool down = false;
  bool left = false;
  bool right = false;
  bool start = false;
  bool back = false;
  bool p1 = false;
};

// Host-endian fields for a ReXGlue guitar PadState.
struct GuitarPad {
  uint16_t buttons = 0;
  int16_t thumb_rx = -32768;
  int16_t thumb_ry = 0;
};

// Returns nullptr for unknown devices, including ordinary gamepads.
const char* guitar_name(uint16_t vid, uint16_t pid) noexcept;
// For manual registration diagnostics only. Never selects a reader.
bool known_guitar_vendor(uint16_t vid) noexcept;
bool is_ps5_guitar(uint16_t vid, uint16_t pid) noexcept;
bool is_xplorer(uint16_t vid, uint16_t pid) noexcept;
// Shared by PS3-style instruments, PC/Mac receivers and the CRKD Les Paul in P3 mode.
bool is_p3_guitar(uint16_t vid, uint16_t pid) noexcept;
constexpr size_t kP3ReportSize = 27;

// Pass one complete HID or XUSB input report including its header. On failure
// returns false, clears out, and never reads beyond length.
bool decode_guitar(uint16_t vid, uint16_t pid, const uint8_t* report,
                   size_t length, GuitarState& out) noexcept;

GuitarPad to_xinput(const GuitarState& state) noexcept;

}  // namespace gh
