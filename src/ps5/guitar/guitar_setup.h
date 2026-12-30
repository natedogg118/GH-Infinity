// guitar_setup - the check of a guitar's controls, step by step, and the setup that is saved from it: where the whammy bar
// and the tilt rest and where they end. No console calls here: ps5/tests/guitar-setup-test.sh runs it on a computer.
// The steps are after GHWoR-PS5 v1.1.1's registration.cpp by gangouskhan (https://github.com/gangouskhan/GHWoR-PS5), GPL-3.0
// with this project's additional terms.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "guitar.h"

namespace gh {

enum class Step : uint8_t { kGreen, kRed, kYellow, kBlue, kOrange, kUp, kDown, kWhammy, kTilt, kStart, kPower, kReview };
constexpr unsigned kChecks = unsigned(Step::kReview);
const char* StepName(Step step);

/** Where an axis rests and where it ends, in the driver's own units (GuitarState). */
struct AxisRange {
  int rest = 0, full = 0;
  bool operator==(const AxisRange&) const = default;
};

/** One guitar model's setup, of one user of the console. */
struct GuitarSetup {
  uint16_t vid = 0, pid = 0;
  bool saved = false;   // false: the guitar was only asked about, and the player said "not now"
  uint16_t passed = 0;  // a bit for each Step
  std::optional<AxisRange> whammy, tilt;
  bool operator==(const GuitarSetup&) const = default;
};

/** The state with its axes moved into the whole range. Unchanged without a setup, or for an axis that was skipped. */
GuitarState Calibrated(const GuitarSetup* setup, GuitarState state);

// The file. `user`: the console's local number of the user, never a name.
std::string SetupText(const GuitarSetup& setup);
std::optional<GuitarSetup> ParseSetup(std::string_view text);
std::filesystem::path SetupPath(const std::filesystem::path& folder, uint32_t user, uint16_t vid, uint16_t pid);
/** What went wrong, empty when it is saved. */
[[nodiscard]] std::string SaveSetup(const std::filesystem::path& folder, uint32_t user, const GuitarSetup& setup);
/** The user's setups. A damaged file counts as none. */
std::vector<GuitarSetup> LoadSetups(const std::filesystem::path& folder, uint32_t user);

/** The check. Each report of the guitar goes in; times are milliseconds of a steady clock. */
class GuitarCheck {
 public:
  enum class Answer : uint8_t { kNone, kSave, kClose };
  static constexpr uint64_t kHold = 2000;  // Start held closes, Star Power held starts again

  void Sample(const GuitarState& state, uint64_t ms);
  /** The time goes on without a report: some guitars send one only when something changes. */
  void Tick(uint64_t ms);
  void Skip();
  void Restart();

  Step step() const { return step_; }
  Answer answer() const { return answer_; }
  bool passed(Step step) const { return passed_ & (1u << unsigned(step)); }
  uint16_t passed() const { return passed_; }
  const GuitarState& state() const { return state_; }
  /** Every fret and the strum bar were let go since the step began. Until then a press does not count. */
  bool released() const { return released_; }
  /** The whammy bar and tilt steps: 0 the rest is measured, 1 it must move, 2 it must come back. */
  int phase() const { return phase_; }
  /** How far the axis of this step has moved from its rest, 0 to 1 of what is needed. */
  float Moved() const;

  uint64_t reports() const { return reports_; }
  uint64_t longest_gap() const { return longest_gap_; }
  uint64_t late() const { return late_; }  // gaps over 20 ms
  uint64_t duration() const { return reports_ ? last_ms_ - first_ms_ : 0; }

  GuitarSetup Result(uint16_t vid, uint16_t pid) const;

 private:
  void Begin(Step step);
  void Pass();
  void Axis(uint64_t ms);
  void Holds(uint64_t ms);
  int Value() const { return step_ == Step::kTilt ? state_.tilt : state_.whammy; }
  int Needed() const;

  Step step_ = Step::kGreen;
  Answer answer_ = Answer::kNone;
  GuitarState state_, before_;
  uint16_t passed_ = 0;
  bool released_ = false;
  int phase_ = 0, rest_ = 0, peak_ = 0;
  std::optional<uint64_t> steady_;  // since when the axis has been still
  int steady_low_ = 0, steady_high_ = 0;
  std::optional<AxisRange> whammy_, tilt_;
  bool start_up_ = false, power_up_ = false;  // seen up: one that was held from before is no hold
  std::optional<uint64_t> start_since_, power_since_;
  uint64_t reports_ = 0, first_ms_ = 0, last_ms_ = 0, longest_gap_ = 0, late_ = 0;
};

/** The report for the logs folder: the guitar's model, its reader, the checks and the times. Nothing about the player. */
std::string CheckReport(const GuitarCheck& check, uint16_t vid, uint16_t pid, std::string_view reader, std::string_view outcome);

}  // namespace gh
