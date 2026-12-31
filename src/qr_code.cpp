#include "qr_code.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace ghwor::qr_code {
namespace {

uint8_t Times(uint8_t a, uint8_t b) {  // in GF(256), polynomial 0x11D
  int r = 0;
  for (int i = 7; i >= 0; --i) {
    r = (r << 1) ^ ((r >> 7) * 0x11D);
    if (b >> i & 1) r ^= a;
  }
  return uint8_t(r);
}

std::vector<uint8_t> Correction(const std::vector<uint8_t>& data, int count) {  // Reed-Solomon
  std::vector<uint8_t> g(count, 0), r(count, 0);
  g.back() = 1;
  uint8_t root = 1;
  for (int i = 0; i < count; ++i) {
    for (int j = 0; j < count; ++j) g[j] = Times(g[j], root) ^ (j + 1 < count ? g[j + 1] : 0);
    root = Times(root, 2);
  }
  for (const uint8_t b : data) {
    const uint8_t f = b ^ r[0];
    r.erase(r.begin());
    r.push_back(0);
    for (int j = 0; j < count; ++j) r[j] ^= Times(g[j], f);
  }
  return r;
}

bool Masked(int mask, int x, int y) {
  switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  }
}

/** From each dark square not covered yet, the larger of: right as far as it goes and then down, or down and then right. */
std::vector<std::array<int, 4>> Rectangles(const std::vector<std::vector<bool>>& dark) {
  const int n = int(dark.size());
  std::vector<std::vector<bool>> covered(n, std::vector<bool>(n));
  std::vector<std::array<int, 4>> out;
  const auto all = [&](int x, int y, int w, int h) {
    if (x + w > n || y + h > n) return false;
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i)
        if (!dark[j][i]) return false;
    return true;
  };
  for (int y = 0; y < n; ++y) {
    for (int x = 0; x < n; ++x) {
      if (!dark[y][x] || covered[y][x]) continue;
      int w1 = 1, h1 = 1, w2 = 1, h2 = 1;
      while (all(x, y, w1 + 1, h1)) ++w1;
      while (all(x, y, w1, h1 + 1)) ++h1;
      while (all(x, y, w2, h2 + 1)) ++h2;
      while (all(x, y, w2 + 1, h2)) ++w2;
      const bool first = w1 * h1 >= w2 * h2;
      const int w = first ? w1 : w2, h = first ? h1 : h2;
      out.push_back({x, y, w, h});
      for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; ++i) covered[j][i] = true;
    }
  }
  return out;
}

/** Where the small squares are, on both axes (version v + 1). */
std::vector<int> Marks(int v) {
  const int version = v + 1;
  if (version == 1) return {};
  const int count = version / 7 + 2, step = (version * 4 + count * 2 + 1) / (count * 2 - 2) * 2;
  std::vector<int> out{6};
  for (int i = count - 2; i >= 0; --i) out.push_back(version * 4 + 10 - i * step);
  return out;
}
/** The bits that a version has for data and correction. */
int Room(int v) {
  const int version = v + 1;
  int bits = (16 * version + 128) * version + 64;
  if (version >= 2) {
    const int count = version / 7 + 2;
    bits -= (25 * count - 10) * count - 55;
    if (version >= 7) bits -= 36;
  }
  return bits;
}
/** Mode, length and text, then the filling up to `size`. `wide`: a length of 16 bits (from version 10). */
std::vector<uint8_t> Data(std::string_view text, bool wide, int size) {
  std::vector<uint8_t> words;
  if (wide) words = {uint8_t(0x40 | text.size() >> 12), uint8_t(text.size() >> 4)};
  else words = {uint8_t(0x40 | text.size() >> 4)};
  uint8_t left = uint8_t(text.size() << 4);
  for (const char c : text) {
    words.push_back(uint8_t(left | uint8_t(c) >> 4));
    left = uint8_t(uint8_t(c) << 4);
  }
  words.push_back(left);
  for (uint8_t pad = 0xEC; int(words.size()) < size; pad ^= 0xEC ^ 0x11) words.push_back(pad);
  return words;
}

/** The code of `words`, the correction among them. `level`: 0 for error correction M, 1 for L. */
Code Draw(const int v, const int level, const std::vector<uint8_t>& words) {
  const int n = 21 + 4 * v;
  std::vector<std::vector<bool>> dark(n, std::vector<bool>(n)), fixed = dark;
  const auto set = [&](int x, int y, bool on) {
    dark[y][x] = on;
    fixed[y][x] = true;
  };
  for (int i = 0; i < n; ++i) {
    set(6, i, i % 2 == 0);
    set(i, 6, i % 2 == 0);
  }
  const int corners[3][2] = {{3, 3}, {n - 4, 3}, {3, n - 4}};
  for (const auto& c : corners) {
    for (int dy = -4; dy <= 4; ++dy) {
      for (int dx = -4; dx <= 4; ++dx) {
        const int x = c[0] + dx, y = c[1] + dy, d = std::max(std::abs(dx), std::abs(dy));
        if (x >= 0 && x < n && y >= 0 && y < n) set(x, y, d != 2 && d != 4);
      }
    }
  }
  const std::vector<int> marks = Marks(v);
  for (const int cy : marks) {
    for (const int cx : marks) {
      if ((cx == 6 && cy == 6) || (cx == 6 && cy == n - 7) || (cx == n - 7 && cy == 6)) continue;  // the corners
      for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) set(cx + dx, cy + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
    }
  }
  if (v >= 6) {  // the version itself, twice
    int rest = v + 1;
    for (int i = 0; i < 12; ++i) rest = rest << 1 ^ (rest >> 11) * 0x1F25;
    const int bits = (v + 1) << 12 | rest;
    for (int i = 0; i < 18; ++i) {
      const int a = n - 11 + i % 3, b = i / 3;
      set(a, b, bits >> i & 1), set(b, a, bits >> i & 1);
    }
  }
  const auto format = [&](int mask) {
    const int data = level << 3 | mask;
    int rest = data;
    for (int i = 0; i < 10; ++i) rest = rest << 1 ^ (rest >> 9) * 0x537;
    const int bits = (data << 10 | rest) ^ 0x5412;
    const auto bit = [&](int i) { return (bits >> i & 1) != 0; };
    for (int i = 0; i < 6; ++i) set(8, i, bit(i));
    set(8, 7, bit(6));
    set(8, 8, bit(7));
    set(7, 8, bit(8));
    for (int i = 9; i < 15; ++i) set(14 - i, 8, bit(i));
    for (int i = 0; i < 8; ++i) set(n - 1 - i, 8, bit(i));
    for (int i = 8; i < 15; ++i) set(8, n - 15 + i, bit(i));
    set(8, n - 8, true);
  };
  format(0);  // their places are taken before the data goes in
  size_t at = 0;
  for (int right = n - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;
    for (int step = 0; step < n; ++step) {
      for (int j = 0; j < 2; ++j) {
        const int x = right - j, y = ((right + 1) & 2) == 0 ? n - 1 - step : step;
        if (fixed[y][x]) continue;
        dark[y][x] = at < words.size() * 8 && (words[at >> 3] >> (7 - (at & 7)) & 1);
        ++at;
      }
    }
  }
  // Any of the eight masks can be read. The one with the fewest rectangles is taken: fewer sprites.
  Code best;
  const auto plain = dark;
  for (int mask = 0; mask < 8; ++mask) {
    for (int y = 0; y < n; ++y)
      for (int x = 0; x < n; ++x)
        if (!fixed[y][x]) dark[y][x] = plain[y][x] != Masked(mask, x, y);
    format(mask);
    auto rectangles = Rectangles(dark);
    if (best.size == 0 || rectangles.size() < best.rectangles.size()) best = {n, dark, std::move(rectangles)};
  }
  return best;
}

}  // namespace

Code Make(std::string_view text) {
  static constexpr int kData[] = {16, 28, 44}, kCorrection[] = {10, 16, 26};
  int v = 0;
  while (v < 3 && int(text.size()) + 2 > kData[v]) ++v;  // 4 bits of mode, 8 of length, 4 of end
  if (v == 3) return {};
  std::vector<uint8_t> words = Data(text, false, kData[v]);
  const auto ec = Correction(words, kCorrection[v]);
  words.insert(words.end(), ec.begin(), ec.end());
  return Draw(v, 0, words);
}

Code MakeLong(std::string_view text) {
  static constexpr int kCorrection[] = {7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22};  // of each block
  static constexpr int kBlocks[] = {1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6};
  for (int v = 0; v < 15; ++v) {
    const int all = Room(v) / 8, blocks = kBlocks[v], data = all - blocks * kCorrection[v];
    if (int(text.size()) + (v >= 9 ? 3 : 2) > data) continue;
    const std::vector<uint8_t> words = Data(text, v >= 9, data);
    // The shorter blocks come first. The words of all blocks alternate.
    const int small = blocks - data % blocks, each = data / blocks;
    std::vector<std::vector<uint8_t>> parts, corrections;
    for (int b = 0, at = 0; b < blocks; ++b) {
      const int size = each + (b >= small);
      parts.emplace_back(words.begin() + at, words.begin() + at + size);
      corrections.push_back(Correction(parts.back(), kCorrection[v]));
      at += size;
    }
    std::vector<uint8_t> out;
    for (int i = 0; i <= each; ++i)
      for (const auto& part : parts)
        if (i < int(part.size())) out.push_back(part[size_t(i)]);
    for (int i = 0; i < kCorrection[v]; ++i)
      for (const auto& part : corrections) out.push_back(part[size_t(i)]);
    return Draw(v, 1, out);
  }
  return {};
}

}  // namespace ghwor::qr_code
