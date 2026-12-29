#include "title/physics_row.hpp"

#include "title/engine_objects.hpp"

#include "win32guest/abi/guest_call.hpp"

namespace bl2::title {

win32guest::process::GuestOverride physics_row_override() {
  return {.module = "Borderlands2.exe",
          .address = exe::PhysXDevice_Detect,
          .name = "PhysXDevice_Detect",
          .handler =
              [](win32guest::abi::GuestCall &call, win32guest::process::Process & /*process*/) {
                call.ret(1);
              },
          .stdcall_arguments = 0};
}

} // namespace bl2::title
