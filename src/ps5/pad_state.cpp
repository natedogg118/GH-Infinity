// ghwor - what the controllers send, for the phone page's button test. The phone asks a few times a second, so a watch
// on SDL's events keeps each press until the phone has read it. It only reads: the game gets every press as before.

#include "pad_state.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <mutex>

namespace ghwor::ps5 {
namespace {

// The bits: song_buttons.h's kButtons in their order, then BACK (a click of the touch pad; the PS5 keeps Create) and Options. -1: a trigger, which is an axis.
constexpr int kButtons[] = {-1,
                            SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
                            SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
                            -1,
                            SDL_GAMEPAD_BUTTON_SOUTH,
                            SDL_GAMEPAD_BUTTON_EAST,
                            SDL_GAMEPAD_BUTTON_WEST,
                            SDL_GAMEPAD_BUTTON_NORTH,
                            SDL_GAMEPAD_BUTTON_DPAD_UP,
                            SDL_GAMEPAD_BUTTON_DPAD_DOWN,
                            SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                            SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
                            SDL_GAMEPAD_BUTTON_LEFT_STICK,
                            SDL_GAMEPAD_BUTTON_RIGHT_STICK,
                            SDL_GAMEPAD_BUTTON_BACK,
                            SDL_GAMEPAD_BUTTON_START};
constexpr uint32_t kL2 = 1u << 0, kR2 = 1u << 3;
constexpr int kTriggerDown = 8000;  // of 32767

std::atomic<uint32_t> g_new{0};   // pressed since the last answer
std::atomic<uint32_t> g_seen{0};  // pressed since ForgetPads

void Pressed(uint32_t bits) {
  g_new |= bits;
  g_seen |= bits;
}

bool SDLCALL Watch(void*, SDL_Event* event) {
  if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
    for (size_t i = 0; i < std::size(kButtons); ++i) {
      if (kButtons[i] == int(event->gbutton.button)) Pressed(1u << i);
    }
  } else if (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && event->gaxis.value > kTriggerDown) {
    if (event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) Pressed(kL2);
    if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) Pressed(kR2);
  }
  return true;
}

int Percent(SDL_Gamepad* pad, SDL_GamepadAxis x, SDL_GamepadAxis y) {
  const int far = std::max(std::abs(int(SDL_GetGamepadAxis(pad, x))), std::abs(int(SDL_GetGamepadAxis(pad, y))));
  return std::min(100, far * 100 / 32767);
}

}  // namespace

PadNow ReadPads() {
  static std::once_flag once;
  std::call_once(once, [] { SDL_AddEventWatch(Watch, nullptr); });
  uint32_t held = 0;
  int pads = 0, left = 0, right = 0, count = 0;
  if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
    for (int i = 0; i < count; ++i) {
      SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);  // the driver opened it: null when it did not
      if (!pad) continue;
      ++pads;
      for (size_t b = 0; b < std::size(kButtons); ++b) {
        if (kButtons[b] >= 0 && SDL_GetGamepadButton(pad, SDL_GamepadButton(kButtons[b]))) held |= 1u << b;
      }
      if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > kTriggerDown) held |= kL2;
      if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > kTriggerDown) held |= kR2;
      left = std::max(left, Percent(pad, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY));
      right = std::max(right, Percent(pad, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY));
    }
    SDL_free(ids);
  }
  g_seen |= held;
  return {pads, held | g_new.exchange(0), g_seen.load(), left, right};
}

std::string PadJson() {
  const PadNow now = ReadPads();
  return "{\"pads\":" + std::to_string(now.pads) + ",\"buttons\":" + std::to_string(now.buttons) + ",\"seen\":" +
         std::to_string(now.seen) + ",\"left\":" + std::to_string(now.left) + ",\"right\":" + std::to_string(now.right) + "}";
}

void ForgetPads() { g_new = 0, g_seen = 0; }

}  // namespace ghwor::ps5
