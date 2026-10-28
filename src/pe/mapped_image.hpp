#pragma once

#include "guest/address_space.hpp"
#include "pe/pe_file.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bl2::pe {

struct ImportEntry {
  std::string symbol; // empty when imported by ordinal
  std::uint16_t ordinal = 0;
  std::uint32_t slot = 0; // guest address of the IAT entry
};

struct ImportedModule {
  std::string dll;
  bool delay_loaded = false;
  std::vector<ImportEntry> entries;
};

struct ExportTarget {
  std::uint32_t address = 0; // zero for a forwarder
  std::string forwarder;     // "DLL.Symbol" or "DLL.#ordinal"
};

// A PE32 image placed in guest memory: headers and sections copied, base relocations applied when
// it could not land at its preferred base. Import and export tables are read back from guest memory.
class MappedImage {
public:
  // Throws std::runtime_error when the image cannot be placed or its tables are malformed.
  MappedImage(const PeFile &file, guest::AddressSpace &space);

  [[nodiscard]] const std::string &name() const {
    return name_;
  }
  [[nodiscard]] std::uint32_t base() const {
    return base_;
  }
  [[nodiscard]] std::uint32_t preferred_base() const {
    return preferred_base_;
  }
  [[nodiscard]] std::uint32_t size() const {
    return size_;
  }

  [[nodiscard]] const std::vector<ImportedModule> &imports() const {
    return imports_;
  }
  [[nodiscard]] std::optional<ExportTarget> find_export(std::string_view symbol) const;
  [[nodiscard]] std::optional<ExportTarget> find_export(std::uint16_t ordinal) const;

private:
  struct ThunkTables {
    std::uint32_t names_rva = 0; // the lookup table, or the IAT itself when there is none
    std::uint32_t slots_rva = 0;
  };

  void copy_sections(const PeFile &file) const;
  void relocate(const PeFile &file) const;
  void read_imports(const PeFile &file);
  void read_delay_imports(const PeFile &file);
  void read_exports(const PeFile &file);
  [[nodiscard]] std::vector<ImportEntry> read_thunks(const ThunkTables &tables) const;
  [[nodiscard]] std::string read_string(std::uint32_t address) const;
  [[nodiscard]] std::uint32_t rva32(std::uint32_t rva) const;
  [[nodiscard]] std::optional<ExportTarget> export_at(std::uint32_t function_rva) const;

  guest::AddressSpace &space_;
  std::string name_;
  std::uint32_t base_ = 0;
  std::uint32_t preferred_base_ = 0;
  std::uint32_t size_ = 0;
  std::vector<ImportedModule> imports_;

  DataDirectory export_directory_;
  std::uint32_t ordinal_base_ = 0;
  std::vector<std::uint32_t> export_functions_;
  std::vector<std::pair<std::string, std::uint16_t>> export_names_;
};

} // namespace bl2::pe
