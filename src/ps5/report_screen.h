// report_screen - "Report a problem" on the TV: the question after a run that ended badly, and the report itself with a QR code
// that opens GitHub on a phone (src/problem_report.h). The game sends nothing by itself.
#pragma once

#include <memory>

namespace rex::ui {
class IDialog;
class IUISystem;
}
namespace rex::hid {
class IInputSystem;
}

namespace ghwor::report_screen {

void Register(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input);
/** Settings, System, "Report a problem": shows it once the settings menu is closed. */
void Open();
/** The game's main thread, each frame. Asks once on the main menu when the last run ended badly. */
void OnMainFrame();
/** The question before the game loads, when it did not come as far as the main menu the last time. Null: nothing to ask. */
std::unique_ptr<rex::ui::IDialog> AtStart(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input);
/** The screen of AtStart is still open. */
bool Shown();

}  // namespace ghwor::report_screen
