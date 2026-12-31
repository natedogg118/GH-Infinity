// stone_screen - what the game's own TV screens share (controls_screen.cpp, import_screen.cpp): the stone pictures and the
// drawing on them. The positions are those of the pictures (ps5/phone/tv-*, 2000 x 1125).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/ui/style.h>

#include "../performance_panel.h"

namespace ghwor::stone {

using rex::ui::DialogFont;

inline constexpr ImU32 kCream = IM_COL32(255, 245, 221, 255), kSoft = IM_COL32(207, 198, 180, 255), kCap = IM_COL32(180, 170, 150, 255),
                kFire = IM_COL32(255, 112, 36, 255), kSteel = IM_COL32(119, 113, 106, 255), kWhite = IM_COL32(255, 255, 255, 255);

struct Rect {
  float x, y, w, h;
  float cx() const { return x + w * 0.5f; }
  float cy() const { return y + h * 0.5f; }
};
inline constexpr Rect kTiles[] = {{42, 224, 240, 194}, {42, 437, 240, 194}, {42, 651, 240, 194}};
inline constexpr Rect kPills[] = {{333, 49, 298, 77}, {646, 49, 298, 77}, {958, 49, 298, 77}};
inline constexpr Rect kReset = {1664, 1022, 288, 80};

// Read as a screen opens for the first time, and kept: ImGui's renderer has them until the game ends.
inline ImTextureData* Load(const char* name) { return performance_panel::LoadPicture(std::string("/app0/phone/tv-") + name); }
inline ImTextureData* Plain() {
  static ImTextureData* const picture = Load("plain.jpg");
  return picture;
}
inline ImTextureData* Lit() {  // tv-plain with the selected tile, pill, button and the fret buttons
  static ImTextureData* const picture = Load("lit.jpg");
  return picture;
}

inline float Ease(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

class StoneDialog : public rex::ui::DialogBase {
 public:
  // Drawn with the game's own frames, as the guitar check.
  bool NeedsContinuousPaint() const override { return false; }
  bool WantsExclusiveInput() const override { return true; }

 protected:
  explicit StoneDialog(rex::ui::IUISystem& ui) : ui_(ui) {}

  /** The start of a frame: the clock, and the picture's place on the TV. */
  void Begin(ImGuiIO& io) {
    draw_ = ImGui::GetForegroundDrawList();
    scale_ = std::min(io.DisplaySize.x / 2000.0f, io.DisplaySize.y / 1125.0f);
    left_ = (io.DisplaySize.x - 2000.0f * scale_) * 0.5f, top_ = (io.DisplaySize.y - 1125.0f * scale_) * 0.5f;
    dt_ = std::clamp(io.DeltaTime, 0.0f, 0.05f);
    time_ += dt_, toast_ -= dt_;
  }
  void Background(const ImGuiIO& io) {
    alpha_ = 1;
    draw_->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(6, 5, 5, 255));
    if (Plain()) draw_->AddImage(Plain()->GetTexRef(), At(0, 0), At(2000, 1125));
  }
  /** The screen itself opens out of the dark. */
  void OpenOut(const ImGuiIO& io) {
    if (time_ < 0.45f) draw_->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(6, 3, 2, int(255 * (1 - Ease(time_ / 0.45f)))));
  }
  void Say(std::string text) { toast_text_ = std::move(text), toast_ = 2.6f; }
  void Toast() {
    if (toast_ <= 0) return;
    const float part = std::min(1.0f, toast_ * 3), wide = Width(DialogFont::kBold, 30, toast_text_) + 90;
    const Rect r{1000 - wide / 2, 1030, wide, 66};
    GlowEdge(r, kFire, 33, part), Fill(r, C(IM_COL32(28, 14, 9, 255), part), 33), Edge(r, C(kFire, part), 33, 3);
    Text(DialogFont::kBold, 30, 1000, 1063, C(kCream, part), toast_text_, .5f);
  }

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
  /** A stone box with a coloured, glowing edge. `lit` 0 to 1: it is pressed. */
  void StoneBox(const Rect& r, ImU32 colour, float lit = 0, bool glow = true) {
    if (glow) GlowEdge(r, colour, 12, 0.35f + lit * 0.6f);
    Cut(Plain(), {60, 676, 204, 150}, r, 1, 12);
    Fill(r, C(colour, 0.2f + 0.7f * lit), 12);
    Edge(r, C(colour), 12, 3);
  }

  rex::ui::IUISystem& ui_;
  ImDrawList* draw_ = nullptr;
  float scale_ = 1, left_ = 0, top_ = 0, shift_ = 0, alpha_ = 1, dt_ = 0, time_ = 0, toast_ = 0;
  std::string toast_text_;
};

}  // namespace ghwor::stone
