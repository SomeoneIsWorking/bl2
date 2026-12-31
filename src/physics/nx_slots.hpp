#pragma once

#include "physics/nx_module.hpp"

#include "win32guest/imports/catalog.hpp"
#include "win32guest/process/process.hpp"

#include "cpu.h"

#include <bit>
#include <cstdint>
#include <deque>
#include <format>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace bl2::physics {

// One call from the game through an Nx vtable: `this` in ECX, the arguments on the guest stack. A
// method that returns a structure has the address for it as its first argument and returns that address.
struct NxCall {
  win32guest::abi::GuestCall &guest_call;
  win32guest::process::Process &process;
  NxModule &module = process.extension<NxModule>();
  GuestValues guest{process.memory()};

  [[nodiscard]] std::uint32_t arg(unsigned index) const {
    return guest_call.arg(index);
  }
  [[nodiscard]] float real(unsigned index) const {
    return std::bit_cast<float>(arg(index));
  }
  // A C++ bool argument, whose upper bytes the caller may leave as they were.
  [[nodiscard]] bool flag(unsigned index) const {
    return (arg(index) & 0xffu) != 0;
  }
  template <class T> [[nodiscard]] T &self() const {
    return module.object<T>(guest_call.cpu().reg[kX86pEcx]);
  }
  template <class T> [[nodiscard]] T &object_arg(unsigned index) const {
    return module.object<T>(arg(index));
  }
  // Calls a guest virtual method: slot `offset` of the vtable at `object`.
  std::uint32_t call_slot(std::uint32_t object, std::uint32_t offset, std::span<const std::uint32_t> arguments) const {
    return process.threads()
        .running(guest_call.thread_id())
        .call_member(guest.word(guest.word(object) + offset), object, arguments);
  }

  // A structure returned through the first argument.
  [[nodiscard]] std::uint32_t give(JPH::Vec3Arg value) const {
    guest.put_vec3(arg(0), value);
    return arg(0);
  }
  [[nodiscard]] std::uint32_t give(JPH::QuatArg value) const {
    guest.put_quat(arg(0), value);
    return arg(0);
  }
  [[nodiscard]] std::uint32_t give(const Pose &value) const {
    guest.put_pose(arg(0), value);
    return arg(0);
  }
  [[nodiscard]] std::uint32_t give_rotation(JPH::QuatArg value) const {
    guest.put_rotation(arg(0), value);
    return arg(0);
  }
};

// One implemented slot of an Nx interface.
struct NxSlot {
  std::uint32_t offset;
  std::string_view name;
  win32guest::imports::Handler handler;
  std::uint8_t arguments;
  // The guest expects a float in x87's ST(0), which host services cannot set.
  bool real;
};

// The slot at `offset`, answered by `Function(NxCall &)`: its result goes to EAX, or to ST(0) when it is a float.
template <auto Function>
constexpr NxSlot slot(std::uint32_t offset, std::string_view name, std::uint8_t arguments = 0) {
  using Result = std::invoke_result_t<decltype(Function), NxCall &>;
  static_assert(!std::is_same_v<Result, double>);
  return {.offset = offset,
          .name = name,
          .handler =
              [](win32guest::abi::GuestCall &guest_call, win32guest::process::Process &process) {
                NxCall call{guest_call, process};
                if constexpr (std::is_void_v<Result>) {
                  Function(call);
                  guest_call.ret(0);
                } else if constexpr (std::is_same_v<Result, float>) {
                  guest_call.ret(std::bit_cast<std::uint32_t>(Function(call)));
                } else {
                  guest_call.ret(static_cast<std::uint32_t>(Function(call)));
                }
              },
          .arguments = arguments,
          .real = std::is_same_v<Result, float>};
}

// One Nx interface's vtable. A slot nothing implements is bound by its offset, so a call to it ends the run naming
// the interface and the slot.
class NxInterface {
public:
  NxInterface(std::string name, std::uint32_t slots, std::initializer_list<std::vector<NxSlot>> implemented);

  void add_to(win32guest::imports::Catalog &catalog) const;
  // The guest vtable, made on first use.
  std::uint32_t vtable(win32guest::process::Process &process);
  // 0 before its first use; and the one a state's memory has.
  [[nodiscard]] std::uint32_t made_vtable() const {
    return vtable_;
  }
  void back_at(std::uint32_t vtable) {
    vtable_ = vtable;
  }

private:
  struct Entry {
    std::string name;
    const NxSlot *slot = nullptr;
  };
  std::string name_;
  std::vector<NxSlot> implemented_;
  std::vector<Entry> entries_;
  std::uint32_t vtable_ = 0;
};

// The slots of each interface, by what answers them.
std::vector<NxSlot> scene_slots();
std::vector<NxSlot> scene_filter_slots();
std::vector<NxSlot> actor_slots();
std::vector<NxSlot> actor_body_slots();
std::vector<NxSlot> shape_slots();
std::vector<NxSlot> box_slots();
std::vector<NxSlot> sphere_slots();
std::vector<NxSlot> capsule_slots();
std::vector<NxSlot> convex_slots();
std::vector<NxSlot> mesh_slots();
std::vector<NxSlot> height_field_slots();
std::vector<NxSlot> wheel_slots();
std::vector<NxSlot> joint_slots();
std::vector<NxSlot> d6_slots();
std::vector<NxSlot> material_slots();
std::vector<NxSlot> compartment_slots();
std::vector<NxSlot> fluid_slots();
std::vector<NxSlot> cloth_slots();
std::vector<NxSlot> cloth_trait_slots();
std::vector<NxSlot> force_field_slots();
std::vector<NxSlot> force_field_shapes_slots();
std::vector<NxSlot> linear_kernel_slots();

} // namespace bl2::physics
