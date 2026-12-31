#include "physics/actor_filter.hpp"
#include "physics/nx_force_fields.hpp"
#include "physics/nx_gpu_scene.hpp"
#include "physics/nx_state.hpp"
#include "physics/nx_world.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Constraints/ConstraintManager.h>

#include <algorithm>
#include <memory>
#include <mutex>

// The bodies and joints of a world, made anew just as they were, then given Jolt's own record of how they move and
// touch; the GPU's fluids and cloths go on from what the game last knew of them.
namespace bl2::physics {

using win32guest::state::Refused;

template <class Archive> void NxWorld::own_parts(Archive &archive) {
  archive.objects(actors);
  archive.objects(materials);
  archive.objects(compartments);
  archive.objects(force_fields);
  archive(mask_filter,
          timing,
          user_notify,
          contact_report,
          results_pending,
          left_over_,
          step_,
          tally_,
          reported_,
          added_since_step_);
  parts(archive, actor_group_flags_);
  parts(archive, pair_flags_);
  each_part(archive, contacts_, [&](NxContact &contact) {
    for (NxShape *&shape : contact.shapes) {
      archive.object(shape);
    }
    archive(contact.normal, contact.separation, contact.points, contact.normal_force, contact.friction_force);
  });
}

void NxWorld::save(PhysicsWriter &archive) {
  own_parts(archive);
  archive(static_cast<std::uint32_t>(groups_apart_.size()));
  for (const IdPair &apart : groups_apart_) {
    archive(apart.first, apart.second);
  }
  filter_->save(archive);
  for (const NxActor *actor : actors) {
    const JPH::BodyCreationSettings settings = actor->body->GetBodyCreationSettings();
    archive(actor->body->GetID().GetIndexAndSequenceNumber());
    settings.SaveBinaryState(archive.jolt());
    archive.shape(actor->body->GetShape());
  }
  // In Jolt's order of the constraints, by which it records them.
  std::vector<NxJoint *> made;
  for (const JPH::Ref<JPH::Constraint> &constraint : system_.GetConstraints()) {
    const auto joint = std::ranges::find_if(joints, [&](const NxJoint *one) {
      return one->constraint == constraint;
    });
    if (joint == joints.end()) {
      throw Refused("a constraint without its joint");
    }
    made.push_back(*joint);
  }
  archive.objects(made);
  archive.objects(joints);
  archive(static_cast<std::uint32_t>(broken_.size()));
  for (const auto &[joint, impulse] : broken_) {
    archive.object(joint);
    archive(impulse);
  }
  system_.SaveState(archive.jolt());
  archive(gpu != nullptr);
  if (gpu != nullptr) {
    gpu->save(archive);
  }
}

void NxWorld::load(PhysicsReader &archive) {
  own_parts(archive);
  std::uint32_t apart = 0;
  for (archive(apart); apart != 0; --apart) {
    IdPair pair;
    archive(pair.first, pair.second);
    groups_apart_.insert(pair);
  }
  filter_->load(archive);
  for (NxActor *actor : actors) {
    std::uint32_t id = 0;
    archive(id);
    JPH::BodyCreationSettings settings;
    settings.RestoreBinaryState(archive.jolt());
    settings.SetShape(archive.shape());
    settings.mUserData = reinterpret_cast<std::uint64_t>(actor);
    settings.mCollisionGroup.SetGroupFilter(filter_);
    actor->body = bodies().CreateBodyWithID(JPH::BodyID(id), settings);
    if (actor->body == nullptr) {
      throw Refused("a body of the state does not fit in");
    }
    if (actor->dynamic) {
      give_mass(*actor);
    }
    bodies().AddBody(actor->body->GetID(), JPH::EActivation::DontActivate);
  }
  std::vector<NxJoint *> made;
  archive.objects(made);
  for (NxJoint *joint : made) {
    refresh(*joint);
  }
  archive.objects(joints);
  std::uint32_t broken = 0;
  for (archive(broken); broken != 0; --broken) {
    auto &[joint, impulse] = broken_.emplace_back();
    archive.object(joint);
    archive(impulse);
  }
  system_.OptimizeBroadPhase();
  if (!system_.RestoreState(archive.jolt())) {
    throw Refused("the state's bodies do not go on");
  }
  bool on_gpu = false;
  archive(on_gpu);
  if (on_gpu) {
    gpu = std::make_unique<NxGpuScene>(*this);
    gpu->load(archive);
  }
}

void NxGpuScene::save(PhysicsWriter &archive) const {
  level_.save(archive);
  particles_.save(archive);
  cloths_.save(archive);
}

void NxGpuScene::load(PhysicsReader &archive) {
  level_.load(archive);
  particles_.load(archive);
  cloths_.load(archive);
}

void LevelBricks::save(PhysicsWriter &archive) const {
  archive(surfaces_);
}

void LevelBricks::load(PhysicsReader &archive) {
  archive(surfaces_);
}

void NxParticles::save(PhysicsWriter &archive) const {
  archive.objects(fluids_);
  archive(slots_, static_cast<std::uint64_t>(most_));
}

void NxParticles::load(PhysicsReader &archive) {
  std::uint64_t most = 0;
  archive.objects(fluids_);
  archive(slots_, most);
  most_ = most;
  for (NxFluid *fluid : fluids_) {
    if (fluid == nullptr) {
      continue;
    }
    for (NxParticle &particle : fluid->particles) {
      particle.born = started_ + 1;
      command(*fluid, particle.id, particle.now);
    }
  }
}

void NxCloths::save(PhysicsWriter &archive) const {
  archive.objects(cloths_);
  archive(slots_, since_step_, tears_);
}

void NxCloths::load(PhysicsReader &archive) {
  archive.objects(cloths_);
  archive(slots_, since_step_, tears_);
  edges_changed_ = true;
  for (NxCloth *cloth : cloths_) {
    if (cloth == nullptr) {
      continue;
    }
    for (std::uint32_t i = 0; i < cloth->vertices.size(); ++i) {
      cloth->vertices[i].born = started_ + 1;
      command(*cloth, i);
    }
  }
}

} // namespace bl2::physics
