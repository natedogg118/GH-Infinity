// The guitar check (src/ps5/guitar/guitar_setup.h): its steps, the calibration, the file and a damaged file.
#include "guitar_setup.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>

#include "safe_file.h"

namespace {

void Must(bool ok, int line) {
  if (ok) return;
  std::fprintf(stderr, "guitar setup test failed at line %d\n", line);
  std::exit(EXIT_FAILURE);
}
#define CHECK(expr) Must((expr), __LINE__)

using gh::GuitarCheck;
using gh::GuitarSetup;
using gh::GuitarState;
using gh::Step;
constexpr uint16_t kVid = 0x12ba, kPid = 0x0100;

/** A guitar that sends a report each 4 ms. */
struct Player {
  GuitarCheck check;
  GuitarState now;
  uint64_t ms = 1000;
  void Hold(uint64_t time) {
    for (const uint64_t end = ms + time; ms < end; ms += 4) check.Sample(now, ms);
  }
  void Tap(const std::function<void(GuitarState&)>& press) {
    const GuitarState rest = now;
    press(now);
    Hold(20);
    now = rest;
    Hold(20);
  }
  void Fret(unsigned fret) {
    Tap([&](GuitarState& s) { s.frets = uint8_t(1u << fret); });
  }
  void ToAxes() {
    Hold(20);
    for (unsigned i = 0; i < 5; ++i) Fret(i);
    Tap([](GuitarState& s) { s.up = true; });
    Tap([](GuitarState& s) { s.down = true; });
    CHECK(check.step() == Step::kWhammy);
  }
};

void test_whole_check() {
  Player p;
  p.now.whammy = 12;
  p.now.tilt = 30;
  p.ToAxes();
  p.Hold(500);
  CHECK(p.check.phase() == 1);
  p.now.whammy = 60;  // not far enough
  p.Hold(100);
  CHECK(p.check.phase() == 1 && p.check.Moved() > 0.5f && p.check.Moved() < 0.7f);
  p.now.whammy = 230;
  p.Hold(100);
  CHECK(p.check.phase() == 2 && !p.check.passed(Step::kWhammy));
  p.now.whammy = 14;
  p.Hold(400);
  CHECK(p.check.step() == Step::kTilt && p.check.passed(Step::kWhammy));
  p.Hold(500);
  p.now.tilt = 210;
  p.Hold(200);
  p.now.tilt = 28;
  p.Hold(400);
  CHECK(p.check.step() == Step::kStart);
  p.Tap([](GuitarState& s) { s.start = true; });
  CHECK(p.check.step() == Step::kPower);
  p.Tap([](GuitarState& s) { s.p1 = true; });
  CHECK(p.check.step() == Step::kReview && p.check.passed() == (1u << gh::kChecks) - 1);
  CHECK(p.check.answer() == GuitarCheck::Answer::kNone);
  p.Fret(0);
  CHECK(p.check.answer() == GuitarCheck::Answer::kSave);
  const GuitarSetup setup = p.check.Result(kVid, kPid);
  CHECK(setup.saved && setup.whammy && *setup.whammy == (gh::AxisRange{14, 230}) && *setup.tilt == (gh::AxisRange{28, 210}));
  CHECK(p.check.longest_gap() == 4 && !p.check.late());
}

void test_wrong_presses() {
  Player p;
  p.now.frets = 1;  // held since before the check, for example to open it: no press
  p.Hold(100);
  CHECK(p.check.step() == Step::kGreen && !p.check.released());
  p.now.frets = 0;
  p.Hold(20);
  p.Fret(1);  // the wrong fret
  CHECK(p.check.step() == Step::kGreen);
  p.Tap([](GuitarState& s) { s.frets = 3; });  // two frets
  p.Tap([](GuitarState& s) { s.frets = 1, s.up = true; });  // with a strum
  CHECK(p.check.step() == Step::kGreen);
  p.Tap([](GuitarState& s) { s.solo_frets = 1; });  // the upper frets count too
  CHECK(p.check.step() == Step::kRed);
  p.now.frets = 2;
  p.Hold(100);
  CHECK(p.check.step() == Step::kYellow);
  p.now.frets = 4;  // red was not let go: a stuck fret is seen
  p.Hold(100);
  CHECK(p.check.step() == Step::kYellow && !p.check.released());
}

void test_axes() {
  // The bar is held as the step begins: its rest is measured again after it is let go.
  Player p;
  p.now.whammy = 200;
  p.ToAxes();
  p.Hold(500);
  CHECK(p.check.phase() == 1);
  p.now.whammy = 0;
  p.Hold(600);
  CHECK(p.check.phase() == 1 && !p.check.passed(Step::kWhammy));
  p.now.whammy = 255;
  p.Hold(100);
  p.now.whammy = 0;
  // A guitar that sends nothing while nothing changes: the time alone ends the step.
  p.Hold(4);
  CHECK(p.check.step() == Step::kWhammy);
  p.check.Tick(p.ms + 100);
  CHECK(p.check.step() == Step::kWhammy);
  p.check.Tick(p.ms + 400);
  CHECK(p.check.step() == Step::kTilt);
  // Skipped with the orange fret: no calibration, the rest as it is.
  p.Hold(20);
  p.Fret(4);
  CHECK(p.check.step() == Step::kStart && !p.check.passed(Step::kTilt));
  p.Fret(4);
  p.Fret(4);
  CHECK(p.check.step() == Step::kReview);
  const GuitarSetup setup = p.check.Result(kVid, kPid);
  CHECK(setup.whammy == (gh::AxisRange{0, 255}) && !setup.tilt);
  p.Fret(4);  // again
  CHECK(p.check.step() == Step::kGreen && !p.check.passed() && !p.check.Result(kVid, kPid).whammy);
  p.check.Skip();
  CHECK(p.check.step() == Step::kRed && !p.check.passed(Step::kGreen));
}

void test_holds() {
  Player p;
  p.now.start = true;  // held from before
  p.Hold(3000);
  CHECK(p.check.answer() == GuitarCheck::Answer::kNone);
  p.now.start = false;
  p.Hold(20);
  p.Fret(0);
  p.now.back = true;
  p.Hold(1900);
  CHECK(p.check.step() == Step::kRed);
  p.Hold(200);
  CHECK(p.check.step() == Step::kGreen);
  p.Hold(3000);  // still held: once only
  p.now.back = false;
  p.Hold(20);
  p.now.start = true;
  p.Hold(4);
  p.check.Tick(p.ms + 2100);
  CHECK(p.check.answer() == GuitarCheck::Answer::kClose);
}

void test_times() {
  Player p;
  p.Hold(40);
  p.ms += 50;
  p.Hold(4);
  p.check.Sample(p.now, 5);  // a clock that goes back must not make a huge gap
  CHECK(p.check.longest_gap() == 54 && p.check.late() == 1 && p.check.reports() == 12);
  const std::string report = gh::CheckReport(p.check, kVid, kPid, "USB FS", "closed");
  CHECK(report.find("Guitar Hero P3 (12ba:0100)") != std::string::npos && report.find("Longest gap: 54 ms") != std::string::npos);
  CHECK(report.find("Green fret: not reached") != std::string::npos && report.find("Read through: USB FS") != std::string::npos);
  GuitarCheck empty;
  empty.Tick(99999);
  CHECK(empty.step() == Step::kGreen && !empty.duration());
}

void test_calibration() {
  GuitarSetup setup{kVid, kPid, true, 0, gh::AxisRange{20, 180}, gh::AxisRange{40, 200}};
  const auto at = [&](int whammy, int tilt) {
    GuitarState s;
    s.whammy = int16_t(whammy), s.tilt = int16_t(tilt), s.frets = 5;
    return gh::Calibrated(&setup, s);
  };
  CHECK(at(0, 0).whammy == 0 && at(20, 40).whammy == 0 && at(20, 40).tilt == 0 && at(23, 44).whammy == 0);
  CHECK(at(180, 200).whammy == 255 && at(180, 200).tilt == 255 && at(255, 255).whammy == 255 && at(180, 0).frets == 5);
  for (int i = 1; i < 256; ++i) CHECK(at(i, i).whammy >= at(i - 1, i).whammy && at(i, i).tilt >= at(i, i - 1).tilt);
  // Nothing saved, "not now" and a skipped axis: every value as build 123 has it.
  const GuitarSetup asked{kVid, kPid, false, 0, setup.whammy, setup.tilt}, skipped{kVid, kPid, true, 0, {}, {}};
  for (int i = 0; i < 256; ++i) {
    GuitarState s;
    s.whammy = s.tilt = int16_t(i);
    for (const GuitarSetup* none : {static_cast<const GuitarSetup*>(nullptr), &asked, &skipped}) {
      const auto a = gh::to_xinput(gh::Calibrated(none, s)), b = gh::to_xinput(s);
      CHECK(a.thumb_rx == b.thumb_rx && a.thumb_ry == b.thumb_ry && a.buttons == b.buttons);
    }
  }
  // The Xplorer's axes are signed and wide.
  setup = {0x1430, 0x4748, true, 0, gh::AxisRange{-32768, 32767}, gh::AxisRange{-2000, 30000}};
  GuitarState x;
  x.xusb_axes = true;
  x.whammy = -32768, x.tilt = -32768;
  CHECK(gh::Calibrated(&setup, x).whammy == -32768 && gh::Calibrated(&setup, x).tilt == 0);
  x.whammy = x.tilt = 32767;
  CHECK(gh::Calibrated(&setup, x).whammy == 32767 && gh::Calibrated(&setup, x).tilt == 32767);
}

void write(const std::filesystem::path& path, std::string_view text) { std::ofstream(path, std::ios::binary) << text; }

void test_file(const std::filesystem::path& folder) {
  CHECK(gh::LoadSetups(folder, 7).empty());  // no folder yet
  const GuitarSetup one{kVid, kPid, true, 0x7ff, gh::AxisRange{14, 230}, gh::AxisRange{28, 210}};
  const GuitarSetup two{0x1430, 0x4748, true, 0x7f, gh::AxisRange{-32768, 32767}, {}};
  const GuitarSetup asked{0x0e6f, 0x0249, false, 0, {}, {}};
  for (const GuitarSetup& setup : {one, two, asked}) {
    CHECK(gh::ParseSetup(gh::SetupText(setup)) == setup);
    CHECK(gh::SaveSetup(folder, 7, setup).empty());
  }
  CHECK(gh::LoadSetups(folder, 7).size() == 3 && gh::LoadSetups(folder, 8).empty());
  CHECK(gh::SaveSetup(folder, 8, two).empty() && gh::LoadSetups(folder, 8) == std::vector{two});
  // Values that cannot be right are not written over the good file.
  CHECK(!gh::SaveSetup(folder, 7, {kVid, kPid, true, 0, gh::AxisRange{100, 101}, {}}).empty());
  CHECK(!gh::SaveSetup(folder, 7, {1, 2, true, 0, {}, {}}).empty());

  // Every byte changed or missing: none of them is taken for a setup.
  const std::string whole = gh::SetupText(one);
  const auto path = gh::SetupPath(folder, 9, kVid, kPid);
  for (size_t i = 0; i < whole.size(); ++i) {
    std::string bad = whole;
    bad[i] = char(bad[i] ^ 1);
    CHECK(!gh::ParseSetup(bad) && !gh::ParseSetup(std::string_view(whole).substr(0, i)));
  }
  for (const std::string& bad : {std::string(), whole.substr(0, 30), whole + "x", std::string(100000, 'a'), std::string(400, '\0')}) {
    write(path, bad);
    CHECK(gh::LoadSetups(folder, 9).empty());
  }
  CHECK(gh::SaveSetup(folder, 9, one).empty() && gh::LoadSetups(folder, 9) == std::vector{one});
  // One guitar's file under another's name counts for neither.
  write(gh::SetupPath(folder, 9, 0x1430, 0x474c), whole);
  CHECK(gh::LoadSetups(folder, 9) == std::vector{one});

  // The drive is full: the old setup stays.
  const auto works = ghwor::safe_file::calls;
  ghwor::safe_file::calls.write = [](const void*, size_t, size_t, std::FILE*) -> size_t { return 0; };
  CHECK(!gh::SaveSetup(folder, 9, {kVid, kPid, true, 1, {}, {}}).empty());
  ghwor::safe_file::calls = works;
  CHECK(gh::LoadSetups(folder, 9) == std::vector{one});
}

}  // namespace

int main(int, char** argv) {
  test_whole_check();
  test_wrong_presses();
  test_axes();
  test_holds();
  test_times();
  test_calibration();
  test_file(std::filesystem::path(argv[1]) / "guitars");
}
