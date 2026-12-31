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
    NumberMember{"frame_rate", &PlayerChoices::frame_rate, kFrameRateOfScreen, 1000},
    NumberMember{"scope_sensitivity", &PlayerChoices::scope_sensitivity, 1, 10},
    NumberMember{"outlines", &PlayerChoices::outlines, 0, kOutlinesAsInTheGame},
    NumberMember{"touch_buttons", &PlayerChoices::touch_buttons, kSimpleTouch, kAllButtons},
    NumberMember{"aim_help", &PlayerChoices::aim_help, kAimHelpWithAutoFire, kAimHelpOn},
    NumberMember{"pickups_by_themselves", &PlayerChoices::pickups_by_themselves, kPickupsByTouch, kPickupsOn},
};
struct SwitchMember {
  const char *name;
  bool PlayerChoices::*value;
};
constexpr std::array kSwitches{
    SwitchMember{"full_screen", &PlayerChoices::full_screen},
    SwitchMember{"claptrap_is_not_funny", &PlayerChoices::claptrap_is_not_funny},
    SwitchMember{"split_side_by_side", &PlayerChoices::split_side_by_side},
    SwitchMember{"travel_apart", &PlayerChoices::travel_apart},
};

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
  for (const SwitchMember &member : kSwitches) {
    const lucent::json::Value *const found = parsed->find(member.name);
    if (found != nullptr && found->boolean() != nullptr) {
      choices_.*member.value = *found->boolean();
    }
  }
}

void PlayerSettings::choose(const PlayerChoices &choices) {
  if (choices == choices_) {
    return;
  }
  choices_ = choices;
  std::string text;
  const auto add = [&text](const char *name, const auto value) {
    text += std::format("{}  \"{}\": {}", text.empty() ? "{\n" : ",\n", name, value);
  };
  for (const NumberMember &member : kNumbers) {
    add(member.name, choices_.*member.value);
  }
  for (const SwitchMember &member : kSwitches) {
    add(member.name, choices_.*member.value);
  }
  text += "\n}\n";
  if (std::string error; !lucent::platform::write_file_atomically(file_, text, error)) {
    lucent::warn("settings", "{} is not saved: {}", file_.string(), error);
  }
}

} // namespace bl2::config
