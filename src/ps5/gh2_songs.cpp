// gh2_songs - see gh2_songs.h.
// The rules of the notes (chords, sustains, hammer-ons) follow src/gh2_midi.cpp of GHWoR-PS5 by gangouskhan
// (https://github.com/gangouskhan/GHWoR-PS5, GPL-3.0 with the same additional terms) and the description at
// https://thenathannator.github.io/GuitarGame_ChartFormats/ .
#include "gh2_songs.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>

#include "audio_file.h"

namespace gh2_songs {

namespace fs = std::filesystem;

namespace {

using Bytes = std::vector<uint8_t>;
constexpr std::array<const char*, 4> kLevels{"Easy", "Medium", "Hard", "Expert"};
constexpr const char* kArchive = "gen/main_0.ark";
constexpr size_t kMostBytes = size_t(96) << 20;  // of one file in the archive

struct Facts {
  const char *folder, *album, *genre, *year, *track;
};
constexpr Facts kFacts[] = {
#include "gh2_song_facts.inc"
};

[[noreturn]] void Fail(const std::string& why) { throw std::runtime_error(why); }

/** Bytes read one after the other; the end of them is an error. */
class Reader {
 public:
  Reader(std::span<const uint8_t> data, const char* what) : data_(data), what_(what) {}
  std::span<const uint8_t> Take(size_t n) {
    if (n > data_.size() - at_) Fail(std::string(what_) + " is damaged");
    at_ += n;
    return data_.subspan(at_ - n, n);
  }
  uint32_t Little(int bytes = 4) {
    const auto b = Take(size_t(bytes));
    uint32_t v = 0;
    for (int i = bytes; i-- > 0;) v = v << 8 | b[size_t(i)];
    return v;
  }
  uint32_t Big(int bytes = 4) {
    uint32_t v = 0;
    for (const uint8_t b : Take(size_t(bytes))) v = v << 8 | b;
    return v;
  }
  uint8_t Byte() { return Take(1)[0]; }
  std::string Text(size_t n) {
    const auto b = Take(n);
    return {b.begin(), b.end()};
  }
  /** A count of things that have at least `bytes` bytes each. */
  size_t Count(size_t bytes, int width = 4) {
    const size_t n = Little(width);
    if (n > (data_.size() - at_) / bytes) Fail(std::string(what_) + " is damaged");
    return n;
  }
  bool End() const { return at_ == data_.size(); }

 private:
  std::span<const uint8_t> data_;
  const char* what_;
  size_t at_ = 0;
};

/** The archive's list and its .dtb files are XORed with a row of random numbers; the first four bytes start it. */
Bytes Plain(const Bytes& b, const char* what) {
  int32_t key = int32_t(Reader(b, what).Little());
  Bytes out(b.begin() + 4, b.end());
  for (uint8_t& c : out) {
    const int64_t next = int64_t(key % 127773) * 16807 - int64_t(key / 127773) * 2836;
    key = int32_t(next > 0 ? next : next + 0x7FFFFFFF);
    c ^= uint8_t(key);
  }
  return out;
}

class Archive {
 public:
  explicit Archive(const launcher::SourceFiles& disc) : disc_(disc) {
    const std::optional<Bytes> raw = disc.Read("gen/main.hdr");
    if (!raw) Fail("gen/main.hdr is not on the disc");
    const Bytes plain = Plain(*raw, "gen/main.hdr");
    Reader in(plain, "gen/main.hdr");
    if (in.Little() != 3) Fail("gen/main.hdr has another version");
    in.Little();
    if (in.Count(4) != 1) Fail("the disc has more than one archive");
    const uint64_t size = in.Little();
    const std::string text = in.Text(in.Count(1));
    std::vector<uint32_t> starts(in.Count(4));
    for (uint32_t& s : starts) s = in.Little();
    const auto name = [&](uint32_t i) -> std::string {
      if (i >= starts.size() || starts[i] >= text.size()) return {};
      return text.c_str() + starts[i];
    };
    for (size_t n = in.Count(20); n-- > 0;) {
      const uint64_t at = in.Little();
      const std::string file = name(in.Little()), folder = name(in.Little());
      const uint32_t bytes = in.Little();
      const bool packed = in.Little() != 0;
      if (at + bytes <= size && !packed) files_[folder + "/" + file] = {at, bytes};
    }
  }

  bool Has(const std::string& name) const { return files_.contains(name); }
  Bytes Read(const std::string& name) const {
    const auto it = files_.find(name);
    if (it == files_.end()) Fail(name + " is not on the disc");
    if (it->second.second > kMostBytes) Fail(name + " is too large");
    std::optional<Bytes> b = disc_.ReadRange(kArchive, it->second.first, it->second.second);
    if (!b || b->size() != it->second.second) Fail(name + " cannot be read");
    return std::move(*b);
  }

 private:
  const launcher::SourceFiles& disc_;
  std::map<std::string, std::pair<uint64_t, uint32_t>> files_;
};

/** A .dtb: lists in lists. A list's first word is its name. */
struct Node {
  std::string text;
  double number = 0;
  bool is_list = false;
  std::vector<Node> list;

  const Node* Find(std::string_view name) const {
    for (const Node& n : list) {
      if (n.is_list && !n.list.empty() && n.list[0].text == name) return &n;
    }
    return nullptr;
  }
  std::string Text(std::string_view name) const {
    const Node* n = Find(name);
    return n && n->list.size() > 1 ? n->list[1].text : std::string();
  }
  double Number(std::string_view name, double otherwise) const {
    const Node* n = Find(name);
    return n && n->list.size() > 1 && !n->list[1].is_list ? n->list[1].number : otherwise;
  }
  /** (name (1 2)) or (name 1): the numbers. */
  std::vector<double> Numbers(std::string_view name) const {
    std::vector<double> out;
    const Node* n = Find(name);
    if (!n || n->list.size() < 2) return out;
    if (!n->list[1].is_list) return {n->list[1].number};
    for (const Node& v : n->list[1].list) out.push_back(v.number);
    return out;
  }
};

void ReadList(Reader& in, Node& out, int depth) {
  if (depth > 32) Fail("a list of the disc is damaged");
  out.is_list = true;
  const size_t n = in.Count(8, 2);
  in.Little();  // its line in the source
  for (size_t i = 0; i < n; ++i) {
    Node& node = out.list.emplace_back();
    switch (const uint32_t kind = in.Little()) {
      case 0x10: case 0x11: case 0x13: ReadList(in, node, depth + 1); break;
      case 2: case 5: case 7: case 0x12: case 0x20: case 0x21: case 0x22: case 0x23: node.text = in.Text(in.Count(1)); break;
      case 1: node.number = std::bit_cast<float>(in.Little()); break;
      default:
        node.number = int32_t(in.Little());
        if (kind > 0x30) Fail("a list of the disc is damaged");
    }
  }
}

Node ReadDtb(const Archive& archive, const std::string& name) {
  const Bytes plain = Plain(archive.Read(name), "a list of the disc");
  Reader in(plain, "a list of the disc");
  if (in.Byte() != 1) Fail(name + " is damaged");
  Node out;
  ReadList(in, out, 0);
  return out;
}

/** The disc's texts are Latin-1; a line break or a quotation mark would end a line of song.ini or notes.chart. */
std::string Utf8(const std::string& s) {
  std::string out;
  for (const char c : s) {
    const uint8_t b = uint8_t(c);
    if (b < 0x20 || b == '"') continue;
    if (b < 0x80) out += c;
    else out += char(0xC0 | b >> 6), out += char(0x80 | (b & 63));
  }
  return out;
}

struct Span {
  int64_t tick, length;
  uint8_t key;
};
struct MidiTrack {
  std::vector<Span> spans;  // in the order of their starts
  std::vector<std::pair<int64_t, std::string>> texts;
};

struct Midi {
  int resolution = 0;
  std::vector<std::pair<int64_t, uint32_t>> tempos;  // microseconds a beat
  std::vector<std::tuple<int64_t, int, int>> signatures;
  std::map<std::string, MidiTrack> tracks;

  explicit Midi(const Bytes& file) {
    Reader in(file, "the chart");
    if (in.Text(4) != "MThd" || in.Big() != 6 || in.Big(2) != 1) Fail("the chart is not a MIDI file of format 1");
    const uint32_t count = in.Big(2);
    resolution = int(in.Big(2));
    if (!resolution || resolution >= 0x8000) Fail("the chart has no ticks a beat");
    for (uint32_t i = 0; i < count; ++i) {
      if (in.Text(4) != "MTrk") Fail("the chart is damaged");
      Track(Reader(in.Take(in.Big()), "the chart"), i == 0);
    }
    if (tempos.empty() || tempos.front().first) tempos.insert(tempos.begin(), {0, 500000});
  }

  const MidiTrack* Find(const std::string& name) const {
    const auto it = tracks.find(name);
    return it == tracks.end() ? nullptr : &it->second;
  }

 private:
  static uint32_t Length(Reader& in) {
    uint32_t n = 0;
    for (int i = 0; i < 4; ++i) {
      const uint8_t b = in.Byte();
      n = n << 7 | (b & 127);
      if (b < 128) return n;
    }
    Fail("the chart is damaged");
  }

  void Track(Reader in, bool first_track) {
    MidiTrack track;
    std::string name;
    std::array<uint32_t, 16 * 128> open{};  // a note that is held: its place in spans, from 1
    int64_t tick = 0;
    uint8_t status = 0;
    while (!in.End()) {
      tick += Length(in);
      const uint8_t first = in.Byte();
      if (first == 0xFF) {
        const uint8_t kind = in.Byte();
        const auto data = in.Take(Length(in));
        if (kind == 0x2F) break;
        const std::string text(data.begin(), data.end());
        if (kind == 3) name = text.c_str();
        else if (kind == 1) track.texts.emplace_back(tick, text.c_str());
        else if (first_track && kind == 0x51 && data.size() == 3) {
          const uint32_t us = uint32_t(data[0]) << 16 | uint32_t(data[1]) << 8 | data[2];
          if (us < 1000) Fail("the chart has a tempo of no length");
          tempos.emplace_back(tick, us);
        } else if (first_track && kind == 0x58 && data.size() >= 2 && data[0] && data[1] < 8) {
          signatures.emplace_back(tick, data[0], data[1]);
        }
        continue;
      }
      if (first == 0xF0 || first == 0xF7) {
        in.Take(Length(in));
        continue;
      }
      if (first & 128) status = first;
      if (status < 0x80 || status >= 0xF0) Fail("the chart is damaged");
      const uint8_t kind = status & 0xF0, key = (first & 128 ? in.Byte() : first) & 127;
      const uint8_t velocity = kind == 0xC0 || kind == 0xD0 ? 0 : in.Byte();
      if (kind != 0x80 && kind != 0x90) continue;
      uint32_t& held = open[size_t(status & 15) * 128 + key];
      if (held) {  // a note's end, or its next start
        Span& s = track.spans[held - 1];
        s.length = tick - s.tick;
        held = 0;
      }
      if (kind == 0x90 && velocity) {
        track.spans.push_back({tick, 0, key});
        held = uint32_t(track.spans.size());
      }
    }
    if (!name.empty()) tracks.emplace(name, std::move(track));
  }
};

/** A part's four difficulties as notes.chart's tracks; how many it has. */
int Part(std::string& t, const MidiTrack& track, int resolution, int hopo, const char* name) {
  struct Note {
    int64_t tick, length;
    uint32_t frets;
  };
  int levels = 0;
  for (int d = 0; d < 4; ++d) {
    std::vector<Note> notes;
    std::vector<std::tuple<int64_t, int, std::string>> rows;
    for (const Span& s : track.spans) {
      const int lane = s.key - 60 - 12 * d;
      if (lane == 7) rows.emplace_back(s.tick, 2, "S 2 " + std::to_string(std::max<int64_t>(1, s.length)));
      if (lane < 0 || lane > 4) continue;
      // Up to 10 ticks of 480 apart, notes are a chord. A sustain has at least 160, and a chord has one length.
      if (notes.empty() || (s.tick - notes.back().tick) * 480 > 10 * resolution) notes.push_back({s.tick, 0, 0});
      Note& n = notes.back();
      n.frets |= 1u << lane;
      if (s.length * 480 >= 160 * resolution) n.length = std::max(n.length, s.tick + s.length - n.tick);
    }
    if (notes.empty()) continue;
    const Note* last = nullptr;
    for (const Note& n : notes) {
      for (int f = 0; f < 5; ++f) {
        if (n.frets >> f & 1) rows.emplace_back(n.tick, 0, "N " + std::to_string(f) + " " + std::to_string(n.length));
      }
      // The importer makes a hammer-on of a single note that differs from the note before and is near enough. The disc's
      // game does not when the chord before has the note's fret.
      if (last && std::has_single_bit(n.frets) && n.tick - last->tick <= hopo && last->frets != n.frets && last->frets & n.frets) {
        rows.emplace_back(n.tick, 1, "N 5 0");
      }
      last = &n;
    }
    std::sort(rows.begin(), rows.end());
    t += std::string("[") + kLevels[size_t(d)] + name + "]\n{\n";
    for (const auto& [at, order, what] : rows) t += "  " + std::to_string(at) + " = " + what + "\n";
    t += "}\n";
    ++levels;
  }
  return levels;
}

/** `rhythm`: with the second part's notes. */
std::string MakeChart(const Midi& midi, const std::string& title, bool coop, bool rhythm, int hopo, const Node& texts) {
  std::string t = "[Song]\n{\n  Name = \"" + title + "\"\n  Offset = 0\n  Resolution = " + std::to_string(midi.resolution) + "\n}\n[SyncTrack]\n{\n";
  std::vector<std::tuple<int64_t, int, std::string>> rows;
  for (const auto& [tick, beats, unit] : midi.signatures) {
    rows.emplace_back(tick, 0, "TS " + std::to_string(beats) + (unit == 2 ? "" : " " + std::to_string(unit)));
  }
  // A tempo of the chart has three decimals: a new one every 16 beats makes up for the rounding of those before it.
  double real = 0, now = 0;  // microseconds
  for (size_t i = 0; i < midi.tempos.size(); ++i) {
    const auto [from, us] = midi.tempos[i];
    const int64_t to = i + 1 < midi.tempos.size() ? midi.tempos[i + 1].first : from + 1;
    for (int64_t at = from; at < to;) {
      const int64_t next = std::min<int64_t>(to, at + 16 * midi.resolution);
      const double beats = double(next - at) / midi.resolution;
      real += beats * us;
      double bpm = std::nearbyint(60e9 * beats / (real - now));
      if (i + 1 == midi.tempos.size() || !(bpm >= 1)) bpm = std::nearbyint(60e9 / us);
      now += beats * 60e9 / bpm;
      rows.emplace_back(at, 1, "B " + std::to_string(int64_t(bpm)));
      at = next;
    }
  }
  std::sort(rows.begin(), rows.end());
  for (const auto& [at, order, what] : rows) t += "  " + std::to_string(at) + " = " + what + "\n";
  t += "}\n[Events]\n{\n";
  if (const MidiTrack* events = midi.Find("EVENTS")) {
    for (const auto& [tick, text] : events->texts) {
      if (!text.starts_with("[section ") || !text.ends_with(']')) continue;
      std::string name = text.substr(9, text.size() - 10);
      if (const std::string shown = texts.Text(name); !shown.empty()) name = shown;
      t += "  " + std::to_string(tick) + " = E \"section " + Utf8(name) + "\"\n";
    }
  }
  t += "}\n";
  const MidiTrack* guitar = coop ? midi.Find("PART GUITAR COOP") : nullptr;
  if (!guitar) guitar = midi.Find("PART GUITAR");
  if (!guitar || !Part(t, *guitar, midi.resolution, hopo, "Single")) Fail("no notes for the guitar");
  const MidiTrack* second = midi.Find("PART BASS");
  if (!second) second = midi.Find("PART RHYTHM");
  if (rhythm && second) Part(t, *second, midi.resolution, hopo, "DoubleBass");
  return t;
}

struct File {
  explicit File(const fs::path& p) : path(p), out(p, std::ios::binary | std::ios::trunc) {}
  void Write(const void* data, size_t bytes) {
    out.write(static_cast<const char*>(data), std::streamsize(bytes)), all += bytes;
    if (!out) Bad();
  }
  void Close() {
    out.close();
    std::error_code ec;
    if (!out || fs::file_size(path, ec) != all || ec) Bad();
  }
  [[noreturn]] void Bad() const {
    throw fs::filesystem_error("the drive is full or does not answer", path, std::make_error_code(std::errc::io_error));
  }
  fs::path path;
  std::ofstream out;
  size_t all = 0;
};
void WriteFile(const fs::path& path, std::span<const uint8_t> data) {
  File f(path);
  f.Write(data.data(), data.size());
  f.Close();
}
void WriteFile(const fs::path& path, const std::string& text) {
  WriteFile(path, std::span(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
}

/** Some channels of the disc's sound file as one WAV: two channels placed left and right, or a lone one as it is. */
struct Stem {
  const char* name = "";
  std::vector<int> from;
  std::vector<std::array<float, 2>> gain;
  int channels = 2;
  std::vector<int16_t> pcm;
  std::unique_ptr<File> file;
};

/** `song`: the list's (song ...) or (song_coop ...). A sound file (.mogg) is a table and then an Ogg Vorbis file. */
void WriteSound(const Archive& archive, const Node& song, const fs::path& folder, const std::atomic<bool>& cancel) {
  const fs::path ogg = folder / "disc.ogg";
  {
    const Bytes mogg = archive.Read(song.Text("name") + ".mogg");
    Reader in(mogg, "the sound");
    if (in.Little() != 10) Fail("the sound is encrypted or damaged");
    const uint32_t start = in.Little();
    if (start >= mogg.size() || mogg.size() - start < 64 || std::memcmp(&mogg[start], "OggS", 4) != 0) Fail("the sound is damaged");
    WriteFile(ogg, std::span(mogg).subspan(start));
  }
  const std::unique_ptr<launcher::AudioFile> audio = launcher::AudioFile::Open({ogg, {}, {}});
  if (!audio) Fail("the sound cannot be read");
  const int channels = audio->channels();
  const uint32_t rate = audio->rate();
  const uint64_t frames = audio->Frames();
  const std::vector<double> pans = song.Numbers("pans"), vols = song.Numbers("vols");
  if (channels < 2 || channels > 16 || pans.size() < size_t(channels) || vols.size() < size_t(channels)) Fail("the sound has other channels than the list");
  if (rate < 8000 || rate > 48000 || frames < rate || frames > 1800ull * rate) Fail("the sound has no length");

  std::vector<Stem> stems(3);
  stems[0].name = "song", stems[1].name = "guitar", stems[2].name = "rhythm";
  std::vector<int> owner(size_t(channels), 0);
  const Node* tracks = song.Find("tracks");
  if (tracks && tracks->list.size() > 1) {
    for (const auto& [name, stem] : {std::pair{"guitar", 1}, {"bass", 2}, {"rhythm", 2}}) {
      for (const double c : tracks->list[1].Numbers(name)) {
        if (c < 0 || c >= channels) Fail("the sound has other channels than the list");
        owner[size_t(c)] = stem;
      }
    }
  }
  // The song's own levels between the channels, the loudest at 0 dB. The importer finds the song's level.
  const double loudest = *std::max_element(vols.begin(), vols.begin() + channels);
  for (int c = 0; c < channels; ++c) {
    Stem& s = stems[size_t(owner[size_t(c)])];
    const double level = std::pow(10.0, (vols[size_t(c)] - loudest) / 20), turn = (std::clamp(pans[size_t(c)], -1.0, 1.0) + 1) * std::acos(-1.0) / 4;
    s.from.push_back(c);
    s.gain.push_back({float(level * std::cos(turn)), float(level * std::sin(turn))});
  }
  if (stems[0].from.empty() || stems[1].from.empty()) Fail("the sound has no channel for the guitar or for the band");
  std::erase_if(stems, [](const Stem& s) { return s.from.empty(); });
  if (frames * 4 > 0xFFFFFF00ull) Fail("the sound is too long");
  for (Stem& s : stems) {
    if (s.from.size() == 1 && std::abs(s.gain[0][0] - s.gain[0][1]) < 1e-4f) s.channels = 1;  // in the middle
    s.file = std::make_unique<File>(folder / (std::string(s.name) + ".wav"));
    std::string head = "RIFF";
    const auto put = [&](uint32_t v, int bytes) {
      for (int i = 0; i < bytes; ++i) head += char(v >> 8 * i);
    };
    const uint32_t each = uint32_t(s.channels) * 2, bytes = uint32_t(frames) * each;
    put(36 + bytes, 4), head += "WAVEfmt ", put(16, 4), put(1, 2), put(uint32_t(s.channels), 2), put(rate, 4), put(rate * each, 4);
    put(each, 2), put(16, 2), head += "data", put(bytes, 4);
    s.file->Write(head.data(), head.size());
  }
  constexpr size_t kBlock = 16384;
  std::vector<float> in(kBlock * size_t(channels));
  uint64_t silent = 0;
  for (uint64_t done = 0; done < frames;) {
    if (cancel.load()) return;
    const size_t want = size_t(std::min<uint64_t>(kBlock, frames - done));
    size_t got = silent ? 0 : audio->Read(in.data(), want);
    if (!got) {  // a file may say a little more than it has
      silent += got = want;
      if (silent > 4096) Fail("the sound ends too early");
      std::fill(in.begin(), in.end(), 0.0f);
    }
    for (Stem& s : stems) {
      s.pcm.resize(got * size_t(s.channels));
      for (size_t f = 0; f < got; ++f) {
        for (int side = 0; side < s.channels; ++side) {
          float v = 0;
          for (size_t c = 0; c < s.from.size(); ++c) v += in[f * size_t(channels) + size_t(s.from[c])] * s.gain[c][size_t(side)];
          s.pcm[f * size_t(s.channels) + size_t(side)] = int16_t(std::lrint(std::clamp(v, -1.0f, 1.0f) * 32767));
        }
      }
      s.file->Write(s.pcm.data(), s.pcm.size() * 2);
    }
    done += got;
  }
  for (Stem& s : stems) s.file->Close();
}

}  // namespace

Result Convert(const launcher::SourceFiles& disc, const fs::path& out, const std::function<void(int, int)>& progress,
               const std::atomic<bool>& cancel) {
  Result result;
  const Archive archive(disc);
  const Node list = ReadDtb(archive, "config/gen/songs.dtb");
  const double usual_hopo = [&] {
    const Node all = ReadDtb(archive, "config/gen/beatmatcher.dtb");
    const Node* parser = all.Find("parser");
    return parser ? parser->Number("hopo_threshold", 170) : 170;
  }();
  Node texts;  // the names of the songs' sections
  try {
    texts = ReadDtb(archive, "ui/eng/gen/locale.dtb");
  } catch (const std::exception&) {  // the short names do as well
  }

  struct Item {
    const Node *entry, *sound;
    std::string name, midi;
    bool coop;     // the guitar of the co-op version
    bool version;  // the title says so
  };
  std::vector<Item> songs;
  for (const Node& entry : list.list) {
    if (!entry.is_list || entry.list.empty()) continue;
    const std::string name = entry.list[0].text;
    const Node *solo = entry.Find("song"), *coop = entry.Find("song_coop");
    // The tutorials and the developers' tests ("budget_...") have no chart of their own on the disc.
    if (name.empty() || name.find_first_of("/\\.") != name.npos || !solo) continue;
    const std::string midi = solo->Text("midi_file");
    if (!midi.starts_with("songs/") || !archive.Has(midi)) continue;
    bool own_notes = false;
    try {
      if (coop && archive.Has(coop->Text("name") + ".mogg")) {
        const Midi chart(archive.Read(midi));
        const MidiTrack* guitar = chart.Find("PART GUITAR COOP");
        own_notes = guitar && !guitar->spans.empty();
        // Without a guitar part of its own, the co-op version is the song itself, and it has the second part's sound.
        if (!own_notes) solo = coop;
      }
    } catch (const std::exception&) {  // told below
    }
    songs.push_back({&entry, solo, name, midi, solo == coop, false});
    if (own_notes) songs.push_back({&entry, coop, name + "_coop", midi, true, true});
  }
  for (size_t i = 0; i < songs.size(); ++i) {
    progress(int(i), int(songs.size()));
    if (cancel.load()) return result;
    const Item& song = songs[i];
    const fs::path folder = out / song.name;
    std::error_code ec;
    try {
      const std::string title = Utf8(song.entry->Text("name")) + (song.version ? " (Co-op)" : "");
      const int hopo = int(song.sound->Number("hopo_threshold", usual_hopo));
      const Midi midi(archive.Read(song.midi));
      const Node* tracks = song.sound->Find("tracks");
      // The song alone has no sound of the second part when the disc has that part in the co-op version only.
      const bool rhythm = tracks && tracks->list.size() > 1 && (tracks->list[1].Find("bass") || tracks->list[1].Find("rhythm"));
      const std::string chart = MakeChart(midi, title, song.coop, rhythm, hopo * midi.resolution / 480, texts);
      fs::create_directories(folder);
      WriteSound(archive, *song.sound, folder, cancel);
      fs::remove(folder / "disc.ogg", ec);
      if (cancel.load()) {
        fs::remove_all(folder, ec);
        return result;
      }
      const std::string id = song.entry->list[0].text;
      const auto facts = std::find_if(std::begin(kFacts), std::end(kFacts), [&](const Facts& f) { return id == f.folder; });
      const bool known = facts != std::end(kFacts);
      const Node* preview = song.entry->Find("preview");
      WriteFile(folder / "song.ini", "[song]\nname = " + title + "\nartist = " + Utf8(song.entry->Text("artist")) + "\nalbum = " +
                                         (known ? facts->album : "") + "\ngenre = " + (known ? facts->genre : "Rock") + "\nyear = " +
                                         (known ? facts->year : "") + "\ncharter = Harmonix\nplaylist_track = " + (known ? facts->track : "") +
                                         (preview && preview->list.size() > 1 ? "\npreview_start_time = " + std::to_string(int64_t(preview->list[1].number)) : "") +
                                         "\nghwor_game = gh2\nhopo_frequency = " + std::to_string(hopo * midi.resolution / 480) + "\n");
      WriteFile(folder / "notes.chart", chart);  // last: a folder without it is no song
      ++result.folders;
    } catch (const fs::filesystem_error&) {
      fs::remove_all(folder, ec);
      throw;
    } catch (const std::exception& e) {
      fs::remove_all(folder, ec);
      result.left_out.push_back(song.name + ": " + e.what());
    }
  }
  progress(int(songs.size()), int(songs.size()));
  return result;
}

}  // namespace gh2_songs
