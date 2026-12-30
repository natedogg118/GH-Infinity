// own_menus' texts: nothing here knows the game, so they run on a Mac for tests.
#include "own_menus.h"

#include <algorithm>
#include <cctype>

namespace ghwor::own_menus {

std::string Plain(std::string text, size_t most) {
  std::erase(text, '\\');
  if (text.size() <= most) return text;
  size_t end = most;
  while (end && (uint8_t(text[end]) & 0xC0) == 0x80) --end;  // not in the middle of a character
  return text.substr(0, end) + "...";
}

std::string When(const std::string& backup) {
  static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  constexpr std::string_view kShape = "dddd-dd-dd_dddddd";
  if (backup.size() < kShape.size()) return backup;
  for (size_t i = 0; i < kShape.size(); ++i) {
    if (kShape[i] == 'd' ? !std::isdigit(uint8_t(backup[i])) : backup[i] != kShape[i]) return backup;
  }
  const int month = std::stoi(backup.substr(5, 2));
  if (month < 1 || month > 12) return backup;
  return std::to_string(std::stoi(backup.substr(8, 2))) + " " + kMonths[month - 1] + " " + backup.substr(0, 4) + ", " +
         backup.substr(11, 2) + ":" + backup.substr(13, 2);
}

}  // namespace ghwor::own_menus
