#pragma once

#include "guest/address_space.hpp"
#include "loader/unresolved_imports.hpp"
#include "pe/image_file.hpp"
#include "pe/mapped_image.hpp"

#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bl2::loader {

// Maps the executable and every guest DLL it reaches that ships beside it, and binds their import
// slots to guest exports. An import no guest module provides is recorded as unresolved; delay-loaded
// imports are bound by the guest's own delay-load helper at run time, so only a missing DLL is recorded.
class ModuleLoader {
public:
  ModuleLoader(guest::AddressSpace &space, const std::filesystem::path &search_dir, UnresolvedImports &unresolved);

  const pe::MappedImage &load_executable(const pe::ImageFile &file);

private:
  pe::MappedImage *module_for(std::string_view dll);
  void bind(const pe::MappedImage &image);
  std::optional<std::uint32_t> resolve(std::string_view dll, const pe::Import &entry, int depth);
  std::optional<std::uint32_t> resolve_forwarder(std::string_view forwarder, int depth);
  pe::MappedImage &map(const pe::ImageFile &file);

  guest::AddressSpace &space_;
  UnresolvedImports &unresolved_;
  std::unordered_map<std::string, std::filesystem::path> files_;
  std::unordered_map<std::string, pe::MappedImage *> loaded_;
  std::set<std::string> absent_;
  std::vector<std::unique_ptr<pe::MappedImage>> modules_;
  std::deque<pe::MappedImage *> unbound_;
};

} // namespace bl2::loader
