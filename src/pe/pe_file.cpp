#include "pe/pe_file.hpp"

#include "pe/pe_layout.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>

namespace bl2::pe {
namespace {

constexpr std::uint16_t kDosMagic = 0x5a4d;
constexpr std::uint32_t kPeSignature = 0x00004550;
constexpr std::uint16_t kMachineI386 = 0x014c;
constexpr std::uint16_t kOptionalMagicPe32 = 0x010b;
constexpr std::uint32_t kSectionHeaderSize = 40;

[[noreturn]] void malformed(const std::filesystem::path &path, const char *what) {
  throw std::runtime_error(path.string() + ": " + what);
}

} // namespace

PeFile::PeFile(const std::filesystem::path &path) : path_(path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    malformed(path, "cannot open");
  }
  bytes_.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  const std::span<const std::uint8_t> file = bytes_;

  if (file.size() < 0x40 || load16(file, 0) != kDosMagic) {
    malformed(path, "no MZ header");
  }
  const std::uint32_t pe = load32(file, 0x3c);
  if (pe > file.size() || file.size() - pe < 24 || load32(file, pe) != kPeSignature) {
    malformed(path, "no PE signature");
  }
  if (load16(file, pe + 4) != kMachineI386) {
    malformed(path, "machine is not i386");
  }
  const std::uint16_t section_count = load16(file, pe + 6);
  const std::uint16_t optional_size = load16(file, pe + 20);

  const std::uint32_t optional = pe + 24;
  if (optional_size < 96 || file.size() - optional < optional_size || load16(file, optional) != kOptionalMagicPe32) {
    malformed(path, "optional header is not PE32");
  }
  image_base_ = load32(file, optional + 28);
  size_of_image_ = load32(file, optional + 56);
  size_of_headers_ = load32(file, optional + 60);
  const std::uint32_t directory_count = load32(file, optional + 92);
  for (std::uint32_t i = 0; i < directory_count && i < directories_.size(); ++i) {
    const std::uint32_t entry = optional + 96 + i * 8;
    if (entry + 8 > optional + optional_size) {
      malformed(path, "data directory past the optional header");
    }
    directories_[i] = {load32(file, entry), load32(file, entry + 4)};
  }

  const std::uint32_t table = optional + optional_size;
  if (file.size() < table + static_cast<std::size_t>(section_count) * kSectionHeaderSize) {
    malformed(path, "section table past end of file");
  }
  for (std::uint16_t i = 0; i < section_count; ++i) {
    const std::uint32_t header = table + i * kSectionHeaderSize;
    Section section;
    for (std::uint32_t c = 0; c < 8 && file[header + c] != 0; ++c) {
      section.name.push_back(static_cast<char>(file[header + c]));
    }
    section.virtual_size = load32(file, header + 8);
    section.rva = load32(file, header + 12);
    section.raw_size = load32(file, header + 16);
    section.raw_offset = load32(file, header + 20);
    if (section.raw_size != 0 &&
        (section.raw_offset > file.size() || file.size() - section.raw_offset < section.raw_size)) {
      malformed(path, "section data past end of file");
    }
    sections_.push_back(std::move(section));
  }
  if (size_of_headers_ > file.size() || size_of_headers_ > size_of_image_) {
    malformed(path, "headers larger than the file or image");
  }
}

} // namespace bl2::pe
