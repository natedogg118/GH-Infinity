// controls_screen - Settings, System, "Controller and guitar": what each button plays, with pictures, and live tests of
// the controller and the USB guitar. The phone page's Controls tab has the same screens (ps5/phone/index.html).
#pragma once

namespace rex::ui {
class IUISystem;
}
namespace rex::hid {
class IInputSystem;
}

namespace ghwor::controls_screen {

void Register(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input);
/** Shows it once the settings menu is closed. */
void Open();
/** The game's main thread, each frame. */
void OnMainFrame();

}  // namespace ghwor::controls_screen
