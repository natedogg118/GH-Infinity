// menu_patch - this version's menus, made on the PS5 from the game's own files and menus.patch (menu_patch.cpp).
#pragma once

#include <atomic>
#include <filesystem>
#include <string>

namespace ghwor::menu_patch {

/** Whether there is a patch and the pack new-menus in `mods` was not made from it. */
bool Needed(const std::filesystem::path& patch, const std::filesystem::path& mods);
/** Makes the pack and switches it on. Empty when that worked, else what went wrong; the pack is then as it was before. */
std::string Apply(const std::filesystem::path& patch, const std::filesystem::path& assets, const std::filesystem::path& mods,
                  void (*progress)(int done, int total), const std::atomic<bool>& stop);

}  // namespace ghwor::menu_patch
