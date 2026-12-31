#include "physics/force_fields.hpp"
#include "physics/nx_cloths.hpp"
#include "physics/nx_force_fields.hpp"
#include "physics/nx_interfaces.hpp"
#include "physics/nx_module.hpp"
#include "physics/nx_particles.hpp"
#include "physics/nx_state.hpp"
#include "physics/nx_world.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <typeindex>
#include <utility>

namespace bl2::physics {
namespace {

using win32guest::state::Refused;

template <class Archive> void parts(Archive &archive, NxMaterial &material) {
  archive(material.index,
          material.dynamic_friction,
          material.static_friction,
          material.restitution,
          material.flags,
          material.friction_combine,
          material.restitution_combine);
}

template <class Archive> void parts(Archive &archive, NxCompartment &compartment) {
  archive(compartment.type);
}

template <class Archive> void parts(Archive &archive, NxWheel &wheel) {
  NxShape *stands_on = wheel.contact.other;
  wheel.contact.other = nullptr; // an address of this process
  archive(wheel);
  archive.object(stands_on);
  wheel.contact.other = stands_on;
}

template <class Archive> void parts(Archive &archive, NxShape &shape) {
  archive.object(shape.actor);
  archive(shape.type,
          shape.flags,
          shape.group,
          shape.material,
          shape.ccd_skeleton,
          shape.density,
          shape.mass,
          shape.skin_width,
          shape.mask,
          shape.local,
          shape.mesh,
          shape.size,
          shape.height,
          shape.material_bits,
          shape.hole_material,
          shape.geometry);
  bool wheel = shape.wheel != nullptr;
  archive(wheel);
  if (wheel) {
    if constexpr (Archive::kReads) {
      shape.wheel = std::make_unique<NxWheel>();
    }
    parts(archive, *shape.wheel);
  }
}

// Without its body, which is its world's, and the count of its joints, which are made anew.
template <class Archive> void parts(Archive &archive, NxActor &actor) {
  archive.objects(actor.shapes);
  archive.object(actor.compartment);
  archive(actor.shape_array,
          actor.dynamic,
          actor.has_wheels,
          actor.in_scene,
          actor.flags,
          actor.body_flags,
          actor.group,
          actor.dominance_group,
          actor.force_field_material,
          actor.contact_report_flags,
          actor.density,
          actor.contact_threshold,
          actor.ccd_threshold,
          actor.sleep_linear,
          actor.sleep_angular,
          actor.sleep_energy,
          actor.sleep_damping,
          actor.max_angular_velocity,
          actor.solver_iterations,
          actor.geometry,
          actor.mass_pose,
          actor.mass,
          actor.inertia,
          actor.has_target,
          actor.target,
          actor.was_awake,
          actor.still_for,
          actor.moving);
}

template <class Archive> void parts(Archive &archive, NxJoint &joint) {
  for (NxActor *&actor : joint.actors) {
    archive.object(actor);
  }
  archive(joint.type,
          joint.flags,
          joint.max_force,
          joint.max_torque,
          joint.broken,
          joint.desc,
          joint.frames,
          joint.linear,
          joint.swing1,
          joint.swing2,
          joint.twist,
          joint.linear_limit,
          joint.swing1_limit,
          joint.swing2_limit,
          joint.twist_low,
          joint.twist_high,
          joint.linear_drive,
          joint.swing_drive,
          joint.twist_drive,
          joint.slerp_drive,
          joint.d6_flags,
          joint.drive_position,
          joint.drive_orientation,
          joint.drive_linear_velocity,
          joint.drive_angular_velocity);
}

template <class Archive> void parts(Archive &archive, NxForceFieldShapes &shapes) {
  archive.object(shapes.field);
}

template <class Archive> void parts(Archive &archive, NxLinearKernel &kernel) {
  archive(*kernel.law);
}

// Its law is the kernel's own as long as that is one of ours and lives, so that the game's changes reach it.
template <class Archive> void parts(Archive &archive, NxForceField &field, const NxModule &module) {
  archive.object(field.shapes);
  archive(field.kernel, field.pose, field.group, field.mask, field.moves_fluid, field.moves_cloth, field.moves_bodies);
  each_part(archive, field.solids, [&](std::unique_ptr<NxShape> &solid) {
    if constexpr (Archive::kReads) {
      solid = std::make_unique<NxShape>();
    }
    parts(archive, *solid);
  });
  const auto *const kernel = module.try_object<NxLinearKernel>(field.kernel);
  bool shared = kernel != nullptr && kernel->law == field.law;
  bool own = !shared && field.law != nullptr;
  archive(shared, own);
  ForceLaw law = own ? *field.law : ForceLaw{};
  archive(law);
  if constexpr (Archive::kReads) {
    if (shared && kernel == nullptr) {
      throw Refused("the state has a force field without its kernel");
    }
    field.law = shared ? std::shared_ptr<const ForceLaw>(kernel->law)
                       : (own ? std::make_shared<const ForceLaw>(law) : nullptr);
  }
}

template <class Archive> void parts(Archive &archive, NxClothVertex &vertex) {
  bool held = vertex.hold.has_value();
  archive(vertex.position, vertex.velocity, vertex.push, held);
  if (held) {
    if constexpr (Archive::kReads) {
      vertex.hold.emplace();
    }
    archive.object(vertex.hold->actor);
    archive(vertex.hold->place);
  }
}

// Where the solver has it is NxCloths' part.
template <class Archive> void parts(Archive &archive, NxCloth &cloth) {
  archive(cloth.mesh,
          cloth.surface.rest,
          cloth.surface.parents,
          cloth.surface.triangles,
          cloth.buffers,
          cloth.traits,
          cloth.solver_iterations,
          cloth.hierarchical_iterations,
          cloth.flags,
          cloth.group,
          cloth.mask,
          cloth.external,
          cloth.wind,
          cloth.valid_bounds,
          cloth.vertex_mass,
          cloth.surface_changed,
          cloth.asleep,
          cloth.still_for,
          cloth.described,
          cloth.index,
          cloth.first_slot,
          cloth.limit);
  each_part(archive, cloth.vertices, [&](NxClothVertex &vertex) {
    parts(archive, vertex);
  });
}

template <class Archive> void parts(Archive &archive, NxFluid &fluid) {
  archive(fluid.settings,
          fluid.weightless,
          fluid.external,
          fluid.limit,
          fluid.reserve,
          fluid.rest_density,
          fluid.buffers,
          fluid.particles,
          fluid.deleted,
          fluid.index,
          fluid.first_slot,
          fluid.free_ids);
}

// The kinds of objects, in the order of their numbers in a state.
using Make = std::unique_ptr<NxObject> (*)();
struct Kind {
  std::type_index type;
  Make make;
};
template <class T> Kind kind_of() {
  return {.type = typeid(T), .make = []() -> std::unique_ptr<NxObject> {
            return std::make_unique<T>();
          }};
}
const std::array<Kind, 11> &kinds() {
  static const std::array<Kind, 11> kAll{kind_of<NxWorld>(),
                                         kind_of<NxMaterial>(),
                                         kind_of<NxCompartment>(),
                                         kind_of<NxShape>(),
                                         kind_of<NxActor>(),
                                         kind_of<NxJoint>(),
                                         kind_of<NxForceField>(),
                                         kind_of<NxForceFieldShapes>(),
                                         kind_of<NxLinearKernel>(),
                                         kind_of<NxCloth>(),
                                         kind_of<NxFluid>()};
  return kAll;
}
std::uint8_t kind_number(const NxObject &object) {
  const auto found = std::ranges::find(kinds(), std::type_index(typeid(object)), &Kind::type);
  if (found == kinds().end()) {
    throw Refused(std::string("a PhysX object that cannot be written: ") + typeid(object).name());
  }
  return static_cast<std::uint8_t>(found - kinds().begin());
}

template <class T, class Archive> bool parts_as(Archive &archive, NxObject &object) {
  auto *const thing = dynamic_cast<T *>(&object);
  if (thing != nullptr) {
    parts(archive, *thing);
  }
  return thing != nullptr;
}

// Everything but what a world does with it.
template <class Archive> void object_parts(Archive &archive, NxObject &object, const NxModule &module) {
  archive(object.name);
  archive.object(object.world);
  if (auto *const field = dynamic_cast<NxForceField *>(&object)) {
    parts(archive, *field, module);
    return;
  }
  static_cast<void>(parts_as<NxMaterial>(archive, object) || parts_as<NxCompartment>(archive, object) ||
                    parts_as<NxShape>(archive, object) || parts_as<NxActor>(archive, object) ||
                    parts_as<NxJoint>(archive, object) || parts_as<NxForceFieldShapes>(archive, object) ||
                    parts_as<NxLinearKernel>(archive, object) || parts_as<NxCloth>(archive, object) ||
                    parts_as<NxFluid>(archive, object));
}

} // namespace

// The objects first, since they name each other; then what they are; then the worlds, which put them to use.
void NxModule::save(win32guest::state::Writer &out, win32guest::process::Process & /*process*/) {
  out.value(installed_);
  for (const NxInterface *interface : interfaces_->all()) {
    out.value(interface->made_vtable());
  }
  out.value(scratch_);
  out.value(scratch_words_);
  out.value(past_);
  std::vector<NxObject *> objects;
  objects.reserve(objects_.size());
  for (const auto &[address, object] : objects_) {
    objects.push_back(object.get());
  }
  std::ranges::sort(objects, {}, &NxObject::address);
  out.value(static_cast<std::uint32_t>(objects.size()));
  for (const NxObject *object : objects) {
    out.value(object->address);
    out.value(kind_number(*object));
  }
  PhysicsWriter archive(out);
  geometry_.save(archive);
  for (NxObject *object : objects) {
    object_parts(archive, *object, *this);
  }
  for (NxObject *object : objects) {
    if (auto *const world = dynamic_cast<NxWorld *>(object)) {
      world->save(archive);
    }
  }
}

void NxModule::load(win32guest::state::Reader &in, win32guest::process::Process & /*process*/) {
  installed_ = in.value<bool>();
  for (NxInterface *interface : interfaces_->all()) {
    interface->back_at(in.value<std::uint32_t>());
  }
  scratch_ = in.value<std::uint32_t>();
  scratch_words_ = in.value<std::uint32_t>();
  past_ = in.value<NxTally>();
  std::vector<NxObject *> objects(in.value<std::uint32_t>());
  for (NxObject *&object : objects) {
    const auto address = in.value<std::uint32_t>();
    const auto kind = in.value<std::uint8_t>();
    if (kind >= kinds().size()) {
      throw Refused("the state has a PhysX object of an unknown kind");
    }
    std::unique_ptr<NxObject> &made = objects_[address] = kinds().at(kind).make();
    made->address = address;
    object = made.get();
  }
  PhysicsReader archive(in, *this);
  geometry_.load(archive);
  for (NxObject *object : objects) {
    object_parts(archive, *object, *this);
  }
  for (NxObject *object : objects) {
    if (auto *const world = dynamic_cast<NxWorld *>(object)) {
      world->load(archive);
    }
  }
}

void NxGeometry::save(PhysicsWriter &archive) const {
  archive(static_cast<std::uint32_t>(meshes_.size()));
  for (const auto &[address, mesh] : meshes_) {
    archive(address, mesh.holders, mesh.shape);
  }
}

void NxGeometry::load(PhysicsReader &archive) {
  std::uint32_t count = 0;
  archive(count);
  for (; count != 0; --count) {
    std::uint32_t address = 0;
    archive(address);
    Mesh &mesh = meshes_[address];
    archive(mesh.holders, mesh.shape);
  }
}

} // namespace bl2::physics
