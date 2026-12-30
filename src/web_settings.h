// web_settings - the game's settings and controls on the phone page (src/phone_page.cpp): a chosen list of the settings
// registry's, each saved to ghwor_options.toml as the in-game menu does. The page (ps5/phone/index.html) has their names.
#pragma once

#include "settings_table.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ghwor::web_settings {

// What a "@list" setting can switch off (stages, artists, guitars): each one's id in the setting, its name and the game it
// is from. Told by whoever reads the definitions, as the game starts; the switched-off ones too. Any thread.
struct Item {
  std::string id;
  std::string name;
  std::string group;
};
void SetItems(std::string_view setting, std::vector<Item> items);

// "/settings" (GET); "/setting/<name>" with the value as the body, "/default/<name>" (POST). The status and the JSON.
std::vector<Item> Items(std::string_view setting);

struct Choice {
  std::string value;  // as the options file has it
  std::string text;   // as a player reads it
};
// For both places, by a row of the table (settings_table.h). Any thread.
std::vector<Choice> ChoicesOf(const settings_table::Row& row);
std::string Default(const settings_table::Row& row);
bool Has(const settings_table::Row& row);    // this build has the setting
bool Shown(const settings_table::Row& row);  // what it needs is on
std::string Read(const settings_table::Row& row);
// Changed at once where the game takes it, and saved: 200, or 400 (not a value of it), 404 (no such setting here), 409
// (not now: a cheat during a song, or no game yet).
int Write(const settings_table::Row& row, const std::string& value);

std::pair<int, std::string> Handle(std::string_view method, std::string_view path, const std::string& body);

}  // namespace ghwor::web_settings
