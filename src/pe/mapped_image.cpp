#include "pe/mapped_image.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace bl2::pe {
namespace {

constexpr std::uint32_t kOrdinalFlag = 0x80000000;
constexpr std::uint32_t kDelayRvaBased = 1;
constexpr std::uint16_t kRelocAbsolute = 0;
constexpr std::uint16_t kRelocHighLow = 3;
constexpr std::size_t kMaxString = 512;

} // namespace

MappedImage::MappedImage(const PeFile &file, guest::AddressSpace &space)
    : space_(space), name_(file.path().filename().string()), preferred_base_(file.image_base()),
      size_(file.size_of_image()) {
  if (space_.commit(preferred_base_, size_)) {
    base_ = preferred_base_;
  } else if (auto placed = space_.commit_anywhere(size_)) {
    base_ = *placed;
  } else {
    throw std::runtime_error(name_ + ": no room for " + std::to_string(size_) + " bytes of image");
  }
  copy_sections(file);
  if (base_ != preferred_base_) {
    relocate(file);
  }
  read_imports(file);
  read_delay_imports(file);
  read_exports(file);
}

void MappedImage::copy_sections(const PeFile &file) const {
  const auto bytes = file.bytes();
  if (!space_.write(base_, bytes.first(file.size_of_headers()))) {
    throw std::runtime_error(name_ + ": headers do not fit the image");
  }
  for (const Section &section : file.sections()) {
    const std::uint32_t span = section.virtual_size == 0 ? section.raw_size : section.virtual_size;
    const std::uint32_t copied = std::min(section.raw_size, span);
    if (copied != 0 && !space_.write(base_ + section.rva, bytes.subspan(section.raw_offset, copied))) {
      throw std::runtime_error(name_ + ": section " + section.name + " lies outside the image");
    }
  }
}

void MappedImage::relocate(const PeFile &file) const {
  const DataDirectory relocs = file.directory(Directory::BaseRelocation);
  if (relocs.size == 0) {
    throw std::runtime_error(name_ + ": preferred base is taken and the image has no relocations");
  }
  const std::uint32_t delta = base_ - preferred_base_;
  std::uint32_t block = relocs.rva;
  while (block + 8 <= relocs.rva + relocs.size) {
    const std::uint32_t page = rva32(block);
    const std::uint32_t block_size = rva32(block + 4);
    if (block_size < 8) {
      break;
    }
    for (std::uint32_t entry = block + 8; entry + 2 <= block + block_size; entry += 2) {
      const std::uint16_t word = space_.read16(base_ + entry).value_or(0);
      const auto type = static_cast<std::uint16_t>(word >> 12);
      if (type == kRelocAbsolute) {
        continue;
      }
      if (type != kRelocHighLow) {
        throw std::runtime_error(name_ + ": relocation type " + std::to_string(type) + " is not handled");
      }
      const std::uint32_t target = base_ + page + (word & 0x0fffu);
      if (!space_.write32(target, rva32(page + (word & 0x0fffu)) + delta)) {
        throw std::runtime_error(name_ + ": relocation outside the image");
      }
    }
    block += block_size;
  }
}

std::uint32_t MappedImage::rva32(std::uint32_t rva) const {
  if (auto value = space_.read32(base_ + rva)) {
    return *value;
  }
  throw std::runtime_error(name_ + ": table read outside the image");
}

std::string MappedImage::read_string(std::uint32_t address) const {
  std::string text;
  std::array<std::uint8_t, 1> byte{};
  while (text.size() < kMaxString && space_.read(address + static_cast<std::uint32_t>(text.size()), byte) &&
         byte[0] != 0) {
    text.push_back(static_cast<char>(byte[0]));
  }
  return text;
}

std::vector<ImportEntry> MappedImage::read_thunks(const ThunkTables &tables) const {
  std::vector<ImportEntry> entries;
  for (std::uint32_t i = 0;; ++i) {
    const std::uint32_t thunk = rva32(tables.names_rva + i * 4);
    if (thunk == 0) {
      break;
    }
    ImportEntry entry;
    entry.slot = base_ + tables.slots_rva + i * 4;
    if ((thunk & kOrdinalFlag) != 0) {
      entry.ordinal = static_cast<std::uint16_t>(thunk & 0xffffu);
    } else {
      entry.ordinal = space_.read16(base_ + thunk).value_or(0); // the hint
      entry.symbol = read_string(base_ + thunk + 2);
    }
    entries.push_back(std::move(entry));
  }
  return entries;
}

void MappedImage::read_imports(const PeFile &file) {
  const DataDirectory directory = file.directory(Directory::Import);
  if (directory.size == 0) {
    return;
  }
  for (std::uint32_t descriptor = directory.rva;; descriptor += 20) {
    const std::uint32_t names = rva32(descriptor);
    const std::uint32_t dll = rva32(descriptor + 12);
    const std::uint32_t slots = rva32(descriptor + 16);
    if (dll == 0 && slots == 0) {
      break;
    }
    ImportedModule module{read_string(base_ + dll), false, read_thunks({names != 0 ? names : slots, slots})};
    imports_.push_back(std::move(module));
  }
}

void MappedImage::read_delay_imports(const PeFile &file) {
  const DataDirectory directory = file.directory(Directory::DelayImport);
  if (directory.size == 0) {
    return;
  }
  for (std::uint32_t descriptor = directory.rva;; descriptor += 32) {
    const std::uint32_t attributes = rva32(descriptor);
    std::uint32_t dll = rva32(descriptor + 4);
    std::uint32_t slots = rva32(descriptor + 12);
    std::uint32_t names = rva32(descriptor + 16);
    if (dll == 0) {
      break;
    }
    if ((attributes & kDelayRvaBased) == 0) {
      dll -= preferred_base_;
      slots -= preferred_base_;
      names -= preferred_base_;
    }
    ImportedModule module{read_string(base_ + dll), true, read_thunks({names, slots})};
    imports_.push_back(std::move(module));
  }
}

void MappedImage::read_exports(const PeFile &file) {
  export_directory_ = file.directory(Directory::Export);
  if (export_directory_.size == 0) {
    return;
  }
  const std::uint32_t directory = export_directory_.rva;
  ordinal_base_ = rva32(directory + 16);
  const std::uint32_t function_count = rva32(directory + 20);
  const std::uint32_t name_count = rva32(directory + 24);
  const std::uint32_t functions = rva32(directory + 28);
  const std::uint32_t names = rva32(directory + 32);
  const std::uint32_t ordinals = rva32(directory + 36);
  for (std::uint32_t i = 0; i < function_count; ++i) {
    export_functions_.push_back(rva32(functions + i * 4));
  }
  for (std::uint32_t i = 0; i < name_count; ++i) {
    const std::uint16_t index = space_.read16(base_ + ordinals + i * 2).value_or(0);
    export_names_.emplace_back(read_string(base_ + rva32(names + i * 4)), index);
  }
}

std::optional<ExportTarget> MappedImage::export_at(std::uint32_t function_rva) const {
  if (function_rva == 0) {
    return std::nullopt;
  }
  if (function_rva >= export_directory_.rva && function_rva < export_directory_.rva + export_directory_.size) {
    return ExportTarget{0, read_string(base_ + function_rva)};
  }
  return ExportTarget{base_ + function_rva, {}};
}

std::optional<ExportTarget> MappedImage::find_export(std::string_view symbol) const {
  const auto named = std::find_if(export_names_.begin(), export_names_.end(), [symbol](const auto &entry) {
    return entry.first == symbol;
  });
  if (named == export_names_.end() || named->second >= export_functions_.size()) {
    return std::nullopt;
  }
  return export_at(export_functions_[named->second]);
}

std::optional<ExportTarget> MappedImage::find_export(std::uint16_t ordinal) const {
  if (ordinal < ordinal_base_ || ordinal - ordinal_base_ >= export_functions_.size()) {
    return std::nullopt;
  }
  return export_at(export_functions_[ordinal - ordinal_base_]);
}

} // namespace bl2::pe
