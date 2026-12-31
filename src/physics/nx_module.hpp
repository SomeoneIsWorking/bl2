#pragma once

#include "physics/nx_geometry.hpp"
#include "physics/nx_objects.hpp"
#include "physics/nx_world.hpp"

#include "win32guest/imports/catalog.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/host_extension.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bl2::physics {

class NxInterface;
struct NxCall;

// The game's PhysX scenes over Jolt (docs/plans/0013-mods-on-host-hardware-first.md). The game keeps its own PhysX SDK
// object and the meshes that makes; the scenes it creates, and every actor, shape, joint, material and compartment in
// them, are ours, seen by the game as guest objects whose vtables lead to host services.
class NxModule final : public win32guest::process::HostExtension {
public:
  // Adds the interfaces' services to `catalog`; call once, before the process is made.
  explicit NxModule(win32guest::imports::Catalog &catalog);
  ~NxModule() override;

  // The override that takes over the SDK's scene functions just before the game creates its first scene.
  static win32guest::process::GuestOverride install_override();

  // The object at guest `address`. Throws std::runtime_error when it is none of ours or of another interface.
  template <class T> T &object(std::uint32_t address) {
    T *found = dynamic_cast<T *>(find(address));
    if (found == nullptr) {
      not_an_object(address, typeid(T).name());
    }
    return *found;
  }
  // The same, or null when it is another interface's or the game's own.
  template <class T> [[nodiscard]] T *try_object(std::uint32_t address) const {
    return dynamic_cast<T *>(find(address));
  }
  // The same for an address the game may leave null.
  template <class T> T *object_or_null(std::uint32_t address) {
    return address == 0 ? nullptr : &object<T>(address);
  }

  // Gives `made` its guest object, seen through `interface`, with the game's own first word.
  template <class T>
  T &adopt(win32guest::process::Process &process,
           std::unique_ptr<T> made,
           NxInterface &interface,
           std::uint32_t user_data) {
    T &object = *made;
    enter(process, std::move(made), interface, user_data);
    return object;
  }
  void release(win32guest::process::Process &process, NxObject &object);

  // A shape of `actor` from an NxShapeDesc.
  NxShape &make_shape(const NxCall &call, NxActor &actor, std::uint32_t desc);
  // The shape's sizes changed.
  void reshape(const NxCall &call, NxShape &shape);
  void release_shape(win32guest::process::Process &process, NxShape &shape);
  void release_actor(win32guest::process::Process &process, NxActor &actor);

  // Guest memory for an array the game reads, at least `words` long; its contents are the caller's to write.
  std::uint32_t scratch(win32guest::process::Process &process, std::uint32_t words);

  // Logs, once for each `what`, that the game asked for something this module does not simulate.
  void not_simulated(std::string_view what);

  // Run end: the scenes' steps and their cost.
  void report() const;

  void save(win32guest::state::Writer &out, win32guest::process::Process &process) override;
  void load(win32guest::state::Reader &in, win32guest::process::Process &process) override;
  void next_frame() {
    geometry_.next_frame();
  }

  struct Interfaces;
  Interfaces &interfaces() {
    return *interfaces_;
  }

private:
  static std::uint32_t create_scene(NxCall &call);
  static void release_scene(NxCall &call);
  void install(win32guest::process::Process &process);
  void enter(win32guest::process::Process &process,
             std::unique_ptr<NxObject> made,
             NxInterface &interface,
             std::uint32_t user_data);
  [[nodiscard]] NxObject *find(std::uint32_t address) const;
  [[noreturn]] static void not_an_object(std::uint32_t address, const char *wanted);

  std::unique_ptr<Interfaces> interfaces_;
  std::unordered_map<std::uint32_t, std::unique_ptr<NxObject>> objects_; // by guest address
  NxGeometry geometry_;
  std::uint32_t scratch_ = 0;
  std::uint32_t scratch_words_ = 0;
  std::unordered_map<std::string_view, std::uint64_t> not_simulated_;
  NxTally past_; // of released scenes
  bool installed_ = false;
};

} // namespace bl2::physics
