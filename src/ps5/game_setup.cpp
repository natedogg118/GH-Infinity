// game_setup - see game_setup.h.
#include "../game_setup.h"

#include <pthread.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <mutex>
#include <system_error>

#include "game.h"
#include "iso.h"
#include "menu_patch.h"

namespace ghwor::game_setup {

namespace fs = std::filesystem;
namespace disc = launcher::game;

namespace {

constexpr size_t kBlock = size_t(8) << 20;

std::mutex g_mutex;
std::condition_variable g_changed;
Places g_places;
void (*g_log)(const std::string&) = nullptr;
Status g_status;
std::chrono::steady_clock::time_point g_begin;
bool g_install = false, g_running = false, g_ended = false;
std::atomic<bool> g_stop{false};

void Say(const std::string& text) {
  if (g_log) g_log("[setup] " + text);
}
std::string Text(const fs::path& p) {
  const std::u8string s = p.u8string();
  return {s.begin(), s.end()};
}
fs::path Path(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
bool Same(std::string a, std::string b) {
  const auto low = [](std::string& s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); }); };
  low(a), low(b);
  return a == b;
}

struct Failure {
  std::string text;
};

Kind Look(const fs::path& path, iso::Image& image) {
  switch (iso::Read(path, image)) {
    case iso::Status::kOk: break;
    case iso::Status::kNotXdvdfs: return Kind::kNoDisc;
    default: return Kind::kDamaged;
  }
  const auto program = std::find_if(image.files.begin(), image.files.end(), [](const iso::File& f) { return Same(f.path, disc::kDiscExecutable); });
  if (program == image.files.end()) return Kind::kNoDisc;
  std::vector<uint8_t> bytes;
  if (!iso::ReadFile(path, *program, bytes)) return Kind::kDamaged;
  if (iso::XexTitleId(bytes) != disc::kTitleId) return Kind::kOtherGame;
  return iso::Crc32(bytes.data(), bytes.size()) == disc::kExecutableCrc32 ? Kind::kGood : Kind::kOtherVersion;
}

/** The images that are there now. One that was there before, with the same size, is not read again. */
void Scan() {
  std::vector<Image> found, before;
  {
    std::lock_guard lock(g_mutex);
    before = g_status.images;
  }
  std::error_code ec;
  fs::create_directories(g_places.import, ec);
  for (int drive = -1; drive < int(g_places.drives.size()); ++drive) {
    std::error_code gone;  // no such drive
    for (fs::directory_iterator it(drive < 0 ? g_places.import : g_places.drives[size_t(drive)], gone), end; !gone && it != end; it.increment(gone)) {
      std::error_code no;
      const std::string name = Text(it->path().filename());
      if (name.starts_with('.') || !Same(Text(it->path().extension()), ".iso") || !it->is_regular_file(no) || no) continue;
      Image image{it->path(), uint64_t(it->file_size(no)), drive >= 0, Kind::kLooking};
      for (const Image& b : before) {
        if (b.path == image.path && b.bytes == image.bytes) image.kind = b.kind;
      }
      found.push_back(std::move(image));
    }
  }
  std::sort(found.begin(), found.end(), [](const Image& a, const Image& b) { return a.path < b.path; });
  {
    std::lock_guard lock(g_mutex);
    g_status.images = found;
  }
  for (size_t i = 0; i < found.size(); ++i) {
    if (found[i].kind != Kind::kLooking) continue;
    if (g_stop) return;
    iso::Image image;
    const Kind kind = Look(found[i].path, image);
    Say(Text(found[i].path) + ": kind " + std::to_string(int(kind)));
    std::lock_guard lock(g_mutex);
    g_status.images[i].kind = kind;
  }
}

void Extract(const fs::path& path) {
  iso::Image image;
  if (Look(path, image) != Kind::kGood) throw Failure{"The disc image is not there any more."};
  // The disc's program last; the others as they lie on the disc.
  std::stable_sort(image.files.begin(), image.files.end(), [](const iso::File& a, const iso::File& b) {
    const bool x = Same(a.path, disc::kDiscExecutable), y = Same(b.path, disc::kDiscExecutable);
    return x != y ? y : a.offset < b.offset;
  });
  {
    std::lock_guard lock(g_mutex);
    g_status.total = image.total_bytes;
  }
  std::ifstream in(path, std::ios::binary);
  std::vector<char> block(kBlock);
  std::error_code ec;
  uint64_t done = 0;
  int kept = 0;
  const auto progress = [&](uint64_t more) {
    done += more;
    std::lock_guard lock(g_mutex);
    g_status.done = done;
  };
  for (const std::string& d : image.directories) fs::create_directories(g_places.assets / Path(d), ec);
  for (const iso::File& file : image.files) {
    const fs::path to = g_places.assets / Path(file.path);
    if (const uint64_t there = fs::file_size(to, ec); !ec && there == file.size) {
      progress(file.size), ++kept;
      continue;
    }
    fs::path part = to;
    part += ".part";
    fs::create_directories(to.parent_path(), ec);
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    in.clear();
    in.seekg(std::streamoff(file.offset));
    std::string error;
    for (uint64_t left = file.size; left && error.empty();) {
      if (g_stop) error = "stopped";
      const auto n = std::streamsize(std::min<uint64_t>(left, block.size()));
      if (error.empty() && !in.read(block.data(), n)) error = "The disc image cannot be read. Is the drive still connected?";
      if (error.empty() && !out.write(block.data(), n)) error = "The files cannot be written. Is the drive full?";
      left -= uint64_t(n);
      if (error.empty()) progress(uint64_t(n));
    }
    out.close();
    if (error.empty() && (!out || fs::file_size(part, ec) != file.size || ec)) error = "The files cannot be written. Is the drive full?";
    if (error.empty()) fs::rename(part, to, ec);
    if (error.empty() && ec) error = "The files cannot be written.";
    if (!error.empty()) {
      fs::remove(part, ec);
      throw Failure{error};
    }
  }
  Say(std::to_string(image.files.size()) + " files, " + std::to_string(kept) + " of them there before");
}

bool FilesMissing(const fs::path& assets) {
  std::error_code ec;
  return !fs::exists(assets / disc::kDiscExecutable, ec);
}

void MakeMenus() {
  if (!menu_patch::Needed(g_places.patch, g_places.mods)) return;
  Say("the menus");
  const std::string error = menu_patch::Apply(g_places.patch, g_places.assets, g_places.mods, [](int done, int total) {
    std::lock_guard lock(g_mutex);
    g_status.menus = true, g_status.done = uint64_t(done), g_status.total = uint64_t(total);
  }, g_stop);
  if (!error.empty()) throw Failure{"The menus were not made: " + error};
}

void* Worker(void*) {
  for (;;) {
    bool install = false;
    fs::path from;
    {
      std::lock_guard lock(g_mutex);
      if (g_stop) break;
      if (g_install) {
        for (const Image& i : g_status.images) {
          if (i.kind == Kind::kGood && from.empty()) from = i.path;
        }
        install = true;
      }
    }
    std::string error;
    try {
      if (install) {
        if (FilesMissing(g_places.assets)) Say("from " + Text(from)), Extract(from);
        MakeMenus();
      } else {
        Scan();
      }
    } catch (const Failure& e) {
      error = e.text;
    } catch (const std::exception& e) {
      error = std::string("The drive did not answer. (") + e.what() + ")";
    }
    std::unique_lock lock(g_mutex);
    if (install) {
      g_install = false;
      g_status.seconds = int(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g_begin).count());
      g_status.state = error.empty() ? Status::State::kDone : Status::State::kFailed;
      g_status.error = error;
      Say(error.empty() ? "done in " + std::to_string(g_status.seconds) + " s" : error);
      if (error.empty()) break;
      g_status.images.clear();  // looked at again: the drive may be another
    } else if (!error.empty()) {
      Say(error);
    }
    if (!g_stop && !g_install) g_changed.wait_for(lock, std::chrono::seconds(3), [] { return g_install || g_stop.load(); });
  }
  std::lock_guard lock(g_mutex);
  g_ended = true;
  g_changed.notify_all();
  return nullptr;
}

}  // namespace

bool Needed(const Places& places) { return FilesMissing(places.assets) || menu_patch::Needed(places.patch, places.mods); }

void Start(const Places& places, void (*log)(const std::string&)) {
  std::lock_guard lock(g_mutex);
  if (g_running) return;
  g_places = places, g_log = log, g_status = {}, g_ended = false, g_stop = false;
  g_install = !FilesMissing(places.assets);  // only the menus
  if (g_install) g_status.state = Status::State::kInstalling, g_begin = std::chrono::steady_clock::now();
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, size_t(2) << 20);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_t thread;
  g_running = pthread_create(&thread, &attr, Worker, nullptr) == 0;
  pthread_attr_destroy(&attr);
}

Status Get() {
  std::lock_guard lock(g_mutex);
  Status s = g_status;
  if (s.state == Status::State::kInstalling) {
    s.seconds = int(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g_begin).count());
  }
  return s;
}

bool Install() {
  std::lock_guard lock(g_mutex);
  if (g_install || g_status.state == Status::State::kDone) return false;
  if (FilesMissing(g_places.assets) && std::none_of(g_status.images.begin(), g_status.images.end(), [](const Image& i) { return i.kind == Kind::kGood; })) return false;
  g_status.state = Status::State::kInstalling;
  g_status.error.clear(), g_status.done = g_status.total = 0, g_status.menus = false;
  g_begin = std::chrono::steady_clock::now();
  g_install = true;
  g_changed.notify_all();
  return true;
}

void Stop() {
  std::unique_lock lock(g_mutex);
  if (!g_running) return;
  g_stop = true;
  g_changed.notify_all();
  g_changed.wait_for(lock, std::chrono::seconds(10), [] { return g_ended; });
  g_running = false;
}

}  // namespace ghwor::game_setup
