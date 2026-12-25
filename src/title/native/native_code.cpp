#include "title/native/native_code.hpp"

#include "title/native/native_functions.hpp"
#include "title/native/scene_passes.hpp"
#include "title/native/shadow_maps.hpp"

#include "win32guest/d3d9/bridge.hpp"
#include "win32guest/process/leaf.hpp"

#include <span>

namespace bl2::title {

win32guest::process::NativeCode native_code(const FramePasses &passes) {
  win32guest::process::NativeCode code{.module = "Borderlands2.exe", .functions = {}, .patches = {}};
  const auto bind = [&code](std::span<const native::Function> functions) {
    for (const native::Function &function : functions) {
      code.functions.push_back({.address = function.address, .name = function.name, .leaf = function.leaf});
    }
  };
  const auto add = [&code](std::span<const native::Patch> patches) {
    for (const native::Patch &patch : patches) {
      code.patches.push_back({.address = patch.address, .bytes = {patch.bytes.begin(), patch.bytes.end()}});
    }
  };
  bind(native::native_functions());
  add(native::native_patches());
  if (!passes.depth) {
    add(native::no_depth_pass_patches());
  }
  if (passes.tiled_shadows) {
    bind(native::tiled_shadow_functions());
    add(native::tiled_shadow_patches());
  }
  return code;
}

void bind_native_code(win32guest::process::Process &process) {
  auto &bridge = process.extension<win32guest::d3d9::Bridge>();
  native::bind_native_functions({.memory = process.memory().memory().host,
                                 .leaf = win32guest::process::call_host_leaf,
                                 .device_states = &bridge.states().values(),
                                 .before_rectangle = [&bridge](const native::DrawnRectangle &drawn) {
                                   bridge.clear_if_overwritten(
                                       *static_cast<IDirect3DDevice9 *>(bridge.host(drawn.direct3d)),
                                       {.vertices = drawn.vertices, .stride = drawn.stride, .indices = drawn.indices});
                                 }});
}

} // namespace bl2::title
