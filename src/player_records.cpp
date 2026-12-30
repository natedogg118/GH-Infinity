// See player_records.h.
#include "player_records.h"

#include <array>
#include <chrono>
#include <mutex>
#include <unordered_set>
#include <vector>

#include <rex/logging/log_category.h>

#include "phone_page.h"
#include "song_texts.h"
#include "streamer.h"
#include "timing_report.h"

namespace ghwor::player_records {
namespace {

using namespace guest_qb;
using Clock = std::chrono::steady_clock;

// Set by the script before it reads one of kAsked.
constexpr const char* kValues[] = {"ghwor_rec_1", "ghwor_rec_2", "ghwor_rec_3", "ghwor_rec_4", "ghwor_rec_5"};
constexpr const char* kAsked[] = {"ghwor_rec_overall", "ghwor_rec_reward", "ghwor_rec_first", "ghwor_rec_next",
                                  "ghwor_rec_song",    "ghwor_rec_best",   "ghwor_rec_done"};

struct Reward {
  std::string name;
  int have = 0, all = 0, next_level = 0;
};
struct Best {
  int part = 0, difficulty = 0, score = 0, stars = 0, percent = 0;
};
struct Song {
  std::string title, artist;
  int times = 0, stars = 0;
  std::vector<Best> best;
};
struct Records {
  int points = 0, level = 0, next_points = 0;
  std::vector<Reward> rewards;
  std::vector<std::pair<int, std::string>> levels;  // the points of a level and what it gives, those to come
  std::vector<Song> songs;
  bool any = false;
};

std::mutex g_mutex;
Records g_shown;               // the last whole reading
Clock::time_point g_asked{};   // when one was asked for; none goes on: zero
bool g_started = false;        // the script answered it
Records g_new;                 // the game's thread
std::vector<uint32_t> g_songs;  // the game's thread, as the next two
size_t g_song = 0;
uint32_t g_now = 0;

int Value(const uint8_t* base, int i) {
  const uint32_t node = GlobalNode(base, QbKey(kValues[i]));
  return node ? int(L32(base, node + 12)) : 0;
}

uint32_t Field(const uint8_t* base, uint32_t s, const char* name) {
  const uint32_t c = Component(base, s, QbKey(name));
  return c ? L32(base, c + 8) : 0;
}

std::string Text(const uint8_t* base, uint32_t s, const char* name) {
  const uint32_t c = Component(base, s, QbKey(name));
  return c ? streamer::TextOf(base, c) : std::string();
}

// Every song of the game's lists once.
void FindSongs(const uint8_t* base) {
  g_songs.clear();
  g_song = 0;
  std::unordered_set<uint32_t> seen;
  for (const uint32_t source : ArrayStructs(base, GlobalArray(base, "gh_songlist"))) {
    const uint32_t props = Component(base, source, QbKey("props"));
    const uint32_t node = props ? GlobalNode(base, L32(base, props + 8)) : 0;
    if (!node || base[node + 2] != kTypeStruct) continue;
    for (uint32_t c = L32(base, L32(base, node + 12) + 4); c; c = L32(base, c + 12)) {
      if (base[c + 2] == kTypeStruct && L32(base, c + 4) && seen.insert(L32(base, c + 4)).second) {
        g_songs.push_back(L32(base, c + 4));
      }
    }
  }
}

// The levels to come and what each gives. The gallery's pictures are not in this version.
void FindLevels(const uint8_t* base) {
  static const uint32_t gallery = QbKey("art_gallery");
  for (const uint32_t level : ArrayStructs(base, GlobalArray(base, "award_point_progression"))) {
    const int points = int(Field(base, level, "award_points"));
    if (points <= g_new.points || g_new.levels.size() >= 8) continue;
    bool any = false;
    if (const uint32_t rewards = Field(base, level, "rewards")) {
      for (const uint32_t reward : ArrayStructs(base, rewards)) any |= Field(base, reward, "reward_type") != gallery;
    }
    std::string text = Text(base, level, "frontend_desc");
    if (any && !text.empty()) g_new.levels.emplace_back(points, std::move(text));
  }
}

// What the script asks with a "$name": the answer it reads.
uint32_t Answer(uint8_t* base, size_t asked) {
  static const uint32_t none = QbKey("none");
  switch (asked) {
    case 0: {
      g_new = {};
      g_new.any = true;
      g_new.points = Value(base, 0);
      g_new.level = Value(base, 1);
      g_new.next_points = Value(base, 2);
      FindLevels(base);
      std::lock_guard lock(g_mutex);
      g_started = true;
      return 0;
    }
    case 1: {
      const std::vector<uint32_t> all = ArrayStructs(base, GlobalArray(base, "g_unlock_tracker_data"));
      const size_t i = size_t(Value(base, 0));
      if (i >= all.size() || Field(base, all[i], "reward_type") == QbKey("art_gallery")) return 0;
      if (Value(base, 2) > 0) {
        g_new.rewards.push_back({Text(base, all[i], "unlockable_type_text"), Value(base, 1), Value(base, 2),
                                 Value(base, 3)});
      }
      return 0;
    }
    case 2:
      FindSongs(base);
      [[fallthrough]];
    case 3:
      g_now = g_song < g_songs.size() ? g_songs[g_song++] : none;
      return g_now;
    case 4: {
      Song song;
      if (const auto texts = TextsOfSong(base, g_now)) {
        song.title = texts->title;
        song.artist = texts->artist;
      }
      song.times = Value(base, 0);
      song.stars = Value(base, 1);
      g_new.songs.push_back(std::move(song));
      return 0;
    }
    case 5:
      if (!g_new.songs.empty()) {
        g_new.songs.back().best.push_back(
            {Value(base, 0), Value(base, 1), Value(base, 2), Value(base, 3), Value(base, 4)});
      }
      return 0;
    default: {
      REXLOG_INFO("[records] read: level {}, {} kinds of rewards, {} songs played of {}", g_new.level,
                  g_new.rewards.size(), g_new.songs.size(), g_songs.size());
      std::lock_guard lock(g_mutex);
      g_shown = std::move(g_new);
      g_asked = {};
      return 0;
    }
  }
}

void AppendText(std::string& out, const std::string& s) {
  out += '"';
  for (const char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += uint8_t(c) < 0x20 ? ' ' : c;
  }
  out += '"';
}

}  // namespace

uint32_t GlobalsBytes() { return 64 + 20 * uint32_t(std::size(kValues) + std::size(kAsked) + 1); }

void SetGlobals(uint8_t* base, Arena& arena) {
  bool ok = SetGlobal(base, arena, QbKey("ghwor_rec_ask"), kTypeInteger, 0);
  for (const char* name : kValues) ok = ok && SetGlobal(base, arena, QbKey(name), kTypeInteger, 0);
  for (const char* name : kAsked) ok = ok && SetGlobal(base, arena, QbKey(name), kTypeInteger, 0);
  if (!ok) REXLOG_WARN("[records] the scripts' globals not made: no rewards and records on the phone page");
}

bool OnResolve(uint8_t* base, uint32_t component) {
  const uint8_t type = base[component + 2];  // as song_search::OnResolve
  if (type != kTypeName && type != 26) return false;
  static const auto asked = [] {
    std::array<uint32_t, std::size(kAsked)> keys;
    for (size_t i = 0; i < keys.size(); ++i) keys[i] = QbKey(kAsked[i]);
    return keys;
  }();
  const uint32_t name = L32(base, component + 8);
  for (size_t i = 0; i < asked.size(); ++i) {
    if (name != asked[i]) continue;
    const uint32_t answer = Answer(base, i);
    base[component + 2] = i == 2 || i == 3 ? kTypeName : kTypeInteger;
    S32(base, component + 8, answer);
    return true;
  }
  return false;
}

std::string Json() {
  const char* state = "reading";
  std::lock_guard lock(g_mutex);
  uint8_t* base = GuestBase();
  const uint32_t ask = base ? GlobalNode(base, QbKey("ghwor_rec_ask")) : 0;
  const uint32_t playing = base ? GlobalNode(base, QbKey("playing_song")) : 0;
  const auto now = Clock::now();
  if (!ask) {
    state = "closed";
  } else if (playing && L32(base, playing + 12) == 1) {
    state = "song";  // the reading waits for the song's end
    g_asked = {};
  } else if (g_asked == Clock::time_point{} || now - g_asked > std::chrono::seconds(30)) {
    g_asked = now;
    g_started = false;
    S32(base, ask + 12, 1);
  } else if (!g_started && now - g_asked > std::chrono::seconds(4)) {
    state = "closed";  // no menu of the game's reads it yet
  }
  const Records& r = g_shown;
  std::string out = std::string("{\"state\":\"") + state + "\",\"any\":" + (r.any ? "true" : "false") +
                    ",\"points\":" + std::to_string(r.points) + ",\"level\":" + std::to_string(r.level) +
                    ",\"next\":" + std::to_string(r.next_points) + ",\"rewards\":[";
  for (size_t i = 0; i < r.rewards.size(); ++i) {
    const Reward& w = r.rewards[i];
    out += i ? ",{\"name\":" : "{\"name\":";
    AppendText(out, w.name);
    out += ",\"have\":" + std::to_string(w.have) + ",\"all\":" + std::to_string(w.all) +
           ",\"level\":" + std::to_string(w.next_level) + "}";
  }
  out += "],\"levels\":[";
  for (size_t i = 0; i < r.levels.size(); ++i) {
    out += (i ? ",[" : "[") + std::to_string(r.levels[i].first) + ",";
    AppendText(out, r.levels[i].second);
    out += "]";
  }
  out += "],\"songs\":[";
  for (size_t i = 0; i < r.songs.size(); ++i) {
    const Song& s = r.songs[i];
    out += i ? ",{\"t\":" : "{\"t\":";
    AppendText(out, s.title);
    out += ",\"a\":";
    AppendText(out, s.artist);
    out += ",\"n\":" + std::to_string(s.times) + ",\"s\":" + std::to_string(s.stars) + ",\"b\":[";
    for (size_t k = 0; k < s.best.size(); ++k) {
      const Best& b = s.best[k];
      out += (k ? ",[" : "[") + std::to_string(b.part) + "," + std::to_string(b.difficulty) + "," +
             std::to_string(b.score) + "," + std::to_string(b.stars) + "," + std::to_string(b.percent) + "]";
    }
    out += "]}";
  }
  const timing_report::Totals notes = timing_report::Notes();
  return out + "],\"notes\":{\"songs\":" + std::to_string(notes.songs) + ",\"hit\":" + std::to_string(notes.hit) +
         ",\"missed\":" + std::to_string(notes.missed) + "}}";
}

}  // namespace ghwor::player_records
