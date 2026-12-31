// guitar_driver - see guitar_driver.h. After GHWoR-PS5's rex_guitar.cpp by gangouskhan (GPL-3.0 with this project's additional
// terms). A thread of its own looks for guitars and reads them. It never writes to a USB device.
#include "guitar_driver.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <rex/driver_module.h>
#include <rex/hid/input_driver.h>
#include <rex/logging/log_category.h>

#include "guitar.h"
#include "guitar_reading.h"
#include "guitar_setup.h"
#include "usb.h"
#include "../../safe_file.h"

namespace ghwor::ps5 {
namespace {

using namespace std::chrono_literals;
using namespace rex::hid;
using rex::ErrorCategory;
using rex::Result;
using Clock = std::chrono::steady_clock;

constexpr size_t kGuitars = 4;

struct Slot {
  PadDeviceID id{};
  uint16_t vid = 0, pid = 0;
  gh::GuitarReading reading;
  gh::GuitarState state;  // as the game's: with the calibration of a saved setup
  std::optional<gh::GuitarSetup> setup;
  const char* reader = "";
  uint64_t reports = 0;
  uint16_t seen = 0;  // every button that went down since the guitar came, as the game's
  int most_whammy = 0, most_tilt = 0;  // percent
};
int Whammy(const gh::GuitarPad& pad) { return (int(pad.thumb_rx) + 32768) * 100 / 65535; }
int Tilt(const gh::GuitarPad& pad) { return std::max(0, int(pad.thumb_ry)) * 100 / 32767; }

// The mutex is never held during USB input or output.
struct Shared {
  std::mutex mutex;
  std::array<Slot, kGuitars> slots{};
  std::array<std::string, kGuitars> status;
  std::string unknown;  // "vid:pid" of a guitar maker's device that no table here has

  std::vector<gh::GuitarSetup> setups;
  std::filesystem::path folder, reports;
  uint32_t user = 0;
  bool checking = false;
  bool quiet = false;  // the controls screen's live test
  PadDeviceID checked{};  // the guitar that is checked; the rest of its last one stays for the report
  uint16_t vid = 0, pid = 0;
  const char* reader = "";
  gh::GuitarCheck check;
};
Shared& Get() {
  static Shared shared;
  return shared;
}

// These need the lock.
Slot* Find(PadDeviceID id) {
  if (id == kInvalidPadDeviceID) return nullptr;
  for (Slot& slot : Get().slots) {
    if (slot.id == id) return &slot;
  }
  return nullptr;
}
void TakeSetup(Slot& slot) {
  slot.setup.reset();
  for (const gh::GuitarSetup& setup : Get().setups) {
    if (setup.vid == slot.vid && setup.pid == slot.pid) slot.setup = setup;
  }
}
void Remember(const gh::GuitarSetup& setup) {
  std::erase_if(Get().setups, [&](const gh::GuitarSetup& s) { return s.vid == setup.vid && s.pid == setup.pid; });
  Get().setups.push_back(setup);
  for (Slot& slot : Get().slots) TakeSetup(slot);
}
uint64_t Ms(Clock::time_point time) {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count());
}

const char* ReaderName(gh::UsbRoute route) {
  switch (route) {
    case gh::UsbRoute::direct: return "USB";
    case gh::UsbRoute::fs: return "USB FS";
    case gh::UsbRoute::usbd: return "USBD";
    case gh::UsbRoute::hid: return "System HID";
  }
  return "";
}

class GuitarDriver final : public IInputDriver {
 public:
  ~GuitarDriver() override { Shutdown(); }

  std::string_view GetName() const override { return "guitar"; }

  Result<void> Initialize(rex::IDriverContext&) override {
    if (worker_.joinable()) return rex::Ok();
    auto readers = std::make_unique<Readers>();
    readers->usb[0].collect_hints(true);
    try {
      worker_ = std::thread([this, readers = std::move(readers)] {
        while (!stop_.load(std::memory_order_acquire)) {
          const bool active = Poll(*readers);
          std::this_thread::sleep_for(active ? 1ms : 10ms);
        }
      });
    } catch (const std::system_error& error) {
      return rex::Err(ErrorCategory::kPlatform, "the guitars' thread did not start", error.code().value());
    }
    return rex::Ok();
  }

  void Shutdown() override {
    stop_.store(true, std::memory_order_release);
    if (worker_.joinable()) worker_.join();
    stop_.store(false, std::memory_order_release);
    std::lock_guard lock(Get().mutex);
    for (Slot& slot : Get().slots) Disconnect(slot);
  }

  rex::u64 GetDeviceRevision() const override { return revision_.load(std::memory_order_acquire); }

  void EnumerateDevices(std::vector<PadDevice>& out) override {
    out.clear();
    std::lock_guard lock(Get().mutex);
    for (const Slot& slot : Get().slots) {
      if (slot.id == kInvalidPadDeviceID) continue;
      PadDevice& device = out.emplace_back();
      device.id = slot.id;
      device.name = gh::guitar_name(slot.vid, slot.pid);
      device.info.type = gh::is_xplorer(slot.vid, slot.pid)     ? PadType::kX360
                         : gh::is_p3_guitar(slot.vid, slot.pid) ? PadType::kPS3
                         : gh::is_ps5_guitar(slot.vid, slot.pid) ? PadType::kPS5
                                                                : PadType::kPS4;
      device.info.vendor = device.identity.vendor = slot.vid;
      device.info.product = device.identity.product = slot.pid;
      device.whammy_bar = device.whammy_rests = true;
    }
  }

  Result<PadState> GetDeviceState(PadDeviceID id) override {
    std::lock_guard lock(Get().mutex);
    Slot* slot = Find(id);
    if (!slot) return rex::Err<PadState>(ErrorCategory::kNotFound, "the guitar is gone");
    slot->reading.Settle(Clock::now());
    PadState state;
    if (Get().checking || Get().quiet) {
      state.thumb_rx = -32768;  // the whammy bar at rest
      return state;
    }
    state.buttons = slot->reading.buttons();
    state.thumb_rx = slot->reading.whammy();
    state.thumb_ry = slot->reading.tilt();
    return state;
  }

  Result<PadCapabilities> GetDeviceCapabilities(PadDeviceID id) override {
    std::lock_guard lock(Get().mutex);
    const Slot* slot = Find(id);
    if (!slot) return rex::Err<PadCapabilities>(ErrorCategory::kNotFound, "the guitar is gone");
    PadCapabilities caps;
    caps.subtype = gh::is_xplorer(slot->vid, slot->pid) ? 7 : 6;
    caps.supported.buttons = 0xF13F;  // A B X Y, LB, the D-pad, Start and Back
    caps.supported.thumb_rx = caps.supported.thumb_ry = 32767;
    return caps;
  }

  Result<void> SetDeviceVibration(PadDeviceID id, const PadVibration&) override {
    std::lock_guard lock(Get().mutex);
    if (!Find(id)) return rex::Err(ErrorCategory::kNotFound, "the guitar is gone");
    return rex::Ok();  // no motors
  }

  rex::u16 TakeDevicePresses(PadDeviceID id) override {
    std::lock_guard lock(Get().mutex);
    Slot* slot = Find(id);
    const rex::u16 presses = slot ? slot->reading.TakePresses() : 0;
    return Get().checking || Get().quiet ? 0 : presses;
  }

 private:
  struct Readers {
    std::array<gh::UsbGuitar, kGuitars> usb;
    std::array<std::string, kGuitars> status, details;
    std::vector<uint32_t> others;  // logged
    unsigned hints = 0;
  };

  static void Check(const Slot& slot, const gh::GuitarState& state, Clock::time_point now) {
    Shared& shared = Get();
    if (!Find(shared.checked)) {
      // The only guitar, or of several the first on which a fret is pressed.
      const auto there = std::count_if(shared.slots.begin(), shared.slots.end(), [](const Slot& s) { return s.id != kInvalidPadDeviceID; });
      if (there > 1 && !state.frets && !state.solo_frets) return;
      shared.checked = slot.id;
      shared.vid = slot.vid;
      shared.pid = slot.pid;
      shared.reader = slot.reader;
      shared.check = {};
    }
    if (shared.checked == slot.id) shared.check.Sample(state, Ms(now));
  }

  void Update(size_t i, uint16_t vid, uint16_t pid, const char* reader, const gh::GuitarState& raw) {
    std::lock_guard lock(Get().mutex);
    Slot& slot = Get().slots[i];
    if (slot.id == kInvalidPadDeviceID || vid != slot.vid || pid != slot.pid) {
      slot = {};
      slot.vid = vid;
      slot.pid = pid;
      slot.id = PadDeviceID{revision_.fetch_add(1, std::memory_order_release) + 1};
      TakeSetup(slot);
    }
    const Clock::time_point now = Clock::now();
    slot.reader = reader;
    if (Get().checking) Check(slot, raw, now);  // what the guitar sends itself
    const gh::GuitarState state = gh::Calibrated(slot.setup ? &*slot.setup : nullptr, raw);
    const gh::GuitarPad pad = gh::to_xinput(state);
    slot.state = state;
    ++slot.reports;
    slot.seen |= pad.buttons;
    slot.most_whammy = std::max(slot.most_whammy, Whammy(pad));
    slot.most_tilt = std::max(slot.most_tilt, Tilt(pad));
    slot.reading.Update(pad, now);
  }

  void Disconnect(Slot& slot) {
    if (slot.id == kInvalidPadDeviceID) return;
    slot = {};
    revision_.fetch_add(1, std::memory_order_release);
  }

  // Whether a guitar is there: it is then read again after 1 ms.
  bool Poll(Readers& readers) {
    std::array<uint16_t, kGuitars> claimed{};
    for (size_t i = 0; i < kGuitars; ++i) claimed[i] = readers.usb[i].location();
    bool active = false, look = true;  // one search for all the empty places
    for (size_t i = 0; i < kGuitars; ++i) {
      gh::UsbGuitar& usb = readers.usb[i];
      if (!claimed[i] && !look) continue;
      const bool was_open = claimed[i] != 0;
      gh::UsbReport report;
      for (int burst = 0; burst < 32 && usb.poll(report, claimed); ++burst) {
        gh::GuitarState state;
        if (gh::decode_guitar(report.vid, report.pid, report.data, report.size, state)) {
          Update(i, report.vid, report.pid, ReaderName(usb.route()), state);
        }
      }
      claimed[i] = usb.location();
      if (!claimed[i]) look = false;
      if (usb.connected()) {
        active = true;
        std::lock_guard lock(Get().mutex);
        Get().slots[i].reading.Settle(Clock::now());
      } else if (was_open || !claimed[i]) {
        std::lock_guard lock(Get().mutex);
        Disconnect(Get().slots[i]);
      }
      if (readers.status[i] != usb.status() || readers.details[i] != usb.details()) {
        readers.status[i] = usb.status();
        readers.details[i] = usb.details();
        if (!i || was_open || claimed[i]) {
          REXHID_INFO("[guitar {}] {}{}{}", i + 1, readers.status[i], readers.details[i].empty() ? "" : " | ", readers.details[i]);
        }
        std::lock_guard lock(Get().mutex);
        Get().status[i] = readers.status[i];
      }
    }
    NoteOthers(readers);
    return active;
  }

  // Each USB device that is no guitar, once: its IDs only. A new guitar's IDs are found that way.
  void NoteOthers(Readers& readers) {
    readers.usb[0].each_other([&](uint16_t vid, uint16_t pid) {
      const uint32_t id = uint32_t(vid) << 16 | pid;
      for (uint32_t seen : readers.others) {
        if (seen == id) return;
      }
      readers.others.push_back(id);
      REXHID_INFO("[guitar] USB {:04x}:{:04x} is no guitar this game knows", vid, pid);
    });
    const auto hints = readers.usb[0].hints();
    if (hints.size() == readers.hints) return;
    readers.hints = unsigned(hints.size());
    const auto& h = hints.back();
    REXHID_INFO("[guitar] USB {:04x}:{:04x} is a guitar maker's: interface {}, endpoint {:02x}, {} bytes", h.vid, h.pid, h.interface_id,
                h.endpoint, h.capacity);
    char text[16];
    std::snprintf(text, sizeof(text), "%04x:%04x", h.vid, h.pid);
    std::lock_guard lock(Get().mutex);
    Get().unknown = text;
  }

  std::atomic<uint64_t> revision_{0};
  std::atomic<bool> stop_{false};
  std::thread worker_;
};

class Provider final : public rex::IModule, public rex::IDriverModule {
 public:
  REX_MODULE_SERVES(rex::IDriverModule)

  std::string_view GetName() const override { return "rexhid-guitar"; }
  Result<void> Connect(rex::IInterfaceFactory&) override { return rex::Ok(); }
  void Disconnect() override {}
  Result<void> Init() override { return rex::Ok(); }
  void Shutdown() override {}
  rex::IInterface* QueryInterface(std::string_view name, rex::u32 version) override {
    return rex::FindModuleInterface<rex::IDriverModule>(*this, name, version);
  }
  std::span<const rex::DriverRegistration> GetDrivers() const override {
    static constexpr rex::DriverRegistration kDrivers[] = {
        {rex::DriverType::kInput, "guitar", rex::GraphicsFamily::kNone,
         []() -> std::unique_ptr<rex::IDriver> { return std::make_unique<GuitarDriver>(); }}};
    return kDrivers;
  }
};

}  // namespace

rex::IModule* GuitarModule() {
  static Provider provider;
  return &provider;
}

std::string GuitarJson() {
  std::lock_guard lock(Get().mutex);
  // The names and states are this program's own texts: letters, digits, spaces, "():.".
  std::string out = "{\"status\":\"" + Get().status[0] + "\",\"unknown\":\"" + Get().unknown + "\",\"guitars\":[";
  bool first = true;
  for (const Slot& slot : Get().slots) {
    if (slot.id == kInvalidPadDeviceID) continue;
    const gh::GuitarPad pad = gh::to_xinput(slot.state);
    char text[256];
    std::snprintf(text, sizeof(text),
                  "%s{\"name\":\"%s\",\"buttons\":%d,\"seen\":%d,\"whammy\":%d,\"tilt\":%d,\"most_whammy\":%d,\"most_tilt\":%d,\"reports\":%llu,\"setup\":%s}",
                  first ? "" : ",", gh::guitar_name(slot.vid, slot.pid), pad.buttons, slot.seen, Whammy(pad), Tilt(pad), slot.most_whammy,
                  slot.most_tilt, static_cast<unsigned long long>(slot.reports), slot.setup && slot.setup->saved ? "true" : "false");
    out += text;
    first = false;
  }
  return out + "]}";
}

GuitarNow ReadGuitar() {
  std::lock_guard lock(Get().mutex);
  for (const Slot& slot : Get().slots) {
    if (slot.id == kInvalidPadDeviceID) continue;
    const gh::GuitarPad pad = gh::to_xinput(slot.state);
    return {gh::guitar_name(slot.vid, slot.pid), uint16_t(pad.buttons), slot.seen, int(Whammy(pad)), int(Tilt(pad)),
            slot.setup && slot.setup->saved};
  }
  return {};
}

void QuietGuitars(bool quiet) {
  std::lock_guard lock(Get().mutex);
  Get().quiet = quiet;
}

void LoadGuitarSetups(const std::filesystem::path& folder, uint32_t user, const std::filesystem::path& reports) {
  std::vector<gh::GuitarSetup> setups = gh::LoadSetups(folder, user);
  REXHID_INFO("[guitar check] {} guitars known", setups.size());
  std::lock_guard lock(Get().mutex);
  Get().setups = std::move(setups);
  Get().folder = folder;
  Get().reports = reports;
  Get().user = user;
  for (Slot& slot : Get().slots) TakeSetup(slot);
}

GuitarModel NewGuitar() {
  std::lock_guard lock(Get().mutex);
  for (const Slot& slot : Get().slots) {
    if (slot.id != kInvalidPadDeviceID && slot.reports && !slot.setup) return {slot.vid, slot.pid, gh::guitar_name(slot.vid, slot.pid)};
  }
  return {};
}

void GuitarAsked(const GuitarModel& model, bool keep) {
  const gh::GuitarSetup asked{model.vid, model.pid, false, 0, {}, {}};
  std::filesystem::path folder;
  uint32_t user = 0;
  {
    std::lock_guard lock(Get().mutex);
    Remember(asked);
    folder = Get().folder;
    user = Get().user;
  }
  if (!keep) return;
  if (const std::string error = gh::SaveSetup(folder, user, asked); !error.empty()) {
    REXHID_WARN("[guitar check] the answer is not saved: {}", error);
  }
}

void BeginGuitarCheck() {
  std::lock_guard lock(Get().mutex);
  Shared& shared = Get();
  shared.checking = true;
  shared.checked = {};
  shared.vid = shared.pid = 0;
  shared.check = {};
}

CheckView ReadGuitarCheck() {
  std::lock_guard lock(Get().mutex);
  Shared& shared = Get();
  if (!shared.checking || !Find(shared.checked)) return {};
  shared.check.Tick(Ms(Clock::now()));
  return {{shared.vid, shared.pid, gh::guitar_name(shared.vid, shared.pid)}, shared.check};
}

void SkipCheckStep() {
  std::lock_guard lock(Get().mutex);
  Get().check.Skip();
}

void RestartGuitarCheck() {
  std::lock_guard lock(Get().mutex);
  Get().check.Restart();
}

std::string EndGuitarCheck(bool save) {
  gh::GuitarCheck check;
  std::filesystem::path folder, reports;
  uint32_t user = 0;
  uint16_t vid = 0, pid = 0;
  const char* reader = "";
  bool there = false;
  {
    std::lock_guard lock(Get().mutex);
    Shared& shared = Get();
    if (!shared.checking) return {};
    there = Find(shared.checked) != nullptr;
    shared.checking = false;
    shared.checked = {};
    check = shared.check;
    folder = shared.folder, reports = shared.reports, user = shared.user;
    vid = shared.vid, pid = shared.pid, reader = shared.reader;
  }
  if (!vid) return save ? "no guitar is connected" : "";  // none was checked: no report
  std::string error;
  if (save) {
    const gh::GuitarSetup setup = check.Result(vid, pid);
    error = gh::SaveSetup(folder, user, setup);
    if (error.empty()) {
      std::lock_guard lock(Get().mutex);
      Remember(setup);
    }
  }
  const char* const outcome = !error.empty() ? "not saved, the drive refused it" : save ? "saved" : there ? "closed without saving" : "the guitar was disconnected";
  char name[48];
  std::snprintf(name, sizeof(name), "guitar-check-%04x-%04x.txt", vid, pid);
  const std::string trouble = safe_file::Replace(reports / name, gh::CheckReport(check, vid, pid, reader, outcome), false);
  REXHID_INFO("[guitar check] {:04x}:{:04x} {}, passed {:03x}, report {}", vid, pid, outcome, check.passed(), trouble.empty() ? name : trouble);
  if (!error.empty()) REXHID_WARN("[guitar check] not saved: {}", error);
  return error;
}

}  // namespace ghwor::ps5
