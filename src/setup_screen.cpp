// setup_screen - see setup_screen.h.
#include "setup_screen.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>

#include <imgui.h>

#include <rex/hid/pad.h>
#include <rex/ui/style.h>

#include "game_setup.h"
#include "performance_panel.h"

namespace ghwor::setup_screen {
namespace {

using rex::ui::DialogFont;
using State = game_setup::Status::State;

constexpr ImU32 kBack = IM_COL32(12, 10, 10, 255), kPanel = IM_COL32(22, 16, 15, 225), kWhite = IM_COL32(245, 240, 236, 255),
                kDim = IM_COL32(178, 168, 162, 255), kFire = IM_COL32(242, 107, 58, 255), kGreen = IM_COL32(108, 201, 120, 255),
                kTrack = IM_COL32(58, 50, 47, 255), kDark = IM_COL32(20, 12, 8, 255);

std::string Gigabytes(uint64_t bytes) {
  char text[32];
  std::snprintf(text, sizeof text, "%.1f GB", double(bytes) / 1073741824.0);
  return text;
}

const char* What(game_setup::Kind kind) {
  switch (kind) {
    case game_setup::Kind::kLooking: return "Reading...";
    case game_setup::Kind::kGood: return "Guitar Hero: Warriors of Rock. Ready to install.";
    case game_setup::Kind::kOtherVersion: return "Warriors of Rock, but another version. The USA, Europe version is needed.";
    case game_setup::Kind::kOtherGame: return "Another game. You can import it later.";
    case game_setup::Kind::kNoDisc: return "Not an Xbox 360 game disc.";
    case game_setup::Kind::kDamaged: return "This image is damaged or not complete.";
  }
  return "";
}

/** The picture behind the text, the game's name, and what the screens draw with. */
class Screen : public rex::ui::DialogBase {
 protected:
  Screen(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input) : ui_(ui), input_(input) {}

  void Background(ImGuiIO& io) {
    draw_ = ImGui::GetForegroundDrawList();
    scale_ = std::min(io.DisplaySize.x / 1920.0f, io.DisplaySize.y / 1080.0f);
    left_ = (io.DisplaySize.x - 1920.0f * scale_) * 0.5f, top_ = (io.DisplaySize.y - 1080.0f * scale_) * 0.5f;
    draw_->AddRectFilled({0, 0}, io.DisplaySize, kBack);

    if (!tried_) {
      tried_ = true;
      scene_ = performance_panel::LoadPicture("/app0/phone/scene.jpg");
      logo_ = performance_panel::LoadPicture("/app0/phone/shield.png");
    }
    if (scene_) {
      draw_->AddImage(scene_->GetTexRef(), At(0, 0), At(1920, 1080));
      draw_->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(10, 6, 6, 190));  // the text must stay easy to read
    }
    if (logo_) {
      const float wide = 190.0f * float(logo_->Width) / float(logo_->Height);
      draw_->AddImage(logo_->GetTexRef(), At(160, 32), At(160 + wide, 222));
    } else {
      Text(DialogFont::kTitle, 58, 160, 110, kWhite, "GH: INFINITY");
      Box(160, 198, 220, 6, kFire, 0);
    }
  }

  ImVec2 At(float x, float y) const { return {left_ + x * scale_, top_ + y * scale_}; }
  float Text(DialogFont font, float size, float x, float y, ImU32 colour, const std::string& text, float wrap = 1600) {
    ImFont* const f = ui_.GetDialogFont(font);
    draw_->AddText(f, size * scale_, At(x, y), colour, text.c_str(), nullptr, wrap * scale_);
    return y + f->CalcTextSizeA(size * scale_, 1e9f, wrap * scale_, text.c_str()).y / scale_;
  }
  void Box(float x, float y, float w, float h, ImU32 colour, float round) {
    draw_->AddRectFilled(At(x, y), At(x + w, y + h), colour, round * scale_);
  }

  void Button(float y, const char* text) {
    Box(160, y, 400, 76, kFire, 38);
    // The cross of the PS5's button.
    const float x = 214, m = y + 38, r = 13;
    draw_->AddLine(At(x - r, m - r), At(x + r, m + r), kDark, 6 * scale_);
    draw_->AddLine(At(x - r, m + r), At(x + r, m - r), kDark, 6 * scale_);
    Text(DialogFont::kBold, 34, 256, y + 16, kDark, text);
  }

  /** The cross button or a guitar's green fret went down, on any controller. */
  bool Pressed() {
    bool down = false;
    for (rex::u32 user = 0; user < 4; ++user) {
      if (const auto state = input_.GetStateForUI(user)) down |= (state->buttons & rex::hid::kPadA) != 0;
    }
    const bool pressed = down && !down_;
    down_ = down;
    return pressed;
  }

  rex::ui::IUISystem& ui_;
  rex::hid::IInputSystem& input_;
  ImDrawList* draw_ = nullptr;
  float scale_ = 1, left_ = 0, top_ = 0;
  ImTextureData* scene_ = nullptr;
  ImTextureData* logo_ = nullptr;
  bool tried_ = false;
  bool down_ = true;  // held since the start of the title: not a press
};

class SetupDialog final : public Screen {
 public:
  SetupDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, std::string folder)
      : Screen(ui, input), folder_(std::move(folder)) {}

  bool Draw(ImGuiIO& io) override {
    const game_setup::Status now = game_setup::Get();
    Background(io);
    const bool good = std::any_of(now.images.begin(), now.images.end(), [](const auto& i) { return i.kind == game_setup::Kind::kGood; });
    switch (now.state) {
      case State::kWaiting: Waiting(now, good); break;
      case State::kFailed: now.menus ? MenusFailed(now) : Waiting(now, good); break;
      case State::kInstalling: Installing(now); break;
      case State::kDone: Done(); break;
    }
    if (Pressed() && (good || now.menus) && (now.state == State::kWaiting || now.state == State::kFailed)) game_setup::Install();
    return true;
  }

 private:
  void Waiting(const game_setup::Status& now, bool good) {
    float y = Text(DialogFont::kBold, 40, 160, 240, kWhite, "First start: install the game files");
    y = Text(DialogFont::kRegular, 28, 160, y + 14, kDim,
             "You need a disc image (.iso) of your own Xbox 360 disc of Guitar Hero: Warriors of Rock, USA, Europe version. "
             "Put it in one of these two places:");
    y = Text(DialogFont::kSemiBold, 28, 190, y + 20, kWhite, "1.  The top level of a USB drive that is connected to the PS5, not in a folder");
    y = Text(DialogFont::kSemiBold, 28, 190, y + 10, kWhite, "2.  The folder " + folder_);
    y += 34;
    Box(160, y, 1600, 316, kPanel, 18);
    float row = Text(DialogFont::kSemiBold, 24, 196, y + 24, kDim, "DISC IMAGES FOUND") + 14;
    if (now.images.empty()) Text(DialogFont::kRegular, 28, 196, row, kWhite, "None yet. This screen looks again every few seconds.");
    // The good one first, and no more than fit.
    auto images = now.images;
    std::stable_sort(images.begin(), images.end(), [](const auto& a, const auto& b) { return (a.kind == game_setup::Kind::kGood) > (b.kind == game_setup::Kind::kGood); });
    for (size_t i = 0; i < std::min<size_t>(images.size(), 3); ++i) {
      const std::u8string name = images[i].path.filename().u8string();
      std::string line(name.begin(), name.end());
      if (line.size() > 70) line = line.substr(0, 67) + "...";
      row = Text(DialogFont::kSemiBold, 28, 196, row, kWhite, line + "   " + Gigabytes(images[i].bytes) + (images[i].usb ? "   USB drive" : ""));
      row = Text(DialogFont::kRegular, 24, 196, row + 2, images[i].kind == game_setup::Kind::kGood ? kGreen : kDim, What(images[i].kind)) + 12;
    }
    if (images.size() > 3) Text(DialogFont::kRegular, 24, 1500, y + 24, kDim, "and " + std::to_string(images.size() - 3) + " more");
    if (now.state == State::kFailed) Text(DialogFont::kSemiBold, 28, 160, y + 336, kFire, "Not installed. " + now.error);
    if (good) {
      Button(890, "Install");
      Text(DialogFont::kRegular, 26, 600, 912, kDim, "About 6 GB are copied. The disc image stays as it is.");
    }
  }

  void Installing(const game_setup::Status& now) {
    const float part = now.total ? float(double(now.done) / double(now.total)) : 0;
    Text(DialogFont::kBold, 40, 160, 330, kWhite, now.menus ? "The menus are prepared" : "The game files are copied");
    Box(160, 430, 1600, 40, kTrack, 20);
    if (part > 0.026f) Box(160, 430, 1600 * part, 40, kFire, 20);
    std::string line = std::to_string(int(part * 100)) + " %";
    if (!now.menus && now.total) line += "   " + Gigabytes(now.done) + " of " + Gigabytes(now.total);
    if (!now.menus && part > 0.03f && now.seconds > 5) {
      const int left = int(double(now.seconds) * (1.0 - part) / part) + 1;
      line += left >= 90 ? "   about " + std::to_string((left + 30) / 60) + " minutes left" : "   about " + std::to_string(left) + " seconds left";
    }
    Text(DialogFont::kSemiBold, 30, 160, 494, kWhite, line);
    Text(DialogFont::kRegular, 28, 160, 580, kDim, now.menus ? "This takes less than a minute. Leave the PS5 on." : "Leave the PS5 on and the USB drive connected. If the copy is stopped, it goes on at the next start.");
  }

  void MenusFailed(const game_setup::Status& now) {
    Text(DialogFont::kBold, 40, 160, 330, kWhite, "The game files are there, but the menus are not ready");
    Text(DialogFont::kRegular, 30, 160, 400, kFire, now.error);
    Button(560, "Try again");
  }

  void Done() {
    Text(DialogFont::kBold, 40, 160, 330, kGreen, "The game is installed");
    Text(DialogFont::kRegular, 30, 160, 400, kWhite, "The game starts again now.");
    if (!done_) done_ = std::chrono::steady_clock::now();
    else if (std::chrono::steady_clock::now() - *done_ > std::chrono::seconds(2)) performance_panel::Restart();
  }

  std::string folder_;
  std::optional<std::chrono::steady_clock::time_point> done_;
};

/** Why the game does not start. The cross button closes it. */
class StoppedDialog final : public Screen {
 public:
  StoppedDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, std::string why, std::function<void()> close)
      : Screen(ui, input), why_(std::move(why)), close_(std::move(close)) {}

  bool Draw(ImGuiIO& io) override {
    Background(io);
    float y = Text(DialogFont::kBold, 40, 160, 330, kWhite, "The game did not start, so that your saves stay safe");
    y = Text(DialogFont::kSemiBold, 30, 160, y + 24, kFire, why_);
    Text(DialogFont::kRegular, 28, 160, y + 24, kDim, "Your saves were not changed.");
    Button(890, "Close the game");
    if (Pressed()) close_();
    return true;
  }

 private:
  std::string why_;
  std::function<void()> close_;
};

}  // namespace

std::unique_ptr<rex::ui::IDialog> CreateStopped(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, std::string why,
                                                std::function<void()> close) {
  return std::make_unique<StoppedDialog>(ui, input, std::move(why), std::move(close));
}

std::unique_ptr<rex::ui::IDialog> CreateDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, std::string folder) {
  return std::make_unique<SetupDialog>(ui, input, std::move(folder));
}

}  // namespace ghwor::setup_screen
