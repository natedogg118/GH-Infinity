// setup_screen - the TV screen of the first start, while the game's files are missing (src/game_setup.h). Drawn by the SDK's
// ImGui layer: the game does not run yet.
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <rex/hid/input_system.h>
#include <rex/ui/ui_system.h>

namespace ghwor::setup_screen {

/** `folder`: the import folder as the player sees it. When the files are in place the program starts again. */
std::unique_ptr<rex::ui::IDialog> CreateDialog(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, std::string folder);
/** The game must not start: `why` (src/player_data.h). `close` is called when the player presses the button. */
std::unique_ptr<rex::ui::IDialog> CreateStopped(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input, std::string why,
                                                std::function<void()> close);

}  // namespace ghwor::setup_screen
