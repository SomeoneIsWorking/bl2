#include "title/native/native_code.hpp"

#include "title/native/native_functions.hpp"

#include "win32guest/d3d9/bridge.hpp"
#include "win32guest/process/leaf.hpp"

namespace bl2::title {

win32guest::process::NativeCode native_code() {
  win32guest::process::NativeCode code{.module = "Borderlands2.exe", .functions = {}, .patches = {}};
  for (const native::Function &function : native::native_functions()) {
    code.functions.push_back({.address = function.address, .name = function.name, .leaf = function.leaf});
  }
  for (const native::Patch &patch : native::native_patches()) {
    code.patches.push_back({.address = patch.address, .bytes = {patch.bytes.begin(), patch.bytes.end()}});
  }
  return code;
}

void bind_native_code(win32guest::process::Process &process) {
  native::bind_native_functions({.memory = process.memory().memory().host,
                                 .leaf = win32guest::process::call_host_leaf,
                                 .device_states = &process.extension<win32guest::d3d9::Bridge>().states().values()});
}

} // namespace bl2::title
