// guitar_screen - see guitar_screen.h. The game's main thread decides when the screen may show, the UI thread draws it. The
// guitar's presses come from its driver (guitar_driver.h), which keeps them from everything else during the check. The other
// controllers come from the SDK (GetStateForUI, which never waits for the input lock).
#include "guitar_screen.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include <imgui.h>

#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>
#include <rex/ui/style.h>

#include "../../settings.h"
#include "../../settings_menu.h"
#include "guitar_driver.h"

extern "C" int sceUserServiceGetInitialUser(int32_t* user);

namespace ghwor::guitar_screen {
namespace {

using rex::ui::DialogFont;
using gh::GuitarCheck;
using gh::Step;
using Clock = std::chrono::steady_clock;

std::atomic<rex::ui::IUISystem*> g_ui{nullptr};
rex::hid::IInputSystem* g_input = nullptr;  // set before g_ui
std::atomic<bool> g_asked{false};           // Open
std::atomic<bool> g_shown{false};           // from the main thread's decision until the dialog is gone
std::atomic<bool> g_close{false};           // a song or a loading screen comes

// As src/setup_screen.cpp's.
constexpr ImU32 kBack = IM_COL32(12, 10, 10, 255), kPanel = IM_COL32(34, 26, 24, 255), kWhite = IM_COL32(245, 240, 236, 255),
                kDim = IM_COL32(178, 168, 162, 255), kFire = IM_COL32(242, 107, 58, 255), kGreen = IM_COL32(108, 201, 120, 255),
                kTrack = IM_COL32(58, 50, 47, 255), kDark = IM_COL32(20, 12, 8, 255);
constexpr ImU32 kFrets[] = {IM_COL32(63, 174, 74, 255), IM_COL32(216, 57, 47, 255), IM_COL32(230, 194, 41, 255),
                            IM_COL32(47, 127, 216, 255), IM_COL32(238, 135, 34, 255)};

class GuitarDialog final : public rex::ui::DialogBase {
 public:
  /** `offer`: the guitar that is asked about first. Without a name the check begins at once. */
  GuitarDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, ps5::GuitarModel offer) : ui_(ui), input_(input), offer_(offer) {
    if (!offer_.name) Begin();
  }

  // Drawn with the game's own frames, as the SDK's quit prompt.
  bool NeedsContinuousPaint() const override { return false; }
  bool WantsExclusiveInput() const override { return true; }

  void OnClose() override {
    static_cast<void>(ps5::EndGuitarCheck(false));  // nothing when it has ended
    g_shown = false;
  }

  bool Draw(ImGuiIO& io) override {
    if (g_close) return false;
    draw_ = ImGui::GetForegroundDrawList();
    scale_ = std::min(io.DisplaySize.x / 1920.0f, io.DisplaySize.y / 1080.0f);
    left_ = (io.DisplaySize.x - 1920.0f * scale_) * 0.5f, top_ = (io.DisplaySize.y - 1080.0f * scale_) * 0.5f;
    const uint16_t pressed = Pressed();
    if (offer_.name) return Offer(io, pressed);
    draw_->AddRectFilled({0, 0}, io.DisplaySize, kBack);
    Text(DialogFont::kTitle, 44, 160, 80, kWhite, "GUITAR CHECK");
    Box(160, 146, 220, 6, kFire, 0);
    if (ended_) return Ended(pressed);
    return Check(pressed);
  }

 private:
  ImVec2 At(float x, float y) const { return {left_ + x * scale_, top_ + y * scale_}; }
  float Text(DialogFont font, float size, float x, float y, ImU32 colour, const std::string& text, float wrap = 1600) {
    ImFont* const f = ui_.GetDialogFont(font);
    draw_->AddText(f, size * scale_, At(x, y), colour, text.c_str(), nullptr, wrap * scale_);
    return y + f->CalcTextSizeA(size * scale_, 1e9f, wrap * scale_, text.c_str()).y / scale_;
  }
  void Box(float x, float y, float w, float h, ImU32 colour, float round) {
    draw_->AddRectFilled(At(x, y), At(x + w, y + h), colour, round * scale_);
  }
  void Tick(float x, float y) {
    draw_->AddLine(At(x - 14, y), At(x - 4, y + 11), kWhite, 6 * scale_);
    draw_->AddLine(At(x - 4, y + 11), At(x + 15, y - 12), kWhite, 6 * scale_);
  }

  /** The buttons that went down on any controller. Not those held as the screen opens: its first moment does not count. */
  uint16_t Pressed() {
    uint16_t down = 0;
    for (rex::u32 user = 0; user < rex::hid::IInputSystem::kMaxUsers; ++user) {
      if (const auto state = input_.GetStateForUI(user)) down |= state->buttons;
    }
    const uint16_t pressed = uint16_t(down & ~down_);
    down_ = down;
    return Clock::now() - opened_ > std::chrono::milliseconds(400) ? pressed : 0;
  }

  void Begin() {
    offer_ = {};
    ps5::BeginGuitarCheck();
  }

  bool Offer(ImGuiIO& io, uint16_t pressed) {
    draw_->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 150));
    Box(460, 360, 1000, 370, kPanel, 24);
    Text(DialogFont::kBold, 44, 510, 396, kWhite, "New guitar", 900);
    Text(DialogFont::kRegular, 30, 510, 462, kDim, std::string(offer_.name) + ". Check its buttons, whammy bar and tilt? It takes about a minute.", 900);
    Text(DialogFont::kSemiBold, 30, 510, 566, kGreen, "Green fret or Cross: check it now", 900);
    Text(DialogFont::kSemiBold, 30, 510, 612, kWhite, "Red fret or Circle: not now. Later: Settings, System.", 900);
    const bool yes = pressed & rex::hid::kPadA, no = pressed & rex::hid::kPadB;
    if (!yes && !no) return true;
    ps5::GuitarAsked(offer_, true);
    if (yes) Begin();
    return yes;
  }

  bool Check(uint16_t pressed) {
    const ps5::CheckView view = ps5::ReadGuitarCheck();
    if (!view.guitar.name) {
      Text(DialogFont::kBold, 60, 160, 240, kWhite, "Press any fret on the guitar");
      Text(DialogFont::kRegular, 30, 160, 330, kDim,
           "Connect the guitar or its receiver to a USB port of the PS5 and turn the guitar on. "
           "CRKD Les Paul: set the switch to P3 and the dial to 1. A guitar that plays as a USB keyboard cannot be checked here.");
      Text(DialogFont::kRegular, 28, 160, 960, kDim, "Controller: Circle closes");
      return !(pressed & rex::hid::kPadB);
    }
    const GuitarCheck& check = view.check;
    Text(DialogFont::kRegular, 28, 160, 170, kDim, view.guitar.name);
    if (check.step() == Step::kReview) {
      Result(check);
    } else {
      Instruction(check);
    }
    Controls(check);

    using Answer = GuitarCheck::Answer;
    const bool review = check.step() == Step::kReview;
    if (check.answer() == Answer::kClose || (pressed & rex::hid::kPadB)) return false;
    if (check.answer() == Answer::kSave || (review && (pressed & rex::hid::kPadA))) {
      error_ = ps5::EndGuitarCheck(true);
      ended_ = opened_ = Clock::now();  // the green fret, still held, is the game's again: not a new press
      down_ = 0xFFFF;
    } else if (pressed & rex::hid::kPadX) {
      ps5::RestartGuitarCheck();
    } else if (!review && (pressed & rex::hid::kPadY)) {
      ps5::SkipCheckStep();
    }
    return true;
  }

  void Instruction(const GuitarCheck& check) {
    const Step step = check.step();
    const char *what = "", *help = "";
    switch (step) {
      case Step::kGreen: what = "Press the green fret"; break;
      case Step::kRed: what = "Press the red fret"; break;
      case Step::kYellow: what = "Press the yellow fret"; break;
      case Step::kBlue: what = "Press the blue fret"; break;
      case Step::kOrange: what = "Press the orange fret"; break;
      case Step::kUp: what = "Strum up"; break;
      case Step::kDown: what = "Strum down"; break;
      case Step::kWhammy:
        what = check.phase() == 0 ? "Let go of the whammy bar" : check.phase() == 1 ? "Press the whammy bar all the way" : "Let it go";
        help = "No whammy bar? The orange fret skips this step.";
        break;
      case Step::kTilt:
        what = check.phase() == 0 ? "Hold the guitar still, as you play" : check.phase() == 1 ? "Raise the neck, as for Star Power" : "Lower it again";
        help = "No tilt? The orange fret skips this step.";
        break;
      case Step::kStart: what = "Press Start"; help = "The orange fret skips this step."; break;
      case Step::kPower: what = "Press the Star Power button"; help = "Often called Select or Back. The orange fret skips this step."; break;
      case Step::kReview: break;
    }
    if (step < Step::kWhammy && !check.released()) help = "First let go of every fret and the strum bar.";
    Text(DialogFont::kBold, 64, 160, 250, kWhite, what);
    Text(DialogFont::kRegular, 30, 160, 340, kDim, help);
    if (step == Step::kWhammy || step == Step::kTilt) {
      Box(160, 400, 800, 20, kTrack, 10);
      if (check.Moved() > 0.03f) Box(160, 400, 800 * check.Moved(), 20, kFire, 10);
    }
    Text(DialogFont::kRegular, 28, 160, 920, kDim, "Guitar: hold Start for 2 seconds to close. Hold Star Power for 2 seconds to start again.");
    Text(DialogFont::kRegular, 28, 160, 960, kDim, "Controller: Circle closes, Square starts again, Triangle skips a step.");
  }

  void Result(const GuitarCheck& check) {
    std::string missing;
    for (unsigned i = 0; i < gh::kChecks; ++i) {
      if (!check.passed(Step(i))) missing += (missing.empty() ? "" : ", ") + std::string(gh::StepName(Step(i)));
    }
    Text(DialogFont::kBold, 64, 160, 250, missing.empty() ? kGreen : kWhite, missing.empty() ? "Every control works" : "The check is done");
    Text(DialogFont::kRegular, 30, 160, 340, kDim, missing.empty() ? "Save the setup of this guitar?" : "Skipped: " + missing + ". Save the setup of this guitar?");
    Text(DialogFont::kSemiBold, 30, 160, 900, kGreen, "Green fret or Cross: save");
    Text(DialogFont::kSemiBold, 30, 160, 944, kWhite, "Orange fret or Square: start again");
    Text(DialogFont::kSemiBold, 30, 860, 944, kWhite, "Red fret or Circle: close without saving");
  }

  void Controls(const GuitarCheck& check) {
    const gh::GuitarState& now = check.state();
    const auto edge = [&](Step step) { return step == check.step() ? kWhite : check.passed(step) ? kGreen : kTrack; };
    for (unsigned i = 0; i < 5; ++i) {
      const float x = 220 + float(i) * 150, y = 530;
      const bool held = (now.frets | now.solo_frets) & (1u << i);
      draw_->AddCircleFilled(At(x, y), (held ? 52 : 40) * scale_, held || check.passed(Step(i)) ? kFrets[i] : kTrack);
      draw_->AddCircle(At(x, y), 56 * scale_, edge(Step(i)), 0, 5 * scale_);
      if (check.passed(Step(i))) Tick(x, y);
    }
    const auto key = [&](Step step, float x, float y, bool held) {
      Box(x, y, 320, 64, held ? kFire : kPanel, 32);
      draw_->AddRect(At(x, y), At(x + 320, y + 64), edge(step), 32 * scale_, 0, 4 * scale_);
      Text(DialogFont::kSemiBold, 28, x + 32, y + 14, held ? kDark : kWhite, gh::StepName(step));
      if (check.passed(step)) Tick(x + 280, y + 32);
    };
    key(Step::kUp, 1000, 480, now.up);
    key(Step::kDown, 1000, 560, now.down);
    key(Step::kStart, 1360, 480, now.start);
    key(Step::kPower, 1360, 560, now.back || now.p1);
    // As the guitar sends them, before any calibration.
    const auto axis = [&](Step step, float y, float part) {
      Text(DialogFont::kSemiBold, 28, 160, y - 10, step == check.step() ? kWhite : kDim, gh::StepName(step));
      Box(360, y, 1200, 20, kTrack, 10);
      if (part > 0.02f) Box(360, y, 1200 * std::min(part, 1.0f), 20, kFire, 10);
      if (check.passed(step)) Tick(1610, y + 10);
    };
    axis(Step::kWhammy, 690, now.xusb_axes ? (float(now.whammy) + 32768) / 65535 : float(now.whammy) / 255);
    axis(Step::kTilt, 760, now.xusb_axes ? float(now.tilt) / 32767 : float(now.tilt) / 255);
  }

  bool Ended(uint16_t pressed) {
    Text(DialogFont::kBold, 64, 160, 250, error_.empty() ? kGreen : kFire, error_.empty() ? "Saved" : "Not saved");
    Text(DialogFont::kRegular, 30, 160, 340, kDim,
         error_.empty() ? "The game uses this setup from now on. You can check the guitar again in Settings, System."
                        : "Reason: " + error_ + ". Press any button.");
    return !pressed && (!error_.empty() || Clock::now() - *ended_ < std::chrono::seconds(3));
  }

  rex::ui::IUISystem& ui_;
  rex::hid::IInputSystem& input_;
  ps5::GuitarModel offer_;
  Clock::time_point opened_ = Clock::now();
  uint16_t down_ = 0xFFFF;
  std::optional<Clock::time_point> ended_;
  std::string error_;
  ImDrawList* draw_ = nullptr;
  float scale_ = 1, left_ = 0, top_ = 0;
};

// The main thread's.
bool g_main_menu = false;

void Show(rex::ui::IUISystem& ui, ps5::GuitarModel offer) {
  g_shown = true;
  g_close = false;
  ui.PostTask([&ui, offer] { ui.AddDialog(std::make_unique<GuitarDialog>(ui, *g_input, offer)); });
}

}  // namespace

void Register(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input) {
  int32_t user = 0;
  if (const int result = sceUserServiceGetInitialUser(&user); result < 0) {
    REXLOG_WARN("[guitar check] no user (0x{:08X}): the setups are for everyone", unsigned(result));
    user = 0;
  }
  ps5::LoadGuitarSetups(SettingValue<std::filesystem::path>("app.user_root", {}) / "guitars", uint32_t(user),
                        SettingValue<std::filesystem::path>("app.log_root", {}));
  g_input = &input;
  g_ui.store(&ui, std::memory_order_release);
}

void Open() { g_asked = true; }

void OnMainMenu(bool free) { g_main_menu = free; }

void OnMainFrame() {
  rex::ui::IUISystem* const ui = g_ui.load(std::memory_order_acquire);
  if (!ui) return;
  if (g_shown) {
    // A song on its way (the phone, another player): it is not covered.
    if (settings_menu::OnMenu()) settings_menu::KeepMenu();
    else g_close = true;
    return;
  }
  if (g_asked) {
    if (ui->IsSettingsMenuOpen()) return;
    g_asked = false;
    if (settings_menu::OnMenu()) Show(*ui, {});
    return;
  }
  // The offer: on the main menu only, once it has been there for a moment with nothing over it.
  static Clock::time_point since;
  const Clock::time_point now = Clock::now();
  if (!g_main_menu || ui->IsExclusiveInputActive() || ui->IsPlayerPanelOpen()) {
    since = now;
    return;
  }
  if (now - since < std::chrono::seconds(1)) return;
  since = now;
  const ps5::GuitarModel guitar = ps5::NewGuitar();
  if (!guitar.name || !settings_menu::OnMenu()) return;
  ps5::GuitarAsked(guitar, false);  // once in a run, also if a song takes the screen before the answer
  REXLOG_INFO("[guitar check] offered for {}", guitar.name);
  Show(*ui, guitar);
}

}  // namespace ghwor::guitar_screen
