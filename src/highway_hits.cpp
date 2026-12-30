// ghwor - the Modern highway style's hits (docs/technical/highway-style.md): a glow on the button, two columns of smoke
// that rise and thin out in 300 ms, and sparks that fall back; while a note is held, new sparks each 160 ms.
//
// They are sprites that our script ghwor_hits_make (src/imported_scripts.cpp) makes in a player's strike line, hidden, with
// copies of one of the game's additive materials that carry our pictures (src/player_gem_colors.cpp). NoteFX tells the
// place of a hit and WhammyFXOn and WhammyFXOff the lanes held; each frame of the highway moves the ones that show. The
// ones at rest are left alone, so a highway without hits costs nothing.

#include "highway_hits.h"

#include "guest_call.h"
#include "guest_qb.h"
#include "mods.h"
#include "player_gem_colors.h"
#include "settings.h"

#include <rex/logging/log_category.h>
#include <rex/ppc/hook.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <utility>
#include <vector>

REX_IMPORT(__imp__sub_823CC0B0, FindHitElement, uint32_t(uint32_t, uint32_t));  // the manager, an id: the element
REX_IMPORT(__imp__sub_823D3CC0, SetHitPos, uint32_t(uint32_t, float, float, uint32_t));
REX_IMPORT(__imp__sub_823D41C8, SetHitScale, uint32_t(uint32_t, float, float, uint32_t, uint32_t));
REX_IMPORT(__imp__sub_823D4398, SetHitAlpha, uint32_t(uint32_t, float, uint32_t));

namespace ghwor::highway_hits {
namespace {

using namespace guest_qb;

constexpr uint32_t kElementManager = 0x829A8854;  // a pointer (sub_823CC310)
constexpr int kLanes = 5, kSparks = 6;
// A lane's sprites, in the script's order.
enum Sprite { kGlow, kSmoke, kSmokeToo, kSpark, kSprites = kSpark + kSparks };
constexpr double kGlowMs = 110, kSmokeMs = 300, kSparkMs = 200, kHoldMs = 160;
// GuitarEvent_HitNote_Spawned puts the flash 25 below the button's place, its picture's lower edge, and the middle of its
// top is 19 above that.
constexpr float kBelow = 44;

struct Lane {
  std::array<uint32_t, kSprites> ids{};
  float x = 0, y = 0;
  bool placed = false;       // a hit told its place
  double hit = -1e9;         // when, ms
  double sparks = -1e9;
  uint32_t seed = 1;
  bool held = false;
  bool star_power = false;
  bool showing = false;      // a sprite of it is not hidden
};
struct Highway {
  std::array<Lane, kLanes> lanes;
  uint32_t first = 0;  // the first sprite when last seen
  bool logged = false;
};
std::array<Highway, 4> g_highways;  // the game's main thread

double NowMs() {
  using namespace std::chrono;
  return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

float LoadF(const uint8_t* base, uint32_t a) {
  const uint32_t v = L32(base, a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}

// A vector's component's place, two floats; 0 when there is none.
uint32_t Vector2(const uint8_t* base, uint32_t s, const char* name) {
  const uint32_t c = Component(base, s, QbKey(name));
  const uint32_t v = c ? L32(base, c + 8) : 0;
  return v >= 0x10000 && !(v & 3) ? v + 4 : 0;
}

// The lane of a hit by its place: the button nearest to it, of those the highway was made with
// ($button_up_models[player - 1].<colour>.pos_2d, left_pos_2d for a lefty).
int LaneAt(const uint8_t* base, uint32_t player, float x) {
  static const std::array<uint32_t, kLanes> names = {QbKey("green"), QbKey("red"), QbKey("yellow"), QbKey("blue"),
                                                     QbKey("orange")};
  const std::vector<uint32_t> players = ArrayStructs(base, GlobalArray(base, "button_up_models"));
  if (player > players.size()) return -1;
  int nearest = -1;
  float distance = 0;
  for (int lane = 0; lane < kLanes; ++lane) {
    const uint32_t c = Component(base, players[player - 1], names[size_t(lane)]);
    const uint32_t at = c ? Vector2(base, L32(base, c + 8), player_gem_colors::Lefty(player) ? "left_pos_2d" : "pos_2d") : 0;
    if (!at) return -1;
    const float d = std::abs(LoadF(base, at) - x);
    if (nearest < 0 || d < distance) nearest = lane, distance = d;
  }
  return nearest;
}

// 0 to 1, from a seed and a number.
float Chance(uint32_t seed, uint32_t n) {
  uint32_t h = seed * 0x9E3779B1u ^ (n + 1) * 0x85EBCA77u;
  h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12;
  return float(h & 0xFFFF) / 65535.0f;
}

}  // namespace

bool Hit(const uint8_t* base, uint32_t params, bool star_power) {
  const uint32_t who = Component(base, params, QbKey("player"));
  const uint32_t player = who ? L32(base, who + 8) : 0;
  if (player < 1 || player > g_highways.size() || !player_gem_colors::Modern(player)) return false;
  const uint32_t at = Vector2(base, params, "pos");
  const int lane = at ? LaneAt(base, player, LoadF(base, at)) : -1;
  Highway& highway = g_highways[player - 1];
  if (lane < 0) {
    if (!std::exchange(highway.logged, true)) {
      REXLOG_WARN("[highway style] player {}: a hit without a lane: the game's flames", player);
    }
    return false;
  }
  Lane& l = highway.lanes[size_t(lane)];
  l.x = LoadF(base, at);
  l.y = LoadF(base, at + 4) - kBelow * float(mods::HighwayScale() * mods::HighwayWidth());
  l.placed = true;
  l.hit = l.sparks = NowMs();
  ++l.seed;
  l.star_power = star_power;
  if (!std::exchange(highway.logged, true)) {
    REXLOG_INFO("[highway style] player {}: hits drawn, the first in lane {} at {:.1f}, {:.1f}", player, lane + 1, l.x, l.y);
  }
  return true;
}

bool Hold(uint32_t player, uint32_t pattern, bool on) {
  if (player < 1 || player > g_highways.size()) return false;
  for (int lane = 0; lane < kLanes; ++lane) {
    if (pattern & (0x10000u >> (4 * lane))) g_highways[player - 1].lanes[size_t(lane)].held = on;
  }
  return player_gem_colors::Modern(player);
}

void Frame(PPCRegister& r1, uint32_t object) {
  uint8_t* base = GuestBase();
  if (!base || !object) return;
  const uint32_t player = L32(base, object + 4);
  if (player < 1 || player > g_highways.size()) return;
  Highway& highway = g_highways[player - 1];
  const double now = NowMs();
  const bool modern = player_gem_colors::Modern(player);
  const auto busy = [&](const Lane& l) {
    return l.showing || (modern && l.placed && (l.held || now - l.hit < kSmokeMs));
  };
  if (std::none_of(highway.lanes.begin(), highway.lanes.end(), busy)) return;
  const uint32_t manager = L32(base, kElementManager);
  GuestCall call(r1);
  if (!manager || !call) return;
  const float size = float(mods::HighwayScale() * mods::HighwayWidth());
  for (int lane = 0; lane < kLanes; ++lane) {
    Lane& l = highway.lanes[size_t(lane)];
    if (!busy(l)) continue;
    if (!l.ids[0]) {
      for (int i = 0; i < kSprites; ++i) l.ids[size_t(i)] = QbKey(std::format("ghwor_hitp{}_{}_{}", player, lane, i));
    }
    std::array<uint32_t, kSprites> elements;
    for (int i = 0; i < kSprites; ++i) elements[size_t(i)] = call(FindHitElement, manager, l.ids[size_t(i)]);
    if (std::find(elements.begin(), elements.end(), 0u) != elements.end()) {  // the highway is gone, or has none
      l.showing = l.held = l.placed = false;
      continue;
    }
    const auto show = [&](int i, float x, float y, float w, float h, float alpha) {
      const uint32_t e = elements[size_t(i)];
      if (alpha > 0) {
        call(SetHitPos, e, l.x + x * size, l.y + y * size, 0u);
        call(SetHitScale, e, w * size, h * size, 0u, 0u);
      }
      call(SetHitAlpha, e, std::max(alpha, 0.0f), 0u);
    };
    const double since = now - l.hit;
    if (l.held && now - l.sparks >= kHoldMs) l.sparks = now, ++l.seed;
    // White at first, the lane's colour after a tenth of a second.
    if (modern) player_gem_colors::TintHits(player, lane, l.star_power, float(std::clamp(0.8 - since / 130, 0.0, 0.8)));
    const float glow = modern && since < kGlowMs ? float(1 - since / kGlowMs) : 0.0f;
    show(kGlow, 0, -8, 1, 1, std::max(std::sqrt(glow), modern && l.held ? 0.45f : 0.0f));
    const float p = float(since / kSmokeMs);
    for (int i = 0; i < 2; ++i) {
      const float late = std::clamp(p - 0.08f * float(i), 0.0f, 1.0f), grow = std::min(1.0f, 0.35f + late * 4);
      const float alpha = modern && p < 1 ? std::pow(1 - p, 1.25f) * (i ? 0.7f : 1.0f) : 0.0f;
      const float side = (Chance(l.seed, uint32_t(40 + i)) < 0.5f ? -1.0f : 1.0f) * (0.95f + 0.25f * late);
      show(kSmoke + i, 0, -6 - 26 * late, side, grow * (0.85f + 0.35f * late), alpha);
    }
    const double flying = now - l.sparks;
    const float t = float(flying / 1000);
    bool sparks = false;
    for (int i = 0; i < kSparks; ++i) {
      const auto roll = [&](uint32_t n) { return Chance(l.seed, uint32_t(i) * 4 + n); };
      const float way = i % 2 ? 1.0f : -1.0f, life = 0.09f + 0.11f * roll(0);
      const bool on = modern && t < life && flying < kSparkMs;
      sparks |= on;
      show(kSpark + i, way * (26 + 22 * roll(1) + t * (30 + 120 * roll(2))),
           -8 - (60 + 170 * roll(3)) * t + 520 * t * t, 1, 1, on ? std::sqrt(1 - t / life) : 0.0f);
    }
    l.showing = modern && (l.held || p < 1 || sparks);
  }
}

}  // namespace ghwor::highway_hits

// [[midasm_hook]] 0x821E6CDC (hooks/note_effects.toml; WhammyFXOff, sub_821E6BC0, its loop done: the pattern at
// [r1 + 80], the player at [r1 + 84]).
void GHWoRWhammyFxOffHook(PPCRegister& r1) {
  if (const uint8_t* base = guest_qb::GuestBase()) {
    ghwor::highway_hits::Hold(guest_qb::L32(base, r1.u32 + 84), guest_qb::L32(base, r1.u32 + 80), false);
  }
}
