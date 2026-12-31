// ghwor - the launcher's settings inside the game (docs/technical/settings-menu.md): START + BACK held for a second
// anywhere, F1, or the first item of the game's Options, open a menu over the whole window.
#pragma once

#include <cstdint>

namespace guest_qb {
class Arena;
}
namespace rex::ui {
class IUISystem;
}

namespace ghwor::settings_menu {

// Gives the SDK's settings menu (IUISystem::SetSettingsMenu) this game's sections. From the app's OnInit, after
// ingame_menu::Register; nothing with ghwor.settings_menu off.
void Register(rex::ui::IUISystem& ui);

// The scripts' globals (src/imported_scripts.cpp, PatchOptions): the item of Options and its texts.
uint32_t GlobalsBytes();
void SetGlobals(uint8_t* base, guest_qb::Arena& arena);

// Once a frame on the game's main thread (GHWoRMainFrameHook).
void OnMainFrame();

// For a screen of ours over the game's menus (src/ps5/guitar/guitar_screen.cpp), on the main thread: whether one may show
// (no song, also not paused, and nothing loads), and, each frame that it shows, the main menu does not go to Party Play.
bool OnMenu();
void KeepMenu();
/** Opens the menu again as such a screen closes, at this heading of settings_table (a literal). */
void OpenAt(const char* section);

}  // namespace ghwor::settings_menu
