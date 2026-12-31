// import_screen - Settings, System, "Import games and songs": the discs and song packages that the game finds, imported with the
// controller or a guitar, without a phone. The work is game_import's: this asks it what the phone page's Import tab asks.
#pragma once

namespace rex::ui {
class IUISystem;
}
namespace rex::hid {
class IInputSystem;
}

namespace ghwor::import_screen {

void Register(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input);
/** Shows it once the settings menu is closed. */
void Open();
/** The game's main thread, each frame. */
void OnMainFrame();

}  // namespace ghwor::import_screen
