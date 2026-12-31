// problem_watch - the console's side of problem reports (src/problem_report.h): reads how the last run ended, notices when the
// game stops answering, and collects the facts for a report.
#pragma once

#include <filesystem>

#include "../problem_report.h"

namespace rex::hid {
class IInputSystem;
}

namespace ghwor::problem_watch {

/** Before the game loads: the last run's notes (one small file). A thread reads its log. */
void Start(rex::hid::IInputSystem& input);
/** The title's threads run from now on: watches that they go on. */
void Watch();
/** The game's main thread, each frame. */
void OnMainFrame();

/** The last run ended badly, or an earlier one of which the player was not asked yet. */
bool Fresh();
/** It never came as far as the main menu, so the player is asked before the game loads. */
bool StartFailed();
/** The player has answered: not asked again about this one. */
void Asked();
/** The report was opened: the problems of this run are no news at the next start. */
void Reported();

problem_report::Facts Collect();
/** Writes the report beside the player's data. Its place as the player finds it, empty when it could not be written. */
std::string Save(const problem_report::Report& report);
/** GET /report and /report/song for the phone page. */
std::pair<int, std::string> Handle(std::string_view method, std::string_view path);

}  // namespace ghwor::problem_watch
