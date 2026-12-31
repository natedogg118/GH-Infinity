// import_screen - see import_screen.h. As controls_screen.cpp: the game's main thread decides when it may show, the UI thread
// draws it. The questions to game_import and song_manager read files on a drive that may sleep, so a thread asks them.
#include "import_screen.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <imgui.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>

#include "../game_import.h"
#include "../player_data.h"
#include "../settings_menu.h"
#include "../song_manager.h"
#include "stone_screen.h"

namespace ghwor::import_screen {
namespace {

using namespace stone;

std::atomic<rex::ui::IUISystem*> g_ui{nullptr};
rex::hid::IInputSystem* g_input = nullptr;  // set before g_ui
std::atomic<bool> g_asked{false}, g_shown{false}, g_close{false};

constexpr ImU32 kGood = IM_COL32(120, 214, 110, 255), kGold = IM_COL32(255, 196, 92, 255);

// --- The answers' JSON ---
struct Value {
  std::string text;  // a string, or a number, true, false and null as they are written
  std::vector<Value> list;
  std::map<std::string, Value, std::less<>> fields;

  const Value& operator[](std::string_view name) const {
    static const Value none;
    const auto it = fields.find(name);
    return it == fields.end() ? none : it->second;
  }
  bool Yes() const { return text == "true"; }
  double Number() const { return std::strtod(text.c_str(), nullptr); }
};
/** Reads what this program wrote itself. At anything else it stops, and the rest is empty. */
class Reader {
 public:
  explicit Reader(std::string_view text) : left_(text) {}
  Value Read(int depth = 0) {
    Value v;
    Space();
    if (left_.empty() || depth > 8) return left_ = {}, v;
    if (left_[0] == '"') return v.text = String(), v;
    if (left_[0] == '{' || left_[0] == '[') {
      const bool object = left_[0] == '{';
      left_.remove_prefix(1);
      for (Space(); !left_.empty() && left_[0] != '}' && left_[0] != ']'; Space()) {
        if (left_[0] == ',') {
          left_.remove_prefix(1);
          continue;
        }
        if (!object) {
          v.list.push_back(Read(depth + 1));
          continue;
        }
        if (left_[0] != '"') return left_ = {}, v;
        std::string name = String();
        Space();
        if (!left_.starts_with(':')) return left_ = {}, v;
        left_.remove_prefix(1);
        v.fields[std::move(name)] = Read(depth + 1);
      }
      if (!left_.empty()) left_.remove_prefix(1);
      return v;
    }
    const size_t end = std::min(left_.find_first_of(",}] \n"), left_.size());
    if (!end) return left_ = {}, v;
    v.text = left_.substr(0, end);
    left_.remove_prefix(end);
    return v;
  }

 private:
  void Space() { left_.remove_prefix(std::min(left_.find_first_not_of(" \n\r\t"), left_.size())); }
  std::string String() {
    std::string out;
    size_t i = 1;
    for (; i < left_.size() && left_[i] != '"'; ++i) {
      if (left_[i] == '\\' && i + 1 < left_.size()) {
        if (left_[++i] == 'u') {  // a control character
          out += ' ', i += 4;
          continue;
        }
      }
      out += left_[i];
    }
    left_.remove_prefix(std::min(i + 1, left_.size()));
    return out;
  }
  std::string_view left_;
};

// --- What is asked, on a thread of its own ---
struct Answers {
  std::mutex mutex;
  std::condition_variable changed;
  bool stop = false;                                       // the screen is closed
  std::vector<std::pair<std::string, std::string>> asked;  // the page's POSTs: path and body
  std::string refused;                                     // for the TV, when one was not taken
  Value imports, songs;
  int status = 0, version = 0;
};

const char* Refused(int status, const std::string& why) {
  return why == "busy"   ? "Another import is running"
         : why == "file" ? "The file is not there any more. Scan again first"
         : status == 503 ? "Imports did not start. Start the game again"
                         : "The PS5 could not do that";
}

void Ask(const std::shared_ptr<Answers>& a) {
  std::unique_lock lock(a->mutex);
  while (!a->stop) {
    std::vector<std::pair<std::string, std::string>> asked = std::move(a->asked);
    a->asked.clear();
    lock.unlock();
    std::string refused;
    for (const auto& [path, body] : asked) {
      const auto [status, answer] = game_import::Handle("POST", path, body);
      REXLOG_INFO("[import screen] {}: {}", path, status);
      if (status != 200) refused = Refused(status, Reader(answer).Read()["error"].text);
    }
    auto [status, text] = game_import::Handle("GET", "/imports", "");
    Value imports = Reader(text).Read(), songs = Reader(song_manager::Handle("GET", "/jobs", "").json).Read();
    const std::string& state = imports["job"]["state"].text;
    bool soon = imports["scanning"].Yes() || state == "converting" || state == "waiting";
    for (const Value& f : imports["files"].list) soon |= f["game"].text == "?";
    for (const Value& j : songs["jobs"].list) soon |= j["state"].text != "done" && j["state"].text != "failed";
    lock.lock();
    a->imports = std::move(imports), a->songs = std::move(songs), a->status = status, ++a->version;
    if (!refused.empty()) a->refused = std::move(refused);
    a->changed.wait_for(lock, std::chrono::milliseconds(soon ? 700 : 3000), [&] { return a->stop || !a->asked.empty(); });
  }
}

std::string Many(int n, const std::string& what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }
std::string Size(double bytes) {
  char out[32];
  if (bytes >= 1073741824.0) std::snprintf(out, sizeof out, "%.1f GB", bytes / 1073741824.0);
  else std::snprintf(out, sizeof out, "%.1f MB", bytes / 1048576.0);
  return out;
}

class ImportDialog final : public StoneDialog {
 public:
  ImportDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input) : StoneDialog(ui), input_(input) {
    Send("/imports/scan");
    std::thread(Ask, answers_).detach();
  }
  void OnClose() override {
    {
      std::lock_guard lock(answers_->mutex);
      answers_->stop = true;
    }
    answers_->changed.notify_all();
    g_shown = false;
  }

  bool Draw(ImGuiIO& io) override {
    if (g_close) return false;
    Begin(io);
    Take();
    ReadInput();
    if (!Act()) return false;
    Background(io);
    Tiles();
    Panel();
    Foot();
    if (confirm_ >= 0) Confirm(io);
    Toast();
    OpenOut(io);
    return true;
  }

 private:
  static constexpr int kScan = 0, kAdd = 1, kCancel = 2, kTileCount = 3;  // the focus: the tiles, then the rows
  static constexpr float kRow = 82;
  struct Line {
    std::string title, detail, state;
    ImU32 colour = kSoft;
    std::string path, game;  // a disc that can be imported
  };

  void Send(std::string path, std::string body = "") {
    {
      std::lock_guard lock(answers_->mutex);
      answers_->asked.emplace_back(std::move(path), std::move(body));
    }
    answers_->changed.notify_all();
  }

  static std::string Name(const Line& l) { return l.title + "\n" + l.detail; }
  /** The newest answers, as the lines on the screen. */
  void Take() {
    {
      std::unique_lock lock(answers_->mutex, std::try_to_lock);
      if (!lock || answers_->version == version_) return;
      version_ = answers_->version, status_ = answers_->status;
      imports_ = answers_->imports, songs_ = answers_->songs;
      if (!answers_->refused.empty()) Say(std::exchange(answers_->refused, {}));
    }
    const Value& job = imports_["job"];
    const std::string& state = job["state"].text;
    busy_ = state == "converting" || state == "waiting";
    reading_ = imports_["scanning"].Yes();
    restart_ = imports_["index"].Yes();
    fresh_ = 0;
    // The line that is selected stays selected.
    const std::string at = focus_ >= kTileCount && focus_ - kTileCount < int(lines_.size()) ? Name(lines_[size_t(focus_ - kTileCount)]) : "";
    lines_.clear();
    std::vector<Line> have;
    for (const Value& f : imports_["files"].list) {
      const bool there = f["have"].Yes(), dlc = !f["dlc"].text.empty();
      const std::string place = " · " + Size(f["bytes"].Number()) + (f["usb"].Yes() ? " · USB drive" : " · import folder");
      if (dlc) {
        fresh_ += !there;
        Line line{f["dlc"].text, f["name"].text + place, there ? "In the game" : "New", there ? kGood : kGold, "", ""};
        (there ? have : lines_).push_back(std::move(line));
        continue;
      }
      const Value& g = Game(f["game"].text);
      const std::string& name = g["name"].text;
      Line line{f["name"].text, (name.empty() ? "Disc image" : name) + place, "", kSoft, "", ""};
      reading_ |= f["game"].text == "?";
      if (f["game"].text == "?") line.state = "Reading…";
      else if (name.empty()) line.state = "Not a disc for import";
      else {
        line.path = f["path"].text, line.game = f["game"].text;
        if (busy_ && job["file"].text == line.path) line.state = "Importing…", line.colour = kGold;
        else if (!g["ready"].text.empty()) line.state = "Waits for a restart", line.colour = kGold;
        else if (g["have"].Yes()) line.state = "Imported", line.colour = kGood;
        else line.state = "Cross: import", line.colour = kGold;
      }
      lines_.push_back(std::move(line));
    }
    for (Line& l : have) lines_.push_back(std::move(l));
    for (const Value& j : songs_["jobs"].list) {  // added since the start: Rock Band packages, and the phone's songs
      const std::string &now = j["state"].text, &why = j["error"].text;
      lines_.push_back({j["title"].text, now == "failed" ? "Left out: " + why : "Song",
                        now == "done" ? "Ready to play" : now == "failed" ? "Not added" : "Converting…",
                        now == "done" ? kGood : now == "failed" ? kFire : kGold, "", ""});
    }
    for (const Value& g : imports_["games"].list) {
      const bool ready = !g["ready"].text.empty(), failed = g["failed"].Yes(), asked = g["asked"].text != "null";
      restart_ |= ready || asked;
      if (!g["have"].Yes() && !ready && !failed) continue;
      lines_.push_back({g["name"].text,
                        failed  ? "The converted files could not be put in place. Import the game again."
                        : ready ? "Imported game · " + g["ready"].text
                                : "Imported game",
                        failed  ? "Failed"
                        : ready ? "Ready for the next start"
                        : asked ? (g["asked"].Yes() ? "On after a restart" : "Off after a restart")
                        : g["on"].Yes() ? "On"
                                        : "Off",
                        failed ? kFire : ready || asked ? kGold : g["on"].Yes() ? kGood : kSoft, "", ""});
    }
    for (size_t i = 0; !at.empty() && i < lines_.size(); ++i) {
      if (Name(lines_[i]) == at) {
        focus_ = kTileCount + int(i);
        break;
      }
    }
    focus_ = std::min(focus_, kTileCount + int(lines_.size()) - 1);
  }
  const Value& Game(const std::string& id) const {
    static const Value none;
    for (const Value& g : imports_["games"].list) {
      if (g["id"].text == id) return g;
    }
    return none;
  }

  // --- Drawing ---
  /** Cut to `wide`, with dots. */
  std::string Fit(DialogFont font, float size, std::string text, float wide) {
    if (Width(font, size, text) <= wide) return text;
    while (!text.empty() && Width(font, size, text + "…") > wide) {
      do {
        text.pop_back();
      } while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80);
      if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
    }
    return text + "…";
  }
  void Select(const Rect& r, float round) {
    GlowEdge(r, kFire, round, 1.0f);
    Edge(r, C(IM_COL32(255, 226, 170, 255)), round, 4);
  }
  void Tiles() {
    const std::string names[] = {"Scan again", fresh_ ? "Add " + Many(fresh_, "new package") : "Add new packages", "Cancel import"};
    const bool can[] = {true, fresh_ > 0 && !busy_, busy_};
    for (int i = 0; i < kTileCount; ++i) {
      const Rect& r = kTiles[i];
      if (focus_ == i) {
        Cut(Lit(), kTiles[0], r);
        Select({r.x + 4, r.y + 4, r.w - 8, r.h - 8}, 8);
      }
      Lines(DialogFont::kBold, 28, r.cx(), r.cy(), can[i] ? kCream : focus_ == i ? kSoft : kSteel, names[i], 190);
    }
    int discs = 0, packages = 0, games = 0;
    for (const Value& f : imports_["files"].list) ++(f["dlc"].text.empty() ? discs : packages);
    for (const Value& g : imports_["games"].list) games += g["have"].Yes();
    const std::string counts[] = {Many(discs, "disc image"), Many(packages, "song package"), Many(games, "imported game")};
    for (int i = 0; i < 3; ++i) Text(DialogFont::kBold, 26, kPills[i].cx(), kPills[i].cy(), kSoft, counts[i], .5f);
    Text(DialogFont::kBold, 52, 1946, 86, kCream, "Import", 1);
  }
  /** The import that runs, or how the last one ended. Returns where the list begins. */
  float Status() {
    const Value& job = imports_["job"];
    const std::string& state = job["state"].text;
    if (state.empty()) return 244;
    const bool dlc = job["game"].text == "dlc";
    const int done = int(job["done"].Number()), songs = int(job["songs"].Number()), seconds = int(job["seconds"].Number());
    std::string text;
    ImU32 colour = kGood;
    if (busy_) {
      const float part = job["total"].Number() > 0 ? std::clamp(float(job["done"].Number() / job["total"].Number()), 0.0f, 1.0f) : 0.0f;
      const std::string percent = std::to_string(int(part * 100)) + " %";
      text = state == "waiting" ? "Waits until the song ends · " + percent
                                : percent + " · " + std::to_string(seconds / 60) + " min " + std::to_string(seconds % 60) + " s";
      colour = kCream;
      const Rect tube{376, 318, 1520, 24};
      Fill(tube, C(IM_COL32(4, 4, 4, 255)), 12);
      if (part > .01f) Fill({tube.x + 3, tube.y + 3, std::max(18.0f, (tube.w - 6) * part), 18}, C(IM_COL32(222, 66, 12, 255)), 9);
      Edge(tube, C(kSteel), 12, 3);
    } else if (state == "ready") {
      text = !dlc            ? "Converted. Start the game again to use it."
             : songs == done ? Many(done, "package") + " added. The songs show in the song list when they are converted."
                             : Many(done, "package") + " added. Start the game again to use them.";
    } else {
      text = state == "cancelled" ? "Cancelled." : "Not imported: " + job["error"].text + ".";
      colour = kFire;
    }
    const std::string& name = Game(job["game"].text)["name"].text;
    Text(DialogFont::kBold, 32, 376, 268, kCream, dlc ? "Song packages" : name);
    const float from = 376 + Width(DialogFont::kBold, 32, dlc ? "Song packages" : name) + 40;
    Text(DialogFont::kBold, 25, 1896, 268, colour, Fit(DialogFont::kBold, 25, text, 1896 - from), 1);
    if (!busy_) return 308;
    return 362;
  }
  void Panel() {
    Text(DialogFont::kBold, 28, 376, 195, kCap, reading_ ? "LOOKING FOR FILES…" : "DISCS, SONG PACKAGES AND IMPORTED GAMES");
    const float top = Status();
    const int room = int((924 - top) / kRow), count = int(lines_.size()), at = focus_ - kTileCount;
    if (!count) {
      const bool off = version_ && status_ != 200;
      Lines(DialogFont::kBold, 34, 1138, 440, kCream,
            off ? "Imports did not start. Start the game again." : !version_ || reading_ ? "Looking for files…" : "No disc images or song packages found.", 1300);
      if (!off) {
        Lines(DialogFont::kSemiBold, 27, 1138, 580, kSoft,
              "Put Xbox 360 disc images (.iso) or song packages (DLC or .rb3con) at the top level of a USB drive, not in a folder. "
              "Connect the drive to the PS5. Then select Scan again.", 1300);
        Lines(DialogFont::kSemiBold, 27, 1138, 720, kSoft, "Or copy them to " + Folder() + ".", 1300);
      }
      return;
    }
    if (at >= 0) first_ = std::clamp(first_, at - room + 1, at);
    first_ = std::clamp(first_, 0, std::max(0, count - room));
    for (int i = first_; i < std::min(count, first_ + room); ++i) {
      const Line& l = lines_[size_t(i)];
      const Rect r{366, top + float(i - first_) * kRow, 1540, kRow - 10};
      Fill(r, C(IM_COL32(48, 44, 40, 255), i == at ? .95f : .5f), 8);
      if (i == at) Select(r, 8);
      const float right = Width(DialogFont::kBold, 25, l.state) + 60;
      Text(DialogFont::kBold, 28, r.x + 24, r.y + 24, kCream, Fit(DialogFont::kBold, 28, l.title, r.w - right - 24));
      Text(DialogFont::kSemiBold, 21, r.x + 24, r.y + 53, kSoft, Fit(DialogFont::kSemiBold, 21, l.detail, r.w - right - 24));
      Text(DialogFont::kBold, 25, r.x + r.w - 24, r.cy(), l.colour, l.state, 1);
    }
    if (count > room) {  // how far the list is
      const float high = float(room) * kRow - 10, part = float(room) / float(count);
      Fill({1916, top, 8, high}, C(IM_COL32(48, 44, 40, 255)), 4);
      Fill({1916, top + high * float(first_) / float(count), 8, high * part}, C(kFire), 4);
    }
  }
  static std::string Folder() {
    const std::string folder = player_data::Folder().string();
    if (folder == "/app0") return "the game's folder PPSA99883/import";
    return folder + "/import";
  }
  void Foot() {
    if (restart_ && !busy_) Text(DialogFont::kBold, 27, 334, 980, kGold, "Close the game and start it again to use what is new.");
    else if (!lines_.empty() && imports_["files"].list.empty()) {
      Text(DialogFont::kBold, 27, 334, 980, kCream,
           Fit(DialogFont::kBold, 27, "No new files. Put .iso, DLC or .rb3con files at the top level of a USB drive, or in " + Folder() + ".", 1610));
    } else if (!lines_.empty()) Text(DialogFont::kBold, 27, 334, 980, kCream, "Files at the top level of a USB drive or in the import folder. You can play during an import.");
    if (toast_ <= 0) Text(DialogFont::kSemiBold, 23, 334, 1050, kSoft, "D-pad or strum bar   Move        Cross   Select        Circle   Close");
    Text(DialogFont::kBold, 27, kReset.cx(), kReset.cy(), kCream, "Circle: Close", .5f);
  }
  void Confirm(const ImGuiIO& io) {
    const Line& l = lines_[size_t(confirm_)];
    const Value& g = Game(l.game);
    draw_->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 170));
    const Rect r{400, 300, 1200, 520};
    Fill(r, C(IM_COL32(20, 18, 17, 255)), 12);
    StoneBox(r, kFire);
    Text(DialogFont::kBold, 40, 1000, 368, kCream, "Import " + g["name"].text + "?", .5f);
    std::string text = "The PS5 converts the disc. This takes some minutes. You can play meanwhile: the import waits during a song.";
    if (l.game == "gh3" || l.game == "gh2") text += " The songs need about 10 GB of free space. Songs that you have already stay as they are.";
    if (g["have"].Yes()) text += " You have this game already. The new import replaces it at the next start, and the old one moves to the folder import-replaced.";
    Lines(DialogFont::kSemiBold, 28, 1000, 560, kCream, text, 1060);
    Text(DialogFont::kBold, 30, 800, 760, kCream, "Cross: Import", .5f);
    Text(DialogFont::kBold, 30, 1200, 760, kCream, "Circle: Back", .5f);
  }

  // --- Input ---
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
    pressed_ = time_ > .3f ? uint16_t(down & ~down_) : uint16_t(0);  // not those held as the screen opens
    // Held up or down goes on through a long list.
    const uint16_t move = down & (kPadDPadUp | kPadDPadDown);
    held_ = move && move == (down_ & (kPadDPadUp | kPadDPadDown)) ? held_ + dt_ : 0;
    again_ = held_ > .5f;
    if (again_) pressed_ |= move, held_ -= .08f;
    down_ = down;
  }
  /** What was pressed. False: the screen closes. */
  bool Act() {
    using namespace rex::hid;
    const auto hit = [&](uint16_t button) { return (pressed_ & button) != 0; };
    if (confirm_ >= int(lines_.size()) || (confirm_ >= 0 && lines_[size_t(confirm_)].path != confirm_path_)) confirm_ = -1;
    if (confirm_ >= 0) {
      if (hit(kPadA)) Send("/imports/start", confirm_path_), Say("The import starts");
      if (hit(kPadA) || hit(kPadB)) confirm_ = -1;
      return true;
    }
    if (hit(kPadB)) return false;
    const int count = kTileCount + int(lines_.size());
    if (const int dy = hit(kPadDPadDown) - hit(kPadDPadUp)) {
      const int next = focus_ + dy;
      if (next >= 0 && next < count) focus_ = next;
      else if (!again_) focus_ = (next + count) % count;  // a held direction stops at the end
    } else if (hit(kPadDPadLeft) && focus_ >= kTileCount) {
      focus_ = kScan;
    } else if (hit(kPadDPadRight) && focus_ < kTileCount && !lines_.empty()) {
      focus_ = kTileCount + std::min(first_, int(lines_.size()) - 1);
    } else if (hit(kPadA)) {
      if (focus_ == kScan) Send("/imports/scan"), Say("Looking for files");
      else if (focus_ == kAdd) Add();
      else if (focus_ == kCancel) {
        if (busy_) Send("/imports/cancel");
        Say(busy_ ? "The import stops" : "No import is running");
      } else if (const Line& l = lines_[size_t(focus_ - kTileCount)]; !l.path.empty()) {
        if (busy_) Say("Another import is running");
        else confirm_ = focus_ - kTileCount, confirm_path_ = l.path;
      } else if (l.state == "New") {
        Say("Select Add new packages on the left");
      }
    }
    return true;
  }
  void Add() {
    if (busy_) return Say("Another import is running");
    if (!fresh_) return Say("There are no new packages");
    Send("/imports/dlc");
    Say("Adding " + Many(fresh_, "package"));
  }

  rex::hid::IInputSystem& input_;
  std::shared_ptr<Answers> answers_ = std::make_shared<Answers>();  // the thread's too, which may end after the screen
  Value imports_, songs_;
  std::vector<Line> lines_;
  int version_ = 0, status_ = 0, focus_ = 0, first_ = 0, fresh_ = 0, confirm_ = -1;
  bool busy_ = false, reading_ = false, restart_ = false, again_ = false;
  std::string confirm_path_;
  uint16_t down_ = 0xFFFF, pressed_ = 0;
  float held_ = 0;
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
  static bool back = false;  // only the main thread
  if (g_shown) {
    // A song on its way (the phone, another player): it is not covered.
    if (settings_menu::OnMenu()) settings_menu::KeepMenu();
    else g_close = true;
    back = !g_close;
    return;
  }
  if (std::exchange(back, false) && settings_menu::OnMenu()) settings_menu::OpenAt("system");
  if (!g_asked || ui->IsSettingsMenuOpen()) return;
  g_asked = false;
  if (!settings_menu::OnMenu()) return;
  g_shown = true;
  g_close = false;
  REXLOG_INFO("[import screen] opens");
  ui->PostTask([ui] { ui->AddDialog(std::make_unique<ImportDialog>(*ui, *g_input)); });
}

}  // namespace ghwor::import_screen
