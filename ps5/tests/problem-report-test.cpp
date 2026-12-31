// What a problem report has, and what it must never have. Run: ps5/tests/problem-report-test.sh
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include "problem_report.h"
#include "qr_code.h"

using namespace ghwor::problem_report;

#define CHECK(x) do { if (!(x)) { std::printf("FAILED, line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

// Private values, put wherever the notes and the log have room for text.
const char* const kPlanted[] = {"73915", "192.168.7.77", "8c:ae:4c:12:34:56", "8cae4c123456", "SERIALF33A01X", "PlantedUser", "planted-folder", "Planted Song",
                                "Planted Artist", "secret-token", "planted@example.org", "ghwor_options.toml", "/mnt/usb0", "/app0", "userdata", "TROPHY"};

const std::string kNotes = R"(title loaded: static constructors running
main: ps5-env.txt GHWOR_NAME=PlantedUser secret-token
player data: /mnt/usb0/planted-folder/PPSA99883: device 73915, exfatfs from SERIALF33A01X
player data: this start is 8cae4c123456
menu
did: 5 PlantedUser
PROBLEM 1 planted-folder
HANG 30
ran: 40
did: 4 12
song: Planted Song - Planted Artist
HANG over 45 PlantedUser
CRASH signal=11 code=1 addr=0x10 rip=0x69ae70 rsp=0x7eff73915000 anchor(Breadcrumb)=0x69a8c0 base=0x400000 end=0x3670000 PlantedUser
ran: 512
did: 1 0 PlantedUser
did: 2 41
did: 3 480
did: 4 490 planted-folder
did: 77 490
song: Planted Song - Planted Artist
  stack[0]=0x69b000
  stack[7]=0x1c00010 secret-token
TERMINATE: uncaught std::runtime_error: /mnt/usb0/planted-folder: PlantedUser
exit: status 1 PlantedUser
)";

std::string Line(const char* clock, const std::string& text) { return std::string("2027-01-01 ") + clock + ".678 W core       t101687 " + text + "\n"; }

std::string Log() {
  std::string out = "2027-01-01 08:00:00.100 I core       t101687 [phone page] open at 192.168.7.77:8085 (the PIN is on the TV, in the song list)\n";
  for (const char* p : kPlanted) {
    // Alone, and after each known beginning.
    out += Line("08:00:01", p);
    for (const char* known : {"[script pools] pool 3F2A ran out (32 items of 204 bytes; ", "[phone page] 924 songs: ", "Graphics device lost ", "uncaught std::bad_alloc: ",
                              "[frames] the song: 9000 frames at 120 Hz, 6 took two vertical blanks and 0 three or more (", "[log file] the drive took 21 ms for ",
                              "[ghwor] Title exited: bug check ", "pthread_create with a stack of 64 KiB failed (12): trying "}) {
      out += Line("08:08:00", known + std::string(p));
    }
    out += std::string(p) + "\n";
  }
  return out + Line("08:08:32", "the last line");
}

Facts Console() {
  Facts f;
  f.version = "02.005.156", f.firmware = 0x13420000, f.drive = "USB drive", f.outside = true;
  f.devices = {{0x054c, 0x0ce6}, {0x3651, 0x5500}};
  f.settings = {{"frame_rate", "120"}, {"phone_page", "true"}, {"skip_intro", "/app0/userdata PlantedUser"}, {"hash_pool_grow", "secret-token"}};
  return f;
}

void Private(const std::string& text, const char* where, bool song = false) {
  for (const char* p : kPlanted) {
    if (song && std::string(p).starts_with("Planted S")) continue;
    if (song && std::string(p).starts_with("Planted A")) continue;
    if (text.find(p) != std::string::npos) std::printf("FAILED: \"%s\" is in the %s:\n%s\n", p, where, text.c_str()), std::exit(1);
  }
}

}  // namespace

int main(int argc, char** argv) {
  // A crash in a song.
  Facts f = Console();
  f.last = ReadRun(kNotes);
  f.last.log = LogLines(Log());
  CHECK(f.last.end == Run::End::kCrash && f.last.signal == 11 && f.last.at == 0x29ae70 && f.last.check == 0x29a8c0 && f.last.address == 0x10);
  CHECK(f.last.stack.size() == 2 && f.last.stack[1] == 0x1800010 && f.last.menu && f.last.Bad());
  CHECK(!f.last.log.empty());
  const Report r = Make(f, false);
  CHECK(r.title == "Crash SIGSEGV at 29ae70 (build 156)");
  CHECK(r.what == "The game crashed during a song. An import failed.");
  CHECK(r.version == "02.005.156" && r.console == "firmware 13.42, model: " && r.controller == "USB 054c:0ce6, 3651:5500");
  const std::string text = Text(r), url = Url(r, 7000), small = Url(r, 425), json = Json(r, true, true);
  Private(text, "report"), Private(url, "address"), Private(small, "QR code"), Private(json, "answer for the phone");
  CHECK(url.size() <= 7000 && small.size() <= 425 && ghwor::qr_code::MakeLong(small).size);
  for (const char* field : {"&title=", "&what=", "&version=", "&console=", "&controller=", "&log="}) CHECK(small.find(field) != std::string::npos);
  CHECK(small.find("at+29ae70") != std::string::npos);
  CHECK(text.find("song playing 22 s, song loading 32 s") != std::string::npos);
  CHECK(text.find("pool 3f2a ran out (32 items of 204 bytes") != std::string::npos && text.find("uncaught std::bad_alloc") != std::string::npos);
  // The song only when the player adds it.
  const std::string with = Text(Make(f, true));
  CHECK(with.find("song: Planted Song - Planted Artist") != std::string::npos);
  Private(with, "report with the song", true);

  // Closed from the PS5's menu, in the menu or in a song: no question. Its own exit too, whatever a thread does after it.
  CHECK(!ReadRun("title loaded\nmenu\n").Bad() && ReadRun("title loaded\nmenu\n").end == Run::End::kClosed);
  CHECK(!ReadRun("title loaded\nmenu\nexit: status 0\nCRASH signal=11 code=1 addr=0x0 rip=0x1 base=0x0 end=0x0\n").Bad());
  CHECK(!ReadRun("").Bad());
  // It answered again before it was closed.
  CHECK(!ReadRun("menu\nHANG 30\nran: 90\ndid: 2 10\nHANG over\n").Bad());
  // A hang, a failed start, and a problem that was reported in its own run.
  Facts h = Console();
  h.last = ReadRun("menu\nHANG 30\nran: 90\ndid: 3 50\n");
  CHECK(h.last.Bad() && Make(h, false).title == "Hang while a song was loading (build 156)" && Make(h, false).log[0] == "hang: no answer for 30 s");
  h.last = ReadRun("title loaded\nexit: status 1\n");
  CHECK(h.last.Bad() && Make(h, false).title == "The game closed with error 1 (build 156)");
  CHECK(ReadRun("menu\nPROBLEM 1\n").Bad() && !ReadRun("menu\nPROBLEM 1\nREPORTED\n").Bad() && !ReadRun("menu\nPROBLEM 99\n").Bad());
  // A crash outside the program (abort): the callers name it.
  h.last = ReadRun("CRASH signal=6 code=0 addr=0x0 rip=0x880001234 rsp=0x1 anchor(Breadcrumb)=0x69a8c0 base=0x400000 end=0x3670000\n  stack[2]=0x69b000\n  stack[3]=0x69c000\n");
  CHECK(Make(h, false).title == "Crash SIGABRT from 29b000 29c000 (build 156)" && Make(h, false).what == "The game crashed before the main menu.");
  // The player updated after the crash: the report names the build that crashed.
  h.last = ReadRun("version: 02.005.150\nmenu\nHANG 30\nran: 90\ndid: 2 10\n");
  const Report old = Make(h, false);
  CHECK(old.title == "Hang in the main menu (build 150)" && old.version == "02.005.150");
  CHECK(std::find(old.log.begin(), old.log.end(), "updated since: 02.005.156") != old.log.end());
  CHECK(ReadRun("version: /data/x 1\nmenu\nHANG 30\n").version.empty());
  h.last = ReadRun("version: 02.005.150\nmenu\n");
  CHECK(Make(h, false).version == "02.005.156");
  // How many songs a player has is not in it.
  CHECK(LogLines(Line("08:00:00", "[phone page] 924 songs: 3 without a file")).empty());
  // From Settings without any problem.
  const Report plain = Make(Console(), true);
  CHECK(plain.title == "Problem (build 156)" && plain.what.empty() && !plain.log.empty());
  CHECK(Url(plain, 425).find("&what=") == std::string::npos);
  // Bad versions and numbers are not copied either.
  Facts bad = Console();
  bad.version = "PlantedUser", bad.firmware = 0;
  Private(Text(Make(bad, false)), "report with a bad version");

  // A real log and real notes, to be read by a person: problem-report-test <log> [<notes>]
  if (argc > 1) {
    const auto read = [](const char* path) {
      std::ifstream in(path, std::ios::binary);
      return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    if (argc > 2) f.last = ReadRun(read(argv[2]));
    f.last.log = LogLines(read(argv[1]));
    std::cout << Text(Make(f, false)) << "\n" << Url(Make(f, false), 425) << "\n";
  }
  std::cout << "problem report: every check passed\n";
}
