// See own_menus.h.
#include "own_menus.h"

#include <array>
#include <bitset>
#include <filesystem>
#include <vector>

#include <rex/logging/log_category.h>

#include "save_backups.h"
#include "settings.h"

namespace ghwor::own_menus {
namespace {

using namespace guest_qb;

constexpr int kShown = 5;  // backups in the list

// The menus' fixed texts.
constexpr std::pair<const char*, const char*> kTexts[] = {
    {"ghwor_t_settings", "SETTINGS"},
    {"ghwor_t_sound", "SOUND"},
    {"ghwor_t_controls", "CONTROLS"},
    {"ghwor_t_controls_help", "CALIBRATE LAG AND SET THE LEFTY MODES"},
    {"ghwor_t_saves", "SAVES"},
    {"ghwor_t_cheats", "CHEATS"},
    {"ghwor_t_cheats_help", "ENTER A CHEAT"},
    {"ghwor_t_none", ""},
    {"ghwor_t_ok", "OK"},
    {"ghwor_t_more_players", "More players are needed to start."},
    {"ghwor_t_rule_players", "There are not enough players for this game rule. Have more players join in."},
    {"ghwor_t_rule_setup",
     "This game rule does not work with your present setup. Change your instruments or the number of players."},
    {"ghwor_t_cancel", "CANCEL"},
    {"ghwor_t_backups", "BACKUPS"},
    {"ghwor_t_backups_help", "RESTORE EARLIER SAVES"},
    {"ghwor_t_backups_body", "The game keeps a backup of your saves at each start. Choose one to restore it."},
    {"ghwor_t_backups_none", "There are no backups yet."},
    {"ghwor_t_restore", "RESTORE"},
    {"ghwor_t_restore_stop", "CANCEL THE RESTORE"},
    {"ghwor_t_restore_done",
     "The backup comes back at the next start. Close the game from the PS5's menu and start it again. Your saves of now "
     "are kept as a backup too."},
    {"ghwor_t_restore_stopped", "Your saves stay as they are."},
    {"ghwor_t_restore_failed", "This did not work. Your saves are not changed."},
};
// The Hero Feed's tips of ours, in turn. The feed keeps a text's address: each has its own memory for good.
constexpr const char* kTips[] = {
    "Add songs from your phone. The song list shows the address and the PIN.",
    "The game keeps backups of your saves. Options, Saves, Backups restores one.",
    "The Rewards page on your phone shows your level, your stars and the song you play most.",
    "Options, Settings changes the note highway, the hit window and the graphics.",
    "Search for a song with the blue button in the Quickplay+ song list.",
    "The Timing page on your phone shows if you play early or late.",
    "Add a song to the playlist from your phone while you play.",
    "Rockers from the other Guitar Hero games are in the Rocker Creator.",
};
// Set by the scripts.
constexpr const char* kNumbers[] = {"ghwor_backup_pick"};
// Answered here: texts with room for so many characters, and numbers.
constexpr std::pair<const char*, uint32_t> kAnswers[] = {
    {"ghwor_backup_1", 64}, {"ghwor_backup_2", 64}, {"ghwor_backup_3", 64},
    {"ghwor_backup_4", 64}, {"ghwor_backup_5", 64}, {"ghwor_backup_ask_text", 300}};
constexpr const char* kAsked[] = {"ghwor_backup_count", "ghwor_backup_waiting", "ghwor_backup_put_back",
                                  "ghwor_backup_stop",  "ghwor_tip_turn",       "ghwor_tip"};

std::array<uint32_t, std::size(kAnswers)> g_room{};  // each text's memory
std::array<uint32_t, std::size(kTips)> g_tips{};
std::vector<save_backups::Backup> g_backups;

std::filesystem::path User() { return SettingValue<std::filesystem::path>("app.user_root", {}); }

uint32_t Value(const uint8_t* base, const char* global) {
  const uint32_t node = GlobalNode(base, QbKey(global));
  return node ? L32(base, node + 12) : 0;
}

std::string BackupText(size_t i) {
  if (i >= g_backups.size()) return {};
  const save_backups::Backup& b = g_backups[i];
  return When(b.name) + (b.current ? " (in use)" : b.before ? " (before a restore)" : "");
}

std::string TextFor(const uint8_t* base, size_t answer) {
  if (answer < 5) return BackupText(answer);
  const uint32_t pick = Value(base, "ghwor_backup_pick");
  return "The saves of " + BackupText(pick - 1) + " come back at the next start of the game.";
}

int NumberFor(const uint8_t* base, size_t asked) {
  switch (asked) {
    case 0:
      g_backups = save_backups::List(User());
      return int(std::min<size_t>(g_backups.size(), kShown));
    case 1: return save_backups::Asked(User()).empty() ? 0 : 1;
    case 2: {
      const uint32_t pick = Value(base, "ghwor_backup_pick");
      if (pick < 1 || pick > g_backups.size()) return 0;
      const std::string& name = g_backups[pick - 1].name;
      const auto [status, json] = save_backups::Handle(User(), "POST", "/saves/restore/" + name);
      REXLOG_INFO("[own menus] the backup {} is asked for in the game: {}", name, status);
      return status == 200 ? 1 : 0;
    }
    case 4: {
      static bool ours = false;
      ours = !ours;
      return ours ? 1 : 0;
    }
    default: return save_backups::Handle(User(), "POST", "/saves/cancel").first == 200 ? 1 : 0;
  }
}

}  // namespace

uint32_t GlobalsBytes() {
  uint32_t bytes = 64 + 20 * uint32_t(std::size(kTexts) + std::size(kNumbers) + std::size(kAnswers) + std::size(kAsked) + 1);
  for (const auto& [name, text] : kTexts) bytes += uint32_t(std::string_view(text).size() + 3) * 2;
  for (const auto& [name, room] : kAnswers) bytes += (room + 2) * 2;
  for (const char* tip : kTips) bytes += uint32_t(std::string_view(tip).size() + 3) * 2;
  return bytes;
}

void SetGlobals(uint8_t* base, Arena& arena) {
  bool ok = true;
  for (const auto& [name, text] : kTexts) {
    ok = ok && SetGlobal(base, arena, QbKey(name), kTypeWideString, GuestWideString(base, arena, text));
  }
  for (const char* name : kNumbers) ok = ok && SetGlobal(base, arena, QbKey(name), kTypeInteger, 0);
  for (const char* name : kAsked) ok = ok && SetGlobal(base, arena, QbKey(name), kTypeInteger, 0);
  for (size_t i = 0; i < std::size(kAnswers); ++i) {
    g_room[i] = arena.Alloc((kAnswers[i].second + 1) * 2);
    ok = ok && g_room[i] && SetGlobal(base, arena, QbKey(kAnswers[i].first), kTypeWideString, g_room[i]);
  }
  for (size_t i = 0; i < std::size(kTips); ++i) g_tips[i] = GuestWideString(base, arena, kTips[i]);
  ok = ok && !arena.failed();
  if (!ok) REXLOG_WARN("[own menus] the scripts' globals not made: menus without their texts");
}

bool OnResolve(uint8_t* base, uint32_t component) {
  const uint8_t type = base[component + 2];  // as song_search::OnResolve
  if (type != kTypeName && type != 26) return false;
  static const auto answers = [] {
    std::array<uint32_t, std::size(kAnswers)> keys;
    for (size_t i = 0; i < keys.size(); ++i) keys[i] = QbKey(kAnswers[i].first);
    return keys;
  }();
  static const auto asked = [] {
    std::array<uint32_t, std::size(kAsked)> keys;
    for (size_t i = 0; i < keys.size(); ++i) keys[i] = QbKey(kAsked[i]);
    return keys;
  }();
  // Every "$name" of every script comes here: nearly all leave at this one test.
  static const auto maybe = [] {
    std::bitset<1024> bits;
    for (const uint32_t key : answers) bits.set(key & 1023);
    for (const uint32_t key : asked) bits.set(key & 1023);
    return bits;
  }();
  const uint32_t name = L32(base, component + 8);
  if (!maybe[name & 1023]) return false;
  for (size_t i = 0; i < answers.size(); ++i) {
    if (name != answers[i] || !g_room[i]) continue;
    Arena room(base, g_room[i], (kAnswers[i].second + 1) * 2);
    std::string text = TextFor(base, i);
    if (text.size() > kAnswers[i].second) text.resize(kAnswers[i].second);
    GuestWideString(base, room, text);
    base[component + 2] = kTypeWideString;
    S32(base, component + 8, g_room[i]);
    return true;
  }
  for (size_t i = 0; i < asked.size(); ++i) {
    if (name != asked[i]) continue;
    if (i == 5) {
      static size_t next = 0;
      const uint32_t tip = g_tips[next++ % g_tips.size()];
      if (!tip) return false;
      base[component + 2] = kTypeWideString;
      S32(base, component + 8, tip);
      return true;
    }
    base[component + 2] = kTypeInteger;
    S32(base, component + 8, uint32_t(NumberFor(base, i)));
    return true;
  }
  return false;
}

}  // namespace ghwor::own_menus
