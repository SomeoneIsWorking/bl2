#include "steam/app_manifest.hpp"

#include <charconv>
#include <format>
#include <fstream>
#include <string_view>
#include <vector>

namespace bl2::steam {
namespace {

// The quoted tokens of one KeyValues line.
std::vector<std::string_view> quoted_tokens(std::string_view line) {
  std::vector<std::string_view> tokens;
  std::size_t at = line.find('"');
  while (at != std::string_view::npos) {
    const std::size_t end = line.find('"', at + 1);
    if (end == std::string_view::npos) {
      break;
    }
    tokens.push_back(line.substr(at + 1, end - at - 1));
    at = line.find('"', end + 1);
  }
  return tokens;
}

std::optional<std::uint32_t> number(std::string_view text) {
  std::uint32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc() || end != text.data() + text.size()) {
    return std::nullopt;
  }
  return value;
}

} // namespace

std::filesystem::path app_manifest_path(const std::filesystem::path &install_root, std::uint32_t app_id) {
  return install_root.parent_path().parent_path() / std::format("appmanifest_{}.acf", app_id);
}

std::optional<AppManifest> read_app_manifest(const std::filesystem::path &path) {
  std::ifstream file(path);
  if (!file) {
    return std::nullopt;
  }
  AppManifest manifest;
  std::string line;
  while (std::getline(file, line)) {
    const std::vector<std::string_view> tokens = quoted_tokens(line);
    if (tokens.size() != 2) {
      continue;
    }
    const std::string_view key = tokens[0];
    if (key == "appid" && manifest.app_id == 0) {
      manifest.app_id = number(tokens[1]).value_or(0);
    } else if (key == "dlcappid") {
      if (const auto dlc = number(tokens[1])) {
        manifest.dlc.insert(*dlc);
      }
    } else if (key == "language") {
      manifest.language = tokens[1];
    }
  }
  if (manifest.app_id == 0) {
    return std::nullopt;
  }
  return manifest;
}

} // namespace bl2::steam
