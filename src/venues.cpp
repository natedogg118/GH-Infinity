// ghwor - the game's own venues switched off in the launcher (venues.h; local_docs/179 step 2,
// docs/technical/venues-off.md).
//
// The game asks is_venue_unlocked (venuelist.qb's LevelZones entry, the save's unlock tag) wherever it lists or picks a
// venue in Quickplay+ and Party Play: the band lobby's venue list (band_lobby_build_select_venue_submenu), its default
// (band_lobby_pick_default_venue: the current venue if unlocked, else the first unlocked one), Party Play's pause menu
// (freeplay_pause_generate_entries_venue) and its start (ui_create_freeplay draws again when the current venue is
// not unlocked), and the random draw (quickplay_choose_random_venue: the game's start, Party Play's changes, an online
// host's song). Our is_venue_unlocked (src/imported_scripts.cpp) answers false for a venue in ghwor_venues_off, so a
// switched-off venue is gone from all of them. The Quest loads its venues itself; an online friend's venue is played
// (net_songlist_continue_msg only checks that it exists).
//
// The thirteen venues are LevelZoneArray's entries without debug_only (viewer, load_z_Screenshot and load_z_GH6Intro
// have it); their names are the same in every language.

#include "venues.h"

#include "fast_venues.h"
#include "guest_qb.h"
#include "imported_venues.h"
#include "settings.h"
#include "web_settings.h"

#include <rex/logging/log_category.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace guest_qb;

struct Venue {
  const char* key;  // LevelZones'
  const char* title;
};

constexpr Venue kVenues[] = {
    {"load_z_punkstage", "CBGB's"},
    {"load_z_riothouse", "Metallic Lab"},
    {"load_z_houseband", "Infernal Hall"},
    {"load_z_mansionstudio", "Paramourn Manor"},
    {"load_z_modular", "Rush - 2112"},
    {"load_z_epicstage", "Thorn Fortress"},
    {"load_z_festival", "Razorback Forest"},
    {"load_z_barbarian", "Serpent's Stronghold"},
    {"load_z_egypt", "The Stage of Kings"},
    {"load_z_finalbattle", "The Monument"},
    {"load_z_credits", "Beast Dethroned"},
    {"load_z_visualizer", "Wormhole"},
    {"load_z_cube", "Hypersphere"},
};

// While the game runs at 120 FPS, only the stages of fast_venues.h can be played on. Every other one is locked for the lobby's
// and Party Play's stage menus and for each random stage, its encore entry with it (is_venue_unlocked in
// src/imported_scripts.cpp, the imported ones' menu in src/imported_venues.cpp). The Quest keeps its stages.
bool Holds120(uint32_t level) {
  static const std::vector<uint32_t> keys = [] {
    std::vector<uint32_t> out;
    for (const std::string_view key : fast_venues::kKeys) {
      out.push_back(QbKey(key));
      out.push_back(QbKey(std::string(key) + "_encore"));
    }
    return out;
  }();
  return std::find(keys.begin(), keys.end(), level) != keys.end();
}

// LevelZones' stages, those that Register added too; the game's own debug_only ones are in no menu and no draw.
std::vector<uint32_t> Levels(const uint8_t* base) {
  std::vector<uint32_t> out;
  const uint32_t zones = GlobalStruct(base, "LevelZones");
  for (uint32_t c = zones ? L32(base, zones + 4) : 0; c; c = L32(base, c + 12)) {
    if (base[c + 2] != kTypeStruct || !L32(base, c + 4)) continue;
    bool debug = false;
    const uint32_t zone = L32(base, c + 8);
    for (uint32_t f = zone ? L32(base, zone + 4) : 0; f; f = L32(base, f + 12)) {
      debug = debug || L32(base, f + 4) == QbKey("debug_only") || (!L32(base, f + 4) && L32(base, f + 8) == QbKey("debug_only"));
    }
    if (!debug) out.push_back(L32(base, c + 4));
  }
  return out;
}

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

// The switched-off ids of the setting, in lower case.
std::vector<std::string> Off() {
  std::vector<std::string> out;
  const std::string list = ghwor::GetSettings().venues_off.Get();
  for (size_t a = 0; a <= list.size();) {
    size_t b = list.find('|', a);
    if (b == std::string::npos) b = list.size();
    if (b > a) out.push_back(Lower(Trim(list.substr(a, b - a))));
    a = b + 1;
  }
  return out;
}

}  // namespace

namespace wor_venues {

std::string NameOf(uint32_t level) {
  for (const Venue& v : kVenues) {
    if (QbKey(v.key) == level) return v.title;
  }
  return "";
}

uint32_t GlobalsBytes(const uint8_t* base) {
  return 20 + 8 + 16 * uint32_t(std::size(kVenues)) + 20 + 8 + 16 * uint32_t(Levels(base).size());
}

bool Only60(uint32_t level) { return ghwor::GetSettings().frame_rate.Get() >= 120 && !Holds120(level); }

bool SetGlobals(uint8_t* base, Arena& arena) {
  const std::vector<std::string> off = Off();
  std::vector<ghwor::web_settings::Item> all;
  for (const Venue& v : kVenues) all.push_back({v.key, v.title, ""});
  ghwor::web_settings::SetItems("ghwor.venues_off", std::move(all));
  std::vector<const Venue*> left_out;
  for (const Venue& v : kVenues) {
    if (std::find(off.begin(), off.end(), v.key) != off.end()) left_out.push_back(&v);
  }
  // Those left to play on: neither switched off nor locked at 120 FPS.
  const auto left = std::count_if(std::begin(kVenues), std::end(kVenues), [&](const Venue& v) {
    return !Only60(QbKey(v.key)) && std::find(left_out.begin(), left_out.end(), &v) == left_out.end();
  });
  if (left == 0 && imported_venues::Added() == 0) {
    REXLOG_WARN("[venues] every venue of the game switched off and no imported venue on: all of them kept");
    left_out.clear();
  }
  StructBuilder venues(base, arena);
  std::string names;
  for (const Venue* v : left_out) {
    venues.Add(QbKey(v->key), kTypeInteger, 1);
    names += (names.empty() ? "" : ", ") + std::string(v->title);
  }
  if (arena.failed() || !SetGlobal(base, arena, QbKey("ghwor_venues_off"), kTypeStruct, venues.address())) {
    REXLOG_WARN("[venues] ghwor_venues_off not made: every venue of the game kept");
    return false;
  }
  if (!left_out.empty()) {
    REXLOG_INFO("[venues] switched off in the launcher (out of the lobby, Party Play and the random venues): {}", names);
  }
  const bool high_fps = ghwor::GetSettings().frame_rate.Get() >= 120;
  StructBuilder only_60(base, arena);
  size_t stages = 0, locked = 0;
  if (high_fps) {
    for (const uint32_t level : Levels(base)) {
      ++stages;
      if (Holds120(level)) continue;
      only_60.Add(level, kTypeInteger, 1);
      ++locked;
    }
  }
  if (arena.failed() || !SetGlobal(base, arena, QbKey("ghwor_60fps_venues"), kTypeStruct, only_60.address())) {
    REXLOG_WARN("[venues] ghwor_60fps_venues not made");
    return false;
  }
  if (high_fps) {
    REXLOG_INFO("[venues] 120 FPS mode: {} of {} stages (encores counted) are not on the list of tested ones and only for the 60 FPS mode",
                locked, stages);
  } else {
    REXLOG_INFO("[venues] 60 FPS mode: every stage");
  }
  return true;
}

}  // namespace wor_venues
