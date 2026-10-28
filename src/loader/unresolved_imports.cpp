#include "loader/unresolved_imports.hpp"

#include <lucent/log.h>

namespace bl2::loader {

void UnresolvedImports::record(std::string_view importer, std::string_view dll, std::string symbol, bool delay_loaded) {
  by_module_[{std::string(importer), std::string(dll), delay_loaded}].push_back(std::move(symbol));
}

std::size_t UnresolvedImports::count() const {
  std::size_t total = 0;
  for (const auto &[key, symbols] : by_module_) {
    total += symbols.size();
  }
  return total;
}

void UnresolvedImports::report() const {
  for (const auto &[key, symbols] : by_module_) {
    const auto &[importer, dll, delay_loaded] = key;
    std::string names;
    for (const std::string &symbol : symbols) {
      names += names.empty() ? symbol : " " + symbol;
    }
    lucent::warn("imports",
                 "unresolved {} {} imports of {}{}: {}",
                 symbols.size(),
                 dll,
                 importer,
                 delay_loaded ? " (delay-loaded)" : "",
                 names);
  }
  lucent::info("imports", "{} unresolved imports", count());
}

} // namespace bl2::loader
