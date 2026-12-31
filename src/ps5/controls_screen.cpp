// controls_screen - see controls_screen.h. The game's main thread decides when the screen may show, the UI thread draws it
// and reads the controllers, as guitar_screen.cpp. The positions are those of the pictures (ps5/phone/tv-*, 2000 x 1125).
// tv-lit has the selected tile, pill, button and the fret buttons: parts of it are drawn over tv-plain.
#include "controls_screen.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>
#include <rex/ui/style.h>

#include "../performance_panel.h"
#include "../settings_menu.h"
#include "../settings_table.h"
#include "../song_buttons.h"
#include "../web_settings.h"
#include "guitar/guitar_driver.h"
#include "guitar/guitar_screen.h"
#include "pad_state.h"

namespace ghwor::controls_screen {
namespace {

using rex::ui::DialogFont;
namespace table = settings_table;

std::atomic<rex::ui::IUISystem*> g_ui{nullptr};
rex::hid::IInputSystem* g_input = nullptr;  // set before g_ui
std::atomic<bool> g_asked{false}, g_shown{false}, g_close{false};

constexpr ImU32 kCream = IM_COL32(255, 245, 221, 255), kSoft = IM_COL32(207, 198, 180, 255), kCap = IM_COL32(180, 170, 150, 255),
                kFire = IM_COL32(255, 112, 36, 255), kSteel = IM_COL32(119, 113, 106, 255), kWhite = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kNoteColours[] = {IM_COL32(47, 190, 72, 255), IM_COL32(236, 42, 54, 255),  IM_COL32(240, 196, 22, 255),
                                  IM_COL32(44, 110, 240, 255), IM_COL32(255, 122, 20, 255), IM_COL32(172, 84, 240, 255),
                                  IM_COL32(44, 208, 240, 255)};
constexpr const char* kNotes[] = {"green", "red", "yellow", "blue", "orange", "open", "star"};
constexpr const char* kNoteNames[] = {"Green", "Red", "Yellow", "Blue", "Orange", "Open note", "Star Power"};
constexpr int kStar = 6, kNoteCount = 7;
constexpr ImU32 kWhammy = IM_COL32(232, 222, 204, 255);  // both sticks, always: the driver has no setting for it here

// ReadPads' bits in their order: the button, its name, and its place on the picture of the controller, in parts of it.
struct Button {
  const char *value, *name;
  float x, y, size;  // size 0: a label above the controller
};
constexpr Button kPad[] = {{"lt", "L2", .196f, -.17f, 0},          {"lb", "L1", .196f, -.06f, 0},
                           {"rb", "R1", .804f, -.06f, 0},          {"rt", "R2", .804f, -.17f, 0},
                           {"south", "Cross", .804f, .387f, .033f}, {"east", "Circle", .876f, .281f, .033f},
                           {"west", "Square", .734f, .281f, .033f}, {"north", "Triangle", .804f, .175f, .033f},
                           {"dpup", "Up", .196f, .204f, .028f},    {"dpdown", "Down", .196f, .357f, .028f},
                           {"dpleft", "Left", .146f, .28f, .028f}, {"dpright", "Right", .245f, .28f, .028f},
                           {"ls", "L3", .348f, .483f, .055f},      {"rs", "R3", .656f, .483f, .055f},
                           {"back", "Touch pad", .499f, .15f, .04f}, {"start", "Options", .725f, .126f, .016f}};
constexpr int kPadCount = int(std::size(kPad)), kTouch = 14;

struct Rect {
  float x, y, w, h;
  float cx() const { return x + w * 0.5f; }
  float cy() const { return y + h * 0.5f; }
};
constexpr Rect kTiles[] = {{42, 224, 240, 194}, {42, 437, 240, 194}, {42, 651, 240, 194}};
constexpr Rect kPills[] = {{333, 49, 298, 77}, {646, 49, 298, 77}, {958, 49, 298, 77}};
constexpr Rect kReset = {1664, 1022, 288, 80};
constexpr Rect kFretBoxes[] = {{375, 312, 178, 284}, {578, 312, 178, 284}, {781, 312, 178, 284}, {984, 312, 178, 284}, {1187, 312, 178, 284}};
constexpr Rect kOpenBox = {366, 690, 335, 132}, kStarBox = {703, 690, 335, 132}, kWhammyBox = {1048, 699, 317, 114};
constexpr Rect kPopup = {328, 152, 1344, 820};
constexpr ImVec2 kLava[] = {{207, 940}, {1690, 118}, {1735, 1000}, {310, 290}};

enum class Page { kNotes, kMap, kPadTest, kGuitarTest, kKeys, kWhammy };
struct Kind {
  const char* name;
  std::vector<std::pair<const char*, Page>> tabs;
};
const std::array<Kind, 3>& Kinds() {
  static const std::array<Kind, 3> kinds{
      {{"PS5 controller", {{"Notes", Page::kNotes}, {"DualSense", Page::kMap}, {"Test", Page::kPadTest}}},
       {"USB guitar", {{"Test", Page::kGuitarTest}}},
       {"Guitar as keyboard", {{"Buttons", Page::kKeys}, {"Whammy & Tilt", Page::kWhammy}}}}};
  return kinds;
}

struct Pictures {
  ImTextureData *plain, *lit, *pad, *popup, *guitar, *strum, *whammy, *dpad, *button;
};
// Read as the screen opens for the first time, and kept: ImGui's renderer has them until the game ends.
const Pictures& Art() {
  static const Pictures art = [] {
    const auto load = [](const char* name) { return performance_panel::LoadPicture(std::string("/app0/phone/tv-") + name); };
    return Pictures{load("plain.jpg"),  load("lit.jpg"),    load("pad.png"),  load("popup.png"), load("guitar.png"),
                    load("strum.png"), load("whammy.png"), load("dpad.png"), load("button.png")};
  }();
  return art;
}

float Ease(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

const table::Row* NoteRow(int note) { return table::Find((std::string(song_buttons::kPrefix) + kNotes[note]).c_str()); }
std::string NoteButton(int note) {
  const table::Row* row = NoteRow(note);
  return row ? web_settings::Read(*row) : "";
}
int BitOf(std::string_view value) {
  for (int i = 0; i < kPadCount; ++i) {
    if (value == kPad[i].value) return i;
  }
  return -1;
}
std::string ButtonName(std::string_view value) {
  if (value == "dpad") return "D-pad";
  const int bit = BitOf(value);
  return bit < 0 ? "None" : kPad[bit].name;
}

// The CRKD guitar as a keyboard: each action's setting has its keys, "D,F".
std::vector<const table::Row*> KeyRows() {
  std::vector<const table::Row*> rows;
  for (const table::Row& row : table::Table()) {
    if (row.kind == table::Kind::kRow && !std::strcmp(row.values, "@keys") && web_settings::Has(row)) rows.push_back(&row);
  }
  return rows;
}
std::vector<std::string> Keys(const std::string& text) {
  std::vector<std::string> out;
  std::string one;
  for (const char c : text + ",") {
    if (c == ',') {
      if (!one.empty()) out.push_back(std::move(one));
      one.clear();
    } else if (c != ' ') {
      one += c;
    }
  }
  return out;
}

class ControlsDialog final : public rex::ui::DialogBase {
 public:
  ControlsDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input) : ui_(ui), input_(input) { Reload(); }

  // Drawn with the game's own frames, as the guitar check.
  bool NeedsContinuousPaint() const override { return false; }
  bool WantsExclusiveInput() const override { return true; }
  void OnClose() override {
    ps5::QuietGuitars(false);
    g_shown = false;
  }

  bool Draw(ImGuiIO& io) override {
    if (g_close) return false;
    draw_ = ImGui::GetForegroundDrawList();
    scale_ = std::min(io.DisplaySize.x / 2000.0f, io.DisplaySize.y / 1125.0f);
    left_ = (io.DisplaySize.x - 2000.0f * scale_) * 0.5f, top_ = (io.DisplaySize.y - 1125.0f * scale_) * 0.5f;
    dt_ = std::clamp(io.DeltaTime, 0.0f, 0.05f);
    time_ += dt_, page_time_ += dt_, popup_time_ += dt_, toast_ -= dt_;
    ReadInput();
    if (!Act()) return false;

    const Pictures& art = Art();
    alpha_ = 1;
    draw_->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(6, 5, 5, 255));
    if (art.plain) draw_->AddImage(art.plain->GetTexRef(), At(0, 0), At(2000, 1125));
    Lava();
    Frame();
    // A new page comes in from the right, over a moment.
    const float in = Ease(page_time_ / 0.32f);
    alpha_ = in, shift_ = (1 - in) * 70;
    items_.clear();
    PageBody();
    if (HasReset()) items_.push_back({kReset, kItemReset, 0});
    Focus();
    alpha_ = 1, shift_ = 0;
    if (popup_) Popup();
    Effects();
    // The screen itself opens out of the dark.
    if (time_ < 0.45f) draw_->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(6, 3, 2, int(255 * (1 - Ease(time_ / 0.45f)))));
    return true;
  }

 private:
  static constexpr int kItemNote = 0, kItemKey = 1, kItemReset = 2;
  struct Item {
    Rect at;
    int what, index;
  };
  struct KeyControl {
    const char *name, *key;
  };

  // --- Drawing ---
  ImVec2 At(float x, float y) const { return {left_ + (x + shift_) * scale_, top_ + y * scale_}; }
  ImU32 C(ImU32 colour, float part = 1) const {
    const float a = float(colour >> IM_COL32_A_SHIFT) * std::clamp(part, 0.0f, 1.0f) * alpha_;
    return (colour & ~IM_COL32_A_MASK) | (ImU32(a) << IM_COL32_A_SHIFT);
  }
  float Width(DialogFont font, float size, const std::string& text) {
    return ui_.GetDialogFont(font)->CalcTextSizeA(size * scale_, 1e9f, 0, text.c_str()).x / scale_;
  }
  /** `anchor` 0 left, 0.5 centre, 1 right. `y` is the line's middle. */
  void Text(DialogFont font, float size, float x, float y, ImU32 colour, const std::string& text, float anchor = 0) {
    const ImVec2 at = At(x - Width(font, size, text) * anchor, y - size * 0.62f);
    draw_->AddText(ui_.GetDialogFont(font), size * scale_, {at.x + 2 * scale_, at.y + 2 * scale_}, C(IM_COL32(0, 0, 0, 190)), text.c_str());
    draw_->AddText(ui_.GetDialogFont(font), size * scale_, at, C(colour), text.c_str());
  }
  /** Centred, in as many lines as `wide` needs. */
  void Lines(DialogFont font, float size, float cx, float cy, ImU32 colour, const std::string& text, float wide) {
    std::vector<std::string> lines{""};
    for (size_t at = 0; at < text.size();) {
      const size_t end = std::min(text.find(' ', at), text.size());
      const std::string word = text.substr(at, end - at), longer = lines.back().empty() ? word : lines.back() + " " + word;
      if (lines.back().empty() || Width(font, size, longer) <= wide) lines.back() = longer;
      else lines.push_back(word);
      at = end + 1;
    }
    float y = cy - float(lines.size() - 1) * size * 0.56f;
    for (const std::string& line : lines) Text(font, size, cx, y, colour, line, 0.5f), y += size * 1.12f;
  }
  void Fill(const Rect& r, ImU32 colour, float round) { draw_->AddRectFilled(At(r.x, r.y), At(r.x + r.w, r.y + r.h), colour, round * scale_); }
  void Edge(const Rect& r, ImU32 colour, float round, float thick) {
    draw_->AddRect(At(r.x, r.y), At(r.x + r.w, r.y + r.h), colour, round * scale_, 0, thick * scale_);
  }
  void Image(ImTextureData* picture, const Rect& r, float part = 1) {
    if (picture) draw_->AddImage(picture->GetTexRef(), At(r.x, r.y), At(r.x + r.w, r.y + r.h), {0, 0}, {1, 1}, C(kWhite, part));
  }
  /** A part of tv-lit or tv-plain, by its place there. */
  void Cut(ImTextureData* picture, const Rect& from, const Rect& to, float part = 1, float round = 0) {
    if (!picture || part <= 0.01f) return;
    draw_->AddImageRounded(picture->GetTexRef(), At(to.x, to.y), At(to.x + to.w, to.y + to.h), {from.x / 2000, from.y / 1125},
                           {(from.x + from.w) / 2000, (from.y + from.h) / 1125}, C(kWhite, part), round * scale_);
  }
  /** Turned by `angle` around its middle. */
  void Turned(ImTextureData* picture, const Rect& r, float angle) {
    if (!picture) return;
    const float s = std::sin(angle), c = std::cos(angle);
    const auto corner = [&](float x, float y) { return At(r.cx() + x * c - y * s, r.cy() + x * s + y * c); };
    const float w = r.w / 2, h = r.h / 2;
    draw_->AddImageQuad(picture->GetTexRef(), corner(-w, -h), corner(w, -h), corner(w, h), corner(-w, h), {0, 0}, {1, 0}, {1, 1}, {0, 1}, C(kWhite));
  }
  void Glow(float x, float y, float radius, ImU32 colour, float part) {
    // Two rings of triangles whose colour fades out: smooth, and far fewer pixels than circles over each other.
    constexpr int kSides = 28;
    static const std::array<ImVec2, kSides> round = [] {
      std::array<ImVec2, kSides> out;
      for (int i = 0; i < kSides; ++i) out[size_t(i)] = {std::cos(6.2832f * float(i) / kSides), std::sin(6.2832f * float(i) / kSides)};
      return out;
    }();
    const ImU32 middle = C(colour, part * .62f), half = C(colour, part * .2f), none = colour & ~IM_COL32_A_MASK;
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel(), at = At(x, y);
    draw_->PrimReserve(kSides * 9, kSides * 2 + 1);
    const ImDrawIdx first = ImDrawIdx(draw_->_VtxCurrentIdx);
    draw_->PrimWriteVtx(at, uv, middle);
    for (const ImVec2& p : round) {
      draw_->PrimWriteVtx({at.x + p.x * radius * .45f * scale_, at.y + p.y * radius * .45f * scale_}, uv, half);
      draw_->PrimWriteVtx({at.x + p.x * radius * scale_, at.y + p.y * radius * scale_}, uv, none);
    }
    for (int i = 0; i < kSides; ++i) {
      const int a = 1 + i * 2, b = 1 + (i + 1) % kSides * 2;
      for (const int v : {0, a, b, a, a + 1, b + 1, a, b + 1, b}) draw_->PrimWriteIdx(ImDrawIdx(first + v));
    }
  }
  void GlowEdge(const Rect& r, ImU32 colour, float round, float part) {
    for (int i = 1; i <= 5; ++i) {
      const float o = float(i) * 3.2f;
      Edge({r.x - o, r.y - o, r.w + 2 * o, r.h + 2 * o}, C(colour, part * (0.42f - 0.07f * float(i))), round + o, 4);
    }
  }
  /** The sign on a controller's button. */
  void Sign(std::string_view value, float x, float y, float r, ImU32 colour) {
    const float thick = r * 0.3f * scale_;
    const ImU32 c = C(colour);
    const auto arrow = [&](float dx, float dy) {
      draw_->AddTriangleFilled(At(x + dx * r, y + dy * r), At(x - dx * r * .7f - dy * r, y - dy * r * .7f + dx * r),
                               At(x - dx * r * .7f + dy * r, y - dy * r * .7f - dx * r), c);
    };
    if (value == "south") {
      draw_->AddLine(At(x - r * .8f, y - r * .8f), At(x + r * .8f, y + r * .8f), c, thick);
      draw_->AddLine(At(x - r * .8f, y + r * .8f), At(x + r * .8f, y - r * .8f), c, thick);
    } else if (value == "east") {
      draw_->AddCircle(At(x, y), r * .95f * scale_, c, 32, thick);
    } else if (value == "west") {
      Edge({x - r * .85f, y - r * .85f, r * 1.7f, r * 1.7f}, c, 0, r * 0.3f);
    } else if (value == "north") {
      draw_->AddTriangle(At(x, y - r), At(x + r, y + r * .8f), At(x - r, y + r * .8f), c, thick);
    } else if (value == "dpad") {
      Fill({x - r, y - r * .36f, r * 2, r * .72f}, c, 2), Fill({x - r * .36f, y - r, r * .72f, r * 2}, c, 2);
    } else if (value == "dpup") {
      arrow(0, -1);
    } else if (value == "dpdown") {
      arrow(0, 1);
    } else if (value == "dpleft") {
      arrow(-1, 0);
    } else if (value == "dpright") {
      arrow(1, 0);
    }
  }
  static bool HasSign(std::string_view v) { return v == "dpad" || (v.size() > 2 && v != "back" && v != "start"); }
  /** The button's sign and name, in one line around `cx`. */
  void ButtonText(const std::string& value, float cx, float cy, float size, ImU32 colour) {
    const std::string name = ButtonName(value);
    const float room = HasSign(value) ? size * 1.15f : 0, wide = Width(DialogFont::kBold, size, name) + room;
    if (room > 0) Sign(value, cx - wide / 2 + size * .38f, cy, size * .36f, colour);
    Text(DialogFont::kBold, size, cx - wide / 2 + room, cy, colour, name);
  }
  void Tick(float x, float y, float r, ImU32 colour = kWhite) {
    draw_->AddLine(At(x - r, y), At(x - r * .3f, y + r * .7f), C(colour), r * .4f * scale_);
    draw_->AddLine(At(x - r * .3f, y + r * .7f), At(x + r, y - r * .8f), C(colour), r * .4f * scale_);
  }
  /** A stone box with a coloured, glowing edge. `lit` 0 to 1: it is pressed. */
  void StoneBox(const Rect& r, ImU32 colour, float lit = 0, bool glow = true) {
    if (glow) GlowEdge(r, colour, 12, 0.35f + lit * 0.6f);
    Cut(Art().plain, {60, 676, 204, 150}, r, 1, 12);
    Fill(r, C(colour, 0.2f + 0.7f * lit), 12);
    Edge(r, C(colour), 12, 3);
  }
  void NoteBox(const Rect& r, int note, const char* title, const std::string& button, const char* fixed = nullptr) {
    StoneBox(r, kNoteColours[note], flash_[size_t(note)]);
    Text(DialogFont::kBold, 28, r.cx(), r.y + r.h * .34f, kCream, title, 0.5f);
    if (fixed) Text(DialogFont::kSemiBold, 22, r.cx(), r.y + r.h * .7f, kSoft, fixed, 0.5f);
    else ButtonText(button, r.cx(), r.y + r.h * .7f, 23, kSoft);
  }
  void Bar(const char* name, float x, float y, float w, float percent) {
    Text(DialogFont::kBold, 22, x, y, kCap, name);
    const Rect tube{x, y + 26, w - 90, 26};
    Fill(tube, C(IM_COL32(4, 4, 4, 255)), 13);
    if (percent > 1) {
      const Rect fill{tube.x + 3, tube.y + 3, std::max(20.0f, (tube.w - 6) * percent / 100), 20};
      Fill(fill, C(IM_COL32(222, 66, 12, 255)), 10);
      Fill({fill.x + 4, fill.y + 3, fill.w - 8, 7}, C(IM_COL32(255, 176, 84, 255), .75f + .25f * std::sin(time_ * 9)), 4);
      Glow(fill.x + fill.w - 6, fill.cy(), 30, kFire, .9f);
    }
    Edge(tube, C(kSteel), 13, 3);
    Text(DialogFont::kBold, 26, x + w, y + 39, kCream, std::to_string(int(percent)) + " %", 1);
  }

  // --- Embers, sparks, rings and comets ---
  struct Spark {
    float x, y, vx, vy, life, whole, size;
    ImU32 colour;
    bool ember;
  };
  struct Ring {
    float x, y, age;
    ImU32 colour;
  };
  struct Comet {
    ImVec2 from, to;
    float age, bend;
    ImU32 colour;
  };
  float Random(float from, float to) {
    seed_ ^= seed_ << 13, seed_ ^= seed_ >> 17, seed_ ^= seed_ << 5;
    return from + (to - from) * float(seed_ & 0xFFFFFF) / float(0xFFFFFF);
  }
  void Ember(float x, float y, float spread) {
    if (sparks_.size() > 420) return;
    const float life = Random(1.6f, 4.2f);
    sparks_.push_back({x + Random(-spread, spread), y, Random(-18, 18), Random(-105, -35), life, life, Random(1.6f, 4.2f),
                       IM_COL32(255, int(Random(90, 190)), 34, 255), true});
  }
  void Burst(float x, float y, ImU32 colour, int count = 26) {
    rings_.push_back({x, y, 0, colour});
    for (int i = 0; i < count && sparks_.size() < 520; ++i) {
      const float angle = Random(0, 6.283f), speed = Random(90, 520), life = Random(.25f, .75f);
      sparks_.push_back({x, y, std::cos(angle) * speed, std::sin(angle) * speed - 90, life, life, Random(2, 4.6f), i % 3 ? colour : kCream, false});
    }
  }
  void Lava() {
    for (const ImVec2& at : kLava) {
      Glow(at.x, at.y, 110 + 14 * std::sin(time_ * 1.7f + at.x), kFire, .3f + .16f * std::sin(time_ * 2.3f + at.y));
    }
    if (Random(0, 1) < dt_ * 7) Ember(Random(0, 2000), 1130, 0);
    // The cracks in the panel's head are cold in tv-plain and glow in tv-lit: they breathe.
    const Rect cracks{1760, 166, 180, 56};
    Cut(Art().lit, cracks, cracks, .55f + .45f * std::sin(time_ * 1.9f));
    Glow(162, 118, 150, kFire, .18f + .12f * std::sin(time_ * 2.1f));  // behind the shield
    const Rect shield{40, 24, 246, 190};
    Cut(Art().plain, shield, shield);
  }
  void Effects() {
    for (Spark& s : sparks_) {
      s.life -= dt_;
      if (s.ember) s.vx += std::sin(time_ * 3 + s.y * .02f) * 40 * dt_;
      else s.vy += 720 * dt_, s.vx *= 1 - 1.6f * dt_;
      s.x += s.vx * dt_, s.y += s.vy * dt_;
      const float left = std::clamp(s.life / s.whole, 0.0f, 1.0f), part = s.ember ? std::min(1.0f, (1 - left) * 6) * left : left;
      if (s.ember) Glow(s.x, s.y, s.size * 4.5f, s.colour, part);
      if (s.ember) draw_->AddCircleFilled(At(s.x, s.y), s.size * scale_, C(s.colour, part), 8);
      else draw_->AddLine(At(s.x, s.y), At(s.x - s.vx * .035f, s.y - s.vy * .035f), C(s.colour, part), s.size * scale_);
    }
    std::erase_if(sparks_, [](const Spark& s) { return s.life <= 0; });
    for (Ring& r : rings_) {
      r.age += dt_;
      const float t = r.age / .5f;
      draw_->AddCircle(At(r.x, r.y), (18 + 120 * Ease(t)) * scale_, C(r.colour, 1 - t), 40, (9 * (1 - t) + 1) * scale_);
    }
    std::erase_if(rings_, [](const Ring& r) { return r.age >= .5f; });
    std::vector<Comet> landed;
    for (Comet& c : comets_) {
      c.age += dt_;
      for (int i = 0; i < 12; ++i) {
        const float t = std::clamp(c.age / .5f - float(i) * .022f, 0.0f, 1.0f), e = t * t * (3 - 2 * t);
        const float x = c.from.x + (c.to.x - c.from.x) * e, y = c.from.y + (c.to.y - c.from.y) * e + c.bend * std::sin(e * 3.1416f);
        draw_->AddCircleFilled(At(x, y), (15 - float(i)) * scale_, C(i ? c.colour : kCream, 1 - float(i) / 12), 16);
      }
      if (c.age >= .5f) landed.push_back(c);
    }
    std::erase_if(comets_, [](const Comet& c) { return c.age >= .5f; });
    for (const Comet& c : landed) Burst(c.to.x, c.to.y, c.colour, 14);
    for (float& f : flash_) f = std::max(0.0f, f - dt_ * 1.8f);
    if (toast_ > 0) {
      const float part = std::min(1.0f, toast_ * 3), wide = Width(DialogFont::kBold, 30, toast_text_) + 90;
      const Rect r{1000 - wide / 2, 1030, wide, 66};
      GlowEdge(r, kFire, 33, part), Fill(r, C(IM_COL32(28, 14, 9, 255), part), 33), Edge(r, C(kFire, part), 33, 3);
      Text(DialogFont::kBold, 30, 1000, 1063, C(kCream, part), toast_text_, .5f);
    }
  }
  void Say(std::string text) { toast_text_ = std::move(text), toast_ = 2.6f; }

  // --- What is shown ---
  Page Now() const { return Kinds()[size_t(kind_)].tabs[size_t(tab_)].second; }
  bool HasReset() const { return Now() != Page::kPadTest && Now() != Page::kGuitarTest; }

  void Frame() {
    const Pictures& art = Art();
    const float step = dt_ * 7;
    for (int i = 0; i < 3; ++i) {
      pill_[i] = std::clamp(pill_[i] + (i == kind_ ? step : -step), 0.0f, 1.0f);
      Cut(art.lit, kPills[0], kPills[i], pill_[i]);
      if (pill_[i] > 0) GlowEdge({kPills[i].x + 5, kPills[i].y + 5, 288, 67}, kFire, 34, pill_[i] * (.2f + .07f * std::sin(time_ * 2)));
      Text(DialogFont::kBold, 26, kPills[i].cx(), kPills[i].cy(), kCream, Kinds()[size_t(i)].name, .5f);
    }
    const auto& tabs = Kinds()[size_t(kind_)].tabs;
    for (int i = 0; i < 3; ++i) {
      const bool there = i < int(tabs.size());
      tile_[i] = std::clamp(tile_[i] + (there && i == tab_ ? step : -step), 0.0f, 1.0f);
      Cut(art.lit, kTiles[0], kTiles[i], tile_[i]);
      if (tile_[i] > 0) GlowEdge({kTiles[i].x + 4, kTiles[i].y + 4, 232, 186}, kFire, 8, tile_[i] * (.2f + .07f * std::sin(time_ * 2)));
      if (there) Text(DialogFont::kBold, 28, kTiles[i].cx(), kTiles[i].cy(), kCream, tabs[size_t(i)].first, .5f);
    }
    static constexpr const char* kTitles[] = {"Notes", "DualSense", "Test the controller", "Test the guitar", "Guitar buttons", "Whammy & Tilt"};
    static constexpr const char* kHeads[] = {"BUTTONS IN A SONG", "BUTTONS IN A SONG", "PRESS EVERY BUTTON", "PRESS EVERY CONTROL",
                                             "CRKD LES PAUL, DIAL 9", "CRKD LES PAUL, DIAL 9"};
    static constexpr const char* kHelp[] = {
        "Select a colour to change its button. A button plays one thing: two colours swap.",
        "Select a note to change its button. The lines show the note of each button.",
        "Press each button once. It lights up when the game receives it. Hold Circle to leave.",
        "Press each control once. Hold Start on the guitar, or press Circle, to leave.",
        "Select a control to change what it does. Changes work from the next start of the game.",
        "The CTRL button, the tilt and the D-pad's up are one key: they do the same thing."};
    const int page = int(Now());
    Text(DialogFont::kBold, 52, 1946, 86, kCream, kTitles[page], 1);
    Text(DialogFont::kBold, 28, 376, 195, kCap, kHeads[page]);
    Text(DialogFont::kBold, 27, 334, 980, kCream, kHelp[page]);
    Text(DialogFont::kSemiBold, 23, 334, 1050, kSoft,
         Now() == Page::kPadTest ? "" : HasReset() ? "L1  R1   Device        L2  R2   Page        Cross   Select        Circle   Close"
                                                     : "L1  R1   Device        Cross   Calibrate        Circle   Close");
    if (HasReset()) Text(DialogFont::kBold, 27, kReset.cx(), kReset.cy(), kCream, "Reset buttons", .5f);
    else if (Now() == Page::kGuitarTest) Text(DialogFont::kBold, 27, kReset.cx(), kReset.cy(), kCream, "Cross: calibrate", .5f);
    else {
      if (hold_ > 0) Fill({kReset.x + 14, kReset.y + 14, (kReset.w - 28) * std::min(hold_ / .9f, 1.0f), kReset.h - 28}, C(kFire, .8f), 6);
      Text(DialogFont::kBold, 27, kReset.cx(), kReset.cy(), kCream, "Hold Circle", .5f);
    }
  }

  void PageBody() {
    switch (Now()) {
      case Page::kNotes: Notes(); break;
      case Page::kMap: Map(); break;
      case Page::kPadTest: PadTest(); break;
      case Page::kGuitarTest: GuitarTest(); break;
      case Page::kKeys: KeyPage(); break;
      case Page::kWhammy: WhammyPage(); break;
    }
  }

  int NoteOf(int bit) const {
    if (bit == kTouch) return kStar;
    for (int i = 0; i < kNoteCount; ++i) {
      if (buttons_[size_t(i)] == kPad[bit].value) return i;
    }
    return bit >= 8 && bit <= 11 && buttons_[kStar] == "dpad" ? kStar : -1;
  }

  /** The controller with its lights. Null: the buttons that play something are lit. */
  void Controller(float x, float y, float w, const ps5::PadNow* live) {
    const float h = w * 589 / 900;
    Glow(x + w / 2, y + h * .45f, w * .55f, IM_COL32(255, 90, 30, 255), .22f);
    Image(Art().pad, {x, y, w, h});
    for (const int i : {12, 13}) {
      const int* const percent = !live ? nullptr : i == 12 ? &live->left : &live->right;
      StickLight(x + kPad[i].x * w, y + kPad[i].y * h, kPad[i].size * w, percent);
    }
    for (int i = 0; i < kPadCount; ++i) {
      const Button& b = kPad[i];
      const int note = NoteOf(i);
      const bool held = live && live->buttons >> i & 1, seen = live && live->seen >> i & 1;
      const ImU32 colour = note >= 0 ? kNoteColours[note] : live ? kFire : kSteel;
      const float cx = x + b.x * w, cy = y + b.y * h, breath = .85f + .15f * std::sin(time_ * 3 + float(i));
      if (live && held && !(held_before_ >> i & 1)) Burst(cx, cy, colour);
      if (b.size == 0) {
        const float cw = w * .15f, ch = h * .095f;
        const Rect r{cx - cw / 2, cy - ch / 2, cw, ch};
        const bool on = live ? seen || held : note >= 0;
        if (on) GlowEdge(r, colour, 9, held ? 1.4f : .5f * breath);
        Fill(r, C(on ? colour : IM_COL32(56, 52, 48, 255), on ? 1 : .8f), 9);
        if (held) Edge(r, C(kWhite), 9, 4);
        Text(DialogFont::kBold, ch * .68f, cx, cy, on ? kCream : kSoft, b.name, .5f);
        if (seen) Tick(cx + cw * .68f, cy, ch * .24f, kCream);
      } else if (live ? seen || held : note >= 0) {
        const float r = b.size * w * (held ? 1.25f : 1);
        Glow(cx, cy, r * 2.4f, colour, held ? 1.5f : .8f * breath);
        draw_->AddCircleFilled(At(cx, cy), r * scale_, C(colour, held ? .95f : .6f), 32);
        if (seen) Tick(cx, cy, std::max(5.0f, r * .5f));
        else if (HasSign(b.value)) Sign(b.value, cx, cy, r * .45f, kCream);
      }
    }
  }

  /** A stick seen from above that is pushed to and fro. */
  void Stick(float x, float y, float r) {
    const float push = std::sin(time_ * 5) * std::max(0.0f, std::sin(time_ * .9f)) * r * .42f;
    draw_->AddCircleFilled(At(x, y), r * scale_, C(IM_COL32(12, 11, 10, 255)), 32);
    draw_->AddCircle(At(x, y), r * scale_, C(kWhammy), 32, 3 * scale_);
    draw_->AddCircleFilled(At(x + push, y), r * .62f * scale_, C(IM_COL32(92, 86, 78, 255)), 32);
    draw_->AddCircle(At(x + push, y), r * .62f * scale_, C(kWhammy), 32, 2 * scale_);
  }
  /** The whammy bar's light around a stick: arrows to both sides, or how far it is pushed. */
  void StickLight(float x, float y, float r, const int* percent) {
    if (percent) {
      if (*percent < 4) return;
      const float part = std::min(1.0f, float(*percent) / 100);
      Glow(x, y, r * 1.9f, kFire, part);
      draw_->PathArcTo(At(x, y), r * 1.12f * scale_, -1.5708f, -1.5708f + 6.2832f * part, 48);
      draw_->PathStroke(C(IM_COL32(255, 190, 110, 255)), 0, 6 * scale_);
      return;
    }
    draw_->AddCircle(At(x, y), r * 1.08f * scale_, C(kWhammy, .6f + .3f * std::sin(time_ * 3)), 40, 3 * scale_);
    const float out = r * (1.28f + .1f * std::sin(time_ * 5));
    for (const float side : {-1.0f, 1.0f}) {
      draw_->AddTriangleFilled(At(x + side * (out + r * .26f), y), At(x + side * out, y - r * .2f), At(x + side * out, y + r * .2f), C(kWhammy));
    }
  }

  void Notes() {
    for (int i = 0; i < 5; ++i) {
      Rect r = kFretBoxes[i];
      // The five come up one after the other.
      const float in = Ease((page_time_ - float(i) * .05f) / .35f);
      r.y += (1 - in) * 90;
      if (flash_[size_t(i)] > 0) GlowEdge(r, kNoteColours[i], 20, flash_[size_t(i)] * 1.6f);
      Cut(Art().lit, kFretBoxes[i], r, in, 20);
      Shine(r, i);
      Text(DialogFont::kBold, 28, r.cx(), r.y - 34, kCream, kNoteNames[i], .5f);
      const std::string& value = buttons_[size_t(i)];
      if (HasSign(value)) {
        Sign(value, r.cx(), r.cy() - 26, 17, kCream);
        const std::string name = ButtonName(value);
        Text(DialogFont::kBold, name.size() > 6 ? 28 : 34, r.cx(), r.cy() + 22, kCream, name, .5f);
      } else {
        Text(DialogFont::kBold, 42, r.cx(), r.cy(), kCream, ButtonName(value), .5f);
      }
      items_.push_back({kFretBoxes[i], kItemNote, i});
    }
    const auto wide = [&](int note, const Rect& at, const char* caption) {
      const Rect r{at.x + 9, at.y + 9, at.w - 18, at.h - 18};
      Text(DialogFont::kBold, 26, r.x, r.y - 32, kCap, caption);
      StoneBox(r, kNoteColours[note], flash_[size_t(note)]);
      ButtonText(buttons_[size_t(note)], r.cx(), r.cy(), 36, kCream);
      items_.push_back({r, kItemNote, note});
    };
    wide(5, kOpenBox, "OPEN NOTE");
    wide(kStar, kStarBox, "STAR POWER");
    Text(DialogFont::kSemiBold, 22, kStarBox.x + 9, 846, kSoft, "Touch pad click works too");
    // The whammy bar is fixed: its box shows it and cannot be selected.
    Text(DialogFont::kBold, 26, kWhammyBox.x, kWhammyBox.y - 32, kCap, "WHAMMY BAR");
    StoneBox(kWhammyBox, kWhammy, 0, false);
    Stick(kWhammyBox.x + 58, kWhammyBox.cy(), 27);
    Text(DialogFont::kBold, 30, kWhammyBox.x + 108, kWhammyBox.cy(), kCream, "Move a stick");
    Text(DialogFont::kSemiBold, 22, kWhammyBox.x, 846, kSoft, "Left or right, during a long note");
    Controller(1448, 432, 474, nullptr);
  }
  /** A light that runs over a fret button's glass now and then. */
  void Shine(const Rect& r, int i) {
    const float t = std::fmod(time_ + float(i) * .16f, 4.5f) / .6f;
    if (t > 1) return;
    const float x = r.x + 24 + (r.w - 78) * t;
    draw_->PushClipRect(At(r.x + 20, r.y + 24), At(r.x + r.w - 20, r.y + r.h - 24), true);
    draw_->AddQuadFilled(At(x + 34, r.y + 20), At(x + 64, r.y + 20), At(x + 4, r.y + r.h - 20), At(x - 26, r.y + r.h - 20), C(kWhite, .2f * std::sin(t * 3.14f)));
    draw_->PopClipRect();
  }

  void Map() {
    constexpr float kX = 770, kY = 440, kW = 740, kH = kW * 589 / 900;
    struct Label {
      int note, bit;
      bool fixed;
    };
    std::vector<Label> sides[2];
    const auto add = [&](int note, int bit, bool fixed) {
      if (bit >= 0) sides[kPad[bit].x > .5f].push_back({note, bit, fixed});
    };
    for (int i = 0; i < kNoteCount; ++i) add(i, buttons_[size_t(i)] == "dpad" ? BitOf("dpleft") : BitOf(buttons_[size_t(i)]), false);
    add(kStar, kTouch, true);
    for (const int stick : {12, 13}) add(kNoteCount, stick, true);  // the whammy bar
    Controller(kX, kY, kW, nullptr);
    for (int right = 0; right < 2; ++right) {
      std::vector<Label>& side = sides[right];
      std::stable_sort(side.begin(), side.end(), [](const Label& a, const Label& b) { return kPad[a.bit].y < kPad[b.bit].y; });
      const float step = std::min(138.0f, 680.0f / float(std::max<size_t>(side.size(), 1))), high = std::min(98.0f, step - 12);
      for (size_t i = 0; i < side.size(); ++i) {
        const Label& l = side[i];
        const Rect r{right ? 1640.0f : 356.0f, 580 + (float(i) - float(side.size() - 1) / 2) * step - high / 2, 282, high};
        const Button& b = kPad[l.bit];
        const float out = b.size == 0 ? (right ? 57.0f : -57.0f) : 0;
        Beam({right ? r.x : r.x + r.w, r.cy()}, {kX + b.x * kW + out, kY + b.y * kH}, l.note == kNoteCount ? kWhammy : kNoteColours[l.note], float(i) * .37f + float(right) * .2f);
        if (l.note == kNoteCount) {
          StoneBox(r, kWhammy, 0, false);
          Text(DialogFont::kBold, 28, r.cx(), r.y + r.h * .34f, kCream, "Whammy bar", 0.5f);
          Text(DialogFont::kSemiBold, 22, r.cx(), r.y + r.h * .7f, kSoft, right ? "Move the right stick" : "Move the left stick", 0.5f);
          continue;
        }
        NoteBox(r, l.note, kNoteNames[l.note], buttons_[size_t(l.note)], l.fixed ? "Touch pad (always)" : nullptr);
        if (!l.fixed) items_.push_back({r, kItemNote, l.note});
      }
    }
  }
  /** A line with energy that runs from the label to the button. It grows as the page opens. */
  void Beam(ImVec2 from, ImVec2 to, ImU32 colour, float phase) {
    const float grown = Ease((page_time_ - .12f) / .45f);
    const auto on = [&](float t) { return At(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t); };
    draw_->AddLine(on(0), on(grown), C(colour, .18f), 11 * scale_);
    draw_->AddLine(on(0), on(grown), C(colour, .9f), 3.4f * scale_);
    if (grown < .99f) return;
    const float head = std::fmod(time_ * .4f + phase, 1.25f);
    for (int i = 0; i < 9; ++i) {
      const float t = head - float(i) * .016f;
      if (t > 0 && t < 1) draw_->AddCircleFilled(on(t), (7.5f - float(i) * .7f) * scale_, C(i < 3 ? kCream : colour, 1 - float(i) / 9), 12);
    }
    draw_->AddCircleFilled(on(1), 6.5f * scale_, C(kWhite), 16);
  }

  void PadTest() {
    if (!pad_.pads) {
      Text(DialogFont::kBold, 40, 1140, 580, kCream, "No controller is connected", .5f);
      return;
    }
    Bar("LEFT STICK (WHAMMY BAR)", 376, 270, 400, float(pad_.left));
    Bar("RIGHT STICK (WHAMMY BAR)", 1505, 270, 400, float(pad_.right));
    Controller(770, 440, 740, &pad_);
    constexpr uint32_t kAll = (1u << kPadCount) - 1;
    const int count = std::popcount(pad_.seen & kAll);
    Text(DialogFont::kBold, 64, 545, 640, count == kPadCount ? kNoteColours[0] : kCream, std::to_string(count) + " / " + std::to_string(kPadCount), .5f);
    Text(DialogFont::kSemiBold, 26, 545, 700, kSoft, count == kPadCount ? "Every button works" : "buttons received", .5f);
    if (count == kPadCount && !all_) {
      for (int i = 0; i < kPadCount; ++i) Burst(770 + kPad[i].x * 740, 440 + kPad[i].y * 484, kNoteColours[i % kNoteCount], 22);
      Say("Every button works");
    }
    all_ = count == kPadCount;
  }

  void GuitarTest() {
    const ps5::GuitarNow& g = guitar_;
    if (!g.name) {
      Turned(Art().guitar, {740, 330, 800, 270}, std::sin(time_ * 1.1f) * .03f);
      Text(DialogFont::kBold, 40, 1140, 690, kCream, "No guitar connected", .5f);
      Lines(DialogFont::kRegular, 27, 1140, 780, kSoft,
            "Connect the guitar or its receiver to a USB port of the PS5. CRKD Les Paul: set the switch to P3 and the dial to 1.", 1100);
      return;
    }
    constexpr uint16_t kFretBits[] = {0x1000, 0x2000, 0x8000, 0x4000, 0x100};
    const auto pressed = [&](uint16_t bit) { return (g.buttons & bit) && !(guitar_before_ & bit); };
    for (int i = 0; i < 5; ++i) {
      const Rect r{kFretBoxes[i].x, 300, 178, 284};
      const bool held = g.buttons & kFretBits[i];
      if (held) GlowEdge(r, kNoteColours[i], 20, 1.8f);
      Cut(Art().lit, kFretBoxes[i], r, 1, 20);
      if (held) Fill({r.x + 14, r.y + 24, r.w - 28, r.h - 48}, C(kNoteColours[i], .75f), 12);
      if (pressed(kFretBits[i])) Burst(r.cx(), r.cy(), kNoteColours[i]);
      if (g.seen & kFretBits[i]) Tick(r.cx(), r.cy(), 26);
      Text(DialogFont::kBold, 28, r.cx(), r.y - 32, kCream, kNoteNames[i], .5f);
    }
    const auto box = [&](const Rect& r, const char* name, uint16_t bit) {
      const bool held = g.buttons & bit, seen = g.seen & bit;
      StoneBox(r, held || seen ? kFire : kSteel, held ? 1.0f : 0, held);
      if (pressed(bit)) Burst(r.cx(), r.cy(), kFire);
      Text(DialogFont::kBold, 27, r.cx(), r.cy(), kCream, name, .5f);
      if (seen) Tick(r.x + r.w - 34, r.cy(), 12);
    };
    const float push = (g.buttons & 2 ? 9.0f : 0) - (g.buttons & 1 ? 9.0f : 0);
    box({1440, 262, 470, 74}, "Strum up", 1);
    Image(Art().strum, {1545, 350 + push, 260, 76});
    box({1440, 440, 470, 74}, "Strum down", 2);
    whammy_ += (float(g.whammy) - whammy_) * std::min(1.0f, dt_ * 18), tilt_ += (float(g.tilt) - tilt_) * std::min(1.0f, dt_ * 12);
    Bar("WHAMMY BAR", 376, 650, 480, whammy_);
    Bar("TILT", 885, 650, 480, tilt_);
    // The guitar on the screen leans and shakes with the real one.
    const float shake = whammy_ * .0004f * std::sin(time_ * 46);
    Turned(Art().guitar, {1425, 560, 500, 169}, -tilt_ * .0065f + shake);
    box({1440, 800, 228, 74}, "Start", 0x10);
    box({1682, 800, 228, 74}, "Star Power", 0x20);
    Text(DialogFont::kBold, 28, 376, 800, kCream, g.name);
    Text(DialogFont::kSemiBold, 26, 376, 845, g.setup ? kNoteColours[0] : kSoft, g.setup ? "The setup is saved on the PS5." : "No setup saved. Cross: calibrate.");
  }

  std::string Does(const char* key) const {
    std::string out;
    for (const auto& [row, keys] : keys_) {
      if (std::find(keys.begin(), keys.end(), key) != keys.end()) out += (out.empty() ? "" : " + ") + std::string(row->label);
    }
    return out.empty() ? "Nothing" : out;
  }
  static constexpr KeyControl kControls[] = {{"Green fret", "D"},    {"Red fret", "F"},      {"Yellow fret", "J"},   {"Blue fret", "K"},
                                             {"Orange fret", "L"},   {"Knob left", "Left"},  {"Knob pressed", "Escape"}, {"Knob right", "Right"},
                                             {"Strum up", "Up"},     {"Strum down", "Down"}, {"D-pad up", "PageDown"}, {"D-pad left", "Space"},
                                             {"D-pad right", "Space"}, {"D-pad down", "B"},  {"Whammy bar", "Slash"},  {"CTRL button", "PageDown"},
                                             {"Tilt", "PageDown"}};
  void KeyBox(const Rect& r, int control, float size = 21) {
    StoneBox(r, IM_COL32(188, 112, 62, 255), 0, false);
    Text(DialogFont::kBold, 25, r.cx(), r.y + 25, kCream, kControls[control].name, .5f);
    Lines(DialogFont::kSemiBold, size, r.cx(), r.y + 25 + (r.h - 20) / 2, kSoft, Does(kControls[control].key), r.w - 24);
    items_.push_back({r, kItemKey, control});
  }
  void KeyPage() {
    for (int i = 0; i < 5; ++i) {
      const Rect r{366 + float(i) * 170, 310, 154, 246};
      Cut(Art().lit, kFretBoxes[i], r, 1, 18);
      Shine(r, i);
      Text(DialogFont::kBold, 27, r.cx(), r.y - 32, kCream, kNoteNames[i], .5f);
      Lines(DialogFont::kBold, 23, r.cx(), r.cy(), kCream, Does(kControls[i].key), r.w - 46);
      items_.push_back({r, kItemKey, i});
    }
    Text(DialogFont::kBold, 26, 366, 632, kCap, "KNOB");
    for (int i = 0; i < 3; ++i) KeyBox({366 + float(i) * 281, 660, 268, 110}, 5 + i);
    Text(DialogFont::kBold, 26, 1250, 272, kCap, "STRUM BAR");
    KeyBox({1250, 300, 270, 110}, 8);
    Image(Art().strum, {1262, 436 + std::sin(time_ * 2) * 3, 246, 71});
    KeyBox({1250, 532, 270, 110}, 9);
    Text(DialogFont::kBold, 26, 1560, 272, kCap, "D-PAD");
    KeyBox({1630, 300, 220, 110}, 10);
    KeyBox({1552, 430, 126, 136}, 11, 20);
    Image(Art().dpad, {1684, 442, 112, 112});
    KeyBox({1802, 430, 126, 136}, 12, 20);
    KeyBox({1630, 586, 220, 110}, 13);
  }
  void WhammyPage() {
    const char* const captions[] = {"WHAMMY BAR", "CTRL BUTTON", "TILT"};
    for (int i = 0; i < 3; ++i) {
      const float x = 376 + float(i) * 522;
      Text(DialogFont::kBold, 26, x, 280, kCap, captions[i]);
      Glow(x + 240, 440, 200, kFire, .22f + .08f * std::sin(time_ * 2 + float(i)));
      KeyBox({x, 620, 480, 120}, 14 + i, 24);
    }
    // Each one shows how it moves.
    Turned(Art().whammy, {426, 370, 380, 148}, std::max(0.0f, std::sin(time_ * 2.2f)) * .16f);
    const float push = std::max(0.0f, std::sin(time_ * 2.2f)) * 8;
    Image(Art().button, {1018 + push, 372 + push, 240 - 2 * push, 155 - 2 * push});
    Turned(Art().guitar, {1420, 360, 480, 162}, -std::max(0.0f, std::sin(time_ * 1.4f)) * .4f);
  }

  void Focus() {
    if (popup_ || items_.empty() || Now() == Page::kPadTest || Now() == Page::kGuitarTest) return;
    focus_ = std::clamp(focus_, 0, int(items_.size()) - 1);
    const Rect& to = items_[size_t(focus_)].at;
    Follow(to);
    if (items_[size_t(focus_)].what == kItemReset) {
      Cut(Art().lit, kReset, kReset);
      Text(DialogFont::kBold, 27, kReset.cx(), kReset.cy(), kCream, "Reset buttons", .5f);
    }
    Flames(at_);
  }
  /** The frame of what is selected glides to its place. */
  void Follow(const Rect& to) {
    const float t = page_time_ < .02f ? 1 : std::min(1.0f, dt_ * 20);
    at_.x += (to.x - at_.x) * t, at_.y += (to.y - at_.y) * t, at_.w += (to.w - at_.w) * t, at_.h += (to.h - at_.h) * t;
  }
  void Flames(const Rect& r) {
    GlowEdge({r.x - 6, r.y - 6, r.w + 12, r.h + 12}, kFire, 18, 1.0f + .15f * std::sin(time_ * 3));
    Edge({r.x - 6, r.y - 6, r.w + 12, r.h + 12}, C(IM_COL32(255, 226, 170, 255)), 18, 4);
  }

  // --- The pop-up ---
  struct Option {
    std::string value, label;
    int note = -1;
    bool on = false;
  };
  Rect OptionAt(int i) const { return {405 + float(i % 4) * 302.4f, 349 + float(i / 4) * 129.7f, 281, 110}; }
  void OpenPopup(const Item& item) {
    popup_ = true, popup_item_ = item, popup_time_ = 0, choice_ = 0;
    Options();
    for (size_t i = 0; i < options_.size(); ++i) {
      if (options_[i].on) {
        choice_ = int(i);
        break;
      }
    }
  }
  void Options() {
    options_.clear();
    if (popup_item_.what == kItemNote) {
      const table::Row* row = NoteRow(popup_item_.index);
      if (!row) return;
      for (const web_settings::Choice& c : web_settings::ChoicesOf(*row)) {
        const int bit = BitOf(c.value);
        options_.push_back({c.value, ButtonName(c.value), bit < 0 ? kStar : NoteOf(bit), c.value == buttons_[size_t(popup_item_.index)]});
      }
    } else {
      for (const auto& [row, keys] : keys_) {
        options_.push_back({row->name, row->label, -1, std::find(keys.begin(), keys.end(), kControls[popup_item_.index].key) != keys.end()});
      }
    }
  }
  void Popup() {
    const float in = Ease(popup_time_ / .22f);
    draw_->AddRectFilled({0, 0}, ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, int(170 * in)));
    alpha_ = in;
    const bool note = popup_item_.what == kItemNote;
    const float fall = std::min(popup_time_ / .16f, 1.0f), drop = -240 * (1 - fall * fall);  // it falls in
    top_ += drop * scale_;
    Glow(1000, 560, 860, kFire, .3f);
    Image(Art().popup, kPopup);
    Text(DialogFont::kBold, 40, 1000, 216, kCream, note ? std::string("Choose a button: ") + kNoteNames[popup_item_.index] : kControls[popup_item_.index].name, .5f);
    Text(DialogFont::kSemiBold, 24, 1000, 264, kSoft, note ? "If another note has the button, the two swap." : "Choose what it does. More than one is possible.", .5f);
    for (int i = 0; i < int(options_.size()); ++i) {
      const Option& o = options_[size_t(i)];
      const Rect r = OptionAt(i);
      if (i >= 14) StoneBox(r, kSteel, 0, false);  // the picture has 14 boxes
      const ImU32 colour = note ? (o.note >= 0 ? kNoteColours[o.note] : kSteel) : kFire;
      if (o.on || (note && o.note >= 0)) {
        Fill({r.x + 4, r.y + 4, r.w - 8, r.h - 8}, C(colour, o.on ? .62f : .16f), 8);
        Edge({r.x + 3, r.y + 3, r.w - 6, r.h - 6}, C(colour), 8, 3);
      }
      if (note) {
        const bool other = o.note >= 0;
        ButtonText(o.value, r.cx(), r.cy() - (other ? 15 : 0), 28, kCream);
        if (other) Text(DialogFont::kSemiBold, 21, r.cx(), r.cy() + 21, kSoft, kNoteNames[o.note], .5f);
      } else {
        Lines(DialogFont::kBold, 25, r.cx() + (o.on ? 16 : 0), r.cy(), kCream, o.label, r.w - 80);
        if (o.on) Tick(r.x + 32, r.cy(), 12);
      }
    }
    // The picture's boxes that have no choice: plain stone from beside them covers them.
    if (ImTextureData* const picture = Art().popup) {
      const Rect from = OptionAt(14);
      const float u = (from.x - 10 - kPopup.x) / kPopup.w, v = (from.y - 10 - kPopup.y) / kPopup.h;
      for (int i = int(options_.size()); i < 14; ++i) {
        const Rect r = OptionAt(i);
        draw_->AddImageRounded(picture->GetTexRef(), At(r.x - 10, r.y - 10), At(r.x + r.w + 10, r.y + r.h + 10), {u, v},
                               {u + (r.w + 20) / kPopup.w, v + (r.h + 20) / kPopup.h}, C(kWhite), 12 * scale_);
      }
    }
    Text(DialogFont::kBold, 25, 1468, 895, kCream, note ? "Circle: Cancel" : "Circle: Done", .5f);
    if (!options_.empty()) Follow(OptionAt(choice_)), Flames(at_);
    top_ -= drop * scale_;
    alpha_ = 1;
  }

  // --- Input ---
  void ReadInput() {
    uint16_t down = 0;
    bool l2 = false, r2 = false;
    for (rex::u32 user = 0; user < rex::hid::IInputSystem::kMaxUsers; ++user) {
      const auto state = input_.GetStateForUI(user);
      if (!state) continue;
      down |= state->buttons;
      l2 |= state->left_trigger > 100, r2 |= state->right_trigger > 100;
      if (state->thumb_ly > 20000) down |= rex::hid::kPadDPadUp;
      if (state->thumb_ly < -20000) down |= rex::hid::kPadDPadDown;
      if (state->thumb_lx > 20000) down |= rex::hid::kPadDPadRight;
      if (state->thumb_lx < -20000) down |= rex::hid::kPadDPadLeft;
    }
    // Not those held as the screen opens.
    pressed_ = time_ > .3f ? uint16_t(down & ~down_) : uint16_t(0);
    pressed_l2_ = time_ > .3f && l2 && !l2_, pressed_r2_ = time_ > .3f && r2 && !r2_;
    down_ = down, l2_ = l2, r2_ = r2;
    held_before_ = pad_.buttons, guitar_before_ = guitar_.buttons;
    if (Now() == Page::kPadTest) pad_ = ps5::ReadPads();
    if (Now() == Page::kGuitarTest) guitar_ = ps5::ReadGuitar();
  }
  void Go(int kind, int tab) {
    kind_ = (kind + 3) % 3;
    const int tabs = int(Kinds()[size_t(kind_)].tabs.size());
    tab_ = (tab + tabs) % tabs;
    page_time_ = 0, focus_ = 0, hold_ = 0, all_ = false;
    pad_ = {}, guitar_ = {};
    // A guitar's own presses test it. They do not move this screen meanwhile.
    ps5::QuietGuitars(Now() == Page::kGuitarTest);
    if (Now() == Page::kPadTest) static_cast<void>(ps5::ReadPads()), ps5::ForgetPads();
  }
  void Move(int dx, int dy) {
    if (items_.empty()) return;
    focus_ = std::clamp(focus_, 0, int(items_.size()) - 1);
    const Rect& now = items_[size_t(focus_)].at;
    int best = -1;
    float least = 1e9f;
    for (int i = 0; i < int(items_.size()); ++i) {
      const float x = items_[size_t(i)].at.cx() - now.cx(), y = items_[size_t(i)].at.cy() - now.cy();
      const float along = x * float(dx) + y * float(dy), aside = std::abs(x * float(dy)) + std::abs(y * float(dx));
      if (i == focus_ || along < 20 || aside > along) continue;
      if (const float far = along + aside * 2.2f; far < least) least = far, best = i;
    }
    // A guitar has only its strum bar: at the end it goes on with the next one.
    if (best < 0 && dy) best = (focus_ + dy + int(items_.size())) % int(items_.size());
    if (best >= 0) focus_ = best;
  }

  /** What was pressed. False: the screen closes. */
  bool Act() {
    using namespace rex::hid;
    const auto hit = [&](uint16_t button) { return (pressed_ & button) != 0; };
    const int dx = hit(kPadDPadRight) - hit(kPadDPadLeft), dy = hit(kPadDPadDown) - hit(kPadDPadUp);
    if (popup_) {
      const int count = int(options_.size());
      if (hit(kPadB) || !count) {
        popup_ = false, page_time_ = std::max(page_time_, 1.0f);
        return true;
      }
      if (dx) choice_ = (choice_ + dx + count) % count;
      if (dy) {
        const int next = choice_ + dy * 4;
        choice_ = next >= 0 && next < count ? next : dy > 0 ? (choice_ + 1) % count : (choice_ + count - 1) % count;
      }
      if (hit(kPadA)) Choose();
      return true;
    }
    if (Now() == Page::kPadTest) {  // every button is tested: only a long press leaves
      hold_ = down_ & kPadB ? hold_ + dt_ : 0;
      if (hold_ > .9f) Go(0, 0);
      return true;
    }
    if (Now() == Page::kGuitarTest) {
      hold_ = guitar_.buttons & 0x10 ? hold_ + dt_ : 0;
      if (hold_ > 1.2f) {
        Go(0, 0);
        return true;
      }
      if (hit(kPadA)) {
        guitar_screen::Open();
        return false;
      }
    }
    if (hit(kPadB)) return false;
    if (hit(kPadRightShoulder)) Go(kind_ + 1, 0);
    else if (hit(kPadLeftShoulder)) Go(kind_ + 2, 0);
    else if (pressed_r2_) Go(kind_, tab_ + 1);
    else if (pressed_l2_) Go(kind_, tab_ - 1);
    else if (dx || dy) Move(dx, dx ? 0 : dy);
    else if (hit(kPadA) && focus_ < int(items_.size())) {
      const Item item = items_[size_t(focus_)];
      if (item.what == kItemReset) Reset();
      else OpenPopup(item);
    }
    return true;
  }
  ImVec2 PlaceOf(int note) const {
    for (const Item& i : items_) {
      if (i.what == kItemNote && i.index == note) return {i.at.cx(), i.at.cy()};
    }
    return {1000, 560};
  }
  void Choose() {
    const Option o = options_[size_t(choice_)];
    if (popup_item_.what == kItemNote) {
      const int note = popup_item_.index;
      popup_ = false;
      if (o.on) return;
      const std::array<std::string, kNoteCount> before = buttons_;
      const table::Row* row = NoteRow(note);
      if (!row || web_settings::Write(*row, o.value) != 200) return Say("It could not be changed");
      Reload();
      const ImVec2 here = PlaceOf(note);
      for (int i = 0; i < kNoteCount; ++i) {
        if (buttons_[size_t(i)] == before[size_t(i)]) continue;
        flash_[size_t(i)] = 1.4f;
        if (i == note) continue;
        // The two buttons fly past each other.
        const ImVec2 there = PlaceOf(i);
        comets_.push_back({here, there, 0, -150, kNoteColours[note]});
        comets_.push_back({there, here, 0, 150, kNoteColours[i]});
      }
      if (comets_.empty()) Burst(here.x, here.y, kNoteColours[note], 14);
      Say(std::string(kNoteNames[note]) + " is " + o.label + " now");
      return;
    }
    const table::Row* row = table::Find(o.value.c_str());
    if (!row) return;
    std::vector<std::string> keys = Keys(web_settings::Read(*row));
    const std::string key = kControls[popup_item_.index].key;
    if (o.on) std::erase(keys, key);
    else keys.push_back(key);
    std::string text;
    for (const std::string& k : keys) text += (text.empty() ? "" : ",") + k;
    if (web_settings::Write(*row, text) != 200) return Say("It could not be changed");
    Reload();
    Options();
    const Rect at = OptionAt(choice_);
    Burst(at.cx(), at.cy(), o.on ? kSteel : kFire);
  }
  void Reset() {
    if (kind_ == 0) {
      for (int i = 0; i < kNoteCount; ++i) {
        if (const table::Row* row = NoteRow(i)) web_settings::Write(*row, web_settings::Default(*row)), flash_[size_t(i)] = 1.4f;
      }
    } else {
      for (const auto& [row, keys] : keys_) web_settings::Write(*row, web_settings::Default(*row));
    }
    Reload();
    for (const Item& i : items_) {
      if (i.what != kItemReset) Burst(i.at.cx(), i.at.cy(), i.what == kItemNote ? kNoteColours[i.index] : kFire, 6);
    }
    Say(kind_ == 0 ? "Buttons reset" : "Buttons reset from the next start");
  }
  void Reload() {
    for (int i = 0; i < kNoteCount; ++i) buttons_[size_t(i)] = NoteButton(i);
    keys_.clear();
    for (const table::Row* row : KeyRows()) keys_.emplace_back(row, Keys(web_settings::Read(*row)));
  }

  rex::ui::IUISystem& ui_;
  rex::hid::IInputSystem& input_;
  ImDrawList* draw_ = nullptr;
  float scale_ = 1, left_ = 0, top_ = 0, shift_ = 0, alpha_ = 1;
  float dt_ = 0, time_ = 0, page_time_ = 0, popup_time_ = 0, toast_ = 0, hold_ = 0, whammy_ = 0, tilt_ = 0;
  float pill_[3] = {}, tile_[3] = {};
  std::array<float, kNoteCount> flash_{};
  int kind_ = 0, tab_ = 0, focus_ = 0, choice_ = 0;
  bool popup_ = false, all_ = false, l2_ = true, r2_ = true, pressed_l2_ = false, pressed_r2_ = false;
  uint16_t down_ = 0xFFFF, pressed_ = 0, guitar_before_ = 0;
  uint32_t held_before_ = 0, seed_ = 0x2F6E2B1;
  Rect at_{1000, 560, 10, 10};
  Item popup_item_{};
  std::string toast_text_;
  std::vector<Item> items_;
  std::vector<Option> options_;
  std::array<std::string, kNoteCount> buttons_;
  std::vector<std::pair<const table::Row*, std::vector<std::string>>> keys_;
  std::vector<Spark> sparks_;
  std::vector<Ring> rings_;
  std::vector<Comet> comets_;
  ps5::PadNow pad_;
  ps5::GuitarNow guitar_;
};

}  // namespace

void Register(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input) {
  g_input = &input;
  g_ui.store(&ui, std::memory_order_release);
}

void Open() { g_asked = true; }

void OnMainFrame() {
  rex::ui::IUISystem* const ui = g_ui.load(std::memory_order_acquire);
  if (!ui) return;
  if (g_shown) {
    // A song on its way (the phone, another player): it is not covered.
    if (settings_menu::OnMenu()) settings_menu::KeepMenu();
    else g_close = true;
    return;
  }
  if (!g_asked || ui->IsSettingsMenuOpen()) return;
  g_asked = false;
  if (!settings_menu::OnMenu()) return;
  g_shown = true;
  g_close = false;
  REXLOG_INFO("[controls] the screen opens");
  ui->PostTask([ui] { ui->AddDialog(std::make_unique<ControlsDialog>(*ui, *g_input)); });
}

}  // namespace ghwor::controls_screen
