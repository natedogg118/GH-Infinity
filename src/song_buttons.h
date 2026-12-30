// ghwor - the buttons a controller plays the notes with (ghwor.pad_*; docs/technical/controller-buttons.md).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rex/settings_registry.h>

namespace ghwor::song_buttons {

inline constexpr std::string_view kPrefix = "ghwor.pad_";

// Gives the driver the buttons chosen (hid.sdl.gamepad_song_binds, for every controller).
void Apply(rex::SettingsRegistry& registry, rex::SettingLayer layer);

// The settings that change when `name` takes `value`: a button plays one thing, so what had it gets the other's.
std::vector<std::pair<std::string, std::string>> Place(const std::string& name, const std::string& value);

// The five lanes' buttons, green to orange: places in kButtons.
inline constexpr std::string_view kButtons[] = {"lt",   "lb",    "rb",   "rt",     "south",  "east",    "west",
                                                "north", "dpup", "dpdown", "dpleft", "dpright", "ls",      "rs"};
std::array<uint8_t, 5> Lanes();

}  // namespace ghwor::song_buttons
