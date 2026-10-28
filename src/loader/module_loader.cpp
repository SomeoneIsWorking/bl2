#include "loader/module_loader.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <cctype>

namespace bl2::loader {
namespace {

// Forwarder chains in system DLLs are short; a longer one is a cycle.
constexpr int kMaxForwarderDepth = 8;

std::string lower(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
    return std::tolower(c);
  });
  return out;
}

// Windows appends ".dll" to a module name without an extension.
std::string module_key(std::string_view dll) {
  std::string key = lower(dll);
  if (key.find('.') == std::string::npos) {
    key += ".dll";
  }
  return key;
}

std::string symbol_text(const pe::ImportEntry &entry) {
  return entry.symbol.empty() ? "#" + std::to_string(entry.ordinal) : entry.symbol;
}

} // namespace

ModuleLoader::ModuleLoader(guest::AddressSpace &space,
                           const std::filesystem::path &search_dir,
                           UnresolvedImports &unresolved)
    : space_(space), unresolved_(unresolved) {
  for (const auto &entry : std::filesystem::directory_iterator(search_dir)) {
    if (entry.is_regular_file()) {
      files_.emplace(lower(entry.path().filename().string()), entry.path());
    }
  }
}

pe::MappedImage &ModuleLoader::map(const pe::PeFile &file) {
  modules_.push_back(std::make_unique<pe::MappedImage>(file, space_));
  pe::MappedImage &image = *modules_.back();
  loaded_.emplace(lower(image.name()), &image);
  unbound_.push_back(&image);
  lucent::info("loader",
               "mapped {} at {:#010x} size {:#x}{}",
               image.name(),
               image.base(),
               image.size(),
               image.base() == image.preferred_base() ? "" : " (relocated)");
  return image;
}

const pe::MappedImage &ModuleLoader::load_executable(const pe::PeFile &file) {
  const pe::MappedImage &executable = map(file);
  while (!unbound_.empty()) {
    const pe::MappedImage *next = unbound_.front();
    unbound_.pop_front();
    bind(*next);
  }
  return executable;
}

pe::MappedImage *ModuleLoader::module_for(std::string_view dll) {
  const std::string key = module_key(dll);
  if (auto found = loaded_.find(key); found != loaded_.end()) {
    return found->second;
  }
  if (absent_.contains(key)) {
    return nullptr;
  }
  const auto file = files_.find(key);
  if (file == files_.end()) {
    absent_.insert(key);
    return nullptr;
  }
  return &map(pe::PeFile(file->second));
}

void ModuleLoader::bind(const pe::MappedImage &image) {
  for (const pe::ImportedModule &imported : image.imports()) {
    if (imported.delay_loaded) {
      if (!files_.contains(module_key(imported.dll))) {
        for (const pe::ImportEntry &entry : imported.entries) {
          unresolved_.record(image.name(), imported.dll, symbol_text(entry), true);
        }
      }
      continue;
    }
    for (const pe::ImportEntry &entry : imported.entries) {
      const auto address = resolve(imported.dll, entry, 0);
      if (!address || !space_.write32(entry.slot, *address)) {
        unresolved_.record(image.name(), imported.dll, symbol_text(entry), false);
      }
    }
  }
}

std::optional<std::uint32_t> ModuleLoader::resolve(std::string_view dll, const pe::ImportEntry &entry, int depth) {
  const pe::MappedImage *provider = module_for(dll);
  if (provider == nullptr) {
    return std::nullopt;
  }
  const auto target = entry.symbol.empty() ? provider->find_export(entry.ordinal) : provider->find_export(entry.symbol);
  if (!target) {
    return std::nullopt;
  }
  if (target->forwarder.empty()) {
    return target->address;
  }
  return resolve_forwarder(target->forwarder, depth + 1);
}

std::optional<std::uint32_t> ModuleLoader::resolve_forwarder(std::string_view forwarder, int depth) {
  const auto dot = forwarder.rfind('.');
  if (depth > kMaxForwarderDepth || dot == std::string_view::npos) {
    return std::nullopt;
  }
  pe::ImportEntry entry;
  const std::string_view symbol = forwarder.substr(dot + 1);
  if (symbol.starts_with('#')) {
    entry.ordinal = static_cast<std::uint16_t>(std::stoul(std::string(symbol.substr(1))));
  } else {
    entry.symbol = std::string(symbol);
  }
  return resolve(forwarder.substr(0, dot), entry, depth);
}

} // namespace bl2::loader
