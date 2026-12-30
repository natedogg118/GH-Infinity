// player_data_ps5 - what src/player_data.cpp needs to know from the console, asked once, at the first use of the folder
// (GhworApp::OnConfigure, before the SDK opens its log). Each answer is logged: docs/PS5-player-data.md has the open questions.
#include <rex/platform.h>

#if REX_PLATFORM_PS5

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

#include <fcntl.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../player_data.h"
#include "../safe_file.h"
#include "ps5_title.h"

// A title's libkernel has this one, not statfs: build 126 did not link with that.
extern "C" int _fstatfs(int fd, struct statfs* out);

namespace ghwor::player_data {
namespace {

namespace fs = std::filesystem;

std::string RandomId() {
  std::random_device random;
  char text[20];
  std::snprintf(text, sizeof text, "%08x%08x", unsigned(random()), unsigned(random()));
  return text;
}

int MountOf(const char* folder, struct statfs& out) {
  const int fd = open(folder, O_RDONLY | O_DIRECTORY);
  if (fd < 0) return -1;
  const int result = _fstatfs(fd, &out), error = errno;
  close(fd);
  errno = error;
  return result;
}

/** What the system says of a folder, for the log. False when there is none. */
bool Ask(const fs::path& folder, struct stat& status, struct statfs& mount, std::vector<std::string>& log) {
  char line[400];
  errno = 0;
  if (stat(folder.c_str(), &status) != 0) {
    if (errno != ENOENT) std::snprintf(line, sizeof line, "%s: stat errno %d", folder.c_str(), errno), log.push_back(line);
    return false;
  }
  if (MountOf(folder.c_str(), mount) != 0) {
    std::snprintf(line, sizeof line, "%s: device %llx, fstatfs errno %d", folder.c_str(), (unsigned long long)status.st_dev, errno);
    std::memset(&mount, 0, sizeof mount);
  } else {
    std::snprintf(line, sizeof line, "%s: device %llx, %.*s from %.*s on %.*s, %llu MB", folder.c_str(), (unsigned long long)status.st_dev,
                  int(sizeof mount.f_fstypename), mount.f_fstypename, int(sizeof mount.f_mntfromname), mount.f_mntfromname,
                  int(sizeof mount.f_mntonname), mount.f_mntonname, (unsigned long long)(mount.f_blocks * mount.f_bsize >> 20));
  }
  log.push_back(line);
  return true;
}

Choice Decide() {
  std::vector<std::string> asked;
  Console console;
  console.title_id = TitleId(safe_file::Read(console.title / "sce_sys/param.json").value_or(""));
  if (const char* const wish = std::getenv("GHWOR_PLAYER_DATA")) console.wish = wish;
  for (int i = 0; i < 8; ++i) console.drives.push_back("/mnt/usb" + std::to_string(i));
  console.drives.insert(console.drives.end(), {"/mnt/ext0", "/mnt/ext1", "/data"});
  console.new_id = RandomId;
  console.connected = [&asked](const fs::path& drive) {
    if (drive == "/data") return true;
    struct stat own{}, parent{};
    struct statfs mount{}, above{};
    if (!Ask(drive, own, mount, asked)) return false;
    return !Ask(drive.parent_path(), parent, above, asked) || own.st_dev != parent.st_dev ||
           std::memcmp(&mount.f_fsid, &above.f_fsid, sizeof mount.f_fsid) != 0;
  };
  console.own_drive = [&asked, &console] {
    const std::string token = "player data: this start is " + RandomId();
    ps5::Breadcrumb(token.c_str());
    struct stat status{};
    struct statfs mount{};
    fs::path from;
    if (Ask(console.title, status, mount, asked)) from = std::string(mount.f_mntfromname, strnlen(mount.f_mntfromname, sizeof mount.f_mntfromname));
    for (const fs::path& drive : console.drives) Ask(drive, status, mount, asked);
    return FindOwnDrive(console.drives, console.title_id, from, token);
  };

  Choice choice;
  try {
    choice = Choose(console);
    if (choice.outside && choice.stopped.empty()) {
      for (std::string& line : FollowMove(choice.folder, console.title)) choice.log.push_back(std::move(line));
    }
  } catch (const std::exception& e) {  // the drive, in the middle of it: not a reason to begin with an empty save
    choice = {};
    choice.folder = console.title / "stopped";
    choice.stopped = std::string("The drive did not answer while the game looked for your saves (") + e.what() + ").";
  }
  choice.log.insert(choice.log.begin(), asked.begin(), asked.end());
  choice.log.push_back(choice.folder.string());
  for (const std::string& line : choice.log) ps5::Breadcrumb(("player data: " + line).c_str());

  if (choice.outside) {
    // The player's own switches, which an update of the title does not take away. The title's file wins.
    ps5::ReadEnvFile((choice.folder / "ps5-env.txt").c_str(), false);
  }
  if (choice.outside || !choice.stopped.empty()) {
    setenv("MESA_SHADER_CACHE_DIR", (choice.folder / "radv-shader-cache").c_str(), 0);  // else the driver takes /app0's
  }
  return choice;
}

}  // namespace

const Choice& Current() {
  static const Choice choice = Decide();
  return choice;
}

}  // namespace ghwor::player_data

#endif  // REX_PLATFORM_PS5
