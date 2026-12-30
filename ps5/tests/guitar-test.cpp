// From GHWoR-PS5 v1.1.1 by gangouskhan (tests/guitar_test.cpp), with a test of guitar_reading.h.
#include "guitar.h"
#include "guitar_reading.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace {

// Keep checks active when CMake builds tests with NDEBUG.
void check(bool ok, int line) {
  if (ok) return;
  std::fprintf(stderr, "guitar test failed at line %d\n", line);
  std::exit(EXIT_FAILURE);
}

#define CHECK(expr) check((expr), __LINE__)

void test_ps5() {
  constexpr uint16_t vid = 0x0e6f;
  constexpr uint16_t pid = 0x0249;
  gh::GuitarState state;
  // Idle PS5 RIFFMASTER report captured by jordanroach2, PS5SX2 issue 103.
  uint8_t report[64] = {
      0x01, 0x80, 0x80, 0x80, 0x80, 0x00, 0x00, 0x00,
      0x0f, 0x00, 0x00, 0x00, 0xae, 0x00, 0x7b, 0x18,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x01,
      0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0xf1, 0xca, 0xbf, 0x05, 0xe9, 0x8a, 0xf9, 0x25,
  };
  CHECK(gh::decode_guitar(vid, pid, report, sizeof report, state));
  const auto rest = gh::to_xinput(state);
  CHECK(rest.buttons == 0 && rest.thumb_rx == -32768 && rest.thumb_ry == 0);

  // Green and orange above, yellow and green below. Up-right and Options.
  report[8] = 0xa1;
  report[9] = 0x61;
  report[41] = 255;
  report[42] = 255;
  report[43] = 0x11;
  report[44] = 0x05;
  CHECK(gh::decode_guitar(vid, pid, report, sizeof report, state));
  CHECK(state.frets == 0x11 && state.solo_frets == 5);
  CHECK(state.start && !state.back && !state.p1);
  CHECK(state.up && state.right && !state.down && !state.left);
  const auto chord = gh::to_xinput(state);
  CHECK(chord.buttons == 0x9119 && chord.thumb_rx == 32767 && chord.thumb_ry == 32767);

  // L3 is also the stick click. It must never synthesize a solo fret.
  report[8] = 0x0f;
  report[9] = 0x40;
  report[43] = report[44] = 0xe0;
  CHECK(gh::decode_guitar(vid, pid, report, sizeof report, state));
  CHECK(state.solo_frets == 0 && gh::to_xinput(state).buttons == 0);
  report[9] = 0x80;
  CHECK(gh::decode_guitar(vid, pid, report, sizeof report, state));
  CHECK(state.p1 && !state.back && gh::to_xinput(state).buttons == 0x20);
  report[9] = 0x10;
  CHECK(gh::decode_guitar(vid, pid, report, sizeof report, state));
  CHECK(state.back && !state.p1 && gh::to_xinput(state).buttons == 0x20);
}

void test_ps4() {
  gh::GuitarState state;
  uint8_t report[78] = {1};
  report[5] = 0x54;  // red and blue, down
  report[6] = 0x10;
  report[44] = 128;
  report[45] = 104;
  report[46] = 0x0a;
  report[47] = 0;
  CHECK(gh::decode_guitar(0x0e6f, 0x024a, report, 64, state));
  CHECK(state.frets == 10 && state.solo_frets == 0);
  CHECK(state.down && !state.up && !state.left && !state.right);
  const auto pad = gh::to_xinput(state);
  CHECK(pad.buttons == 0x6022 && pad.thumb_rx == 128 && pad.thumb_ry == 20479);
  report[5] = 8;
  report[6] = 0;
  report[46] = 0;
  report[47] = 0x1f;
  CHECK(gh::decode_guitar(0x0738, 0x8261, report, sizeof report, state));
  CHECK(gh::to_xinput(state).buttons == 0xf100);
  CHECK(gh::decode_guitar(0x0e6f, 0x0173, report, sizeof report, state));
  CHECK(gh::to_xinput(state).buttons == 0xf100);
}

void test_p3() {
  constexpr uint16_t vid = 0x12ba, pid = 0x0100;
  CHECK(gh::is_p3_guitar(vid, pid) && !gh::is_ps5_guitar(vid, pid));
  CHECK(!std::strcmp(gh::guitar_name(vid, pid), "Guitar Hero P3"));
  CHECK(!gh::guitar_name(vid, 0x0200) && !gh::is_p3_guitar(0x0e6f, 0x0249));
  gh::GuitarState state;
  uint8_t data[64] = {};
  auto read = [&] { CHECK(gh::decode_guitar(vid, pid, data, 27, state)); };
  data[2] = 8;
  data[5] = 128;
  constexpr uint8_t masks[] = {2, 4, 1, 8, 16};
  constexpr uint16_t colors[] = {0x1000, 0x2000, 0x8000, 0x4000, 0x0100};
  for (unsigned chord = 0; chord < 32; ++chord) {
    data[0] = 0;
    uint16_t expected = 0;
    for (unsigned i = 0; i < 5; ++i) {
      if (!(chord & (1u << i))) continue;
      data[0] |= masks[i];
      expected |= colors[i];
    }
    read();
    CHECK(state.frets == chord && !state.solo_frets && !state.xusb_axes);
    CHECK(gh::to_xinput(state).buttons == expected);
  }
  data[0] = 0;
  constexpr uint16_t directions[] = {1, 9, 8, 10, 2, 6, 4, 5};
  for (unsigned i = 0; i < 256; ++i) {
    data[2] = data[5] = i;
    read();
    CHECK(gh::to_xinput(state).buttons == (i < 8 ? directions[i] : 0));
    CHECK(state.whammy == (i < 128 ? 0 : (int(i) - 128) * 255 / 127));
  }
  CHECK(gh::to_xinput(state).thumb_rx == 32767);
  data[5] = 128;
  data[2] = 8;
  data[1] = 0x0a;
  read();
  CHECK(state.start && !state.back && gh::to_xinput(state).buttons == 0x10);
  CHECK(gh::to_xinput(state).thumb_rx == -32768);
  data[1] = 1;
  read();
  CHECK(!state.start && state.back && gh::to_xinput(state).buttons == 0x20);
  // The captured status bit fires when the neck points down as well.
  for (int x : {0, 380, 500, 512, 650}) {
    data[19] = x & 255;
    data[20] = x >> 8;
    data[0] = 0;
    read();
    CHECK(!state.tilt);
    data[0] = 0x20;
    read();
    CHECK(state.tilt == (x == 380 ? 255 : x == 500 ? 24 : 0));
  }
  for (size_t n = 0; n <= sizeof(data); ++n) {
    if (n == 27) continue;
    state.frets = 31;
    CHECK(!gh::decode_guitar(vid, pid, data, n, state));
    CHECK(gh::to_xinput(state).buttons == 0);
  }
  CHECK(!gh::decode_guitar(vid, pid, nullptr, 27, state));

  // PC/Mac sends the same five fret bits with a neutral hat of 31.
  // Its physical pedal is separate from the accelerometer.
  CHECK(gh::is_p3_guitar(0x1430, 0x474c) && !gh::is_xplorer(0x1430, 0x474c));
  data[0] = 0x1f;
  data[1] = 0;
  data[2] = 31;
  data[19] = 128;
  data[20] = 1;
  CHECK(gh::decode_guitar(0x1430, 0x474c, data, 27, state));
  CHECK(state.frets == 31 && !state.up && !state.down && state.tilt == 255 && !state.p1);
  data[0] = 0x20;
  data[19] = 0;
  data[20] = 2;
  CHECK(gh::decode_guitar(0x1430, 0x474c, data, 27, state));
  CHECK(!state.frets && !state.tilt && state.p1 && gh::to_xinput(state).buttons == 0x20);
  CHECK(!gh::decode_guitar(0x1430, 0x474c, data, 20, state));
  CHECK(!gh::decode_guitar(0x1430, 0x474c, data, 64, state));
}

void test_device_formats() {
  const struct {
    uint16_t vid, pid;
    bool ps5;
  } ids[] = {
      {0x0e6f, 0x0249, true}, {0x0e6f, 0x024a, false},
      {0x3651, 0x1600, true}, {0x3651, 0x1500, false},
      {0x3651, 0x5600, true}, {0x3651, 0x5500, false},
      {0x3651, 0x8600, true}, {0x3651, 0x8500, false},
      {0x3651, 0x8610, true}, {0x3651, 0x8510, false},
      {0x3958, 0x5600, true}, {0x3958, 0x5500, false},
      {0x0738, 0x8261, false}, {0x0e6f, 0x0173, false},
  };
  gh::GuitarState state;
  for (const auto& id : ids) {
    CHECK(gh::guitar_name(id.vid, id.pid));
    CHECK(gh::is_ps5_guitar(id.vid, id.pid) == id.ps5);
    uint8_t report[64] = {1};
    report[5] = 8;
    report[7] = 2;
    report[8] = 15;
    report[10] = 2;
    report[41] = 5;
    report[42] = 6;
    report[43] = 7;
    report[44] = 8;
    report[45] = 9;
    report[46] = 10;
    report[47] = 11;
    CHECK(gh::decode_guitar(id.vid, id.pid, report, sizeof report, state));
    CHECK(state.whammy == (id.ps5 ? 5 : 8) && state.tilt == (id.ps5 ? 6 : 9));
    CHECK(state.frets == (id.ps5 ? 7 : 10) && state.solo_frets == (id.ps5 ? 8 : 11));
    CHECK(state.p1 == (id.vid == 0x3651 || id.vid == 0x3958));
  }
}

void test_ranges() {
  gh::GuitarState state;
  uint8_t report[64] = {1};
  const uint16_t directions[] = {1, 9, 8, 10, 2, 6, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0};
  for (uint8_t hat = 0; hat < 16; ++hat) {
    report[8] = hat;
    CHECK(gh::decode_guitar(0x0e6f, 0x0249, report, sizeof report, state));
    CHECK(gh::to_xinput(state).buttons == directions[hat]);
  }
  const uint16_t colors[] = {0x1000, 0x2000, 0x8000, 0x4000, 0x0100};
  for (unsigned i = 0; i < 5; ++i) {
    for (unsigned bank = 43; bank <= 44; ++bank) {
      report[bank] = static_cast<uint8_t>(1u << i);
      CHECK(gh::decode_guitar(0x0e6f, 0x0249, report, sizeof report, state));
      CHECK(gh::to_xinput(state).buttons == colors[i]);
      report[bank] = 0;
    }
  }
  for (unsigned i = 0; i < 256; ++i) {
    report[41] = report[42] = static_cast<uint8_t>(i);
    CHECK(gh::decode_guitar(0x0e6f, 0x0249, report, sizeof report, state));
    const auto pad = gh::to_xinput(state);
    CHECK(pad.thumb_rx == std::lround(-32768.0 + i / 255.0 * 65535.0));
    const auto tilt = std::lround(i / 208.0 / 0.8 * 32767.0);
    CHECK(pad.thumb_ry == (tilt > 32767 ? 32767 : tilt));
  }
}

void test_xplorer() {
  constexpr uint16_t vid = 0x1430, pid = 0x4748;
  CHECK(gh::is_xplorer(vid, pid) && !gh::is_ps5_guitar(vid, pid));
  CHECK(!gh::is_xplorer(0x0e6f, 0x0249) && !gh::is_xplorer(vid, pid + 1));
  gh::GuitarState state;
  uint8_t report[64] = {0, 20, 0, 0, 66, 142, 0, 0, 0, 0, 0, 128, 0xc6, 0xfa};
  CHECK(gh::decode_guitar(vid, pid, report, 20, state));
  auto pad = gh::to_xinput(state);
  CHECK(state.xusb_axes && !pad.buttons && pad.thumb_rx == -32768 && pad.thumb_ry == -1338);
  constexpr uint16_t colors[] = {0x1000, 0x2000, 0x8000, 0x4000, 0x0100};
  for (unsigned i = 0; i < 5; ++i) {
    report[3] = colors[i] >> 8;
    CHECK(gh::decode_guitar(vid, pid, report, 20, state));
    CHECK(state.frets == (1u << i) && !state.solo_frets);
  }
  for (unsigned i = 0; i < 65536; ++i) {
    report[2] = report[10] = i & 255;
    report[3] = report[11] = i >> 8;
    report[12] = ~i & 255;
    report[13] = (~i >> 8) & 255;
    CHECK(gh::decode_guitar(vid, pid, report, 20, state));
    pad = gh::to_xinput(state);
    CHECK(pad.buttons == (i & 0xf13f) && !state.p1 && !state.solo_frets);
    CHECK(pad.thumb_rx == static_cast<int16_t>(i) && pad.thumb_ry == static_cast<int16_t>(~i));
  }
  for (size_t size = 0; size <= sizeof(report); ++size)
    if (size != 20) CHECK(!gh::decode_guitar(vid, pid, report, size, state));
  CHECK(!gh::decode_guitar(vid, pid, nullptr, 20, state));
  CHECK(!gh::decode_guitar(vid, pid + 1, report, 20, state));
  report[1] = 19;
  CHECK(!gh::decode_guitar(vid, pid, report, 20, state));
  report[1] = 20;
  report[0] = 1;
  CHECK(!gh::decode_guitar(vid, pid, report, 20, state));
  CHECK(!state.xusb_axes && gh::to_xinput(state).buttons == 0);
}

void test_rejects() {
  gh::GuitarState state;
  uint8_t report[80] = {1};
  CHECK(!gh::guitar_name(0x054c, 0x0ce6));
  CHECK(!gh::decode_guitar(0x054c, 0x0ce6, report, 64, state));
  CHECK(!gh::decode_guitar(0x0e6f, 0x0249, nullptr, 64, state));
  for (size_t i = 0; i <= sizeof report; ++i) {
    if (i == 64) continue;
    CHECK(!gh::decode_guitar(0x0e6f, 0x0249, report, i, state));
    CHECK(!gh::decode_guitar(0x0e6f, 0x024a, report, i, state));
  }
  state.up = true;
  state.frets = 0x1f;
  state.whammy = 255;
  report[0] = 2;
  CHECK(!gh::decode_guitar(0x0e6f, 0x0249, report, 64, state));
  CHECK(gh::to_xinput(state).buttons == 0 && state.whammy == 0);
}

}  // namespace

// This port: the 17 ms press, the 10 ms bounce, the strum turned round.
void test_reading() {
  using namespace std::chrono_literals;
  const auto t = std::chrono::steady_clock::now();
  auto pad = [](uint16_t b) { gh::GuitarPad p; p.buttons = b; return p; };
  gh::GuitarReading r;
  r.Update(pad(2), t);
  CHECK(r.buttons() == 2 && r.TakePresses() == 2 && r.TakePresses() == 0);
  r.Update(pad(0), t + 1ms);
  CHECK(r.buttons() == 2);           // a 1 ms strum is still seen
  r.Settle(t + 17ms);
  CHECK(r.buttons() == 0);
  r.Update(pad(2), t + 18ms);        // the switch's bounce
  r.Update(pad(0), t + 20ms);
  r.Settle(t + 40ms);
  CHECK(r.buttons() == 0 && r.TakePresses() == 0);
  r.Update(pad(2), t + 60ms);        // the next strum, at once
  CHECK(r.buttons() == 2);
  r.Update(pad(1), t + 62ms);        // turned round within the 17 ms
  CHECK(r.buttons() == 1 && r.TakePresses() == 3);
  r.Update(pad(0x1001), t + 63ms);   // another button is not held back
  CHECK(r.buttons() == 0x1001);
}

int main() {
  test_reading();
  test_ps5();
  test_ps4();
  test_p3();
  test_xplorer();
  test_device_formats();
  test_ranges();
  test_rejects();
  std::puts("Guitar HID and XInput tests passed.");
}
