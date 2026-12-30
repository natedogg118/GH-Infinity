// From GHWoR-PS5 v1.1.1 by gangouskhan (https://github.com/gangouskhan/GHWoR-PS5), GPL-3.0 with this project's additional
// terms. Changes for this port are marked "this port".
#include "guitar.h"
#include <algorithm>

namespace gh {
namespace {

// Report sources and model-specific notes are in docs/guitars.md.
enum class Format { PS4, PS4Bluetooth, PS5, Xplorer, P3 };
enum class P1 { None, R3, Touchpad, Pedal };
constexpr uint16_t kFretButtons[] = {0x1000, 0x2000, 0x8000, 0x4000, 0x0100};  // A B Y X LB

struct Device {
  uint16_t vid, pid;
  Format format;
  P1 p1;
  const char* name;
};

constexpr Device kDevices[] = {
    {0x12ba, 0x0100, Format::P3, P1::None, "Guitar Hero P3"},
    {0x1430, 0x474c, Format::P3, P1::Pedal, "Guitar Hero PC/Mac"},
    {0x1430, 0x4748, Format::Xplorer, P1::None, "Xplorer Xbox 360"},
    {0x0e6f, 0x0249, Format::PS5, P1::R3, "RIFFMASTER PS5"},
    {0x0e6f, 0x024a, Format::PS4, P1::R3, "RIFFMASTER PS4"},
    {0x3651, 0x1600, Format::PS5, P1::Touchpad, "CRKD SG PS5"},
    {0x3651, 0x5600, Format::PS5, P1::Touchpad, "CRKD SG PS5 dongle"},
    {0x3651, 0x1500, Format::PS4, P1::Touchpad, "CRKD SG PS4"},
    {0x3651, 0x5500, Format::PS4, P1::Touchpad, "CRKD SG PS4 dongle"},
    {0x3651, 0x8600, Format::PS5, P1::Touchpad, "CRKD SG 2026 PS5"},
    {0x3651, 0x8610, Format::PS5, P1::Touchpad, "CRKD SG 2026 PS5 dongle"},
    {0x3651, 0x8500, Format::PS4, P1::Touchpad, "CRKD SG 2026 PS4"},
    {0x3651, 0x8510, Format::PS4, P1::Touchpad, "CRKD SG 2026 PS4 dongle"},
    {0x3958, 0x5600, Format::PS5, P1::Touchpad, "Kramer PS5"},
    {0x3958, 0x5500, Format::PS4, P1::Touchpad, "Kramer PS4"},
    {0x0738, 0x8261, Format::PS4Bluetooth, P1::None, "Mad Catz Stratocaster PS4"},
    {0x0e6f, 0x0173, Format::PS4Bluetooth, P1::None, "PDP Jaguar PS4"},
};

const Device* find_device(uint16_t vid, uint16_t pid) noexcept {
  for (const auto& device : kDevices) {
    if (vid == device.vid && pid == device.pid) return &device;
  }
  return nullptr;
}

void read_hat(uint8_t hat, GuitarState& out) noexcept {
  // Eight directions clockwise from up. All neutral codes (8, 15, 31)
  // leave every direction released.
  out.up = hat <= 1 || hat == 7;
  out.right = hat >= 1 && hat <= 3;
  out.down = hat >= 3 && hat <= 5;
  out.left = hat >= 5 && hat <= 7;
}

bool decode_p3(const uint8_t* report, size_t length, GuitarState& out, bool pc) noexcept {
  // No report ID. The first byte is already the fret bitfield, even
  // when it is 00 (quiet) or 01 (yellow). See docs/guitars.md.
  if (length != kP3ReportSize) return false;
  const uint8_t buttons = report[0];
  constexpr uint8_t masks[] = {0x02, 0x04, 0x01, 0x08, 0x10};
  for (unsigned i = 0; i < 5; ++i)
    if (buttons & masks[i]) out.frets |= 1u << i;
  out.start = (report[1] & 0x02) != 0;
  out.back = (report[1] & 0x01) != 0;
  read_hat(report[2], out);
  // P3 whammy rests at the midpoint. Scale the positive half of travel
  // to the same 0..255 units used by registration and the game.
  out.whammy = static_cast<int16_t>(std::max(0, int(report[5]) - 128) * 255 / 127);
  // The CRKD tilt bit also fires with the neck pointing down. Require a
  // lift on the X accelerometer as well. Ignore missing/zero sensor data.
  const int x = report[19] | (report[20] << 8);
  // The PC/Mac receiver uses R1 for a pedal. Its accelerometer works
  // independently, with values around 512 at rest.
  out.p1 = pc && (buttons & 0x20);
  if (x > 0 && (pc || (buttons & 0x20)))
    out.tilt = static_cast<int16_t>(std::clamp((512 - x) * 2, 0, 255));
  return true;
}

bool decode_xplorer(const uint8_t* report, size_t length, GuitarState& out) noexcept {
  // The four short startup messages on this endpoint are not button states.
  if (length != 20 || report[0] != 0 || report[1] != 20) return false;
  const auto word = [report](size_t i) {
    return static_cast<uint16_t>(report[i] | (report[i + 1] << 8));
  };
  const uint16_t buttons = word(2);
  for (unsigned i = 0; i < 5; ++i) {
    if (buttons & kFretButtons[i]) out.frets |= 1u << i;
  }
  out.up = (buttons & 1) != 0;
  out.down = (buttons & 2) != 0;
  out.left = (buttons & 4) != 0;
  out.right = (buttons & 8) != 0;
  out.start = (buttons & 0x10) != 0;
  out.back = (buttons & 0x20) != 0;
  // Guide and the auxiliary roll sensors have no gameplay binding.
  out.xusb_axes = true;
  out.whammy = static_cast<int16_t>(word(10));
  out.tilt = static_cast<int16_t>(word(12));
  return true;
}

}  // namespace

const char* guitar_name(uint16_t vid, uint16_t pid) noexcept {
  const Device* device = find_device(vid, pid);
  return device ? device->name : nullptr;
}

bool known_guitar_vendor(uint16_t vid) noexcept {
  for (const auto& device : kDevices)
    if (device.vid == vid) return true;
  return false;
}

bool is_ps5_guitar(uint16_t vid, uint16_t pid) noexcept {
  const Device* device = find_device(vid, pid);
  return device && device->format == Format::PS5;
}

bool is_xplorer(uint16_t vid, uint16_t pid) noexcept {
  const Device* device = find_device(vid, pid);
  return device && device->format == Format::Xplorer;
}

bool is_p3_guitar(uint16_t vid, uint16_t pid) noexcept {
  const Device* device = find_device(vid, pid);
  return device && device->format == Format::P3;
}

bool decode_guitar(uint16_t vid, uint16_t pid, const uint8_t* report,
                   size_t length, GuitarState& out) noexcept {
  out = {};
  const Device* device = find_device(vid, pid);
  if (!device || !report) return false;
  if (device->format == Format::P3) return decode_p3(report, length, out, device->p1 == P1::Pedal);
  if (device->format == Format::Xplorer) return decode_xplorer(report, length, out);
  // A Bluetooth report can also arrive normalized to the 64-byte layout.
  if (length != 64 && !(device->format == Format::PS4Bluetooth && length == 78)) return false;
  if (report[0] != 0x01) return false;

  const bool ps5 = device->format == Format::PS5;
  const unsigned buttons = ps5 ? 8 : 5;
  const unsigned axes = ps5 ? 41 : 44;
  read_hat(report[buttons] & 0x0f, out);

  const uint8_t menu = report[buttons + 1];
  out.start = (menu & 0x20) != 0;
  out.back = (menu & 0x10) != 0;
  out.p1 = (device->p1 == P1::R3 && (menu & 0x80)) ||
           (device->p1 == P1::Touchpad && (report[buttons + 2] & 0x02));
  out.whammy = report[axes];
  out.tilt = report[axes + 1];
  // The duplicate face-button flags cannot distinguish chords across both
  // banks. L3 also doubles as the RIFFMASTER stick click.
  out.frets = report[axes + 2] & 0x1f;
  out.solo_frets = report[axes + 3] & 0x1f;
  return true;
}

GuitarPad to_xinput(const GuitarState& state) noexcept {
  GuitarPad pad;
  // rex/hid/pad.h button bits. GHWoR reads both banks as five strummed frets.
  const uint8_t held = state.frets | state.solo_frets;
  for (unsigned i = 0; i < 5; ++i) {
    if (held & (1u << i)) pad.buttons |= kFretButtons[i];
  }
  if (state.up) pad.buttons |= 0x01;
  if (state.down) pad.buttons |= 0x02;
  if (state.left) pad.buttons |= 0x04;
  if (state.right) pad.buttons |= 0x08;
  if (state.start) pad.buttons |= 0x10;
  if (state.back || state.p1) pad.buttons |= 0x20;
  if (state.xusb_axes) {
    pad.thumb_rx = state.whammy;
    pad.thumb_ry = state.tilt;
    return pad;
  }
  pad.thumb_rx = static_cast<int16_t>(state.whammy * 257 - 32768);

  // Match ReXGlue's CalibratedTilt with kPsDongleTilt. Reach full travel
  // at 80% of 0xd0, round to the nearest positive axis value and saturate.
  constexpr int scale = 0xd0 * 4;
  const int tilt = (state.tilt * 5 * 32767 + scale / 2) / scale;
  pad.thumb_ry = static_cast<int16_t>(tilt > 32767 ? 32767 : tilt);
  return pad;
}

}  // namespace gh
