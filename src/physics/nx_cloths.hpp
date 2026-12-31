#pragma once

#include "physics/cloth_mesh.hpp"
#include "physics/guest_array.hpp"
#include "physics/nx_objects.hpp"
#include "physics/slot_commands.hpp"
#include "physics/solver_data.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Geometry/AABox.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace bl2::physics {

class LevelBricks;
class PhysicsReader;
class PhysicsWriter;

// An NxMeshData: what the game reads the cloth's surface from, to draw it.
struct ClothBuffers {
  GuestArray position;
  GuestArray normal;
  GuestArray index;
  GuestArray parent;
  std::uint32_t vertex_count = 0; // addresses
  std::uint32_t index_count = 0;
  std::uint32_t parent_count = 0;
  std::uint32_t dirty_flags = 0;
  std::uint32_t most_vertices = 0;
};

// What the game holds a vertex by: a place, or a point of an actor.
struct ClothHold {
  const NxActor *actor = nullptr;
  JPH::Vec3 place = JPH::Vec3::sZero(); // in the actor's frame, or the world's

  [[nodiscard]] Real3 now() const;
};

struct NxClothVertex {
  Real3 position{};
  Real3 velocity{};
  Real3 push{}; // change of velocity the GPU has not had yet
  std::optional<ClothHold> hold = std::nullopt;
  std::uint64_t born = 0; // the solver step that first has it where it was put
};

// NxCloth's own numbers, each behind a setter and a getter.
struct ClothTraits {
  float bending_stiffness = 1;
  float stretching_stiffness = 1;
  float hard_stretch = 1;
  float damping = 0.5f;
  float friction = 0.5f;
  float pressure = 1;
  float tear_factor = 1.5f;
  float attachment_tear_factor = 1.5f;
  float thickness = 0.01f;
  float self_collision_thickness = 0;
  float collision_response = 0.2f;
  float attachment_response = 0.2f;
  float from_fluid_response = 1;
  float to_fluid_response = 1;
  float compression_limit = 1;
  float compression_stiffness = 1;
  float min_adhere_velocity = 1;
  float sleep_linear_velocity = -1;
  float density = 1;
};

struct NxCloth final : NxObject {
  std::uint32_t mesh = 0; // the guest NxClothMesh
  ClothMesh surface;
  ClothBuffers buffers;
  ClothTraits traits;
  std::uint32_t solver_iterations = 5;
  std::uint32_t hierarchical_iterations = 2;
  std::uint32_t flags = 0;
  std::uint16_t group = 0;
  GroupsMask mask{};
  JPH::Vec3 external = JPH::Vec3::sZero(); // acceleration on top of the scene's gravity
  JPH::Vec3 wind = JPH::Vec3::sZero();
  JPH::AABox valid_bounds;
  float vertex_mass = 1;
  std::vector<NxClothVertex> vertices;
  bool edges_changed = true;
  bool surface_changed = true; // since the game was last told
  bool asleep = false;
  float still_for = 0;    // seconds
  bool described = false; // in the log

  // The solver's side of it, kept by NxCloths.
  std::uint32_t index = 0;
  std::uint32_t first_slot = 0;
  std::uint32_t limit = 0;     // vertices, torn ones included
  std::uint32_t first_run = 0; // of its edges
  std::uint32_t runs = 0;

  void wake() {
    asleep = false;
    still_for = 0;
  }
  [[nodiscard]] std::vector<Real3> positions() const;
  [[nodiscard]] JPH::AABox bounds() const;
};

// A scene's cloths, and where the GPU last had them.
class NxCloths {
public:
  NxCloths(NxWorld &world, LevelBricks &level) : world_(world), level_(level) {}

  void add(NxCloth &cloth);
  void remove(NxCloth &cloth);
  // Puts a vertex somewhere, at a speed.
  void place(NxCloth &cloth, std::uint32_t vertex, const Real3 &position, const Real3 &velocity);
  static void push(NxCloth &cloth, std::uint32_t vertex, const Real3 &change);
  void hold(NxCloth &cloth, std::uint32_t vertex, const ClothHold &hold);
  static void let_go(NxCloth &cloth, std::uint32_t vertex);
  // Opens the cloth at `vertex`, across `direction`.
  void tear(NxCloth &cloth, std::uint32_t vertex, const Real3 &direction);
  // An actor leaves the scene: what it held hangs where it was.
  void forget(const NxActor &actor);

  void advance(float seconds);
  [[nodiscard]] bool busy() const;
  void add_places(std::vector<JPH::AABox> &places) const;
  [[nodiscard]] ClothStep take_step();
  void take_results(const SolverResults &results);
  // Something near moved.
  void wake_all();

  // A new scene is given every vertex again.
  void save(PhysicsWriter &archive) const;
  void load(PhysicsReader &archive);

  [[nodiscard]] const std::vector<NxCloth *> &cloths() const {
    return cloths_;
  }
  [[nodiscard]] std::uint64_t tears() const {
    return tears_;
  }

private:
  void command(const NxCloth &cloth, std::uint32_t vertex);
  void grown(NxCloth &cloth, std::uint32_t from);
  void tear_overstretched(const std::vector<float> &stretch);
  [[nodiscard]] ClothSettings settings_of(const NxCloth &cloth);
  [[nodiscard]] ClothEdges all_edges();

  NxWorld &world_;
  LevelBricks &level_;
  std::vector<NxCloth *> cloths_; // by index; null once released
  std::uint32_t slots_ = 0;
  SlotCommands<ClothCommand> commands_;
  std::vector<ClothEdge> sent_edges_; // in the solver's order
  bool edges_changed_ = false;
  float since_step_ = 0; // seconds
  std::uint64_t started_ = 0;
  std::uint64_t tears_ = 0;
};

} // namespace bl2::physics
