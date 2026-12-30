// ghwor - every setting a player can change, once: the headings, the groups, the rows' names, helps and choices. The
// settings menu in the game (src/settings_menu.cpp) and the phone page (src/web_settings.cpp) are both made from it, so
// a setting is always in both, under the same heading (docs/technical/settings-menu.md).
#pragma once

#include <span>

namespace ghwor::settings_table {

enum class Kind {
  kHeading,  // `name` its id, `label` its title, `help` the line under it
  kGroup,    // `label` the title over the rows after it
  kFold,     // as kGroup, closed until it is opened
  kRow,
  kAction,   // `name` what it opens: in the game's menu only (src/settings_menu.cpp)
};

enum class When { kNow, kNextSong, kRestart };

struct Row {
  Kind kind = Kind::kRow;
  const char* name = "";  // the SDK's, or "game.x": the game's own, kept in its save (GameValues)
  const char* label = "";
  const char* help = "";
  // "" a switch, "a|b|c" the choices, "40:120:5" a range and its step, "@pictures" a file of the highway folder,
  // "@colors" the notes' colours, "@list" ids separated by | that are switched off (web_settings::SetItems), "@keys" keys
  // with commas between them.
  const char* values = "";
  When when = When::kRestart;
  const char* needs = "";  // shown only with "setting=value|value", more of them with & between
  const char* words = "";  // "value=text|value=text"
  const char* unit = "";
  const char* standard = nullptr;  // the default, where it is not the setting's own
};

std::span<const Row> Table();
const Row* Find(const char* name);

}  // namespace ghwor::settings_table
