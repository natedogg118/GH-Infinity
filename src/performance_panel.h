// performance_panel - the start screen's panel (docs/PS5.md "The start screen"): the frame rate that is on, in the middle
// of the player's own picture, and the orange fret to change it, which starts the game again.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

#include <rex/ui/ui_system.h>

struct ImTextureData;

namespace guest_qb {
class Arena;
}

namespace ghwor::performance_panel {

/** The layer that draws the picture while the start screen shows, for the whole session. */
std::unique_ptr<rex::ui::IDialog> CreateDialog();

/** A PNG or JPEG file as a picture for the UI's drawing, null without it. Never freed: the drawing keeps the address. */
ImTextureData* LoadPicture(const std::filesystem::path& path);

uint32_t GlobalsBytes();
void SetGlobals(uint8_t* base, guest_qb::Arena& arena);

/** Each frame on the game's main thread: whether the screen shows, and whether the orange fret was pressed. */
void OnMainFrame();

/** Closes the game the way Quit Game does and starts it again (PS5: ExitTitle, src/ps5/ps5_title.cpp). Any thread. */
void Restart();
/** Whether Restart asked for the end that comes now. */
bool Restarting();

}  // namespace ghwor::performance_panel
