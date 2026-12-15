#pragma once

#include <lucent/bug_report.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

union SDL_Event;

namespace bl2::report {

// The bug report's words, typed over the frozen game: a one-line summary and a description. Tab
// switches field, Enter saves once the summary has text, Escape discards. Keys are read by scancode,
// so a key the control channel pushes acts as the player's does.
class BugReportForm {
public:
  enum class Outcome : std::uint8_t { Save, Discard };

  // `folder`: the draft's folder, named on the form.
  explicit BugReportForm(std::string folder);

  // A commit refused the words; shown until the next edit.
  void refuse(std::string reason);
  [[nodiscard]] std::optional<Outcome> handle(const SDL_Event &event);
  [[nodiscard]] lucent::bug_report::PlayerText text() const;
  // What the form shows, one string per line of the debug font.
  [[nodiscard]] std::vector<std::string> lines() const;

private:
  enum class Field : std::uint8_t { Summary, Description };

  std::string &edited() {
    return field_ == Field::Summary ? summary_ : description_;
  }

  Field field_ = Field::Summary;
  std::string summary_;
  std::string description_;
  std::string folder_;
  std::string status_;
};

} // namespace bl2::report
