// ghwor - the buttons a controller plays the notes with (ghwor.pad_*; docs/technical/controller-buttons.md). The menus
// keep theirs: the SDK's driver reads these only while a song is played on Guitar Hero III's layout.

#include "song_buttons.h"

#include <algorithm>
#include <iterator>
#include <mutex>

#include <rex/logging/log_category.h>

#include "settings.h"

namespace ghwor::song_buttons {
namespace {

constexpr size_t kActions = 7;
constexpr const char* kNames[kActions] = {"green", "red", "yellow", "blue", "orange", "open", "star"};
constexpr size_t kStar = 6;
constexpr std::string_view kWholePad = "dpad";
constexpr std::string_view kPad[] = {"dpup", "dpdown", "dpleft", "dpright"};
using Values = std::array<std::string, kActions>;

Values Read() {
  Settings& s = GetSettings();
  return {s.pad_green.Get(),  s.pad_red.Get(),  s.pad_yellow.Get(), s.pad_blue.Get(),
          s.pad_orange.Get(), s.pad_open.Get(), s.pad_star.Get()};
}

bool Fits(size_t action, std::string_view value) {
  return (action == kStar && value == kWholePad) ||
         std::find(std::begin(kButtons), std::end(kButtons), value) != std::end(kButtons);
}

std::mutex g_mutex;
size_t g_action = kActions;  // the one changed last, and what all of them were before that: a player who steps through
Values g_before;             // the buttons moves only the one they stop at

}  // namespace

void Apply(rex::SettingsRegistry& registry, rex::SettingLayer layer) {
  const Values values = Read();
  std::string text = "*:";
  for (size_t i = 0; i < kActions; ++i) {
    if (!Fits(i, values[i])) continue;
    text += std::string(i ? "," : "") + kNames[i] + "=";
    if (i != kStar) {
      text += values[i];
      continue;
    }
    // The button beside the touch pad always turns Star Power on. A direction that plays a note is not the pad's.
    text += "back";
    if (values[i] != kWholePad) text += "|" + values[i];
    for (const std::string_view direction : kPad) {
      if (values[i] == kWholePad && std::find(values.begin(), values.end(), direction) == values.end()) {
        text += "|" + std::string(direction);
      }
    }
  }
  if (rex::Result<void> set = registry.SetText(layer, "hid.sdl.gamepad_song_binds", text); !set) {
    REXLOG_WARN("[song buttons] {} not set: {}", text, set.error().GetDescription());
    return;
  }
  REXLOG_INFO("[song buttons] {}", text);
}

std::vector<std::pair<std::string, std::string>> Place(const std::string& name, const std::string& value) {
  size_t action = 0;
  while (action < kActions && name != std::string(kPrefix) + kNames[action]) ++action;
  if (action == kActions || !Fits(action, value)) return {};
  std::lock_guard lock(g_mutex);
  const Values now = Read();
  if (g_action != action) g_action = action, g_before = now;
  Values next = g_before;
  next[action] = value;
  for (size_t other = 0; other < kActions; ++other) {
    if (other == action || next[other] != value) continue;
    next[other] = g_before[action];
    if (Fits(other, next[other])) continue;
    for (const std::string_view free : kButtons) {
      next[other].clear();
      if (std::find(next.begin(), next.end(), free) != next.end()) continue;
      next[other] = free;
      break;
    }
  }
  std::vector<std::pair<std::string, std::string>> changes;
  for (size_t i = 0; i < kActions; ++i) {
    if (next[i] != now[i]) changes.emplace_back(std::string(kPrefix) + kNames[i], next[i]);
  }
  return changes;
}

std::array<uint8_t, 5> Lanes() {
  const Values values = Read();
  std::array<uint8_t, 5> lanes{};
  for (size_t i = 0; i < lanes.size(); ++i) {
    const auto found = std::find(std::begin(kButtons), std::end(kButtons), values[i]);
    lanes[i] = uint8_t(found == std::end(kButtons) ? i : size_t(found - std::begin(kButtons)));
  }
  return lanes;
}

}  // namespace ghwor::song_buttons
