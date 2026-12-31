// guitar_driver - USB guitars on the PS5 as guitars, with their whammy bar and tilt as axes (docs/PS5.md, "Real guitars").
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "guitar_setup.h"

namespace rex {
class IModule;
}

namespace ghwor::ps5 {

// Serves the input driver "guitar" (hid.drivers in src/startup.cpp).
rex::IModule* GuitarModule();

// What each guitar sends now, for the phone page.
std::string GuitarJson();

/** The first guitar connected, as GuitarJson has it. */
struct GuitarNow {
  const char* name = nullptr;  // null: none
  uint16_t buttons = 0, seen = 0;
  int whammy = 0, tilt = 0;  // percent
  bool setup = false;
};
GuitarNow ReadGuitar();
/** While `quiet` the guitars are at rest for the game and for the UI, and ReadGuitar still has their presses. */
void QuietGuitars(bool quiet);

// The guitar check (guitar_screen.cpp). Files are read and written on the caller's thread, never with the driver's lock held.

/** Reads the setups of this user of the console. Until then, and for a guitar without one, nothing is calibrated.
 *  `reports`: where the check's report goes. */
void LoadGuitarSetups(const std::filesystem::path& folder, uint32_t user, const std::filesystem::path& reports);

struct GuitarModel {
  uint16_t vid = 0, pid = 0;
  const char* name = nullptr;  // null: none
};
/** A connected guitar that sends reports, has no setup and was not asked about yet. */
GuitarModel NewGuitar();
/** This model is not asked about again: in this run, with `keep` at the next starts too. */
void GuitarAsked(const GuitarModel& model, bool keep);

/** Until EndGuitarCheck every USB guitar is at rest for the game and for the UI: its presses are the check's only. */
void BeginGuitarCheck();
struct CheckView {
  GuitarModel guitar;  // without a name: none is connected, or none of several has pressed a fret yet
  gh::GuitarCheck check;
};
CheckView ReadGuitarCheck();
void SkipCheckStep();
void RestartGuitarCheck();
/** Ends the check, saves it if asked to, and writes the report. What went wrong, empty when nothing did. */
std::string EndGuitarCheck(bool save);

}  // namespace ghwor::ps5
