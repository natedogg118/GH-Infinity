// gh3_songs - see gh3_songs.h.
#include "gh3_songs.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <stdexcept>
#include <tuple>

#include "gh_formats.h"

namespace gh3_songs {

namespace fs = std::filesystem;

namespace {

using Bytes = std::vector<uint8_t>;
constexpr int kResolution = 480;
constexpr double kStep = 2.95;  // hammer_on_measure_scale: a natural HOPO is a note within a beat / 2.95 of the one before
constexpr std::array<std::pair<const char*, const char*>, 4> kLevels{
    {{"easy", "Easy"}, {"medium", "Medium"}, {"hard", "Hard"}, {"expert", "Expert"}}};

struct Facts {
  const char *folder, *album, *genre, *track;
};
constexpr Facts kFacts[] = {
#include "gh3_song_facts.inc"
#include "gha_song_facts.inc"
};

uint32_t Key(std::string_view s) {  // CRC-32 of the lower-case name, without the final inversion
  uint32_t crc = 0xFFFFFFFF;
  for (const char c : s) {
    crc ^= uint8_t(std::tolower(static_cast<unsigned char>(c)));
    for (int i = 0; i < 8; ++i) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0);
  }
  return crc;
}

uint32_t U32(const Bytes& b, size_t at) {
  if (at + 4 > b.size() || at + 4 < at) throw std::runtime_error("a damaged file");
  return uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | b[at + 3];
}
uint32_t Little(const Bytes& b, size_t at, int bytes = 4) {
  if (at + size_t(bytes) > b.size()) throw std::runtime_error("a damaged sound bank");
  uint32_t v = 0;
  for (int i = bytes; i-- > 0;) v = v << 8 | b[at + size_t(i)];
  return v;
}

/** The files in a pak, their bytes from its .pab when it has one. */
std::vector<std::pair<uint32_t, Bytes>> Pak(const launcher::SourceFiles& disc, const std::string& name) {
  const auto read = [&](const std::string& path) {
    const std::optional<Bytes> raw = disc.Read(path);
    if (!raw) throw std::runtime_error(path + " is not on the disc");
    Bytes out = gh::InflateRaw(*raw);
    if (out.empty()) throw std::runtime_error(path + " is damaged");
    return out;
  };
  const Bytes p = read(name + ".pak.xen");
  struct Entry {
    uint32_t kind;
    size_t at, size;
  };
  std::vector<Entry> entries;
  for (size_t o = 0; o + 32 <= p.size();) {
    const uint32_t kind = U32(p, o);
    if (kind == Key(".last") || kind == Key("last")) break;
    entries.push_back({kind, U32(p, o + 4) + o, U32(p, o + 8)});
    o += 32 + (U32(p, o + 28) & 32 ? 160 : 0);
  }
  const bool apart = disc.Exists(name + ".pab.xen");
  const Bytes pab = apart ? read(name + ".pab.xen") : Bytes();
  const Bytes& body = apart ? pab : p;
  size_t first = 0;
  if (apart && !entries.empty()) first = std::min_element(entries.begin(), entries.end(), [](auto& a, auto& b) { return a.at < b.at; })->at;
  std::vector<std::pair<uint32_t, Bytes>> out;
  for (const Entry& e : entries) {
    const size_t at = std::min(e.at - first, body.size());
    out.emplace_back(e.kind, Bytes(body.begin() + ptrdiff_t(at), body.begin() + ptrdiff_t(at + std::min(e.size, body.size() - at))));
  }
  return out;
}

std::map<uint32_t, uint32_t> Globals(const Bytes& b) {
  std::map<uint32_t, uint32_t> out;
  if (b.size() <= 40) return out;
  for (size_t o = 28; o + 20 <= b.size();) {
    if (U32(b, o) >> 16 == 0x20 && std::memcmp(&b[o + 8], &b[36], 4) == 0) {
      out[U32(b, o + 4)] = U32(b, o + 12);
      o += 20;
    } else {
      o += 4;
    }
  }
  return out;
}

/** An array's words: the numbers, or the places of the arrays in it. */
std::vector<uint32_t> Words(const Bytes& b, size_t at) {
  const uint32_t kind = U32(b, at), n = U32(b, at + 4);
  if (kind == 0x10000 || !n) return {};
  if (n == 1) return {U32(b, at + 8)};
  const size_t from = U32(b, at + 8);
  if (n > b.size() / 4) throw std::runtime_error("a damaged file");
  std::vector<uint32_t> out(n);
  for (size_t i = 0; i < n; ++i) out[i] = U32(b, from + 4 * i);
  return out;
}

void AppendUtf8(std::string& out, uint32_t c) {
  if (c < 0x80) out += char(c);
  else if (c < 0x800) out += char(0xC0 | c >> 6), out += char(0x80 | (c & 63));
  else out += char(0xE0 | c >> 12), out += char(0x80 | (c >> 6 & 63)), out += char(0x80 | (c & 63));
}

struct Item {
  uint32_t kind = 0, value = 0;
  std::string text;
};
/** `order`: the keys as the disc has them. */
std::map<uint32_t, Item> Struct(const Bytes& b, size_t at, std::vector<uint32_t>* order = nullptr) {
  std::map<uint32_t, Item> out;
  size_t o = U32(b, at + 4);
  for (int guard = 0; o && guard < 100000; ++guard) {
    Item item{U32(b, o), U32(b, o + 8), {}};
    if (item.kind == 0x830000) {
      for (size_t i = item.value; i < b.size() && b[i]; ++i) AppendUtf8(item.text, b[i]);
    } else if (item.kind == 0x840000) {
      for (size_t i = item.value; i + 1 < b.size() && (b[i] || b[i + 1]); i += 2) AppendUtf8(item.text, uint32_t(b[i]) << 8 | b[i + 1]);
      for (size_t i; (i = item.text.find("\\L")) != std::string::npos;) item.text.erase(i, 2);
    }
    const uint32_t key = U32(b, o + 4);
    o = U32(b, o + 12);
    if (order && !out.contains(key)) order->push_back(key);
    out[key] = std::move(item);
  }
  return out;
}

std::string Trim(std::string s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  size_t i = 0;
  while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
  return s.substr(i);
}

/** Every song's properties by its name on the disc. */
std::map<std::string, std::map<uint32_t, Item>> SongList(const launcher::SourceFiles& disc) {
  std::map<std::string, std::map<uint32_t, Item>> out;
  for (const auto& [kind, b] : Pak(disc, "DATA/COMPRESSED/PAK/qb")) {
    const std::map<uint32_t, uint32_t> g = Globals(b);
    const auto list = g.find(Key("permanent_songlist_props"));
    if (list == g.end()) continue;
    std::vector<uint32_t> order;
    const std::map<uint32_t, Item> all = Struct(b, list->second, &order);
    for (const uint32_t key : order) {  // two have the name of Cult of Personality: the last one counts
      const Item& item = all.at(key);
      if (item.kind != 0x8A0000) continue;
      std::map<uint32_t, Item> song = Struct(b, item.value);
      std::string name = song[Key("name")].text;
      std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
      if (!name.empty()) out[name] = std::move(song);
    }
  }
  return out;
}

struct Note {
  int32_t ms, length;
  uint32_t frets;
  bool hopo;
};

class Chart {
 public:
  Chart(const launcher::SourceFiles& disc, std::string name, double step) : name_(std::move(name)), step_(step) {
    for (auto& [kind, bytes] : Pak(disc, "DATA/COMPRESSED/SONGS/" + name_ + "_song")) {
      if (kind != Key(".qb")) continue;
      b_ = std::move(bytes);
      break;
    }
    globals_ = Globals(b_);
    bars_ = Numbers("fretbars");
    if (bars_.size() < 2) throw std::runtime_error("no beats");
    if (bars_[0] != 0) throw std::runtime_error("the first beat is not at 0");
  }

  std::vector<int32_t> Numbers(const std::string& what) const {
    const auto it = globals_.find(Key(name_ + "_" + what));
    if (it == globals_.end()) return {};
    const std::vector<uint32_t> w = Words(b_, it->second);
    return {w.begin(), w.end()};
  }
  std::vector<std::vector<int32_t>> Rows(const std::string& what) const {
    const auto it = globals_.find(Key(name_ + "_" + what));
    std::vector<std::vector<int32_t>> out;
    if (it == globals_.end()) return out;
    for (const uint32_t at : Words(b_, it->second)) {
      const std::vector<uint32_t> w = Words(b_, at);
      out.emplace_back(w.begin(), w.end());
    }
    return out;
  }

  int Tick(int32_t ms) const {
    const size_t i = Bar(ms);
    return int(std::nearbyint((double(i) + double(ms - bars_[i]) / double(bars_[i + 1] - bars_[i])) * kResolution));
  }

  /** Bit 5 of the disc's frets turns the natural strum or HOPO round. */
  std::vector<Note> Notes(const std::string& track, const char* level) const {
    const std::vector<int32_t> v = Numbers("song_" + track + level);
    std::vector<Note> out;
    for (size_t i = 0; i + 2 < v.size(); i += 3) {
      const uint32_t bits = uint32_t(v[i + 2]), frets = bits & 31;
      const bool natural = !out.empty() && !(frets & (frets - 1)) && frets != out.back().frets &&
                           Tick(v[i]) - Tick(out.back().ms) <= kResolution / step_;
      out.push_back({v[i], v[i + 1], frets, natural != bool(bits & 32)});
    }
    return out;
  }

  std::string Text(const std::string& title, bool coop) const {
    std::string t = "[Song]\n{\n  Name = \"" + title + "\"\n  Offset = 0\n  Resolution = " + std::to_string(kResolution) + "\n}\n[SyncTrack]\n{\n";
    std::map<int, std::pair<int, int>> signs;
    for (const auto& s : Rows("timesig")) {
      if (s.size() >= 3) signs[Tick(s[0])] = {s[1], s[2]};
    }
    double now = 0;  // the time that the chart's own tempos reach, so that their rounding does not add up
    for (size_t i = 0; i + 1 < bars_.size(); ++i) {
      const int at = int(i) * kResolution;
      const std::string start = "  " + std::to_string(at) + " = ";
      if (const auto s = signs.find(at); s != signs.end()) {
        t += start + "TS " + std::to_string(s->second.first);
        if (s->second.second != 4) t += " " + std::to_string(std::bit_width(unsigned(s->second.second)) - 1);
        t += "\n";
      }
      const double bpm = std::nearbyint(60e6 / (bars_[i + 1] - now));
      now += 60e6 / bpm;
      t += start + "B " + std::to_string(int64_t(bpm)) + "\n";
    }
    t += "}\n";
    for (const auto& [track, name] : {std::pair<std::string, const char*>{coop ? "guitarcoop_" : "", "Single"},
                                      {coop ? "rhythmcoop_" : "rhythm_", "DoubleBass"}}) {
      for (const auto& [level, title_of_level] : kLevels) {
        const std::vector<Note> notes = Notes(track, level);
        if (notes.empty()) continue;
        std::vector<std::tuple<int, int, std::string>> rows;
        std::optional<std::pair<int, uint32_t>> last;
        for (const Note& n : notes) {
          const int at = Tick(n.ms);
          const size_t bar = Bar(n.ms);
          const int hold = 2 * n.length > bars_[bar + 1] - bars_[bar] ? std::max(0, Tick(n.ms + n.length) - at) : 0;
          for (int f = 0; f < 5; ++f) {
            if (n.frets >> f & 1) rows.emplace_back(at, 0, "N " + std::to_string(f) + " " + std::to_string(hold));
          }
          const bool natural = last && !(n.frets & (n.frets - 1)) && last->second != n.frets && at - last->first <= kResolution / 3 + 1;
          if (n.hopo != natural) rows.emplace_back(at, 1, "N 5 0");
          last = {at, n.frets};
        }
        for (const auto& s : Rows(track + level + "_star")) {
          if (s.size() < 2) continue;
          const int at = Tick(s[0]);
          rows.emplace_back(at, 2, "S 2 " + std::to_string(std::max(1, Tick(s[0] + s[1]) - at)));
        }
        std::sort(rows.begin(), rows.end());
        t += std::string("[") + title_of_level + name + "]\n{\n";
        for (const auto& [at, order, what] : rows) t += "  " + std::to_string(at) + " = " + what + "\n";
        t += "}\n";
      }
    }
    return t;
  }

 private:
  size_t Bar(int32_t ms) const {
    const ptrdiff_t i = std::upper_bound(bars_.begin(), bars_.end(), ms) - bars_.begin() - 1;
    return size_t(std::clamp<ptrdiff_t>(i, 0, ptrdiff_t(bars_.size()) - 2));
  }

  std::string name_;
  double step_;
  Bytes b_;
  std::map<uint32_t, uint32_t> globals_;
  std::vector<int32_t> bars_;
};

struct Sound {
  std::string name;
  uint32_t frames, rate, channels;
  size_t at, size;
};
struct Bank {
  Bytes bytes;
  std::vector<Sound> sounds;
};

/** An FSB3 bank: its bytes are bit-reversed and XORed with a key of ten letters. */
Bank ReadBank(const launcher::SourceFiles& disc, const std::string& name) {
  std::optional<Bytes> raw = disc.Read("DATA/MUSIC/" + name + ".fsb.xen");
  if (!raw) throw std::runtime_error("no sound on the disc");
  constexpr std::string_view kKey = "5atu6w4zaw";
  uint8_t table[10][256];
  for (size_t k = 0; k < 10; ++k) {
    for (unsigned b = 0; b < 256; ++b) {
      uint8_t v = uint8_t(b) ^ uint8_t(kKey[k]), r = 0;
      for (int i = 0; i < 8; ++i) r = uint8_t(r << 1 | (v >> i & 1));
      table[k][b] = r;
    }
  }
  Bank bank{std::move(*raw), {}};
  Bytes& x = bank.bytes;
  for (size_t i = 0; i < x.size(); ++i) x[i] = table[i % 10][x[i]];
  if (x.size() < 24 || std::memcmp(x.data(), "FSB3", 4) != 0) throw std::runtime_error("not an FSB3 bank");
  const uint32_t n = Little(x, 4);
  size_t q = 24, at = 24 + size_t(Little(x, 8));
  for (uint32_t i = 0; i < n; ++i) {
    Sound s;
    const uint32_t size = Little(x, q, 2);
    if (size < 64) throw std::runtime_error("a damaged sound bank");
    for (size_t c = q + 2; c < q + 32 && x[c]; ++c) s.name += char(std::tolower(x[c]));
    s.frames = Little(x, q + 32), s.size = Little(x, q + 36), s.rate = Little(x, q + 52), s.channels = Little(x, q + 62, 2), s.at = at;
    if (at + s.size > x.size() || s.channels < 1 || s.channels > 2) throw std::runtime_error("a damaged sound bank");
    at += s.size, q += size;
    bank.sounds.push_back(std::move(s));
  }
  return bank;
}

void WriteFile(const fs::path& path, std::initializer_list<std::span<const char>> parts) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  size_t all = 0;
  for (const auto& p : parts) out.write(p.data(), std::streamsize(p.size())), all += p.size();
  out.close();
  std::error_code ec;
  if (!out || fs::file_size(path, ec) != all || ec) throw fs::filesystem_error("the drive is full or does not answer", path, ec);
}

void WriteWav(const Bank& bank, const Sound& s, const fs::path& path, Decode decode) {
  std::vector<int16_t> pcm;
  std::string error;
  const std::string part = path.filename().string();
  if (!decode({bank.bytes.data() + s.at, s.size}, int(s.channels), int(s.rate), pcm, error)) throw std::runtime_error(part + ": " + error);
  const size_t want = size_t(s.frames) * s.channels;
  if (pcm.size() + size_t(4096) * s.channels < want) throw std::runtime_error(part + ": the sound ends too early");
  pcm.resize(want);
  std::string head = "RIFF";
  const auto put = [&](uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) head += char(v >> 8 * i);
  };
  const uint32_t bytes = uint32_t(want * 2);
  put(36 + bytes, 4), head += "WAVEfmt ", put(16, 4), put(1, 2), put(s.channels, 2), put(s.rate, 4), put(s.rate * s.channels * 2, 4);
  put(s.channels * 2, 2), put(16, 2), head += "data", put(bytes, 4);
  WriteFile(path, {head, {reinterpret_cast<const char*>(pcm.data()), bytes}});
}

}  // namespace

Result Convert(const Disc& game, const launcher::SourceFiles& disc, const fs::path& out, Decode decode,
               const std::function<void(int, int)>& progress, const std::atomic<bool>& cancel) {
  Result result;
  std::vector<std::pair<std::string, std::map<uint32_t, Item>>> songs;
  for (auto& [name, props] : SongList(disc)) {
    if (name.find("tutorial") != name.npos || name.find("synctest") != name.npos || name.find("mutetest") != name.npos) continue;
    if (name == "timrapptest" || name == "kingsandqueenscredits") continue;  // Aerosmith's: a test, and a song a second time
    if (name == "ihatemyselfforlovingyou") {  // the disc says "Placeholder 4" by "Opening Act"
      props[Key("title")].text = "I Hate Myself for Loving You", props[Key("artist")].text = "Joan Jett & the Blackhearts";
      props[Key("year")].text = "1988";
    }
    if (!disc.Exists("DATA/COMPRESSED/SONGS/" + name + "_song.pak.xen") || !disc.Exists("DATA/MUSIC/" + name + ".fsb.xen")) continue;
    songs.emplace_back(name, std::move(props));
  }
  for (size_t i = 0; i < songs.size(); ++i) {
    progress(int(i), int(songs.size()));
    if (cancel.load()) return result;
    auto& [name, props] = songs[i];
    fs::path folder;
    try {
      double step = kStep;
      if (const auto own = props.find(Key("hammer_on_measure_scale")); own != props.end()) step = std::bit_cast<float>(own->second.value);
      const Chart chart(disc, name, step);
      const Bank bank = ReadBank(disc, name);
      for (const bool coop : {false, true}) {
        if (coop && chart.Numbers("song_guitarcoop_expert").empty()) continue;
        const std::string title = Trim(props[Key("title")].text) + (coop ? " (Co-op)" : "");
        std::string year = props[Key("year")].text;
        std::erase_if(year, [](unsigned char c) { return !std::isdigit(c); });
        const std::string id = name + (coop ? "_coop" : "");
        folder = out / id;
        fs::create_directories(folder);
        for (const char* part : {"song", "guitar", "rhythm"}) {
          const std::string start = (name + (coop ? "_coop_" : "_") + part).substr(0, 29);  // a sound's name has 29 letters
          const Sound* hit = nullptr;
          for (const Sound& s : bank.sounds) {
            if (!s.name.starts_with(start)) continue;
            if (hit) throw std::runtime_error("two sounds named " + start);
            hit = &s;
          }
          if (!hit) throw std::runtime_error("no sound named " + start);
          WriteWav(bank, *hit, folder / (std::string(part) + ".wav"), decode);
          if (cancel.load()) return result;
        }
        const auto facts = std::find_if(std::begin(kFacts), std::end(kFacts), [&](const Facts& f) { return id == f.folder; });
        const bool known = facts != std::end(kFacts);
        const std::string ini = "[song]\nname = " + title + "\nartist = " + Trim(props[Key("artist")].text) + "\nalbum = " +
                                (known ? facts->album : "") + "\ngenre = " + (known ? facts->genre : "Rock") + "\nyear = " + year +
                                "\ncharter = Neversoft\nplaylist_track = " + (known ? facts->track : "") +
                                "\nghwor_game = " + game.id + "\nhopo_frequency = " + std::to_string(kResolution / 3 + 1) + "\n";
        WriteFile(folder / "song.ini", {ini});
        WriteFile(folder / "notes.chart", {chart.Text(title, coop)});  // last: a folder without it is no song
        ++result.folders;
      }
    } catch (const fs::filesystem_error&) {
      throw;
    } catch (const std::exception& e) {
      std::error_code ec;
      if (!folder.empty() && !fs::exists(folder / "notes.chart", ec)) fs::remove_all(folder, ec);
      result.left_out.push_back(name + ": " + e.what());
    }
  }
  progress(int(songs.size()), int(songs.size()));
  return result;
}

}  // namespace gh3_songs
