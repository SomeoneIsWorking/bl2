#include "steam/steam_account.hpp"

#include "steam/app_manifest.hpp"
#include "steam/key_values.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <vector>

namespace bl2::steam {
namespace {

struct Login {
  SteamAccount account;
  std::string name;
  // When it last signed in, in seconds.
  std::uint64_t signed_in = 0;
};

// 0 for text that is no number.
std::uint64_t number(std::string_view text) {
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc() && end == text.data() + text.size() ? value : 0;
}

// Each account is its ID on a line of its own, then a block of its values.
std::vector<Login> logins(const std::filesystem::path &path) {
  std::vector<Login> found;
  std::ifstream file(path);
  std::string line;
  while (std::getline(file, line)) {
    const std::vector<std::string_view> tokens = quoted_tokens(line);
    if (tokens.size() == 1) {
      if (const std::uint64_t id = number(tokens[0]); id != 0) {
        found.push_back({.account = {.id = id, .persona = {}}, .name = {}});
      }
    } else if (tokens.size() == 2 && !found.empty()) {
      if (lucent::text::ascii_iequals(tokens[0], "AccountName")) {
        found.back().name = tokens[1];
      } else if (lucent::text::ascii_iequals(tokens[0], "PersonaName")) {
        found.back().account.persona = tokens[1];
      } else if (lucent::text::ascii_iequals(tokens[0], "timestamp")) {
        found.back().signed_in = number(tokens[1]);
      }
    }
  }
  return found;
}

} // namespace

std::optional<SteamAccount>
steam_account(const std::filesystem::path &steam, std::string_view login, const std::optional<AppManifest> &manifest) {
  if (!steam.empty()) {
    const std::vector<Login> known = logins(steam / "config" / "loginusers.vdf");
    for (const Login &one : known) {
      if (!login.empty() && lucent::text::ascii_iequals(one.name, login)) {
        lucent::info("steam", "the account Steam started the game for");
        return one.account;
      }
    }
    if (const auto last = std::ranges::max_element(known, {}, &Login::signed_in); last != known.end()) {
      lucent::info("steam", "the account last signed in to Steam");
      return last->account;
    }
  }
  if (manifest && manifest->owner != 0) {
    lucent::info("steam", "the account that installed the game");
    return SteamAccount{.id = manifest->owner, .persona = {}};
  }
  return std::nullopt;
}

} // namespace bl2::steam
