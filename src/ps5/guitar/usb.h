// From GHWoR-PS5 v1.1.1 by gangouskhan (https://github.com/gangouskhan/GHWoR-PS5), GPL-3.0 with this project's additional
// terms. Changes for this port are marked "this port".
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <span>

namespace gh {

class UsbInput;
enum class UsbRoute : uint8_t { direct, fs, usbd, hid };

struct UsbReport {
  uint16_t vid = 0;
  uint16_t pid = 0;
  uint8_t data[128]{};
  size_t size = 0;
};

// Single reader. Poll regularly on the input thread and clear held buttons
// when connected() becomes false. A false poll alone means no new report.
class UsbGuitar {
 public:
  UsbGuitar() = default;
  UsbGuitar(const UsbGuitar&) = delete;
  UsbGuitar& operator=(const UsbGuitar&) = delete;
  ~UsbGuitar();

  // The bus and address identify the open receiver, including while it is
  // waiting for its first sample. All readers in a group use one I/O thread.
  uint16_t location() const noexcept { return location_; }
  bool poll(UsbReport& report, std::span<const uint16_t> claimed = {}) noexcept;
  bool connected() const noexcept { return connected_; }
  const char* status() const noexcept { return status_; }
  const char* details() const noexcept { return details_; }
  // Last recognised ID is also available when opening its endpoint failed.
  uint16_t vendor() const noexcept { return detected_vid_; }
  uint16_t product() const noexcept { return detected_pid_; }
  uint16_t detected_location() const noexcept { return detected_location_; }
  size_t rejected_length() const noexcept { return rejected_length_; }
  UsbRoute route() const noexcept;
  void prefer(uint16_t vid, uint16_t pid, UsbRoute method) noexcept {
    preferred_vid_ = vid;
    preferred_pid_ = pid;
    preferred_ = method;
  }
  bool access_denied() const noexcept { return access_denied_; }

  // Manual setup only. Some vendors also sell ordinary gamepads. These
  // hints describe a cached descriptor and never qualify a device for input.
  struct Hint {
    uint16_t vid, pid, capacity;
    uint8_t interface_id, endpoint;
  };
  void collect_hints(bool enabled) noexcept {
    hints_enabled_ = enabled;
    hint_count_ = 0;
  }
  std::span<const Hint> hints() const noexcept { return {hints_, hint_count_}; }
  // This port: the IDs of the devices that are no guitar, for the log.
  template <class F>
  void each_other(F&& f) const {
    for (unsigned i = 0; i < other_count_; ++i) f(others_[i].vid, others_[i].pid);
  }

 private:
  // This port: the devices that are no guitar, by bus and address. Each is asked for its ID every ten searches (10 s), not
  // every second: the game's own drive is one of them. One that is unplugged is forgotten at once. The ten searches are for a
  // guitar whose mode switch brings it back at the same address between two searches.
  struct Other {
    uint16_t location, vid, pid;
  };
  Other others_[32]{};
  unsigned other_count_ = 0, searches_ = 0;
  void note_unknown(int control) noexcept;
  Hint hints_[4]{};
  unsigned hint_count_ = 0;
  bool hints_enabled_ = false;
  void scan(std::span<const uint16_t> claimed) noexcept;
  int open_input(int control, const char* control_path, unsigned bus, unsigned address) noexcept;
  void close_input() noexcept;
  UsbInput* alternate_ = nullptr;
  int fd_ = -1;
  uint16_t location_ = 0;
  uint16_t vid_ = 0;
  uint16_t pid_ = 0;
  size_t read_size_ = 0;
  size_t rejected_length_ = 0;
  bool connected_ = false;
  bool access_denied_ = false;
  bool yield_reader_ = false;
  uint16_t detected_vid_ = 0, detected_pid_ = 0, detected_location_ = 0;
  uint16_t preferred_vid_ = 0, preferred_pid_ = 0;
  UsbRoute preferred_ = UsbRoute::direct;
  // Continue a failed read only on the same receiver. Never carry a failed
  // method over to a different model, another USB port, or the next scan cycle.
  uint16_t retry_location_ = 0, retry_vid_ = 0, retry_pid_ = 0;
  uint8_t tried_ = 0;
  uint64_t deadline_ms_ = 0;
  char status_[80] = "Waiting for USB guitar";
  char details_[224]{};
};

namespace usb_detail {

constexpr size_t kReportSize = 64;  // PS4 and PS5 USB guitar input reports
constexpr size_t kXplorerPacket = 32;  // 20-byte input in a 32-byte endpoint

// Only the Xplorer's first interface carries the guitar. The composite
// device also has interrupt inputs for other functions. Never open those.
inline uint8_t xplorer_endpoint(const uint8_t* config, size_t length) noexcept {
  if (!config || length < 9 || config[0] != 9 || config[1] != 2 ||
      length != static_cast<size_t>(config[2] | (config[3] << 8)) ||
      !config[4] || !config[5]) return 0;
  bool primary = false, seen = false, guitar = false, input = false, output = false;
  for (size_t i = 9; i < length;) {
    const auto* d = config + i;
    if (d[0] < 2 || d[0] > length - i) return 0;
    if (d[1] == 4) {
      if (d[0] < 9) return 0;
      primary = d[2] == 0 && d[3] == 0;
      if (primary) {
        if (seen || d[4] != 2 || d[5] != 0xff || d[6] != 0x5d || d[7] != 1) return 0;
        seen = true;
      }
    } else if (primary && d[1] == 0x21) {
      // XUSB 1.10, alternate guitar (subtype 7).
      if (guitar || d[0] < 5 || d[2] != 0x10 || d[3] != 1 || d[4] != 7) return 0;
      guitar = true;
    } else if (primary && d[1] == 5) {
      if (d[0] < 7 || (d[3] & 3) != 3 || d[4] != kXplorerPacket || d[5] || !d[6])
        return 0;
      if (d[2] == 0x81 && !input) input = true;
      else if (d[2] == 0x02 && !output) output = true;
      else return 0;
    }
    i += d[0];
  }
  return guitar && input && output ? 1 : 0;
}

struct InputEndpoint {
  uint8_t interface_id = 0;
  uint8_t address = 0;
  uint16_t packet = 0;
  uint8_t index = 0;
};

// USB 2.0, sections 9.6.3, 9.6.5 and 9.6.6. Parse the entire descriptor
// chain before accepting a node. Composite guitars can have audio inputs.
// Return the interrupt IN endpoint number (zero denotes no usable endpoint).
inline uint8_t guitar_endpoint(const uint8_t* config, size_t length,
                                InputEndpoint* result = nullptr,
                                size_t required = kReportSize) noexcept {
  if (result) *result = {};
  if (!config || length < 9 || config[0] != 9 || config[1] != 2 ||
      length != static_cast<size_t>(config[2] | (config[3] << 8))) {
    return 0;
  }
  bool hid = false;
  uint8_t interface_id = 0;
  unsigned interfaces = 0;
  InputEndpoint endpoint{};
  for (size_t i = 9; i < length;) {
    const uint8_t* d = config + i;
    if (d[0] < 2 || d[0] > length - i) return 0;
    if (d[1] == 4) {  // interface, default alternate setting, non-boot HID
      if (d[0] < 9) return 0;
      if (d[3] == 0 && ++interfaces > 255) return 0;
      interface_id = d[2];
      hid = d[3] == 0 && d[4] != 0 && d[5] == 3 && d[6] == 0 && d[7] == 0;
    } else if (d[1] == 5 && hid) {
      if (d[0] < 7) return 0;
      const unsigned packet = d[4] | (d[5] << 8);
      if (d[2] > 0x80 && d[2] <= 0x8f && (d[3] & 3) == 3 &&
          required && packet >= required && packet <= sizeof(UsbReport::data)) {
        if (endpoint.address) return 0;  // no guessing between interfaces
        endpoint = {interface_id, d[2], static_cast<uint16_t>(packet), uint8_t(interfaces - 1)};
      }
    }
    i += d[0];
  }
  if (result) *result = endpoint;
  return endpoint.address & 0x0f;
}

}  // namespace usb_detail
}  // namespace gh
