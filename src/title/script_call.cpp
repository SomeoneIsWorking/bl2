#include "title/script_call.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/threads.hpp"

#include <array>
#include <stdexcept>
#include <string>

namespace bl2::title {

void run_script(win32guest::process::Process &process,
                std::uint32_t thread_id,
                std::uint32_t object,
                std::string_view name,
                std::uint32_t parameters) {
  const std::uint32_t function = find_field(process.memory(), object, name);
  if (function == 0) {
    throw std::runtime_error("an object of the game has no " + std::string(name));
  }
  const std::array<std::uint32_t, 3> arguments = {function, parameters, 0};
  static_cast<void>(process.threads().running(thread_id).call_member(exe::UObject_RunFunction, object, arguments));
}

} // namespace bl2::title
