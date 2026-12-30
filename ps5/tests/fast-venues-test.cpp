// Only the stages of src/fast_venues.h are for 120 FPS: not the ones measured as too slow, and not one that nobody measured.
#include "fast_venues.h"

#include <cstdio>
#include <set>

int main() {
  using fast_venues::Holds120;
  int failed = 0;
  const auto check = [&](bool ok, const char* what) { if (!ok) ++failed, std::printf("FAILED: %s\n", what); };
  std::set<std::string_view> once;
  for (const std::string_view key : fast_venues::kKeys) {
    check(once.insert(key).second, "a stage twice in the list");
    check(key.starts_with("load_z_") && !key.ends_with("_encore"), "a key that is not a stage's");
    check(Holds120(key) && Holds120(std::string(key) + "_encore"), "a listed stage or its encore");
  }
  for (const char* slow : {"load_z_riothouse", "load_z_barbarian", "load_z_finalbattle", "load_z_egypt", "load_z_epicstage", "load_z_subway", "load_z_festival", "load_z_cathedral", "load_z_mall", "load_z_nashville", "load_z_mexicocity", "load_z_paris", "load_z_dublin", "load_z_cabo", "load_z_vegas", "load_z_easterisland", "load_z_centralpark", "load_z_goth", "load_z_atlantis", "load_z_neworleans", "load_z_drum_kit", "load_z_forum", "load_z_dragrace", "load_z_amazon", "load_z_hotel", "load_z_houseband", "load_z_cairo", "load_z_punkstage"}) {
    check(!Holds120(slow) && !Holds120(std::string(slow) + "_encore"), slow);
  }
  for (const char* unknown : {"load_z_my_own_stage", "load_z_tokyo2", "z_tokyo", "load_z_", "_encore", ""}) check(!Holds120(unknown), unknown);
  check(Holds120("load_Z_Donnington"), "capitals");
  std::printf(failed ? "%d checks failed\n" : "every check passed (%d failed)\n", failed);
  return failed != 0;
}
