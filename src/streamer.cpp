// ghwor - streamer mode (streamer.h; docs/technical/streamer-mode.md, local_docs/180).
//
// One file, <user data>\streamer\currentsong.txt (UTF-8), written when a song's
// music starts and emptied when it stops, so an OBS Text source reading it shows the song while it plays and nothing in
// the menus. Its text is ghwor.streamer_format with its placeholders: %s the song, %a the
// artist, %b the album, %y the year, %g the genre, %p the playlist, %c the charter, %n a new line and %i the
// cover picture's path (the player's own songs' album.png / .jpg in their folder; empty for the others).
//
// The song is the first player in the game's current_song_name when SAP_Play starts its music (Quickplay+, a
// setlist's songs, Party Play's, practice, online; WoR leaves $current_song at none). Its texts are
// src/song_texts.cpp's, read on the main thread. Left out: the calibration screen's song (calibrate_lag_enabled). The
// file is written on a thread of its own, through a temporary file renamed over it (OBS never reads half of it).

#include "streamer.h"

#include "guest_qb.h"
#include "phone_page.h"
#include "settings.h"
#include "song_texts.h"
#include "timing_report.h"

#include <rex/logging/log_category.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>

namespace {

using namespace guest_qb;

std::filesystem::path FilePath() {
  return ghwor::SettingValue<std::filesystem::path>("app.user_root", {}) / "streamer" / "currentsong.txt";
}

// The format with the song's texts in place of the placeholders.
std::string Formatted(const std::string& format, const ghwor::SongTexts& t) {
  std::string out;
  for (size_t i = 0; i < format.size(); ++i) {
    if (format[i] != '%' || i + 1 >= format.size()) {
      out += format[i];
      continue;
    }
    switch (format[++i]) {
      case 's': out += t.title; break;
      case 'a': out += t.artist; break;
      case 'b': out += t.album; break;
      case 'y': out += t.year; break;
      case 'g': out += t.genre; break;
      case 'p': out += t.playlist; break;
      case 'c': out += t.charter; break;
      case 'i': out += t.cover; break;
      case 'n': out += "\r\n"; break;
      case '%': out += '%'; break;
      default:
        out += '%';
        out += format[i];
    }
  }
  return out;
}

// The writer: the latest text, written on a thread of its own.
std::mutex g_mutex;
std::condition_variable g_wake;
std::optional<std::string> g_pending;
bool g_started = false;

void WriteFile(const std::string& text) {
  const std::filesystem::path path = FilePath();
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  const std::filesystem::path temp = path.parent_path() / "currentsong.tmp";
  {
    std::ofstream f(temp, std::ios::binary | std::ios::trunc);
    if (!f) {
      REXLOG_WARN("[streamer] {} not written", path.string());
      return;
    }
    f.write(text.data(), std::streamsize(text.size()));
  }
  // OBS opens the file to read it now and then: a replace refused while it does is tried again.
  for (int attempt = 0; attempt < 25; ++attempt) {
    ec.clear();
    std::filesystem::rename(temp, path, ec);
    if (!ec) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  REXLOG_WARN("[streamer] {} not replaced: {}", path.string(), ec.message());
}

void Post(std::string text) {
  std::lock_guard lock(g_mutex);
  g_pending = std::move(text);
  if (!g_started) {
    g_started = true;
    std::thread([] {
      for (;;) {
        std::string text;
        {
          std::unique_lock lock(g_mutex);
          g_wake.wait(lock, [] { return g_pending.has_value(); });
          text = std::move(*g_pending);
          g_pending.reset();
        }
        WriteFile(text);
      }
    }).detach();
  }
  g_wake.notify_one();
}

bool On() {
  static const bool on = ghwor::GetSettings().streamer.Get();
  return on;
}

bool g_showing = false;  // the main thread's: a song's texts are in the file

}  // namespace

namespace ghwor::streamer {

std::string TextOf(const uint8_t* base, uint32_t component) { return TextOfComponent(base, component); }

void Start() {
  if (!On()) return;
  REXLOG_INFO("[streamer] the song playing written to {} (format \"{}\")", FilePath().string(),
              ghwor::GetSettings().streamer_format.Get());
  Post({});
}

void SongStarted() {
  const bool phone = !phone_page::Address().empty();
  if (!On() && !phone) return;
  uint8_t* base = GuestBase();
  if (!base) return;
  const uint32_t song = SongPlaying(base);
  if (!song) {
    REXLOG_INFO("[streamer] the music starts but no player has a song, or it is the calibration's: nothing written");
    return;
  }
  if (phone) timing_report::Begin(song);
  const std::optional<SongTexts> texts = TextsOfSong(base, song);
  if (!texts) {
    REXLOG_INFO("[streamer] song {:08X} has no props: nothing written", song);
    return;
  }
  if (phone) phone_page::Playing(texts->title, texts->artist);
  if (!On()) return;
  const std::string text = Formatted(ghwor::GetSettings().streamer_format.Get(), *texts);
  REXLOG_INFO("[streamer] now playing: {} - {}{}", texts->title, texts->artist,
              texts->cover.empty() ? "" : " (with a cover)");
  g_showing = true;
  Post(text);
}

std::string TitleOf(const uint8_t* base, uint32_t song) {
  const std::optional<SongTexts> texts = TextsOfSong(base, song);
  return texts ? texts->title : std::string();
}

void SongEnded() {
  timing_report::End();
  phone_page::Playing({}, {});
  if (!On() || !g_showing) return;
  g_showing = false;
  Post({});
}

}  // namespace ghwor::streamer
