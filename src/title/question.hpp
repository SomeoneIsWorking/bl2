#pragma once

#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <string_view>

namespace bl2::title {

enum class Answer : std::uint8_t { None, Yes, No, Cancel };

// A question to the players in the game's own dialog box. Either of them can answer, with whatever they hold.
class Question {
public:
  struct Text {
    std::string_view title;
    std::string_view text;
    std::string_view yes;
    std::string_view no;
    std::string_view cancel;
  };
  // Requires the first player and no question open. `thread_id` is a guest thread in a call of ours.
  void ask(win32guest::process::Process &process, std::uint32_t thread_id, const Text &text);

  [[nodiscard]] bool open() const {
    return box_ != 0;
  }
  // The answer once, None until there is one; a box that went without one is Cancel. To be asked every frame.
  Answer answer(const win32guest::memory::AddressSpace &memory);

private:
  std::uint32_t box_ = 0;    // the WillowGFxDialogBox
  std::uint32_t result_ = 0; // where it keeps the tag of the button chosen
};

} // namespace bl2::title
