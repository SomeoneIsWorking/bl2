#include "report/bug_report_form.hpp"

#include <SDL3/SDL_events.h>

#include <algorithm>
#include <format>
#include <string_view>
#include <utility>

namespace bl2::report {
namespace {

// Characters per line the form wraps text to.
constexpr std::size_t kWrap = 72;
// The debug font draws printable ASCII.
constexpr char kFirstPrintable = ' ';
constexpr char kLastPrintable = '~';

// `text` indented under its heading, wrapped.
void wrap(std::string_view text, std::vector<std::string> &lines) {
  do {
    const std::string_view piece = text.substr(0, kWrap);
    lines.push_back("  " + std::string(piece));
    text.remove_prefix(piece.size());
  } while (!text.empty());
}

} // namespace

BugReportForm::BugReportForm(std::string folder) : folder_(std::move(folder)) {}

void BugReportForm::refuse(std::string reason) {
  status_ = std::move(reason);
}

std::optional<BugReportForm::Outcome> BugReportForm::handle(const SDL_Event &event) {
  if (event.type == SDL_EVENT_TEXT_INPUT) {
    std::string &text = edited();
    for (const char *c = event.text.text; *c != '\0'; ++c) {
      if (*c >= kFirstPrintable && *c <= kLastPrintable) {
        text.push_back(*c);
      }
    }
    status_.clear();
    return std::nullopt;
  }
  if (event.type != SDL_EVENT_KEY_DOWN) {
    return std::nullopt;
  }
  switch (event.key.scancode) {
  case SDL_SCANCODE_ESCAPE:
    return Outcome::Discard;
  case SDL_SCANCODE_TAB:
    field_ = field_ == Field::Summary ? Field::Description : Field::Summary;
    return std::nullopt;
  case SDL_SCANCODE_BACKSPACE:
    if (!edited().empty()) {
      edited().pop_back();
    }
    status_.clear();
    return std::nullopt;
  case SDL_SCANCODE_RETURN:
  case SDL_SCANCODE_KP_ENTER:
    if (std::ranges::all_of(summary_, [](char c) {
          return c == ' ';
        })) {
      status_ = "a summary is needed";
      return std::nullopt;
    }
    return Outcome::Save;
  default:
    return std::nullopt;
  }
}

lucent::bug_report::PlayerText BugReportForm::text() const {
  return lucent::bug_report::PlayerText{.summary = summary_, .description = description_, .marks = {}};
}

std::vector<std::string> BugReportForm::lines() const {
  std::vector<std::string> lines;
  lines.emplace_back("BUG REPORT - the game is paused");
  lines.emplace_back("");
  lines.emplace_back(std::format("{} summary", field_ == Field::Summary ? '>' : ' '));
  wrap(summary_ + (field_ == Field::Summary ? "_" : ""), lines);
  lines.emplace_back("");
  lines.emplace_back(
      std::format("{} what happened, what should have happened", field_ == Field::Description ? '>' : ' '));
  wrap(description_ + (field_ == Field::Description ? "_" : ""), lines);
  lines.emplace_back("");
  lines.emplace_back(status_.empty() ? "tab switches field, enter saves, esc discards" : status_);
  lines.emplace_back("");
  lines.emplace_back("saved with the picture and the run's facts under");
  wrap(folder_, lines);
  return lines;
}

} // namespace bl2::report
