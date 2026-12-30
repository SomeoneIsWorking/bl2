#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bl2::title {

// The controller page's rows for the devices, one each.
class DeviceRows {
public:
  // What a device can be set to, in the order the row shows them.
  enum class User : std::uint8_t { First, Second, Nobody };
  struct Row {
    std::string caption;
    User user = User::Nobody;
  };

  DeviceRows() = default;
  DeviceRows(const DeviceRows &) = delete;
  DeviceRows &operator=(const DeviceRows &) = delete;
  DeviceRows(DeviceRows &&) = delete;
  DeviceRows &operator=(DeviceRows &&) = delete;
  virtual ~DeviceRows() = default;

  virtual std::vector<Row> rows() = 0;
  // Where the row is: the page, its list, which is filled again when the choice moved another device too, the row's
  // place in it and the event the page knows the row by; no list when it was not chosen there.
  struct Place {
    std::uint32_t page = 0;
    std::uint32_t list = 0;
    std::uint32_t row = 0;
    std::uint32_t event = 0;
  };
  // `device` counts the rows() last asked for.
  virtual void choose(std::size_t device, User user, const Place &place) = 0;
};

} // namespace bl2::title
