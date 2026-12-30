// ghwor - the highway's style (ghwor.lane_style; docs/technical/highway-style.md).
//
// Everything on the highway is a flat picture in up to three layers, and a layer's colour is the lane's
// (src/gem_colors.cpp). Each player has copies of these materials (src/player_gem_colors.cpp). Modern puts our own
// pictures in the copies, each in the place and the size of the game's one that it stands for: the game still moves the
// buttons, picks the lit and the pressed ones, scales the notes and gives them their colours. So a player can have the
// style and the one beside not, and it changes in a song's pause at once.
//
// - A material keeps a layer's picture as a pointer to the texture's object (sub_824C8168). Ours are copies of the
//   game's objects with a D3D header of our own: the engine reads a sprite's size from the object, the GPU the header's.
// - The pictures are ps5/highway/modern.bin, made by make.py there, read when a player first has the style.
// - A label shows on a button at rest only, for a player on a controller with Guitar Hero III's layout: the game's lit
//   and pressed buttons are other materials, and those get the plain centre.

#include "highway_style.h"
#include "song_buttons.h"

#include "guest_qb.h"

#include <rex/kernel/heap.h>
#include <rex/kernel/thread_state.h>
#include <rex/logging/log_category.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <utility>

// stb_image's inflate (its implementation is in the launcher's importer).
extern "C" int stbi_zlib_decode_noheader_buffer(char* out, int out_size, const char* in, int in_size);

namespace ghwor::highway_style {
namespace {

using namespace guest_qb;

// What a picture of the game's is, by its file in tex\models\highway.
enum class Kind {
  kNone, kFrame, kCupRing, kCupGlow, kFront, kCapBase, kCapRing, kCapGlow, kGemBase, kGemBody, kGemCap, kGemTap, kStarBase,
  kStarBody, kStarCap, kStarTap, kOpenBase, kOpenBody, kOpenHammer, kTail, kTailDead, kTailWide, kEffect, kNeck,
};
struct Rule {
  std::string_view file;
  Kind kind;
  int shape = 0;  // the strike line's three shapes: the lanes 1 and 5, 2 and 4, 3
};
constexpr Rule kRules[] = {
    {"NB_Cup1_Base_01", Kind::kFrame, 0},       {"NB_Cup2_Base_01", Kind::kFrame, 1},
    {"NB_Cup3_Base_01", Kind::kFrame, 2},       {"NB_Cup1_Base_02", Kind::kFrame, 0},
    {"NB_Cup2_Base_02", Kind::kFrame, 1},       {"NB_Cup3_Base_02", Kind::kFrame, 2},
    {"nb_Cup1_Hook_01", Kind::kNone},           {"nb_Cup2_Hook_01", Kind::kNone},
    {"nb_Cup3_Hook_01", Kind::kNone},           {"NB_Cup1_Ring_01", Kind::kCupRing, 0},
    {"NB_Cup2_Ring_01", Kind::kCupRing, 1},     {"NB_Cup3_Ring_01", Kind::kCupRing, 2},
    {"NB_Cup1_Base_GLOW_02", Kind::kCupGlow, 0}, {"NB_Cup2_Base_GLOW_02", Kind::kCupGlow, 1},
    {"NB_Cup3_Base_GLOW_02", Kind::kCupGlow, 2}, {"NB_Cup1_Ring_02", Kind::kFront, 0},
    {"NB_Cup2_Ring_02", Kind::kFront, 1},       {"NB_Cup3_Ring_02", Kind::kFront, 2},
    {"nb_cap1_base_01", Kind::kCapBase, 0},     {"nb_cap2_base_01", Kind::kCapBase, 1},
    {"nb_cap3_base_01", Kind::kCapBase, 2},     {"nb_cap1_collar_01", Kind::kCapRing, 0},
    {"nb_cap2_collar_01", Kind::kCapRing, 1},   {"nb_cap3_collar_01", Kind::kCapRing, 2},
    {"nb_cap1_glow_cm0_01", Kind::kCapGlow, 0}, {"nb_cap2_glow_cm0_01", Kind::kCapGlow, 1},
    {"nb_cap3_glow_cm0_01", Kind::kCapGlow, 2},
    {"button_grey_Base01", Kind::kGemBase},     {"button_grey_Collar01", Kind::kGemBody},
    {"Button_grey_Cap01", Kind::kGemCap},       {"button_grey_Collar_Ctrhu01", Kind::kGemTap},
    {"Button_grey_highlight_Anim02", Kind::kNone}, {"Button_Grey_Hammer_Halo01", Kind::kNone},
    {"star_grey_base01", Kind::kStarBase},      {"star_grey_collar01", Kind::kStarBody},
    {"star_grey_cap01", Kind::kStarCap},        {"star_grey_collar_Cthru01", Kind::kStarTap},
    {"Star_Grey_Highlight01", Kind::kNone},     {"star_grey_hammer_halo01", Kind::kNone},
    {"Button_open_note_Base01", Kind::kOpenBase}, {"Button_open_note_Collar01", Kind::kOpenBody},
    {"Button_Open_Note_highlight01", Kind::kNone}, {"Button_Open_Note_Hammer01", Kind::kOpenHammer},
    {"WhammyBAR_Grey", Kind::kTail},            {"WhammyBAR_Grey_Cthru", Kind::kTail},
    {"WhammyBAR_DeadTOP", Kind::kTailDead},     {"WhammyBAR_Grey_wide", Kind::kTailWide},
    {"apm_Smoke01", Kind::kEffect},
    {"NowBar_Neck", Kind::kNeck},
};

// The materials without a colour of a choice's: the missed notes' and the buttons' necks.
constexpr const char* kUncolored[] = {
    "Mat_NB_Neck", "Mat_Gem_Dead", "Mat_Gem_Star_Dead", "Mat_Gem_Hammer_Dead", "Mat_Gem_Star_Hammer_Dead",
    "Mat_Gem_Tapping_Dead", "Mat_Gem_Star_Tapping_Dead", "Mat_Whammy_Dead", "Mat_Gem_Open_Dead",
    "Mat_Gem_Star_Open_Dead", "Mat_Gem_Hammer_Open_Dead", "Mat_Gem_Star_Hammer_Open_Dead",
};
constexpr const char* kHammerPasses[] = {"Mat_Gem_Hammer", "Mat_Gem_Star_Hammer", "Mat_Gem_Open_Hammer"};
constexpr const char* kTapPasses[] = {
    "Mat_Gem_Tapping_Base", "Mat_Gem_Tapping_Base_SP", "Mat_Gem_Tapping_Base_Deadnote", "Mat_Gem_Star_Tapping_Base",
    "Mat_Gem_Star_Tapping_Base_SP", "Mat_Gem_Star_Tapping_Base_Deadnote"};
constexpr std::string_view kColorNames[] = {"Green", "Red", "Yellow", "Blue", "Orange", "Purple"};

template <size_t N>
bool OneOf(const char* const (&names)[N], uint32_t key) {
  return std::any_of(std::begin(names), std::end(names), [key](const char* name) { return QbKey(name) == key; });
}

const Rule* RuleOf(uint32_t picture) {
  static const std::map<uint32_t, const Rule*> rules = [] {
    std::map<uint32_t, const Rule*> r;
    for (const Rule& rule : kRules) {
      r[QbKey("tex\\models\\highway\\" + std::string(rule.file) + ".dds")] = &rule;
    }
    return r;
  }();
  const auto found = rules.find(picture);
  return found == rules.end() ? nullptr : found->second;
}

// The strike line's materials that are a state of a button (Mat_NB_Green_Cap_LIT_POS1...) or its rim.
enum class State { kOther, kLit, kDown, kRim };
State StateOf(uint32_t definition) {
  static const std::map<uint32_t, State> states = [] {
    std::map<uint32_t, State> s;
    for (const std::string_view color : kColorNames) {
      for (const char* pos : {"1", "2", "3"}) {
        const std::string name = "Mat_NB_" + std::string(color);
        s[QbKey(name + "_Cap_LIT_POS" + pos)] = State::kLit;
        s[QbKey(name + "_Cup_DWN_POS" + pos)] = State::kDown;
        s[QbKey(name + "_rim_POS" + pos)] = State::kRim;
      }
    }
    return s;
  }();
  const auto found = states.find(definition);
  return found == states.end() ? State::kOther : found->second;
}

std::string PictureName(const Rule& rule, const Part& part, const Look& look) {
  const State state = StateOf(part.definition);
  const std::string shape = std::to_string(rule.shape);
  // A note leans toward the vanishing point: the lane's place, turned around on a lefty's highway.
  const int lane = std::clamp(part.lane, 0, 4);
  const std::string place = std::to_string(look.lefty ? 4 - lane : lane);
  const char* cap = part.tap ? "tap" : part.hammer ? "hopo" : "normal";
  switch (rule.kind) {
    case Kind::kNone: return "none";
    case Kind::kFrame: return "nb_frame" + shape;
    case Kind::kCupRing: return state == State::kDown ? "nb_ring" + shape : "none";
    case Kind::kCupGlow: return "nb_dim" + shape;
    case Kind::kFront: return "nb_front" + shape;
    case Kind::kCapBase:
      if (state == State::kLit || !look.labels || part.lane > 4) return "nb_centre" + shape;
      // The game mirrors the lanes 4 and 5, on a lefty's highway the others.
      return "nb_" + std::string(song_buttons::kButtons[look.buttons[size_t(lane)]]) + std::to_string(std::min(lane, 4 - lane)) +
             ((lane > 2) != look.lefty ? "m" : "");
    case Kind::kCapRing: return "nb_ring" + shape;
    case Kind::kCapGlow: return state == State::kLit ? "nb_lit" + shape : "none";
    case Kind::kGemBase: return "gem_base" + place;
    case Kind::kGemBody: return "gem_body" + place;
    case Kind::kGemCap: return "gem_cap_" + std::string(cap) + place;
    case Kind::kGemTap: return "gem_tap" + place;
    case Kind::kStarBase: return "star_base" + place;
    case Kind::kStarBody: return "star_body" + place;
    case Kind::kStarCap: return "star_cap_" + std::string(cap) + place;
    case Kind::kStarTap: return "star_tap" + place;
    case Kind::kOpenBase: return "open_base";
    case Kind::kOpenBody: return "open_body";
    case Kind::kOpenHammer: return "open_hopo";
    case Kind::kTail: return "tail";
    case Kind::kTailDead: return "tail_dead";
    case Kind::kTailWide: return "tail_wide";
    case Kind::kNeck: return "nb_neck";
    case Kind::kEffect: return part.effect ? std::string(kEffects[part.effect - 1]).substr(6) : "none";
  }
  return {};
}

// --- The pictures in guest memory

struct Picture {
  uint32_t width, height, levels;
  uint32_t address;  // the first level's; the others after it
};
std::map<std::string, Picture, std::less<>> g_pictures;
bool g_tried = false;

std::filesystem::path File() {
#ifdef __PROSPERO__
  return "/app0/highway/modern.bin";
#else
  return "highway/modern.bin";
#endif
}

// The first level's bytes: DXT5, linear, rows of 32 blocks or more, 4 KB aligned (make.py's pack).
uint32_t LevelSize(uint32_t width, uint32_t height) {
  const auto up = [](uint32_t a, uint32_t b) { return (a + b - 1) / b * b; };
  return up(up(width / 4, 32) * 16 * up(height / 4, 32), 4096);
}

void Load() {
  if (std::exchange(g_tried, true)) return;
  std::ifstream in(File(), std::ios::binary);
  const std::vector<char> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto word = [&d](size_t at) { uint32_t v; std::memcpy(&v, &d[at], 4); return v; };
  constexpr size_t kHead = 12, kEntry = 40;
  const uint32_t count = d.size() >= kHead && !std::memcmp(d.data(), "GHLANES1", 8) ? word(8) : 0;
  if (!count || count > 1000 || d.size() < kHead + count * kEntry) {
    REXLOG_WARN("[highway style] no pictures in {}: Classic", File().string());
    return;
  }
  size_t total = 0;
  for (uint32_t i = 0; i < count; ++i) total += word(kHead + i * kEntry + 36);
  // The game's thread: its address space, with the physical view (src/highway_images.cpp).
  rex::kernel::ThreadState* thread = rex::kernel::ThreadState::Get();
  rex::kernel::GuestAddressSpace* memory = thread ? thread->GetAddressSpace() : nullptr;
  const uint32_t block =
      memory && total < 64u << 20 ? memory->SystemHeapAlloc(uint32_t(total), 0x1000, rex::kernel::kSystemHeapPhysical) : 0;
  if (!block) {
    REXLOG_WARN("[highway style] no memory for the pictures ({} bytes): Classic", total);
    return;
  }
  char* to = memory->TranslatePhysical<char*>(memory->GetPhysicalAddress(block));
  size_t from = kHead + count * kEntry, at = 0;
  std::map<std::string, Picture, std::less<>> pictures;
  for (uint32_t i = 0; i < count; ++i) {
    const size_t e = kHead + i * kEntry;
    const std::string name(&d[e], strnlen(&d[e], 24));
    const uint32_t size = word(e + 24), levels = word(e + 28), packed = word(e + 32), bytes = word(e + 36);
    if (from + packed > d.size() || LevelSize(size & 0xFFFF, size >> 16) > bytes ||
        stbi_zlib_decode_noheader_buffer(to + at, int(bytes), &d[from], int(packed)) != int(bytes)) {
      REXLOG_WARN("[highway style] {} is damaged: Classic", File().string());
      return;
    }
    pictures[name] = {size & 0xFFFF, size >> 16, levels, block + uint32_t(at)};
    from += packed;
    at += bytes;
  }
  g_pictures = std::move(pictures);
  REXLOG_INFO("[highway style] {} pictures, {} KB at {:08X}", count, total / 1024, block);
}

constexpr uint32_t kObject = 0x80, kHeader = 0x34;  // copied of the object (its fields end before), a D3D texture's
constexpr uint32_t kD3DTexture = 28;                // the object's pointer to it
constexpr uint32_t kFetch = 28;                     // the header's fetch constant, six words

// Our texture in the place of the game's `texture`: its object, with the picture's header.
uint32_t TextureOf(uint8_t* base, uint32_t texture, const std::string& name) {
  static std::map<std::pair<uint32_t, std::string>, uint32_t> made;
  if (const auto found = made.find({texture, name}); found != made.end()) return found->second;
  const auto picture = g_pictures.find(name);
  const uint32_t header = L32(base, texture + kD3DTexture);
  if (picture == g_pictures.end() || !header) return 0;
  rex::kernel::ThreadState* thread = rex::kernel::ThreadState::Get();
  rex::kernel::GuestAddressSpace* memory = thread ? thread->GetAddressSpace() : nullptr;
  const uint32_t own = memory ? memory->SystemHeapAlloc(kObject + 0x40, 0x20) : 0;
  if (!own) return 0;
  const uint32_t own_header = own + kObject, fetch = own_header + kFetch;
  std::memcpy(base + own, base + texture, kObject);
  std::memcpy(base + own_header, base + header, kHeader);
  S32(base, own + kD3DTexture, own_header);
  const Picture& p = picture->second;
  // A sprite is as large as the object says. The wall of a raised button is as wide as its cap, twice the game's neck:
  // the object's width, found by the header's, doubled.
  if (name == "nb_neck") {
    const uint32_t size = L32(base, fetch + 8), width = (size & 0x1FFF) + 1, height = (size >> 13 & 0x1FFF) + 1;
    int found = 0;
    for (uint32_t at = 0; at + 4 <= kObject; at += 2) {
      const auto half = [base, own](uint32_t offset) { return uint32_t(base[own + offset] << 8 | base[own + offset + 1]); };
      if (half(at) != width || half(at + 2) != height) continue;
      base[own + at] = uint8_t(width * 2 >> 8), base[own + at + 1] = uint8_t(width * 2);
      ++found;
    }
    std::string words;
    for (uint32_t at = 0; !found && at < kObject; at += 4) words += std::format(" {:08X}", L32(base, own + at));
    REXLOG_INFO("[highway style] the neck's object: {} x {} at {} places{}", width, height, found, words);
  }
  const uint32_t pitch = std::max(p.width, 128u) / 32;
  constexpr uint32_t kDxt45 = 20, kEndian8In16 = 1 << 6, kRgba = 0xD10;
  S32(base, fetch, (L32(base, fetch) & 0x003FFFFF) | pitch << 22);  // linear
  S32(base, fetch + 4, (L32(base, fetch + 4) & 0xF00) | kDxt45 | kEndian8In16 | p.address);
  S32(base, fetch + 8, (p.height - 1) << 13 | (p.width - 1));
  S32(base, fetch + 12, (L32(base, fetch + 12) & ~0x1FFFu) | kRgba);
  S32(base, fetch + 16, (L32(base, fetch + 16) & ~0x3FCu) | p.levels << 6);
  S32(base, fetch + 20, (L32(base, fetch + 20) & 0x7FF) | (p.levels ? p.address + LevelSize(p.width, p.height) : 0));
  made[{texture, name}] = own;
  return own;
}

// --- The materials

struct Slot {
  uint32_t sampler, picture, texture;
};
std::map<uint32_t, std::vector<Slot>> g_slots;  // a material's pictures, as the game gave them
struct Kept {
  uint32_t address, words[4];
};
std::map<uint32_t, std::vector<Kept>> g_kept;  // a material's values that Modern changes

// Where a parameter's value is (sub_824C7EE8, sub_824C8168): a vector's in the pixel or the vertex shader's, a sampler's
// picture in the material itself.
uint32_t ValueAt(const uint8_t* base, uint32_t material, uint32_t name) {
  const uint32_t parameter = FindParameter(base, material, name);
  if (!parameter) return 0;
  const uint32_t kind = L32(base, parameter + 20), index = L32(base, parameter + 28);
  if (kind & 0x40) return material + 4 * (index + 18);
  if (kind & 0x80) return material + 4 * (index + 2);
  if (kind & 2) return L32(base, material + 132) + 16 * index;
  if (kind & 1) return L32(base, material + 124) + 16 * index;
  return 0;
}

void Change(uint8_t* base, uint32_t material, const char* name, std::initializer_list<float> value) {
  const uint32_t at = ValueAt(base, material, QbKey(name));
  if (!at) return;
  Kept kept{at, {L32(base, at), L32(base, at + 4), L32(base, at + 8), L32(base, at + 12)}};
  g_kept[material].push_back(kept);
  uint32_t to = at;
  for (const float v : value) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    S32(base, to, bits);
    to += 4;
  }
}

}  // namespace

bool NeedsCopy(uint32_t material_name) { return OneOf(kUncolored, material_name); }
bool IsHammerPass(uint32_t definition) { return OneOf(kHammerPasses, definition); }
bool IsTapPass(uint32_t definition) { return OneOf(kTapPasses, definition); }

uint32_t ColorOf(const uint8_t* base, uint32_t material) {
  return ValueAt(base, material, QbKey("m_psPass0MaterialColor"));
}

void Tint(uint8_t* base, uint32_t color, float r, float g, float b) {
  if (!color) return;
  uint32_t to = color;
  for (const float v : {r, g, b, 1.0f}) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    S32(base, to, bits);
    to += 4;
  }
}

uint32_t FindParameter(const uint8_t* base, uint32_t material, uint32_t name) {
  const uint32_t shader = L32(base, material + 116), technique = L32(base, material + 152);
  if (!shader || technique >= L32(base, shader + 24)) return 0;
  const uint32_t t = L32(base, shader + 28) + 88 * technique;
  const uint32_t passes = L32(base, t + 12), list = L32(base, t + 16);
  for (uint32_t i = 0; i < passes; ++i) {
    const uint32_t count = L32(base, list + 160 * i + 56), parameters = L32(base, list + 160 * i + 60);
    for (uint32_t n = 0; n < count; ++n) {
      if (L32(base, parameters + 52 * n + 12) == name) return parameters + 52 * n;
    }
  }
  return 0;
}

void Taken(uint32_t material, uint32_t sampler, uint32_t picture, uint32_t texture) {
  if (RuleOf(picture)) g_slots[material].push_back({sampler, picture, texture});
}

void Apply(uint8_t* base, const std::vector<Part>& parts, const Look& look) {
  if (look.modern) Load();
  const bool modern = look.modern && !g_pictures.empty();
  size_t put = 0, missing = 0;
  for (const Part& part : parts) {
    if (const auto kept = g_kept.find(part.material); kept != g_kept.end()) {
      for (auto k = kept->second.rbegin(); k != kept->second.rend(); ++k) {
        for (uint32_t i = 0; i < 4; ++i) S32(base, k->address + 4 * i, k->words[i]);
      }
      g_kept.erase(kept);
    }
    const auto slots = g_slots.find(part.material);
    if (slots == g_slots.end()) continue;
    for (const Slot& slot : slots->second) {
      const uint32_t at = ValueAt(base, part.material, slot.sampler);
      if (!at) continue;
      const Rule& rule = *RuleOf(slot.picture);
      const uint32_t own = modern ? TextureOf(base, slot.texture, PictureName(rule, part, look)) : 0;
      if (modern && !own) ++missing;
      S32(base, at, own ? own : slot.texture);
      put += own != 0;
      if (!own) continue;
      if (rule.kind == Kind::kFront || rule.kind == Kind::kNeck) Change(base, part.material, "m_psPass0MaterialColor", {1, 1, 1, 1});  // metal
      if (rule.kind == Kind::kStarBody) Change(base, part.material, "m_Pass1Animated", {0});
      if (rule.kind == Kind::kStarBase || rule.kind == Kind::kStarTap) {
        // One picture where the game's has sixteen, one after the other. A sprite's size is its first layer's picture's by
        // the number of cells, so that stays: the layers are not animated instead, as the game's cap is not.
        if (ValueAt(base, part.material, QbKey("m_Pass1Animated"))) {
          Change(base, part.material, rule.kind == Kind::kStarBase ? "m_Pass0Animated" : "m_Pass1Animated", {0});
        } else {  // a tap note's second material, on the first one's sprite
          Change(base, part.material, "m_UCells", {1});
          Change(base, part.material, "m_VCells", {1});
        }
      }
    }
  }
  REXLOG_INFO("[highway style] {}: {} pictures on {} materials{}{}{}", modern ? "Modern" : "Classic", put, parts.size(),
              look.labels ? ", with labels" : "", look.lefty ? ", lefty" : "",
              missing ? ", " + std::to_string(missing) + " not made" : std::string());
}

}  // namespace ghwor::highway_style
