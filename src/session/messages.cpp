#include "session/messages.hpp"

#include <lucent/json.h>
#include <lucent/text.h>

#include <algorithm>
#include <array>
#include <format>
#include <limits>

namespace bl2::session {
namespace {

using lucent::json::Value;
using lucent::text::json_quote;

constexpr std::size_t kMostRegions = 8;
constexpr std::array<std::string_view, 3> kSteps{"updated", "decremented", "completed"};

// Names are looked up among the game's own; nothing else is let in.
struct Letters {
  std::string_view others; // than those of the alphabet and digits
  std::size_t most = 0;
};
constexpr Letters kName{.others = "_", .most = 64}; // of a station or a map
constexpr Letters kPath{.others = "_-.:", .most = 256};

std::optional<std::string> name_in(const Value &from, std::string_view key, const Letters &letters = kName) {
  const Value *value = from.find(key);
  const std::string *text = value == nullptr ? nullptr : value->string();
  const auto fits = [&](char letter) {
    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') ||
           letters.others.find(letter) != std::string_view::npos;
  };
  if (text == nullptr || text->empty() || text->size() > letters.most || !std::ranges::all_of(*text, fits)) {
    return std::nullopt;
  }
  return *text;
}

template <typename Number> std::optional<Number> number_in(const Value &from, std::string_view key) {
  const Value *value = from.find(key);
  const std::optional<std::int64_t> number = value == nullptr ? std::nullopt : value->integer();
  if (!number || *number < 0 || *number > std::int64_t{std::numeric_limits<Number>::max()}) {
    return std::nullopt;
  }
  return static_cast<Number>(*number);
}

std::string write_region(const Region &region) {
  return std::format(R"({{"name":{},"address":{},"port":{}}})", json_quote(region.name), region.address, region.port);
}

std::optional<Region> read_region(const Value &from) {
  const auto name = name_in(from, "name");
  const auto address = number_in<std::uint32_t>(from, "address");
  const auto port = number_in<std::uint16_t>(from, "port");
  if (!name || !address || !port) {
    return std::nullopt;
  }
  return Region{.name = *name, .address = *address, .port = *port};
}

std::string write(const Ask &ask) {
  return std::format(R"({{"kind":"ask","station":{},"region":{}{}}})",
                     json_quote(ask.station),
                     json_quote(ask.region),
                     ask.traveller ? std::format(R"(,"traveller":{})", *ask.traveller) : "");
}

std::string write(const Go &go) {
  return std::format(R"({{"kind":"go","station":{},"region":{},"copy":{}}})",
                     json_quote(go.station),
                     write_region(go.region),
                     go.copy);
}

std::string write(const Holds &holds) {
  std::string regions;
  for (const Region &region : holds.regions) {
    regions += (regions.empty() ? "" : ",") + write_region(region);
  }
  return std::format(R"({{"kind":"holds","regions":[{}]}})", regions);
}

std::string write(const Step &step) {
  return std::format(R"({{"kind":"step","what":"{}","about":{},"parts":{}}})",
                     kSteps.at(static_cast<std::size_t>(step.what)),
                     json_quote(step.about),
                     step.parts);
}

} // namespace

std::string write_message(const Message &message) {
  return std::visit(
      [](const auto &each) {
        return write(each);
      },
      message);
}

std::optional<Message> read_message(std::string_view text) {
  std::string error;
  const std::optional<Value> parsed = lucent::json::parse(text, error);
  const std::optional<std::string> kind = parsed ? name_in(*parsed, "kind") : std::nullopt;
  if (kind == "ask") {
    auto station = name_in(*parsed, "station");
    auto region = name_in(*parsed, "region");
    if (station && region) {
      return Ask{.station = std::move(*station),
                 .region = std::move(*region),
                 .traveller = number_in<std::uint32_t>(*parsed, "traveller")};
    }
  } else if (kind == "go") {
    auto station = name_in(*parsed, "station");
    const Value *where = parsed->find("region");
    auto region = where == nullptr ? std::nullopt : read_region(*where);
    const auto copy = number_in<std::uint32_t>(*parsed, "copy");
    if (station && region && copy) {
      return Go{.station = std::move(*station), .region = std::move(*region), .copy = *copy};
    }
  } else if (kind == "holds") {
    const Value *listed = parsed->find("regions");
    if (listed != nullptr && listed->array() != nullptr && listed->array()->size() <= kMostRegions) {
      Holds holds;
      for (const Value &each : *listed->array()) {
        auto region = read_region(each);
        if (!region) {
          return std::nullopt;
        }
        holds.regions.push_back(std::move(*region));
      }
      return holds;
    }
  } else if (kind == "step") {
    const auto what = std::ranges::find(kSteps, name_in(*parsed, "what").value_or(""));
    auto about = name_in(*parsed, "about", kPath);
    const auto parts = number_in<std::uint32_t>(*parsed, "parts");
    if (what != kSteps.end() && about && parts) {
      return Step{.what = static_cast<Step::What>(what - kSteps.begin()), .about = std::move(*about), .parts = *parts};
    }
  }
  return std::nullopt;
}

} // namespace bl2::session
