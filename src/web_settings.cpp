#include "web_settings.h"

#include <native_x_renderer/native_x_renderer.h>
#include <rex/logging/log_category.h>
#include <rex/settings_registry.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "gem_colors.h"
#include "guest_qb.h"
#include "ingame_menu.h"
#include "player_choices.h"
#include "song_buttons.h"
#include "settings.h"

namespace ghwor::web_settings {
namespace {

using settings_table::Kind;
using settings_table::Row;
using settings_table::When;

// The server's thread and the UI's (the settings menu) read and write.
std::recursive_mutex g_mutex;
// Saved for the next start, where the running game does not take a change.
std::map<std::string, std::string, std::less<>> g_pending;
std::set<std::string, std::less<>> g_restart_pending;       // non-live settings currently differing from boot value

std::mutex g_items_mutex;
std::map<std::string, std::vector<Item>, std::less<>> g_items;

void AppendJson(std::string& out, std::string_view s) {
  out += '"';
  for (const char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<unsigned char>(c) < 0x20) out += ' ';
    else out += c;
  }
  out += '"';
}

std::vector<std::string> Pictures() {
  std::vector<std::string> out;
  std::error_code ec;
  const std::filesystem::path folder = std::filesystem::u8path(GetSettings().highway_folder.Get());
  if (folder.empty()) return out;
  for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
    std::string end = entry.path().extension().string();
    std::transform(end.begin(), end.end(), end.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (end == ".png" || end == ".jpg" || end == ".jpeg" || end == ".bmp" || end == ".tga") {
      const std::u8string name = entry.path().filename().u8string();
      out.emplace_back(name.begin(), name.end());
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<std::string> Split(std::string_view s) {
  std::vector<std::string> out;
  for (size_t at = 0; at <= s.size();) {
    const size_t end = std::min(s.find('|', at), s.size());
    out.emplace_back(s.substr(at, end - at));
    at = end + 1;
  }
  return out;
}

bool Range(std::string_view values, int& low, int& high, int& step) {
  return std::sscanf(std::string(values).c_str(), "%d:%d:%d", &low, &high, &step) == 3;
}

// --- The game's own values (its mixer, its cheats, its lag and lefty modes), kept in its save: its scripts read them
// into arrays and set them from there (ghwor_set_watch, src/imported_scripts.cpp).

constexpr const char* kGameValues[] = {
    "game.volume_guitar", "game.volume_bass", "game.volume_drums", "game.volume_vocals", "game.volume_band",
    "game.volume_microphone", "game.volume_effects", "game.volume_crowd", "game.microphone_eq",
    // ghwor_set_cheat_names' order
    "game.cheat_no_fail", "game.cheat_performance", "game.cheat_focus", "game.cheat_hud_free",
    "game.cheat_air_instruments", "game.cheat_invisible_rockers", "game.cheat_all_hopos", "game.cheat_all_taps",
    "game.cheat_all_strums", "game.cheat_mirror", "game.cheat_note_shuffle", "game.cheat_color_shuffle",
    "game.cheat_hyper_speed", "game.cheat_auto_kick", "game.cheat_freedrum", "game.cheat_all_characters",
    "game.cheat_all_venues",
    "game.lag_audio", "game.lag_video", "game.lefty_guitar", "game.lefty_drums"};
constexpr uint32_t kVolumes = 9, kCheats = 17, kPlayer = 4;
constexpr uint32_t kHopos = kVolumes + 6, kStrums = kVolumes + 8;
static_assert(std::size(kGameValues) == kVolumes + kCheats + kPlayer);

bool IsGame(std::string_view name) { return name.starts_with("game."); }

uint32_t ArrayAt(const char* name, uint32_t index) {
  const uint8_t* base = guest_qb::GuestBase();
  const uint32_t array = base ? guest_qb::GlobalArray(base, name) : 0;
  return array && index < guest_qb::L32(base, array + 4) ? guest_qb::L32(base, array + 8) + 4 * index : 0;
}

uint32_t GameValueAt(uint32_t i) {
  return i < kVolumes             ? ArrayAt("ghwor_set_volumes", i)
         : i < kVolumes + kCheats ? ArrayAt("ghwor_set_cheats", i - kVolumes)
                                  : ArrayAt("ghwor_set_player", i - kVolumes - kCheats);
}

int32_t GetInt(const char* name) {
  uint8_t* base = guest_qb::GuestBase();
  const uint32_t node = base ? guest_qb::GlobalNode(base, guest_qb::QbKey(name)) : 0;
  return node ? int32_t(guest_qb::L32(base, node + 12)) : 0;
}

void SetInt(const char* name, int32_t value) {
  uint8_t* base = guest_qb::GuestBase();
  const uint32_t node = base ? guest_qb::GlobalNode(base, guest_qb::QbKey(name)) : 0;
  if (node) guest_qb::S32(base, node + 12, uint32_t(value));
}

int GameIndex(std::string_view name) {
  const auto at = std::find(std::begin(kGameValues), std::end(kGameValues), name);
  return at == std::end(kGameValues) ? -1 : int(at - std::begin(kGameValues));
}

bool WriteGame(uint32_t i, int32_t value) {
  const uint32_t at = GameValueAt(i), flag = ArrayAt("ghwor_set_todo", i);
  if (!at || !flag) return false;
  uint8_t* base = guest_qb::GuestBase();
  guest_qb::S32(base, at, uint32_t(value));
  guest_qb::S32(base, flag, 1);
  // All HOPOs, All Taps and All Strums turn each other off.
  if (value && i >= kHopos && i <= kStrums) {
    for (uint32_t other = kHopos; other <= kStrums; ++other) {
      if (other != i) WriteGame(other, 0);
    }
  }
  SetInt("ghwor_set_dirty", 1);
  SetInt("ghwor_set_save", 1);
  return true;
}

// The game's values asked for, and whether its scripts gave them (not before the main menu).
bool AskGame() {
  if (!GameValueAt(0)) return false;
  SetInt("ghwor_set_ask", 1);
  for (int i = 0; i < 25; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (GetInt("ghwor_set_ask") == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      return true;
    }
  }
  return false;
}

// --- The bands of other games' songs: the values the scripts read at each song.

struct Band {
  std::string global;
  bool names = false;  // a script's name, else a number
};
Band BandGlobal(std::string_view name) {
  const auto rest = [&](std::string_view start) { return std::string(name.substr(start.size())); };
  if (name == "ghwor.auto_assign_characters") return {"imported_auto_assign", true};
  if (name == "ghwor.imported_kit_ghvh") return {"imported_kit_now_ghvh", false};
  if (name.starts_with("ghwor.imported_band_look_")) {
    return {"imported_band_look_now_" + rest("ghwor.imported_band_look_"), true};
  }
  if (name.starts_with("ghwor.imported_guests_")) {
    return {"imported_guests_now_" + rest("ghwor.imported_guests_"), false};
  }
  return {};
}

std::string ReadBand(const Row& row, const Band& band) {
  uint8_t* base = guest_qb::GuestBase();
  if (!base || !guest_qb::GlobalNode(base, guest_qb::QbKey(band.global.c_str()))) return "";
  const uint32_t now = uint32_t(GetInt(band.global.c_str()));
  for (const std::string& value : Split(row.values)) {
    const uint32_t is = band.names ? guest_qb::QbKey(value.c_str())
                                   : uint32_t(value == "on" ? 1 : value == "off" ? 0 : std::atoi(value.c_str()));
    if (is == now) return value;
  }
  return "";
}

void WriteBand(const Band& band, const std::string& value) {
  SetInt(band.global.c_str(), band.names ? int32_t(guest_qb::QbKey(value.c_str()))
                                         : value == "on" ? 1 : value == "off" ? 0 : std::atoi(value.c_str()));
}

// The options file's name of a setting. The bands' go without our prefix there, as the launcher and Custom Settings have
// them (src/custom_settings.cpp); a point would make a table of the line.
std::string FileKey(std::string_view name) {
  if (name.starts_with("hid.")) return std::string(name.substr(4));
  if (name.starts_with("ghwor.imported_") && !BandGlobal(name).global.empty()) return std::string(name.substr(6));
  if (name.starts_with("ghwor.")) return "ghwor_" + std::string(name.substr(6));
  return std::string(name);
}

bool Known(const Row& row) {
  if (row.kind != Kind::kRow) return false;
  if (std::string_view(row.name) == "ghwor.highway_dim") return native_x_renderer::Renders();
  return IsGame(row.name) ? GameIndex(row.name) >= 0 : bool(rex::GetSettingsRegistry().Find(row.name));
}

bool Valid(const Row& k, const std::string& value) {
  const std::string_view values = k.values;
  int low = 0, high = 0, step = 0;
  if (values.empty()) return value == "true" || value == "false";
  if (values == "@keys") {
    return value.size() <= 100 && std::all_of(value.begin(), value.end(), [](unsigned char c) {
      return std::isalnum(c) || (c && std::string_view(" ,;'./-=[]`").find(char(c)) != std::string_view::npos);
    });
  }
  if (values == "@list") {  // ids of the definitions; one that is gone may stay in the list
    return value.size() <= 16000 && std::all_of(value.begin(), value.end(), [](unsigned char c) {
      return std::isalnum(c) || (c && std::string_view("_-.|").find(char(c)) != std::string_view::npos);
    });
  }
  if (values == "@colors" || values == "@pictures") {
    if (value.empty()) return true;
    if (value.find_first_of("\"\\|\r\n") != std::string::npos) return false;
    const auto have = ChoicesOf(k);
    return std::any_of(have.begin(), have.end(), [&](const Choice& c) { return c.value == value; });
  }
  if (Range(values, low, high, step)) {
    const size_t sign = low < 0 && value.starts_with('-') ? 1 : 0;
    if (value.size() <= sign || value.size() > 4 ||
        value.find_first_not_of("0123456789", sign) != std::string::npos) {
      return false;
    }
    const int n = std::atoi(value.c_str());
    return n >= low && n <= high;
  }
  const std::vector<std::string> choices = Split(values);
  return std::find(choices.begin(), choices.end(), value) != choices.end();
}

void AppendField(std::string& out, const char* key, std::string_view value) {
  out += ",\"";
  out += key;
  out += "\":";
  AppendJson(out, value);
}

void AppendPairs(std::string& out, const std::vector<Choice>& pairs) {
  out += '[';
  for (size_t i = 0; i < pairs.size(); ++i) {
    out += i ? ",[" : "[";
    AppendJson(out, pairs[i].value);
    out += ',';
    AppendJson(out, pairs[i].text);
    out += ']';
  }
  out += ']';
}

std::string SettingsJson() {
  const bool game = AskGame();
  std::lock_guard lock(g_mutex);
  std::string out = "{\"settings\":[", layout;
  bool first = true, first_heading = true, in_group = false, first_group = true, first_row = true;
  const auto close = [&](bool heading) {
    if (in_group) layout += "]}";
    in_group = false;
    if (heading && !first_heading) layout += "]}";
  };
  for (const Row& k : settings_table::Table()) {
    if (k.kind == Kind::kHeading) {
      close(true);
      layout += first_heading ? "{\"id\":" : ",{\"id\":";
      first_heading = false;
      first_group = true;
      AppendJson(layout, k.name);
      AppendField(layout, "name", k.label);
      AppendField(layout, "help", k.help);
      layout += ",\"groups\":[";
      continue;
    }
    if (k.kind == Kind::kAction) continue;  // a screen on the TV
    if (k.kind != Kind::kRow) {
      close(false);
      layout += first_group ? "{\"name\":" : ",{\"name\":";
      first_group = false;
      first_row = true;
      in_group = true;
      AppendJson(layout, k.label);
      layout += k.kind == Kind::kFold ? ",\"fold\":true,\"rows\":[" : ",\"rows\":[";
      continue;
    }
    if (!Known(k) || (IsGame(k.name) && !game)) continue;
    if (!first_row) layout += ',';
    first_row = false;
    AppendJson(layout, k.name);
    out += first ? "{\"name\":" : ",{\"name\":";
    first = false;
    AppendJson(out, k.name);
    AppendField(out, "value", Read(k));
    AppendField(out, "values", k.values);
    AppendField(out, "label", k.label);
    AppendField(out, "help", k.help);
    AppendField(out, "unit", k.unit);
    AppendField(out, "needs", k.needs);
    AppendField(out, "def", Default(k));
    AppendField(out, "when", k.when == When::kNow ? "now" : k.when == When::kNextSong ? "song" : "restart");
    if (std::string_view(k.values) != "@list" && !Split(k.values).empty() && *k.values) {
      int low = 0, high = 0, step = 0;
      if (!Range(k.values, low, high, step) || *k.words) {
        out += ",\"choices\":";
        AppendPairs(out, ChoicesOf(k));
      }
    }
    out += std::string(",\"live\":") + (k.when == When::kRestart ? "false" : "true") + "}";
  }
  close(true);
  out += "],\"layout\":[" + layout + "],\"lists\":{";
  first = true;
  {
    std::lock_guard items_lock(g_items_mutex);
    for (const auto& [setting, items] : g_items) {
      if (!first) out += ',';
      first = false;
      AppendJson(out, setting);
      out += ":[";
      for (size_t i = 0; i < items.size(); ++i) {
        out += i ? ",[" : "[";
        AppendJson(out, items[i].id);
        out += ',';
        AppendJson(out, items[i].name);
        out += ',';
        AppendJson(out, items[i].group);
        out += ']';
      }
      out += ']';
    }
  }
  out += "},\"pending\":[";
  first = true;
  for (const std::string& name : g_restart_pending) {
    if (!first) out += ',';
    first = false;
    AppendJson(out, name);
  }
  out += std::string("],\"game\":") + (game ? "true" : "false") + ",\"song\":" +
         (GetInt("playing_song") == 1 ? "true" : "false") + "}";
  return out;
}

}  // namespace

void SetItems(std::string_view setting, std::vector<Item> items) {
  std::lock_guard lock(g_items_mutex);
  g_items.insert_or_assign(std::string(setting), std::move(items));
}

std::vector<Item> Items(std::string_view setting) {
  std::lock_guard lock(g_items_mutex);
  const auto found = g_items.find(setting);
  return found == g_items.end() ? std::vector<Item>() : found->second;
}

std::vector<Choice> ChoicesOf(const Row& row) {
  static constexpr std::pair<const char*, const char*> kGems[] = {
      {"pink", "Pink"}, {"pastel", "Pastel"}, {"dark", "Dark"}, {"outline", "Outline"}, {"black", "Black"},
      {"stealth", "Stealth"}, {"gold", "Solid gold"}, {"platinum", "Platinum"}, {"diabolic", "Diabolic"},
      {"toxic", "Toxic waste"}, {"glory", "Old glory"}, {"eggs", "Eggs and bacon"}};
  static constexpr std::pair<const char*, const char*> kKeys[] = {
      {"D", "Green fret"}, {"F", "Red fret"}, {"J", "Yellow fret"}, {"K", "Blue fret"}, {"L", "Orange fret"},
      {"Up", "Strum up"}, {"Down", "Strum down"}, {"Left", "Knob left"}, {"Right", "Knob right"},
      {"PageDown", "Tilt, CTRL, D-pad up"}, {"Space", "D-pad left or right"}, {"B", "D-pad down"},
      {"Slash", "Whammy bar"}, {"Return", "Enter"}, {"Escape", "Knob pressed in"}, {"Backspace", "Backspace"},
      {"X", "X"}};
  const std::string_view values = row.values;
  std::vector<Choice> out;
  if (values == "@colors") {
    out.push_back({"", "Default"});
    for (const gem_colors::Listed& c : gem_colors::List()) {
      std::string text = c.name;
      for (const auto& [id, name] : kGems) {
        if (text.empty() && c.choice == "<" + std::string(id) + ">") text = name;
      }
      out.push_back({c.choice, text.empty() ? c.choice : text});
    }
    return out;
  }
  if (values == "@pictures") {
    out = {{"", "Default"}, {"<dark>", "Black"}};
    if (!native_x_renderer::Renders()) return out;
    out.push_back({"<random>", "Random"});
    for (const std::string& name : Pictures()) out.push_back({name, name.substr(0, name.rfind('.'))});
    return out;
  }
  if (values == "@keys") {
    for (const auto& [id, name] : kKeys) out.push_back({id, name});
    return out;
  }
  if (values.empty()) return {{"false", "Off"}, {"true", "On"}};
  if (values == "@list") return out;
  std::vector<std::string> all;
  int low = 0, high = 0, step = 0;
  if (Range(values, low, high, step)) {
    for (int v = low; v <= high; v += step) all.push_back(std::to_string(v));
  } else {
    all = Split(values);
  }
  const std::vector<std::string> words = *row.words ? Split(row.words) : std::vector<std::string>();
  for (const std::string& value : all) {
    std::string text = value == "on" ? "On" : value == "off" ? "Off" : value + row.unit;
    if (!value.empty() && value.find_first_not_of("-0123456789") != std::string::npos && value != "on" &&
        value != "off") {
      text = value;
      text[0] = char(std::toupper(static_cast<unsigned char>(text[0])));
    }
    for (const std::string& word : words) {
      if (word.starts_with(value + "=")) text = word.substr(value.size() + 1);
    }
    out.push_back({value, std::move(text)});
  }
  return out;
}

std::string Default(const Row& row) {
  if (row.standard) return row.standard;
  if (IsGame(row.name)) return "0";
  const rex::Result<rex::SettingBase*> found = rex::GetSettingsRegistry().Find(row.name);
  return found ? (*found)->GetDefaultText() : std::string();
}

bool Has(const Row& row) { return Known(row); }

std::string Read(const Row& row) {
  std::lock_guard lock(g_mutex);
  const std::string_view name = row.name;
  if (const int i = GameIndex(name); i >= 0) {
    const uint32_t at = GameValueAt(uint32_t(i));
    const int32_t value = at ? int32_t(guest_qb::L32(guest_qb::GuestBase(), at)) : 0;
    return *row.values ? std::to_string(value) : value == 1 ? "true" : "false";
  }
  if (const Band band = BandGlobal(name); !band.global.empty()) {
    if (std::string value = ReadBand(row, band); !value.empty()) return value;
  }
  if (const auto pending = g_pending.find(name); pending != g_pending.end()) return pending->second;
  const rex::Result<rex::SettingBase*> found = rex::GetSettingsRegistry().Find(name);
  return found ? (*found)->GetText() : std::string();
}

bool Shown(const Row& row) {
  if (!*row.needs) return true;
  std::string_view needs = row.needs;
  while (!needs.empty()) {
    const size_t end = std::min(needs.find('&'), needs.size());
    const std::string_view one = needs.substr(0, end);
    needs.remove_prefix(std::min(end + 1, needs.size()));
    const size_t equals = one.find('=');
    const Row* const other = settings_table::Find(std::string(one.substr(0, equals)).c_str());
    if (!other || !Known(*other)) return false;
    const std::vector<std::string> values = Split(one.substr(equals + 1));
    if (std::find(values.begin(), values.end(), Read(*other)) == values.end()) return false;
  }
  return true;
}

int Write(const Row& row, const std::string& value) {
  std::lock_guard lock(g_mutex);
  if (!Known(row)) return 404;
  if (!Valid(row, value)) return 400;
  const std::string name = row.name;
  if (const int i = GameIndex(name); i >= 0) {
    // The notes are made as a song starts.
    if (name.starts_with("game.cheat_") && GetInt("playing_song") == 1) return 409;
    const int32_t number = *row.values ? std::atoi(value.c_str()) : value == "true" ? 1 : 0;
    if (!WriteGame(uint32_t(i), number)) return 409;
    REXLOG_INFO("[settings] {} = {}", name, value);
    return 200;
  }
  if (name.starts_with(song_buttons::kPrefix)) {
    for (const auto& [changed, button] : song_buttons::Place(name, value)) {
      static_cast<void>(rex::GetSettingsRegistry().SetText(changed, button));
      ingame_menu::SaveOptions({{FileKey(changed), "\"" + button + "\""}});
      REXLOG_INFO("[settings] {} = {}", changed, button);
    }
    song_buttons::Apply(rex::GetSettingsRegistry(), rex::SettingLayer::kRuntime);
    player_choices::LauncherChanged();
    return 200;
  }
  const rex::Result<rex::SettingBase*> found = rex::GetSettingsRegistry().Find(name);
  if (!found) return 404;
  const bool text = (*found)->GetType() == rex::SettingType::kString;
  bool now = false;
  if (row.when != When::kRestart) {
    const rex::Result<void> set = rex::GetSettingsRegistry().SetText(name, value);
    now = set && (*found)->GetText() == value;
  }
  if (now || value == (*found)->GetText()) {
    g_pending.erase(name);
    g_restart_pending.erase(name);
  } else {
    g_pending[name] = value;
    g_restart_pending.insert(name);
  }
  if (const Band band = BandGlobal(name); !band.global.empty()) WriteBand(band, value);
  ingame_menu::SaveOptions({{FileKey(name), text ? "\"" + value + "\"" : value}});
  if (now && (name == "ghwor.gem_colors" || name == "ghwor.lane_style")) player_choices::LauncherChanged();
  else if (now) ingame_menu::Apply(std::string_view(name).substr(6));
  REXLOG_INFO("[settings] {} = {}{}", name, value, now ? "" : " from the next start");
  return 200;
}

std::pair<int, std::string> Handle(std::string_view method, std::string_view path, const std::string& body) {
  if (method == "GET" && path == "/settings") return {200, SettingsJson()};
  constexpr std::string_view kSet = "/setting/";
  if (method != "POST" || path.substr(0, kSet.size()) != kSet) return {404, "{\"error\":\"page\"}"};
  const Row* const row = settings_table::Find(std::string(path.substr(kSet.size())).c_str());
  const int status = row ? Write(*row, body) : 404;
  // The settings menu has the game save its values as it closes; here each one is on its own.
  if (status == 200 && IsGame(row->name)) SetInt("ghwor_set_save", 2);
  if (status == 200) return {200, "{\"ok\":true}"};
  return {status, status == 404   ? "{\"error\":\"setting\"}"
                  : status == 409 ? "{\"error\":\"song\"}"
                                  : "{\"error\":\"value\"}"};
}

}  // namespace ghwor::web_settings
