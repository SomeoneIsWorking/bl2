#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace bl2::pe {

enum class Directory : std::uint8_t {
  Export = 0,
  Import = 1,
  BaseRelocation = 5,
  DelayImport = 13,
};

struct DataDirectory {
  std::uint32_t rva = 0;
  std::uint32_t size = 0;
};

struct Section {
  std::string name;
  std::uint32_t rva = 0;
  std::uint32_t virtual_size = 0;
  std::uint32_t raw_offset = 0;
  std::uint32_t raw_size = 0;
};

// An x86 PE32 file read whole from disk, headers parsed. Throws std::runtime_error naming the path
// and the first malformed field.
class PeFile {
public:
  explicit PeFile(const std::filesystem::path &path);

  [[nodiscard]] const std::filesystem::path &path() const {
    return path_;
  }
  [[nodiscard]] std::span<const std::uint8_t> bytes() const {
    return bytes_;
  }
  [[nodiscard]] std::uint32_t image_base() const {
    return image_base_;
  }
  [[nodiscard]] std::uint32_t size_of_image() const {
    return size_of_image_;
  }
  [[nodiscard]] std::uint32_t size_of_headers() const {
    return size_of_headers_;
  }
  [[nodiscard]] const std::vector<Section> &sections() const {
    return sections_;
  }
  [[nodiscard]] DataDirectory directory(Directory which) const {
    return directories_[static_cast<std::size_t>(which)];
  }

private:
  std::filesystem::path path_;
  std::vector<std::uint8_t> bytes_;
  std::uint32_t image_base_ = 0;
  std::uint32_t size_of_image_ = 0;
  std::uint32_t size_of_headers_ = 0;
  std::vector<Section> sections_;
  std::array<DataDirectory, 16> directories_{};
};

} // namespace bl2::pe
