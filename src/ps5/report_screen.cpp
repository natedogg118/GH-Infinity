// report_screen - see report_screen.h. As import_screen.cpp: the game's main thread decides when it may show, the UI thread
// draws it. The report is made on a thread of its own, for it writes a file.
#include "report_screen.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <imgui.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>

#include "../problem_report.h"
#include "../qr_code.h"
#include "../settings_menu.h"
#include "../settings_table.h"
#include "../web_settings.h"
#include "problem_watch.h"
#include "stone_screen.h"

namespace ghwor::report_screen {
namespace {

using namespace stone;

constexpr const char* kAsk = "ghwor.report_ask";
constexpr size_t kCodeBytes = 425;  // 69 squares: a phone reads it from the couch

std::atomic<rex::ui::IUISystem*> g_ui{nullptr};
rex::hid::IInputSystem* g_input = nullptr;  // set before g_ui
std::atomic<bool> g_asked{false}, g_shown{false}, g_close{false};

bool Asks() {
  const settings_table::Row* const row = settings_table::Find(kAsk);
  return !row || web_settings::Read(*row) != "false";
}
void SetAsks(bool on) {
  if (const settings_table::Row* const row = settings_table::Find(kAsk)) web_settings::Write(*row, on ? "true" : "false");
}

struct Made {
  std::mutex mutex;
  int version = 0;
  std::string text, place, what;
  bool song = false;  // there is one to add
  qr_code::Code code;
};
void Make(const std::shared_ptr<Made>& made, bool with_song, bool save) {
  std::thread([made, with_song, save] {
    const problem_report::Facts facts = problem_watch::Collect();
    const problem_report::Report report = problem_report::Make(facts, with_song);
    qr_code::Code code = qr_code::MakeLong(problem_report::Url(report, kCodeBytes));
    std::string text = problem_report::Text(report), place = save ? problem_watch::Save(report) : "";
    std::lock_guard lock(made->mutex);
    made->text = std::move(text), made->code = std::move(code), made->what = report.what;
    made->song = facts.last.Bad() && !facts.last.song.empty();
    if (save) made->place = std::move(place);
    ++made->version;
  }).detach();
}

class ReportDialog final : public StoneDialog {
 public:
  ReportDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, bool ask, bool start) : StoneDialog(ui), input_(input), ask_(ask), start_(start) {
    Make(made_, false, !ask);
    if (!ask) problem_watch::Reported();
  }
  void OnClose() override { g_shown = false; }
  bool NeedsContinuousPaint() const override { return start_; }  // no game draws frames yet

  bool Draw(ImGuiIO& io) override {
    if (Frame(io)) return true;
    g_shown = false;
    return false;
  }

 private:
  bool Frame(ImGuiIO& io) {
    if (g_close) return false;
    Begin(io);
    Take();
    ReadInput();
    if (!(ask_ ? ActAsk() : Act())) return false;
    if (ask_) {
      Ask(io);
      return true;
    }
    Background(io);
    Tiles();
    Panel();
    Toast();
    OpenOut(io);
    return true;
  }

  static constexpr int kSong = 0, kQuestion = 1, kClose = 2;
  static constexpr int kRows = 24;
  static constexpr float kWide = 800;

  void Take() {
    std::unique_lock lock(made_->mutex, std::try_to_lock);
    if (!lock || made_->version == version_) return;
    version_ = made_->version;
    place_ = made_->place, what_ = made_->what, has_song_ = made_->song, code_ = made_->code;
    lines_.clear();
    std::string line;
    for (const char c : made_->text) {
      if (c == '\n') Wrap(std::exchange(line, {}));
      else line += c;
    }
  }
  /** A line of the report, in as many as the panel's width needs. */
  void Wrap(const std::string& text) {
    std::string line;
    for (size_t at = 0; at < text.size();) {
      const size_t end = std::min(text.find(' ', at), text.size());
      const std::string word = text.substr(at, end - at), longer = line.empty() ? word : line + " " + word;
      if (!line.empty() && Width(DialogFont::kSemiBold, 22, longer) > kWide) lines_.push_back(line), line = "    " + word;
      else line = longer;
      at = end + 1;
    }
    lines_.push_back(line);
  }

  void Select(const Rect& r, float round) {
    GlowEdge(r, kFire, round, 1.0f);
    Edge(r, C(IM_COL32(255, 226, 170, 255)), round, 4);
  }

  // --- The question ---
  void Ask(const ImGuiIO& io) {
    alpha_ = Ease(time_ / 0.3f);
    draw_->AddRectFilled({0, 0}, io.DisplaySize, C(IM_COL32(0, 0, 0, 190)));
    const Rect r{420, 270, 1160, 590};
    Fill(r, C(IM_COL32(20, 18, 17, 255)), 12);
    StoneBox(r, kFire);
    Text(DialogFont::kBold, 42, 1000, 345, kCream, "Something went wrong last time", .5f);
    Lines(DialogFont::kBold, 30, 1000, 430, kFire, what_, 1040);
    Lines(DialogFont::kSemiBold, 27, 1000, 560, kCream,
          "A report helps to repair it. You see the whole report first, and you send it yourself with your phone. Reports on GitHub are public. The game sends nothing by itself.", 1000);
    const char* const names[] = {"Report", "Not now", "Do not ask again"};
    for (int i = 0; i < 3; ++i) {
      const Rect b{470 + float(i) * 360, 690, 340, 90};
      Fill(b, C(focus_ == i ? IM_COL32(150, 48, 14, 255) : IM_COL32(48, 44, 40, 255)), 10);
      if (focus_ == i) Select(b, 10);
      Text(DialogFont::kBold, 29, b.cx(), b.cy(), kCream, names[i], .5f);
    }
    Text(DialogFont::kSemiBold, 23, 1000, 822, kSoft, "Later: Settings, System, Report a problem", .5f);
  }
  bool ActAsk() {
    using namespace rex::hid;
    if (Hit(kPadB)) return problem_watch::Asked(), false;
    // A guitar's strum bar is up and down.
    if (Hit(kPadDPadRight) || Hit(kPadDPadDown)) focus_ = (focus_ + 1) % 3;
    if (Hit(kPadDPadLeft) || Hit(kPadDPadUp)) focus_ = (focus_ + 2) % 3;
    if (!Hit(kPadA)) return true;
    problem_watch::Asked();
    REXLOG_INFO("[problem report] the player's answer: {}", focus_);
    if (focus_ == 2) SetAsks(false);
    if (focus_ != 0) return false;
    ask_ = false, focus_ = kClose, time_ = 0;
    problem_watch::Reported();
    Make(made_, false, true);
    return true;
  }

  // --- The report ---
  void Tiles() {
    const std::string names[] = {!has_song_ ? "No song to add" : with_song_ ? "Take the song's name out" : "Add the song's name",
                                 asks_ ? "Ask after a crash: on" : "Ask after a crash: off", "Close"};
    for (int i = 0; i < 3; ++i) {
      const Rect& r = kTiles[i];
      if (focus_ == i) {
        Cut(Lit(), kTiles[0], r);
        Select({r.x + 4, r.y + 4, r.w - 8, r.h - 8}, 8);
      }
      Lines(DialogFont::kBold, 27, r.cx(), r.cy(), i != kSong || has_song_ ? kCream : focus_ == i ? kSoft : kSteel, names[i], 190);
    }
    Text(DialogFont::kBold, 48, 1946, 86, kCream, "Report a problem", 1);
  }
  void Panel() {
    Text(DialogFont::kBold, 26, 376, 195, kCap, "THE WHOLE REPORT");
    const int count = int(lines_.size());
    first_ = std::clamp(first_, 0, std::max(0, count - kRows));
    for (int i = first_; i < std::min(count, first_ + kRows); ++i) {
      Text(i ? DialogFont::kSemiBold : DialogFont::kBold, 22, 376, 244 + float(i - first_) * 29.5f, i ? kSoft : kCream, lines_[size_t(i)]);
    }
    if (count > kRows) {
      const float top = 232, high = 700, part = float(kRows) / float(count);
      Fill({1206, top, 8, high}, C(IM_COL32(48, 44, 40, 255)), 4);
      Fill({1206, top + high * float(first_) / float(count), 8, high * part}, C(kFire), 4);
    }
    if (!version_) Text(DialogFont::kBold, 30, 376, 300, kCream, "Making the report…");

    if (code_.size) {
      // Whole pixels, and four light squares around it, as a reader needs.
      const float unit = std::max(1.0f, std::floor(640 * scale_ / float(code_.size + 8))), side = unit * float(code_.size + 8);
      const ImVec2 middle = At(1564, 560), at{std::floor(middle.x - side / 2), std::floor(middle.y - side / 2)};
      draw_->AddRectFilled(at, {at.x + side, at.y + side}, C(IM_COL32(255, 255, 255, 255)));
      const ImDrawListFlags flags = draw_->Flags;
      draw_->Flags &= ~ImDrawListFlags_AntiAliasedFill;
      for (const auto& [x, y, w, h] : code_.rectangles) {
        const ImVec2 from{at.x + unit * float(x + 4), at.y + unit * float(y + 4)};
        draw_->AddRectFilled(from, {from.x + unit * float(w), from.y + unit * float(h)}, C(IM_COL32(0, 0, 0, 255)));
      }
      draw_->Flags = flags;
    }
    Text(DialogFont::kBold, 26, 1564, 195, kCap, "SCAN IT WITH YOUR PHONE", .5f);
    Lines(DialogFont::kSemiBold, 25, 1564, 886, kCream, "GitHub opens filled in. Reports are public, with your GitHub name.", 680);
    if (toast_ <= 0) {
      Text(DialogFont::kSemiBold, 24, 334, 1000, kSoft,
           place_.empty() ? "The full report is also on the phone page: Settings, System, Report a problem." : "Full report: phone page, Settings, System. Also the file " + place_);
      Text(DialogFont::kSemiBold, 23, 334, 1050, kSoft, "Up and down   Select or read on        Cross   Change        Circle   Close");
    }
    Text(DialogFont::kBold, 27, kReset.cx(), kReset.cy(), kCream, "Circle: Close", .5f);
  }
  bool Act() {
    using namespace rex::hid;
    if (Hit(kPadB) || (Hit(kPadA) && focus_ == kClose)) return false;
    const int dy = Hit(kPadDPadDown) - Hit(kPadDPadUp), last = std::max(0, int(lines_.size()) - kRows);
    // Down past the last tile reads on in the report, up comes back.
    if (dy > 0) {
      if (focus_ < kClose) ++focus_;
      else first_ = std::min(first_ + 4, last);
    } else if (dy < 0) {
      if (first_ > 0) first_ = std::max(0, first_ - 4);
      else focus_ = std::max(0, focus_ - 1);
    }
    if (Hit(kPadA) && focus_ == kSong) {
      if (!has_song_) return Say("No song was playing"), true;
      with_song_ = !with_song_;
      Make(made_, with_song_, true);
    } else if (Hit(kPadA) && focus_ == kQuestion) {
      SetAsks(asks_ = !asks_);
    }
    return true;
  }

  // --- Input ---
  bool Hit(uint16_t button) const { return (pressed_ & button) != 0; }
  void ReadInput() {
    using namespace rex::hid;
    uint16_t down = 0;
    for (rex::u32 user = 0; user < IInputSystem::kMaxUsers; ++user) {
      const auto state = input_.GetStateForUI(user);
      if (!state) continue;
      down |= state->buttons;
      if (state->thumb_ly > 20000) down |= kPadDPadUp;
      if (state->thumb_ly < -20000) down |= kPadDPadDown;
      if (state->thumb_lx > 20000) down |= kPadDPadRight;
      if (state->thumb_lx < -20000) down |= kPadDPadLeft;
    }
    pressed_ = time_ > .5f ? uint16_t(down & ~down_) : uint16_t(0);  // not those held as the screen opens
    down_ = down;
  }

  rex::hid::IInputSystem& input_;
  std::shared_ptr<Made> made_ = std::make_shared<Made>();  // the thread's too, which may end after the screen
  std::vector<std::string> lines_;
  std::string place_, what_;
  qr_code::Code code_;
  int version_ = 0, focus_ = 0, first_ = 0;
  bool ask_, start_, asks_ = Asks(), has_song_ = false, with_song_ = false;
  uint16_t down_ = 0xFFFF, pressed_ = 0;
};

}  // namespace

void Register(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input) {
  g_input = &input;
  g_ui.store(&ui, std::memory_order_release);
}

void Open() { g_asked = true; }
bool Shown() { return g_shown; }

std::unique_ptr<rex::ui::IDialog> AtStart(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input) {
  if (!problem_watch::StartFailed() || !Asks()) return nullptr;
  g_shown = true;
  g_close = false;
  return std::make_unique<ReportDialog>(ui, input, true, true);
}

void OnMainFrame() {
  rex::ui::IUISystem* const ui = g_ui.load(std::memory_order_acquire);
  if (!ui) return;
  static bool back = false, from_settings = false;  // only the main thread
  static int calm = 0;
  if (g_shown) {
    // A song on its way (the phone, another player): it is not covered.
    if (settings_menu::OnMenu()) settings_menu::KeepMenu();
    else g_close = true;
    back = !g_close && from_settings;
    return;
  }
  if (std::exchange(back, false) && settings_menu::OnMenu()) settings_menu::OpenAt("system");
  const bool asked = g_asked;
  if (!asked && !problem_watch::Fresh()) return;
  if (ui->IsSettingsMenuOpen() || ui->IsExclusiveInputActive() || !settings_menu::OnMenu()) {
    calm = 0;
    if (asked && !ui->IsSettingsMenuOpen()) g_asked = false;
    return;
  }
  if (!asked) {
    if (++calm < 240) return;  // the main menu has come to rest
    if (!Asks()) return problem_watch::Asked();
  }
  g_asked = false, calm = 0, from_settings = asked;
  g_shown = true;
  g_close = false;
  if (asked) problem_notes::Now(problem_notes::Did::kReport);
  REXLOG_INFO("[problem report] the screen opens{}", asked ? "" : " with the question");
  ui->PostTask([ui, asked] { ui->AddDialog(std::make_unique<ReportDialog>(*ui, *g_input, !asked, false)); });
}

}  // namespace ghwor::report_screen
