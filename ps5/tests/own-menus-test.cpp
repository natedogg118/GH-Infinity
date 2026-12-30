// The texts of src/own_menus_texts.cpp. Run: ps5/tests/own-menus-test.sh
#include <cassert>
#include <iostream>

#include "own_menus.h"

using namespace ghwor::own_menus;

int main() {
  assert(When("2026-12-27_104656") == "27 Dec 2026, 10:46");
  assert(When("2026-01-05_000159") == "5 Jan 2026, 00:01");
  assert(When("2026-13-05_000159") == "2026-13-05_000159");
  assert(When("") == "" && When("notes") == "notes");
  assert(Plain("AC\\nDC", 40) == "ACnDC");
  assert(Plain("Bj\xC3\xB6rk", 3) == "Bj...");  // the o is two bytes: not cut in half
  std::cout << "own menus: every check passed\n";
}
