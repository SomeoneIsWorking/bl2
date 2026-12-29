#include "title/question.hpp"

#include "title/engine_objects.hpp"
#include "title/play_state.hpp"
#include "title/script_call.hpp"

#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::process::Process;
using win32guest::services::load32;
using win32guest::services::store32;

// What the box calls its buttons, names the game has already.
constexpr std::array kButtons{std::pair{Answer::Yes, std::string_view("Yes")},
                              std::pair{Answer::No, std::string_view("No")},
                              std::pair{Answer::Cancel, std::string_view("Cancel")}};

std::uint32_t place_of(const AddressSpace &memory, std::uint32_t object, std::string_view property) {
  const std::uint32_t field = find_field(memory, object, property);
  if (field == 0) {
    throw std::runtime_error("an object of the game has no " + std::string(property));
  }
  return object + load32(memory, field + exe::UProperty_offset);
}

} // namespace

void Question::ask(Process &process, std::uint32_t thread_id, const Text &text) {
  AddressSpace &memory = process.memory();
  ParameterBlock block(process);
  const std::uint32_t movies = load32(memory, place_of(memory, player_controller(memory, 0), "GFxUIManager"));
  // ShowDialog(only over its owner's half of the screen): the box
  const std::uint32_t shown = block.put(std::array<std::uint32_t, 4>{});
  run_script(process, thread_id, movies, "ShowDialog", shown);
  const std::uint32_t box = load32(memory, shown + 4);
  if (box == 0) {
    return;
  }
  std::vector<std::uint32_t> said;
  block.add(said, text.title);
  block.add(said, text.text);
  run_script(process, thread_id, box, "SetText", block.put(said));
  for (const auto &[answer, name] : kButtons) {
    const std::string_view caption = answer == Answer::Yes ? text.yes : answer == Answer::No ? text.no : text.cancel;
    // AppendButton(tag, caption, tip, what it calls): whether there was room
    // A name of two words, two strings and a delegate of three each, the result.
    constexpr std::size_t kButtonWords = 12;
    std::vector<std::uint32_t> button{find_name(memory, name), 0};
    block.add(button, caption);
    button.resize(kButtonWords);
    run_script(process, thread_id, box, "AppendButton", block.put(button));
  }
  run_script(process, thread_id, box, "ApplyLayout", 0);
  run_script(process, thread_id, box, "SetAllowNonOwnerInput", block.put(std::array<std::uint32_t, 1>{1}));
  // Set after the layout, which would put the choice on it.
  store32(memory, place_of(memory, box, "CancelButtonTag"), find_name(memory, "Cancel"));
  result_ = place_of(memory, box, "DialogResult");
  store32(memory, result_, 0);
  box_ = box;
}

Answer Question::answer(const AddressSpace &memory) {
  if (box_ == 0) {
    return Answer::None;
  }
  // An answered box is closed by the time it is asked here, so its answer comes first.
  const std::uint32_t result = load32(memory, result_);
  for (const auto &[answer, name] : kButtons) {
    if (result != 0 && engine_name(memory, result) == name) {
      box_ = 0;
      return answer;
    }
  }
  if (!movie_open(memory, box_)) {
    box_ = 0;
    return Answer::Cancel;
  }
  return Answer::None;
}

} // namespace bl2::title
