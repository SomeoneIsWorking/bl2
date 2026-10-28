#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace bl2::loader {

// Every import the loader could not bind, kept for the run-end report: one line per importing
// module and DLL, with the count and the symbols.
class UnresolvedImports {
public:
  void record(std::string_view importer, std::string_view dll, std::string symbol, bool delay_loaded);
  void report() const;
  [[nodiscard]] std::size_t count() const;

private:
  std::map<std::tuple<std::string, std::string, bool>, std::vector<std::string>> by_module_;
};

} // namespace bl2::loader
