// menu_patch - this version's menus (the mod pack "new-menus") made from the game's own files and menus.patch, which holds
// only what is new in them. So the package has none of the game's files. The patch is made by menu-patch/make-patch.py,
// which describes its format; docs/PS5.md, "First start".
#include "menu_patch.h"

#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

// SDL's copy of miniz: only its deflate.
#define SDL_malloc malloc
#define SDL_free free
#define SDL_realloc realloc
#define MINIZ_SDL_MALLOC
#include <cstdlib>
#include "miniz.h"

#include "iso.h"

// stb_image's inflate (its implementation is in the launcher's importer).
extern "C" int stbi_zlib_decode_noheader_buffer(char* out, int out_size, const char* in, int in_size);

namespace ghwor::menu_patch {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

namespace {

constexpr size_t kBlock = 0x80000, kHead = 0x80, kSector = 2048, kFile = 32768;
constexpr uint32_t kNew = 0xFFFFFFFF, kLast = 0xFFFFFFFF;

[[noreturn]] void Fail(const std::string& text) { throw std::runtime_error(text); }

Bytes Read(const fs::path& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) Fail("no file " + path.filename().string());
  Bytes d(size_t(in.tellg()));
  in.seekg(0);
  if (!in.read(reinterpret_cast<char*>(d.data()), std::streamsize(d.size()))) Fail(path.filename().string() + " cannot be read");
  return d;
}
void Write(const fs::path& path, const Bytes& d) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
  out.close();
  if (!out) Fail("the files cannot be written. Is the drive full?");
}
uint32_t Big(const Bytes& d, size_t at) {
  if (at + 4 > d.size()) Fail("a file is too short");
  return uint32_t(d[at]) << 24 | uint32_t(d[at + 1]) << 16 | uint32_t(d[at + 2]) << 8 | d[at + 3];
}
void Big(Bytes& d, size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) d[at + size_t(i)] = uint8_t(v >> (24 - 8 * i));
}
size_t Up(size_t n, size_t to) { return (n + to - 1) / to * to; }

Bytes Inflate(const uint8_t* in, size_t packed, size_t size) {
  Bytes out(size);
  if (size && stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(out.data()), int(size), reinterpret_cast<const char*>(in), int(packed)) != int(size))
    Fail("packed bytes are damaged");
  return out;
}

struct Pak {
  Bytes raw;
  std::vector<Bytes> chunks;  // with their heads, as they are in the file
};
Pak Unpack(const Bytes& d) {
  Pak pak;
  for (size_t p = 0;;) {
    if (p + kHead > d.size() || std::memcmp(&d[p], "CHNK", 4) != 0) Fail("a game file is damaged");
    const size_t head = Big(d, p + 4), packed = Big(d, p + 8), next = Big(d, p + 12), size = Big(d, p + 20);
    if (p + head + packed > d.size() || size > kBlock || Big(d, p + 24) != pak.raw.size()) Fail("a game file is damaged");
    const Bytes part = Inflate(&d[p + head], packed, size);
    pak.raw.insert(pak.raw.end(), part.begin(), part.end());
    pak.chunks.emplace_back(d.begin() + long(p), d.begin() + long(p + head + packed));
    if (next == kLast) return pak;
    p += next;
  }
}

struct Packed {
  Bytes file;
  uint32_t disk = 0, blocks = 0, first = 0;  // as compress.toc has them
};
/** Blocks that did not change stay as they were. */
Packed Pack(const Bytes& raw, const Pak& was) {
  std::vector<Bytes> out;
  constexpr int kFlags = 1024;  // tries at each place; no zlib head
  Bytes room(kBlock + kBlock / 8 + 1024);
  for (size_t at = 0, i = 0; at < raw.size(); at += kBlock, ++i) {
    const size_t size = std::min(kBlock, raw.size() - at), before = at < was.raw.size() ? std::min(kBlock, was.raw.size() - at) : 0;
    if (i < was.chunks.size() && size == before && !std::memcmp(&raw[at], &was.raw[at], size) && Big(was.chunks[i], 4) == kHead) {
      out.push_back(was.chunks[i]);
      continue;
    }
    const size_t packed = tdefl_compress_mem_to_mem(room.data(), room.size(), &raw[at], size, kFlags);
    if (!packed) Fail("a menu file cannot be packed");
    Bytes c(was.chunks[0].begin(), was.chunks[0].begin() + long(kHead));
    c.insert(c.end(), room.begin(), room.begin() + long(packed));
    out.push_back(std::move(c));
  }
  Packed r;
  for (size_t i = 0; i < out.size(); ++i) {
    const bool last = i + 1 == out.size();
    const size_t size = Up(out[i].size(), kSector);
    Big(out[i], 4, kHead), Big(out[i], 8, uint32_t(out[i].size() - kHead)), Big(out[i], 12, last ? kLast : uint32_t(size));
    Big(out[i], 16, last ? 0 : uint32_t(Up(out[i + 1].size(), kSector)));
    Big(out[i], 20, uint32_t(std::min(kBlock, raw.size() - i * kBlock))), Big(out[i], 24, uint32_t(i * kBlock));
    if (!last) out[i].resize(size);
    r.file.insert(r.file.end(), out[i].begin(), out[i].end());
    r.disk += uint32_t(size + kHead);
    if (!i) r.first = uint32_t(size);
  }
  r.blocks = uint32_t(out.size());
  r.file.resize(Up(r.disk, kFile));
  return r;
}

struct Reader {
  const Bytes& d;
  size_t at = 0;
  const uint8_t* Take(size_t n) {
    if (n > d.size() - at) Fail("menus.patch is damaged");
    at += n;
    return d.data() + at - n;
  }
  uint32_t U32() {
    uint32_t v;
    std::memcpy(&v, Take(4), 4);
    return v;
  }
  std::string Text() {
    uint16_t n;
    std::memcpy(&n, Take(2), 2);
    const uint8_t* p = Take(n);
    const std::string s(p, p + n);
    if (s.find("..") != std::string::npos || s.starts_with('/')) Fail("menus.patch is damaged");
    return s;
  }
};

struct Row {
  uint32_t key, was, raw;
  Packed packed;
};

/** The patch's mark in the pack: the check value in its head. */
std::string Mark(const Bytes& head) {
  uint32_t v;
  std::memcpy(&v, &head[8], 4);
  return std::to_string(v);
}
constexpr const char* kMark = "made-from.txt";

}  // namespace

bool Needed(const fs::path& patch, const fs::path& mods) {
  std::error_code ec;
  if (!fs::exists(patch, ec)) return false;
  try {
    const Bytes mark = Read(mods / "new-menus" / kMark);
    Bytes head(12);
    std::ifstream(patch, std::ios::binary).read(reinterpret_cast<char*>(head.data()), 12);
    return std::string(mark.begin(), mark.end()) != Mark(head);
  } catch (const std::exception&) {
    return true;
  }
}

std::string Apply(const fs::path& patch, const fs::path& assets, const fs::path& mods, void (*progress)(int done, int total), const std::atomic<bool>& stop) {
  // Made beside the pack, then moved into its place: a stop in the middle leaves the pack as it was.
  const fs::path work = mods / ".new-menus-work", pack = mods / "new-menus", old = mods / ".new-menus-old";
  std::error_code ec;
  try {
    fs::remove_all(work, ec);
    const Bytes data = Read(patch);
    Reader in{data};
    if (std::memcmp(in.Take(8), "GHMENUS1", 8) != 0 || in.U32() != iso::Crc32(data.data() + 12, data.size() - 12)) Fail("menus.patch is damaged");
    std::vector<Row> rows;
    const uint32_t files = in.U32();
    for (uint32_t f = 0; f < files; ++f) {
      if (stop) Fail("stopped");
      if (progress) progress(int(f), int(files));
      const uint8_t kind = *in.Take(1);
      const std::string to = in.Text();
      const uint32_t crc = in.U32(), size = in.U32();
      if (kind == 0) {
        const uint32_t packed = in.U32();
        const Bytes d = Inflate(in.Take(packed), packed, size);
        if (iso::Crc32(d.data(), d.size()) != crc) Fail("menus.patch is damaged");
        Write(work / to, d);
        continue;
      }
      const std::string from = in.Text();
      const uint32_t from_crc = in.U32();
      Bytes source = Read(assets / from);
      if (kind == 2) {
        if (iso::Crc32(source.data(), source.size()) != from_crc) Fail(from + " is not the disc's file");
        for (const Row& row : rows) {
          size_t at = 0;
          while (at + 20 <= source.size() && !(Big(source, at) == row.key && Big(source, at + 4) == row.was)) at += 4;
          if (at + 20 > source.size()) Fail("a file is not in the table");
          Big(source, at + 4, row.raw), Big(source, at + 8, row.packed.disk);
          Big(source, at + 12, (Big(source, at + 12) & 0xFFFF0000) | row.packed.blocks);
          Big(source, at + 16, row.packed.first + (row.packed.blocks == 1 ? uint32_t(kSector) : 0));
        }
        Write(work / to, source);
        continue;
      }
      if (kind != 1) Fail("menus.patch is damaged");
      const Pak pak = Unpack(source);
      if (iso::Crc32(pak.raw.data(), pak.raw.size()) != from_crc) Fail(from + " is not the disc's file");
      const uint32_t key = in.U32(), count = in.U32();
      std::vector<std::pair<uint32_t, uint32_t>> runs(count);
      for (auto& r : runs) r.first = in.U32(), r.second = in.U32();
      const uint32_t fresh_size = in.U32(), packed = in.U32();
      const Bytes fresh = Inflate(in.Take(packed), packed, fresh_size);
      Bytes raw;
      raw.reserve(size);
      size_t used = 0;
      for (const auto& [at, n] : runs) {
        const Bytes& d = at == kNew ? fresh : pak.raw;
        const size_t begin = at == kNew ? used : at;
        if (begin > d.size() || n > d.size() - begin) Fail("menus.patch is damaged");
        raw.insert(raw.end(), d.begin() + long(begin), d.begin() + long(begin + n));
        if (at == kNew) used += n;
      }
      if (raw.size() != size || iso::Crc32(raw.data(), raw.size()) != crc) Fail("menus.patch is damaged");
      Row row{key, uint32_t(pak.raw.size()), size, Pack(raw, pak)};
      Write(work / to, row.packed.file);
      row.packed.file = {};
      rows.push_back(std::move(row));
    }
    const std::string mark = Mark(data);
    Write(work / kMark, Bytes(mark.begin(), mark.end()));
    // The pack is on: the last line of the list, so its files win.
    const fs::path list = mods / "enabled.txt";
    std::string lines;
    if (fs::exists(list)) {
      const Bytes d = Read(list);
      lines.assign(d.begin(), d.end());
    }
    fs::remove_all(old, ec);
    if (fs::exists(pack)) fs::rename(pack, old);
    fs::rename(work, pack);
    fs::remove_all(old, ec);
    if (("\n" + lines).find("\nnew-menus\n") == std::string::npos) {
      if (!lines.empty() && lines.back() != '\n') lines += '\n';
      lines += "new-menus\n";
      Write(list, Bytes(lines.begin(), lines.end()));
    }
    return "";
  } catch (const std::exception& e) {
    fs::remove_all(work, ec);
    return e.what();
  }
}

}  // namespace ghwor::menu_patch
