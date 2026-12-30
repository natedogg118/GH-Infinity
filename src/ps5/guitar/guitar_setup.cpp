// guitar_setup - see guitar_setup.h. The steps are after GHWoR-PS5 v1.1.1's registration.cpp by gangouskhan
// (https://github.com/gangouskhan/GHWoR-PS5), GPL-3.0 with this project's additional terms.
#include "guitar_setup.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include "../../safe_file.h"

namespace gh {
namespace {

// How far an axis must move before it counts as one, in the units of the guitar.
int WhammyNeeded(bool xusb) { return xusb ? 20000 : 80; }
int TiltNeeded(bool xusb) { return xusb ? 10000 : 48; }

int Move(int value, const AxisRange& range, int low, int high) {
  // A little of each end is taken off: the axis rests at its end and reaches the other, also when it trembles.
  const int64_t wide = int64_t(range.full) - range.rest, from = range.rest + wide * 3 / 100, to = range.full - wide * 5 / 100;
  if (to <= from) return value;
  return int(std::clamp<int64_t>(low + (value - from) * (high - low) / (to - from), low, high));
}

bool ValidRange(const AxisRange& range, bool xusb, int needed) {
  const int low = xusb ? -32768 : 0, high = xusb ? 32767 : 255;
  return range.rest >= low && range.full <= high && range.full - range.rest >= needed / 2;
}

std::string Prefix(uint32_t user) {
  char text[32];
  std::snprintf(text, sizeof text, "guitar-%08x-", unsigned(user));
  return text;
}

}  // namespace

const char* StepName(Step step) {
  static constexpr const char* kNames[] = {"Green fret", "Red fret", "Yellow fret", "Blue fret", "Orange fret", "Strum up",
                                           "Strum down", "Whammy bar", "Tilt", "Start", "Star Power", "Result"};
  return kNames[unsigned(step)];
}

GuitarState Calibrated(const GuitarSetup* setup, GuitarState state) {
  if (!setup || !setup->saved) return state;
  const bool xusb = state.xusb_axes;
  if (setup->whammy) state.whammy = int16_t(Move(state.whammy, *setup->whammy, xusb ? -32768 : 0, xusb ? 32767 : 255));
  if (setup->tilt) state.tilt = int16_t(Move(state.tilt, *setup->tilt, 0, xusb ? 32767 : 255));
  return state;
}

std::string SetupText(const GuitarSetup& setup) {
  char line[64];
  std::snprintf(line, sizeof line, "guitar-setup 1\nmodel %04x:%04x\nsaved %d\npassed %04x\n", setup.vid, setup.pid, setup.saved ? 1 : 0,
                setup.passed);
  std::string text = line;
  for (const auto& [name, axis] : {std::pair{"whammy", setup.whammy}, std::pair{"tilt", setup.tilt}}) {
    if (!axis) continue;
    std::snprintf(line, sizeof line, "%s %d %d\n", name, axis->rest, axis->full);
    text += line;
  }
  uint32_t sum = 2166136261u;  // FNV-1a: a changed digit is seen
  for (const char c : text) sum = (sum ^ uint8_t(c)) * 16777619u;
  std::snprintf(line, sizeof line, "sum %08x\n", unsigned(sum));
  return text + line;
}

std::optional<GuitarSetup> ParseSetup(std::string_view text) {
  if (text.size() > 512) return std::nullopt;
  GuitarSetup setup;
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size());
    const std::string line(text.substr(at, end - at));
    at = end + 1;
    unsigned a = 0, b = 0;
    AxisRange range;
    if (std::sscanf(line.c_str(), "model %4x:%4x", &a, &b) == 2) {
      setup.vid = uint16_t(a), setup.pid = uint16_t(b);
    } else if (std::sscanf(line.c_str(), "saved %1u", &a) == 1) {
      setup.saved = a == 1;
    } else if (std::sscanf(line.c_str(), "passed %4x", &a) == 1) {
      setup.passed = uint16_t(a);
    } else if (std::sscanf(line.c_str(), "whammy %6d %6d", &range.rest, &range.full) == 2) {
      setup.whammy = range;
    } else if (std::sscanf(line.c_str(), "tilt %6d %6d", &range.rest, &range.full) == 2) {
      setup.tilt = range;
    }
  }
  // Only a file that this program would write the same way, its sum included, is whole.
  if (SetupText(setup) != text || !guitar_name(setup.vid, setup.pid) || setup.passed >> kChecks) return std::nullopt;
  const bool xusb = is_xplorer(setup.vid, setup.pid);
  if (setup.whammy && !ValidRange(*setup.whammy, xusb, WhammyNeeded(xusb))) return std::nullopt;
  if (setup.tilt && !ValidRange(*setup.tilt, xusb, TiltNeeded(xusb))) return std::nullopt;
  return setup;
}

std::filesystem::path SetupPath(const std::filesystem::path& folder, uint32_t user, uint16_t vid, uint16_t pid) {
  char model[16];
  std::snprintf(model, sizeof model, "%04x-%04x.txt", vid, pid);
  return folder / (Prefix(user) + model);
}

std::string SaveSetup(const std::filesystem::path& folder, uint32_t user, const GuitarSetup& setup) {
  const std::string text = SetupText(setup);
  if (!ParseSetup(text)) return "the values are not right";
  return ghwor::safe_file::Replace(SetupPath(folder, user, setup.vid, setup.pid), text, false);
}

std::vector<GuitarSetup> LoadSetups(const std::filesystem::path& folder, uint32_t user) {
  std::vector<GuitarSetup> all;
  const std::string prefix = Prefix(user);
  std::error_code ec;
  for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    if (!it->path().filename().string().starts_with(prefix)) continue;
    std::ifstream in(it->path(), std::ios::binary);
    char bytes[513];  // one more than a whole file can have
    in.read(bytes, sizeof bytes);
    const std::optional<GuitarSetup> setup = ParseSetup({bytes, size_t(in.gcount())});
    if (setup && it->path().filename() == SetupPath(folder, user, setup->vid, setup->pid).filename()) all.push_back(*setup);
  }
  return all;
}

int GuitarCheck::Needed() const { return step_ == Step::kTilt ? TiltNeeded(state_.xusb_axes) : WhammyNeeded(state_.xusb_axes); }

void GuitarCheck::Begin(Step step) {
  step_ = step;
  released_ = false;
  phase_ = 0;
  steady_.reset();
}

void GuitarCheck::Pass() {
  passed_ |= uint16_t(1u << unsigned(step_));
  Begin(Step(unsigned(step_) + 1));
}

void GuitarCheck::Skip() {
  if (step_ != Step::kReview) Begin(Step(unsigned(step_) + 1));
}

void GuitarCheck::Restart() {
  passed_ = 0;
  whammy_.reset();
  tilt_.reset();
  answer_ = Answer::kNone;
  start_up_ = power_up_ = false;
  start_since_.reset();
  power_since_.reset();
  Begin(Step::kGreen);
}

void GuitarCheck::Sample(const GuitarState& state, uint64_t ms) {
  if (reports_++ == 0) {
    first_ms_ = ms;
  } else if (ms > last_ms_) {
    longest_gap_ = std::max(longest_gap_, ms - last_ms_);
    late_ += ms - last_ms_ > 20;
  }
  last_ms_ = std::max(last_ms_, ms);
  before_ = state_;
  state_ = state;
  if (answer_ != Answer::kNone) return;

  const unsigned held = state.frets | state.solo_frets, held_before = before_.frets | before_.solo_frets;
  const bool strum = state.up || state.down, was_released = released_;
  released_ |= !held && !strum;
  const auto pressed = [&](unsigned fret) { return was_released && held == (1u << fret) && !(held_before & (1u << fret)); };
  switch (step_) {
    case Step::kGreen: case Step::kRed: case Step::kYellow: case Step::kBlue: case Step::kOrange:
      if (was_released && held == (1u << unsigned(step_)) && !strum) Pass();
      break;
    case Step::kUp:
      if (was_released && state.up && !state.down && !held) Pass();
      break;
    case Step::kDown:
      if (was_released && state.down && !state.up && !held) Pass();
      break;
    case Step::kWhammy: case Step::kTilt:
      if (pressed(4)) Skip();
      break;
    case Step::kStart:
      if (state.start && !before_.start) Pass();
      else if (pressed(4)) Skip();
      break;
    case Step::kPower:
      if ((state.back || state.p1) && !before_.back && !before_.p1) Pass();
      else if (pressed(4)) Skip();
      break;
    case Step::kReview:
      if (pressed(0)) answer_ = Answer::kSave;
      else if (pressed(1)) answer_ = Answer::kClose;
      else if (pressed(4)) Restart();
      break;
  }
  Tick(ms);
}

void GuitarCheck::Tick(uint64_t ms) {
  if (!reports_ || answer_ != Answer::kNone) return;
  Axis(ms);
  Holds(ms);
}

void GuitarCheck::Holds(uint64_t ms) {
  const auto held = [ms](bool down, bool& up, std::optional<uint64_t>& since) {
    if (!down) {
      up = true;
      since.reset();
    } else if (up) {
      if (!since) since = ms;
      return ms >= *since + kHold;
    }
    return false;
  };
  if (held(state_.start, start_up_, start_since_)) answer_ = Answer::kClose;
  else if (held(state_.back || state_.p1, power_up_, power_since_)) Restart();
}

void GuitarCheck::Axis(uint64_t ms) {
  if (step_ != Step::kWhammy && step_ != Step::kTilt) return;
  const bool tilt = step_ == Step::kTilt;
  const int value = Value(), needed = Needed(), tremble = (tilt ? 16 : 10) * (state_.xusb_axes ? 128 : 1);
  const auto still = [&](uint64_t time) {
    if (steady_) {
      steady_low_ = std::min(steady_low_, value);
      steady_high_ = std::max(steady_high_, value);
    }
    if (!steady_ || steady_high_ - steady_low_ > tremble) {
      steady_ = ms;
      steady_low_ = steady_high_ = value;
    }
    return ms >= *steady_ + time;
  };
  if (phase_ == 0) {
    if (!still(400)) return;
    rest_ = peak_ = value;
    phase_ = 1;
    steady_.reset();
    return;
  }
  peak_ = std::max(peak_, value);
  if (phase_ == 1) {
    if (value < rest_ - needed / 4) {  // it was not at rest: the bar was held, or the neck was up
      phase_ = 0;
      steady_.reset();
    } else if (peak_ - rest_ >= needed) {
      phase_ = 2;
    }
    return;
  }
  if (value > rest_ + (peak_ - rest_) / (tilt ? 3 : 5)) {
    steady_.reset();
  } else if (still(300)) {
    (tilt ? tilt_ : whammy_) = AxisRange{value, peak_};
    Pass();
  }
}

float GuitarCheck::Moved() const {
  if (!phase_ || (step_ != Step::kWhammy && step_ != Step::kTilt)) return 0;
  return std::clamp(float(Value() - rest_) / float(Needed()), 0.0f, 1.0f);
}

GuitarSetup GuitarCheck::Result(uint16_t vid, uint16_t pid) const { return {vid, pid, true, passed_, whammy_, tilt_}; }

std::string CheckReport(const GuitarCheck& check, uint16_t vid, uint16_t pid, std::string_view reader, std::string_view outcome) {
  const char* const name = guitar_name(vid, pid);
  char line[160];
  std::snprintf(line, sizeof line, "Guitar check\nGuitar: %s (%04x:%04x)\nRead through: %.*s\nEnd: %.*s\n", name ? name : "unknown", vid, pid,
                int(reader.size()), reader.data(), int(outcome.size()), outcome.data());
  std::string text = line;
  for (unsigned i = 0; i < kChecks; ++i) {
    const char* const state = check.passed(Step(i)) ? "passed" : Step(i) < check.step() ? "skipped" : "not reached";
    std::snprintf(line, sizeof line, "%s: %s\n", StepName(Step(i)), state);
    text += line;
  }
  const GuitarSetup result = check.Result(vid, pid);
  if (result.whammy) {
    std::snprintf(line, sizeof line, "Whammy bar: rest %d, full %d\n", result.whammy->rest, result.whammy->full);
    text += line;
  }
  if (result.tilt) {
    std::snprintf(line, sizeof line, "Tilt: rest %d, full %d\n", result.tilt->rest, result.tilt->full);
    text += line;
  }
  std::snprintf(line, sizeof line, "Reports: %llu in %.1f s\nLongest gap: %llu ms\nGaps over 20 ms: %llu\n",
                static_cast<unsigned long long>(check.reports()), double(check.duration()) / 1000.0,
                static_cast<unsigned long long>(check.longest_gap()), static_cast<unsigned long long>(check.late()));
  return text + line + "Some guitars send a report only when something changes. Their gaps are long.\n";
}

}  // namespace gh
