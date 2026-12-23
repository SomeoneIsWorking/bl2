#include "physics/nx_fluids.hpp"
#include "physics/nx_gpu_scene.hpp"
#include "physics/nx_interfaces.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <memory>
#include <span>
#include <vector>

namespace bl2::physics {
namespace {

// The least a particle keeps from a surface; closer, rounding lets it through.
constexpr float kSmallestRadius = 0.004f;
// Particles act on each other within this many of their rest distances.
constexpr float kReach = 2.0f;
// What of PhysX's viscosity makes a particle follow its neighbours halfway.
constexpr float kHalfViscosity = 40.0f;

float positive(float value, float otherwise) {
  return value > 0 ? value : otherwise;
}

Real3 real3(JPH::Vec3Arg v) {
  return {v.GetX(), v.GetY(), v.GetZ()};
}

FluidBuffers buffers_of(const GuestValues &guest, std::uint32_t desc) {
  const std::uint32_t write = desc + abi::NxFluidDesc_particles;
  const auto array = [&](std::uint32_t pointer, std::uint32_t stride) {
    return guest_array(guest, pointer, stride);
  };
  return {.count = guest.word(write + abi::NxParticleData_count),
          .position = array(write + abi::NxParticleData_position, write + abi::NxParticleData_positionStride),
          .velocity = array(write + abi::NxParticleData_velocity, write + abi::NxParticleData_velocityStride),
          .life = array(write + abi::NxParticleData_life, write + abi::NxParticleData_lifeStride),
          .density = array(write + abi::NxParticleData_density, write + abi::NxParticleData_densityStride),
          .id = array(write + abi::NxParticleData_id, write + abi::NxParticleData_idStride),
          .flags = array(write + abi::NxParticleData_flags, write + abi::NxParticleData_flagsStride),
          .normal = array(write + abi::NxParticleData_normal, write + abi::NxParticleData_normalStride),
          .created_count = guest.word(desc + abi::NxFluidDesc_createdCount),
          .created = array(desc + abi::NxFluidDesc_createdIds, desc + abi::NxFluidDesc_createdStride),
          .deleted_count = guest.word(desc + abi::NxFluidDesc_deletedCount),
          .deleted = array(desc + abi::NxFluidDesc_deletedIds, desc + abi::NxFluidDesc_deletedStride),
          .packet_count = guest.word(desc + abi::NxFluidDesc_packetCount),
          .packets = guest.word(desc + abi::NxFluidDesc_packets)};
}

// Particles from `from` on, as the game's elements from `first` on.
void put_particles(const GuestValues &guest, const NxFluid &fluid, std::uint32_t first, std::size_t from) {
  const std::span<const NxParticle> all = std::span(fluid.particles).subspan(from);
  const FluidBuffers &to = fluid.buffers;
  put_all(guest, to.position, first, all.size(), [&](std::size_t i) {
    return all[i].now.position;
  });
  put_all(guest, to.velocity, first, all.size(), [&](std::size_t i) {
    return all[i].now.velocity;
  });
  put_all(guest, to.life, first, all.size(), [&](std::size_t i) {
    return all[i].life;
  });
  put_all(guest, to.density, first, all.size(), [&](std::size_t i) {
    return all[i].now.density * fluid.rest_density;
  });
  put_all(guest, to.id, first, all.size(), [&](std::size_t i) {
    return all[i].id;
  });
  put_all(guest, to.flags, first, all.size(), [&](std::size_t i) {
    return all[i].now.state == ParticleState::kTouching ? nx::kParticleTouchesStatic : 0u;
  });
  put_all(guest, to.normal, first, all.size(), [&](std::size_t i) {
    return all[i].now.normal;
  });
}

// The particles as one packet: PhysX cuts them into cubes with a box each.
void put_packet(const GuestValues &guest, const NxFluid &fluid) {
  if (fluid.buffers.packets == 0) {
    return;
  }
  if (!fluid.particles.empty()) {
    Real3 low;
    Real3 high;
    low.fill(std::numeric_limits<float>::max());
    high.fill(std::numeric_limits<float>::lowest());
    for (const NxParticle &particle : fluid.particles) {
      for (std::size_t axis = 0; axis < low.size(); ++axis) {
        low.at(axis) = std::min(low.at(axis), particle.now.position.at(axis));
        high.at(axis) = std::max(high.at(axis), particle.now.position.at(axis));
      }
    }
    std::array<std::uint32_t, 9> packet{};
    for (std::size_t axis = 0; axis < low.size(); ++axis) {
      packet.at(axis) = std::bit_cast<std::uint32_t>(low.at(axis));
      packet.at(axis + 3) = std::bit_cast<std::uint32_t>(high.at(axis));
    }
    packet[7] = static_cast<std::uint32_t>(fluid.particles.size()); // after the first particle's place, 0
    for (std::uint32_t i = 0; i < packet.size(); ++i) {
      guest.put_word(fluid.buffers.packets + (i * 4), packet.at(i));
    }
  }
  put_count(guest, fluid.buffers.packet_count, fluid.particles.empty() ? 0 : 1);
}

// addParticles(const NxParticleData &, bool append): the new particles' IDs, and the particles at the end of the
// game's own, are read as soon as this returns.
void add_particles(NxCall &call) {
  auto &fluid = call.self<NxFluid>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  const std::uint32_t wanted = guest.word(guest.word(desc + abi::NxParticleData_count));
  const std::uint32_t positions = guest.word(desc + abi::NxParticleData_position);
  const std::uint32_t velocities = guest.word(desc + abi::NxParticleData_velocity);
  const std::uint32_t lives = guest.word(desc + abi::NxParticleData_life);
  const std::size_t before = fluid.particles.size();
  for (std::uint32_t i = 0; i < wanted; ++i) {
    const JPH::Vec3 position = guest.vec3(positions + (i * guest.word(desc + abi::NxParticleData_positionStride)));
    const JPH::Vec3 velocity =
        velocities == 0 ? JPH::Vec3::sZero()
                        : guest.vec3(velocities + (i * guest.word(desc + abi::NxParticleData_velocityStride)));
    const float life = lives == 0 ? std::numeric_limits<float>::max()
                                  : guest.real(lives + (i * guest.word(desc + abi::NxParticleData_lifeStride)));
    if (fluid.world->gpu->particles().spawn(fluid, real3(position), real3(velocity), life) == nullptr) {
      break;
    }
  }
  const std::size_t made = fluid.particles.size() - before;
  put_count(guest, fluid.buffers.created_count, made);
  if (made != 0) {
    const Real3 &at = fluid.particles[before].now.position;
    lucent::debug(
        "physics", "fluid {:#x} gets {} particles at {:.2f} {:.2f} {:.2f}", fluid.address, made, at[0], at[1], at[2]);
  }
  put_all(guest, fluid.buffers.created, 0, made, [&](std::size_t i) {
    return fluid.particles[before + i].id;
  });
  if (fluid.buffers.count != 0) {
    const std::uint32_t held = guest.word(fluid.buffers.count);
    put_particles(guest, fluid, held, before);
    guest.put_word(fluid.buffers.count, held + static_cast<std::uint32_t>(made));
  }
}

void remove_all_particles(NxCall &call) {
  auto &fluid = call.self<NxFluid>();
  fluid.world->gpu->particles().clear(fluid);
}

// updateParticles(const NxParticleUpdateData &): a push and flags for each particle named by ID.
void update_particles(NxCall &call) {
  auto &fluid = call.self<NxFluid>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  const std::uint32_t count = guest.word(desc + abi::NxParticleUpdateData_count);
  const std::uint32_t forces = guest.word(desc + abi::NxParticleUpdateData_forces);
  const std::uint32_t flags = guest.word(desc + abi::NxParticleUpdateData_flags);
  const std::uint32_t ids = guest.word(desc + abi::NxParticleUpdateData_ids);
  if (forces != 0) {
    call.module.not_simulated("a force on a fluid's particles");
  }
  if (flags == 0 || ids == 0) {
    return;
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    if ((guest.word(flags + (i * guest.word(desc + abi::NxParticleUpdateData_flagsStride))) & nx::kParticleDelete) !=
        0) {
      fluid.world->gpu->particles().erase(
          fluid, guest.word(ids + (i * guest.word(desc + abi::NxParticleUpdateData_idsStride))));
    }
  }
}

std::uint32_t get_scene(NxCall &call) {
  return call.self<NxFluid>().world->address;
}

} // namespace

std::uint32_t create_fluid(NxCall &call) {
  auto &world = call.self<NxWorld>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  NxGpuScene *gpu = NxGpuScene::of(world);
  if (gpu == nullptr) {
    return 0;
  }
  NxFluid &fluid = call.module.adopt(call.process,
                                     std::make_unique<NxFluid>(),
                                     call.module.interfaces().fluid,
                                     guest.word(desc + abi::NxFluidDesc_userData));
  fluid.world = &world;
  fluid.limit = guest.word(desc + abi::NxFluidDesc_maxParticles);
  const std::uint32_t flags = guest.word(desc + abi::NxFluidDesc_flags);
  fluid.reserve = (flags & nx::kFluidPriority) != 0 ? guest.word(desc + abi::NxFluidDesc_reserve) : 0;
  fluid.rest_density = guest.real(desc + abi::NxFluidDesc_restDensity);
  fluid.weightless = (flags & nx::kFluidNoGravity) != 0;
  fluid.external = real3(guest.vec3(desc + abi::NxFluidDesc_acceleration));
  fluid.buffers = buffers_of(guest, desc);
  const float spacing = 1.0f / positive(guest.real(desc + abi::NxFluidDesc_restParticlesPerMeter), 50.0f);
  const std::uint32_t method = guest.word(desc + abi::NxFluidDesc_simulationMethod);
  const bool meets_level = (guest.word(desc + abi::NxFluidDesc_collisionMethod) & nx::kFluidMeetsStatic) != 0;
  GroupsMask mask{};
  for (std::uint32_t i = 0; i < mask.size(); ++i) {
    mask.at(i) = guest.word(desc + abi::NxFluidDesc_groupsMask + (i * 4));
  }
  const float viscosity = guest.real(desc + abi::NxFluidDesc_viscosity);
  fluid.settings = {
      .acceleration = {},
      .damping = guest.real(desc + abi::NxFluidDesc_damping),
      .radius = std::max(guest.real(desc + abi::NxFluidDesc_collisionDistance) * spacing, kSmallestRadius),
      .restitution = guest.real(desc + abi::NxFluidDesc_restitution),
      .dynamic_friction = guest.real(desc + abi::NxFluidDesc_dynamicFriction),
      .static_friction = std::max(guest.real(desc + abi::NxFluidDesc_staticFriction),
                                  guest.real(desc + abi::NxFluidDesc_dynamicFriction)),
      .motion_limit = positive(guest.real(desc + abi::NxFluidDesc_motionLimit), 3.0f) * spacing,
      .reach = method == nx::kFluidNoInteraction ? 0 : kReach * spacing,
      .viscosity = viscosity / (viscosity + kHalfViscosity),
      .level = meets_level ? gpu->level().level_for(guest.half(desc + abi::NxFluidDesc_group), mask) : kNoLevel};
  gpu->particles().add(fluid);
  lucent::debug("physics",
                "fluid {:#x}: {} particles, {} in reserve, {} m apart, method {}, collides {:#x}, flags {:#x}, radius "
                "{} m, {} m a step, restitution {}, friction {} and {}, damping {}, viscosity {}",
                fluid.address,
                fluid.limit,
                fluid.reserve,
                spacing,
                method,
                guest.word(desc + abi::NxFluidDesc_collisionMethod),
                flags,
                fluid.settings.radius,
                fluid.settings.motion_limit,
                fluid.settings.restitution,
                fluid.settings.dynamic_friction,
                fluid.settings.static_friction,
                fluid.settings.damping,
                viscosity);
  return fluid.address;
}

void release_fluid(NxCall &call) {
  auto &fluid = call.object_arg<NxFluid>(0);
  fluid.world->gpu->particles().remove(fluid);
  call.module.release(call.process, fluid);
}

std::uint32_t fluid_count(NxCall &call) {
  const auto &gpu = call.self<NxWorld>().gpu;
  return gpu == nullptr
             ? 0
             : static_cast<std::uint32_t>(std::ranges::count_if(gpu->particles().fluids(), [](const NxFluid *fluid) {
                 return fluid != nullptr;
               }));
}

void report_fluids(NxCall &call, NxParticles &particles) {
  for (NxFluid *fluid : particles.fluids()) {
    if (fluid == nullptr) {
      continue;
    }
    put_particles(call.guest, *fluid, 0, 0);
    put_count(call.guest, fluid->buffers.count, fluid->particles.size());
    put_all(call.guest, fluid->buffers.deleted, 0, fluid->deleted.size(), [&](std::size_t i) {
      return fluid->deleted[i];
    });
    put_count(call.guest, fluid->buffers.deleted_count, fluid->deleted.size());
    put_packet(call.guest, *fluid);
    NxParticles::reuse_deleted(*fluid);
  }
}

std::vector<NxSlot> fluid_slots() {
  return {
      slot<add_particles>(abi::NxFluid_vt_addParticles, "addParticles", 2),
      slot<remove_all_particles>(abi::NxFluid_vt_removeAllParticles, "removeAllParticles"),
      slot<update_particles>(abi::NxFluid_vt_updateParticles, "updateParticles", 1),
      slot<get_scene>(abi::NxFluid_vt_getScene, "getScene"),
  };
}

} // namespace bl2::physics
