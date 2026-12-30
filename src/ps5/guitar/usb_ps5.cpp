// From GHWoR-PS5 v1.1.1 by gangouskhan (https://github.com/gangouskhan/GHWoR-PS5), GPL-3.0 with this project's additional
// terms. Changes for this port are marked "this port".
#include "usb.h"
#include "guitar.h"
#include "usb_input.h"

#include <algorithm>
#include <iterator>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <dev/usb/usb_ioctl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace gh {
namespace {

constexpr uint64_t kRescanMs = 1000;
constexpr uint64_t kSilenceMs = 2000;
// The automatic controls prompt lasts 2.7 s. Give each reader time for an
// initial report (including a 500 ms FS timeout) within that same window.
constexpr uint64_t kFirstReportMs = 550;
constexpr uint64_t kNextReaderMs = 20;
constexpr int kReadFlags = O_RDONLY | O_NONBLOCK;

constexpr uint8_t route_bit(UsbRoute method) {
  return uint8_t(1u << unsigned(method));
}
constexpr uint8_t available_routes(bool xplorer) {
  return route_bit(UsbRoute::direct) | route_bit(UsbRoute::fs) | route_bit(UsbRoute::usbd) |
         (xplorer ? 0 : route_bit(UsbRoute::hid));
}
const char* route_name(UsbRoute method) {
  switch (method) {
    case UsbRoute::hid: return "HID";
    case UsbRoute::fs: return "FS";
    case UsbRoute::usbd: return "USBD";
    default: return "direct";
  }
}

uint64_t now_ms() noexcept {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return static_cast<uint64_t>(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

}  // namespace

UsbGuitar::~UsbGuitar() { close_input(); }

UsbRoute UsbGuitar::route() const noexcept {
  if (!alternate_) return UsbRoute::direct;
  if (alternate_->hid()) return UsbRoute::hid;
  return alternate_->service() ? UsbRoute::usbd : UsbRoute::fs;
}

void UsbGuitar::close_input() noexcept {
  delete alternate_;
  alternate_ = nullptr;
  if (fd_ >= 0) close(fd_);
  fd_ = -1;
  yield_reader_ = false;
}

// Only called for device IDs in guitar.cpp. The active descriptor is cached
// by ugen. Never issue control transfers or take an interface from its driver.
int UsbGuitar::open_input(int control, const char* control_path, unsigned bus, unsigned address) noexcept {
  const bool xplorer = is_xplorer(vid_, pid_);
  details_[0] = 0;
  access_denied_ = false;
  uint8_t config[4096]{};
  usb_gen_descriptor request{};
  request.ugd_data = config;
  request.ugd_maxlen = sizeof(config);
  request.ugd_config_index = USB_UNCONFIG_INDEX;
  if (xplorer) {
    // Use the active index as in the console capture. This is read-only.
    int index = -1;
    if (ioctl(control, USB_GET_CONFIG, &index) == 0 && index >= 0 && index < USB_UNCONFIG_INDEX)
      request.ugd_config_index = static_cast<uint8_t>(index);
  }
  if (ioctl(control, USB_GET_FULL_DESC, &request) != 0) {
    snprintf(status_, sizeof(status_), "USB %04x:%04x config error %d", vid_, pid_, errno);
    return -1;
  }
  usb_detail::InputEndpoint info{0, 0x81, usb_detail::kXplorerPacket};
  const size_t required = is_p3_guitar(vid_, pid_) ? kP3ReportSize : usb_detail::kReportSize;
  const unsigned endpoint = request.ugd_actlen > sizeof(config) ? 0 :
      xplorer ? usb_detail::xplorer_endpoint(config, request.ugd_actlen)
              : usb_detail::guitar_endpoint(config, request.ugd_actlen, &info, required);
  if (!endpoint) {
    snprintf(status_, sizeof(status_), "USB %04x:%04x no unique %s input",
             vid_, pid_, xplorer ? "XUSB" : "HID");
    return -1;
  }
  char path[48];
  snprintf(path, sizeof(path), "/dev/usb/%u.%u.%u", bus, address, endpoint);
  const uint16_t location = static_cast<uint16_t>((bus << 8) | address);
  const bool saved = preferred_vid_ == vid_ && preferred_pid_ == pid_;
  const auto first = saved ? preferred_ : UsbRoute::direct;

  if (retry_location_ != location || retry_vid_ != vid_ || retry_pid_ != pid_)
    tried_ = 0;
  retry_location_ = location;
  retry_vid_ = vid_;
  retry_pid_ = pid_;

  usb_detail::Attempts attempts;
  const uint8_t previous = tried_;
  if (previous & route_bit(UsbRoute::direct)) strcpy(attempts.direct, "tried");
  if (previous & route_bit(UsbRoute::hid)) strcpy(attempts.system, "tried");
  if (previous & route_bit(UsbRoute::fs)) strcpy(attempts.fs, "tried");
  if (previous & route_bit(UsbRoute::usbd)) strcpy(attempts.service, "tried");
  const auto record = [&] {
    snprintf(details_, sizeof(details_),
             "%s %u.%u if=%u ep=%02x packet=%u direct=%s usb_fs=%s%s usbd=%s hid=%s first=%s",
             guitar_name(vid_, pid_), bus, address, info.interface_id, info.address, info.packet,
             attempts.direct, attempts.read_only ? "read-only/" : "", attempts.fs,
             attempts.service, attempts.system, route_name(first));
  };
  // A saved method gets the first attempt, including System HID. Fall through
  // the normal list exactly once. A reader that opened but never returned a
  // valid sample must not starve the remaining readers on the next poll.
  int error = 0;
  bool changed = false;
  const auto still_present = [&] {
    uint16_t vid, pid;
    return usb_detail::identify(control, vid, pid) && vid == vid_ && pid == pid_;
  };
  for (const auto method : {first, UsbRoute::direct, UsbRoute::hid, UsbRoute::fs, UsbRoute::usbd}) {
    if ((xplorer && method == UsbRoute::hid) || (tried_ & route_bit(method))) continue;
    tried_ |= route_bit(method);
    if (method == UsbRoute::direct) {
      const int input = open(path, kReadFlags);
      if (input < 0) {
        error = errno;
        snprintf(attempts.direct, sizeof(attempts.direct), "%d", error);
        access_denied_ = error == EACCES || error == EPERM;
        // A missing endpoint node need not mean the receiver was unplugged.
        if ((error == ENODEV || error == ENXIO) && !still_present()) {
          changed = true;
          break;
        }
        continue;
      }
      // A hot-unplug between opens must not redirect reads to a new device.
      if (!still_present()) {
        close(input);
        strcpy(attempts.direct, "changed");
        changed = true;
        break;
      }
      int allow_short = 1;
      ioctl(input, USB_SET_RX_SHORT_XFER, &allow_short);
      read_size_ = info.packet;
      strcpy(attempts.direct, "active");
      record();
      snprintf(status_, sizeof(status_), "USB %04x:%04x waiting for input", vid_, pid_);
      return input;
    }
    auto* reader = new (std::nothrow) UsbInput(vid_, pid_, info);
    if (!reader) { error = ENOMEM; break; }
    if (reader->begin(method, control, control_path, bus, address, attempts)) {
      alternate_ = reader;
      access_denied_ = false;
      record();
      snprintf(status_, sizeof(status_), "%s %s waiting for input",
               guitar_name(vid_, pid_), reader->route());
      return control;
    }
    changed = reader->replaced();
    delete reader;
    if (changed) break;
  }
  record();
  if (changed)
    snprintf(status_, sizeof(status_), "USB %04x:%04x device changed", vid_, pid_);
  else if (previous)
    snprintf(status_, sizeof(status_), "%s no remaining input method", guitar_name(vid_, pid_));
  else
    snprintf(status_, sizeof(status_), "%s input unavailable (%d)", guitar_name(vid_, pid_),
             error ? error : EIO);
  tried_ = 0;
  return -1;
}

void UsbGuitar::note_unknown(int control) noexcept {
  if (hint_count_ >= std::size(hints_) || !known_guitar_vendor(vid_)) return;
  for (const auto& h : hints())
    if (h.vid == vid_ && h.pid == pid_) return;
  // Restrict the hint to a single plausible non-boot HID interrupt input.
  // No input handle, report data, strings, USB address or serial number.
  uint8_t config[4096]{};
  usb_gen_descriptor request{};
  request.ugd_data = config;
  request.ugd_maxlen = sizeof(config);
  request.ugd_config_index = USB_UNCONFIG_INDEX;
  usb_detail::InputEndpoint input{};
  if (ioctl(control, USB_GET_FULL_DESC, &request) == 0 && request.ugd_actlen <= sizeof(config) &&
      usb_detail::guitar_endpoint(config, request.ugd_actlen, &input, kP3ReportSize))
    hints_[hint_count_++] = {vid_, pid_, input.packet, input.interface_id, input.address};
}

void UsbGuitar::scan(std::span<const uint16_t> claimed) noexcept {
  details_[0] = 0;
  access_denied_ = false;
  detected_vid_ = detected_pid_ = detected_location_ = 0;
  rejected_length_ = 0;
  bool found = false;
  int error = 0;
  // The diagnostic checks both names for endpoint zero. Some PS5 setups
  // expose only the numbered nodes. Probe each physical address once.
  if (++searches_ % 10 == 0) other_count_ = 0;  // this port
  uint8_t seen[256][16]{};
  uint8_t listed[256][16]{};  // this port: every device the folders name
  for (bool alias : {true, false}) {
    DIR* devices = opendir(alias ? "/dev" : "/dev/usb");
    if (!devices) {
      if (alias) error = errno;
      continue;
    }
    while (const dirent* entry = readdir(devices)) {
      unsigned bus, address;
      if (sscanf(entry->d_name, alias ? "ugen%3u.%3u" : "%3u.%3u", &bus, &address) != 2 ||
          bus > 255 || address < 2 || address > 127) continue;
      char name[32], path[48];
      snprintf(name, sizeof(name), alias ? "ugen%u.%u" : "%u.%u.0", bus, address);
      if (strcmp(entry->d_name, name) != 0) continue;
      const uint16_t location = static_cast<uint16_t>((bus << 8) | address);
      if (std::find(claimed.begin(), claimed.end(), location) != claimed.end()) continue;
      auto& byte = seen[bus][address / 8];
      const auto mask = 1u << (address % 8);
      if (byte & mask) continue;
      listed[bus][address / 8] |= mask;
      if (std::any_of(others_, others_ + other_count_, [&](const Other& o) { return o.location == location; })) {
        byte |= mask;
        continue;
      }
      snprintf(path, sizeof(path), alias ? "/dev/%s" : "/dev/usb/%s", name);
      const int control = open(path, kReadFlags);
      if (control < 0) {
        if (errno == EACCES || errno == EPERM) error = errno;
        continue;
      }
      if (!usb_detail::identify(control, vid_, pid_)) {
        error = errno;
      } else {
        byte |= mask;
        if (guitar_name(vid_, pid_)) {
          found = true;
          detected_vid_ = vid_;
          detected_pid_ = pid_;
          detected_location_ = location;
          rejected_length_ = 0;
          fd_ = open_input(control, path, bus, address);
        } else {
          if (hints_enabled_) note_unknown(control);
          if (other_count_ < std::size(others_)) others_[other_count_++] = {location, vid_, pid_};
        }
      }
      if (fd_ != control) close(control);
      if (fd_ >= 0) {
        location_ = location;
        break;
      }
    }
    closedir(devices);
    if (fd_ >= 0) break;
  }
  if (found) return;
  // The whole list was read: forget what is not in it any more.
  other_count_ = unsigned(std::remove_if(others_, others_ + other_count_, [&](const Other& o) {
    return !(listed[o.location >> 8][(o.location & 0xff) / 8] & (1u << (o.location & 7)));
  }) - others_);
  tried_ = 0;
  if (error) {
    snprintf(status_, sizeof(status_), "USB discovery incomplete (error %d)", error);
  } else {
    snprintf(status_, sizeof(status_), "No supported USB guitar");
  }
}

bool UsbGuitar::poll(UsbReport& report, std::span<const uint16_t> claimed) noexcept {
  report.size = 0;
  // A synchronous system read can wait up to 8 ms. Never repeat that
  // wait in the same Fret Test frame or in an input-thread drain loop.
  if (yield_reader_) {
    yield_reader_ = false;
    return false;
  }
  const uint64_t now = now_ms();
  if (fd_ < 0) {
    if (now < deadline_ms_) return false;
    scan(claimed);
    deadline_ms_ = now + (fd_ < 0 ? kRescanMs : kFirstReportMs);
    if (fd_ < 0) return false;
  }
  // Read a single report to preserve rapid up/down edges in the receive FIFO.
  ssize_t count;
  if (alternate_) {
    count = alternate_->receive(report.data);
    if (count < 0) errno = static_cast<int>(-count);
  } else {
    count = read(fd_, report.data, read_size_);
  }
  // Drain at most the four short status packets seen at Xplorer startup.
  // Never consume a second gameplay sample in the same poll.
  for (int i = 0; !alternate_ && i < 4 && count == 3 && is_xplorer(vid_, pid_) &&
       report.data[0] != 0; ++i) {
    count = read(fd_, report.data, read_size_);
  }
  const int read_error = count < 0 ? errno : 0;
  if (count > 0) {
    report.vid = vid_;
    report.pid = pid_;
    report.size = static_cast<size_t>(count);
    GuitarState sample;
    if (decode_guitar(vid_, pid_, report.data, report.size, sample)) {
      deadline_ms_ = now + kSilenceMs;
      if (!connected_) {
        // A working session ends this round of attempts. If that reader
        // later stalls, let every other reader try again.
        tried_ = route_bit(route());
        snprintf(status_, sizeof(status_), "USB %04x:%04x receiving%s%s", vid_, pid_,
                 alternate_ ? " via " : "", alternate_ ? alternate_->route() : "");
        connected_ = true;
      }
      yield_reader_ = alternate_ && alternate_->service();
      return true;
    }
    rejected_length_ = report.size;
    if (now < deadline_ms_) return false;
    // The first P3 byte contains fret presses, not a report ID.
    snprintf(status_, sizeof(status_), "USB %04x:%04x unexpected report (%zu bytes)",
             vid_, pid_, report.size);
  } else if (read_error == EAGAIN || read_error == EWOULDBLOCK || read_error == EINTR) {
    if (now < deadline_ms_) return false;
    snprintf(status_, sizeof(status_), "USB %04x:%04x input timed out", vid_, pid_);
  } else {
    snprintf(status_, sizeof(status_), "USB %04x:%04x disconnected (error %d)",
             vid_, pid_, read_error);
  }
  const bool removed = connected_ && (!count || read_error == ENXIO || read_error == ENODEV);
  const bool more = !removed && (available_routes(is_xplorer(vid_, pid_)) & ~tried_);
  const size_t used = strlen(details_);
  snprintf(details_ + used, sizeof(details_) - used, " failed=%s transfer_error=%d fallback=%d",
           route_name(route()), alternate_ ? alternate_->transfer_error() : 0, int(more));
  if (!more) tried_ = 0;
  close_input();
  location_ = 0;
  connected_ = false;
  deadline_ms_ = now + (more ? kNextReaderMs : kRescanMs);
  return false;
}

}  // namespace gh
