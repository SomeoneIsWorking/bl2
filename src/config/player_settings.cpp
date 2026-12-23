#include "config/player_settings.hpp"

#include <lucent/json.h>
#include <lucent/log.h>
#include <lucent/platform.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

namespace bl2::config {
namespace {

struct NumberMember {
  const char *name;
  int PlayerChoices::*value;
  int least;
  int most;
};
constexpr std::array kNumbers{
    NumberMember{"picture_height", &PlayerChoices::picture_height, 0, 16384},
    NumberMember{"scope_sensitivity", &PlayerChoices::scope_sensitivity, 1, 10},
};
constexpr const char *kFullScreen = "full_screen";

} // namespace

PlayerSettings::PlayerSettings(std::filesystem::path file) : file_(std::move(file)) {
  std::ifstream stream(file_, std::ios::binary);
  if (!stream) {
    return;
  }
  const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
  std::string error;
  const std::optional<lucent::json::Value> parsed = lucent::json::parse(text, error);
  if (!parsed) {
    lucent::warn("settings", "{} is unreadable, so the defaults hold: {}", file_.string(), error);
    return;
  }
  for (const NumberMember &member : kNumbers) {
    const lucent::json::Value *const found = parsed->find(member.name);
    const std::optional<std::int64_t> number = found == nullptr ? std::nullopt : found->integer();
    if (number && *number >= member.least && *number <= member.most) {
      choices_.*member.value = static_cast<int>(*number);
    }
  }
  if (const lucent::json::Value *const found = parsed->find(kFullScreen);
      found != nullptr && found->boolean() != nullptr) {
    choices_.full_screen = *found->boolean();
  }
}

void PlayerSettings::choose(const PlayerChoices &choices) {
  if (choices == choices_) {
    return;
  }
  choices_ = choices;
  std::string text = "{\n";
  for (const NumberMember &member : kNumbers) {
    text += std::format("  \"{}\": {},\n", member.name, choices_.*member.value);
  }
  text += std::format("  \"{}\": {}\n}}\n", kFullScreen, choices_.full_screen);
  if (std::string error; !lucent::platform::write_file_atomically(file_, text, error)) {
    lucent::warn("settings", "{} is not saved: {}", file_.string(), error);
  }
}

} // namespace bl2::config
