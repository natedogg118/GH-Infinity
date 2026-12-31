// rock-band-package-test <a Rock Band package with one song> <scratch folder>: the package through the phone page's upload
// and the importer (src/song_manager.cpp, src/ps5/song_import.cpp), then out again. rock-band-package-test.sh builds it.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>

#include "song_import.h"
#include "song_manager.h"

namespace fs = std::filesystem;
using namespace ghwor::song_manager;

int g_bad = 0;
void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  g_bad += !ok;
}
std::string Library() { return Handle("GET", "/library", "").json; }
bool Wait(const char* text) {
  for (int i = 0; i < 600; ++i) {
    if (Library().find(text) != std::string::npos) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  return false;
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  const fs::path package = argv[1], root = argv[2], songs = root / "songs", library = root / "clonehero";
  fs::remove_all(root);
  fs::create_directories(library);
  Check(song_import::PackageSongs(package).size() == 1, "one song in the package");
  Check(PackagePlace("s", "Beat It_rb3con") == fs::path("s/Downloads/Beat It/Beat It.rb3con") &&
            PackagePlace("s", "a.b.CON") == fs::path("s/Downloads/a_b/a_b.rb3con") && PackagePlace("s", "../x") == fs::path("s/Downloads/___x/___x.rb3con"),
        "the package's place");
  // One that an earlier run took and did not convert.
  const fs::path early = PackagePlace(songs, "early");
  fs::create_directories(early.parent_path());
  fs::copy_file(package, early);
  Start(songs, library, [](const std::string& line) { std::printf("     %s\n", line.c_str()); });
  Check(Wait("\"state\":\"done\""), "a package from before the start is converted");
  std::ofstream(root / "bad", std::ios::binary) << "CON " << std::string(100000, 'x');
  Received(root / "bad", "bad.rb3con");
  Check(Wait("or a Rock Band song package") && !fs::exists(PackagePlace(songs, "bad")), "a damaged package is refused");
  fs::copy_file(package, root / "up");
  Received(root / "up", "early.rb3con");
  Check(Wait("in the songs folder already") && fs::exists(early), "the same package is not taken twice");

  const song_import::Library have = song_import::Read(library);
  Check(have.songs.size() == 1 && have.left_out.empty(), "one song in the library");
  if (have.songs.empty()) return 1;
  std::ifstream in(library / "library.txt", std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(in), {}};
  std::printf("%s\n", text.substr(0, 3500).c_str());
  Check(text.find("source=rockband") != std::string::npos && text.find("package=" + early.string()) != std::string::npos, "played from the package");

  Check(Handle("POST", "/remove/" + have.songs[0].id, "").status == 200 && ApplyRemovals(songs, library) == 1, "taken out");
  Check(!fs::exists(early.parent_path()) && fs::exists(root / "songs-removed/early.rb3con") && song_import::Read(library).songs.empty(),
        "the package is in songs-removed");
  std::printf("%d failed\n", g_bad);
  std::fflush(stdout);
  std::_Exit(g_bad != 0);  // the worker's thread still runs
}
