// guitar_screen - the guitar check on the TV (docs/PS5.md, "The guitar check"): Settings, System, "Check the guitar", and
// offered once on the main menu for a guitar without a saved setup. Drawn by the SDK's ImGui layer over the game's menu.
#pragma once

#include <rex/hid/input_system.h>
#include <rex/ui/ui_system.h>

namespace ghwor::guitar_screen {

// From the app's OnInit: reads the user's saved setups too.
void Register(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input);

// Opens the check once the settings menu is closed. Any thread.
void Open();

// Once a frame on the game's main thread. `free`: the main menu shows, with no dialog box over it (src/quit_prompt.cpp).
void OnMainMenu(bool free);
void OnMainFrame();

}  // namespace ghwor::guitar_screen
