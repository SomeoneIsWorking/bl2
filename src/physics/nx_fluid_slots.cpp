#include "physics/nx_fluids.hpp"
#include "physics/nx_interfaces.hpp"
#include "physics/nx_particles.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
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
  namespace at = nx::fluid_desc;
  namespace data = nx::particle_data;
  const std::uint32_t write = desc + at::kParticles;
  const auto array = [&](std::uint32_t pointer, std::uint32_t stride) {
    return GuestArray{.address = guest.word(pointer), .stride = guest.word(stride)};
  };
  return {.count = guest.word(write + data::kCount),
          .position = array(write + data::kPosition, write + data::kPositionStride),
          .velocity = array(write + data::kVelocity, write + data::kVelocityStride),
          .life = array(write + data::kLife, write + data::kLifeStride),
          .density = array(write + data::kDensity, write + data::kDensityStride),
          .id = array(write + data::kId, write + data::kIdStride),
          .flags = array(write + data::kFlags, write + data::kFlagsStride),
          .normal = array(write + data::kNormal, write + data::kNormalStride),
          .created_count = guest.word(desc + at::kCreatedCount),
          .created = array(desc + at::kCreatedIds, desc + at::kCreatedStride),
          .deleted_count = guest.word(desc + at::kDeletedCount),
          .deleted = array(desc + at::kDeletedIds, desc + at::kDeletedStride),
          .packet_count = guest.word(desc + at::kPacketCount),
          .packets = guest.word(desc + at::kPackets)};
}

// Writes `count` elements of an array the game interleaves with others: the whole stretch at once, with what lies
// between the elements kept.
template <class Value>
void put_all(const GuestValues &guest, const GuestArray &array, std::uint32_t first, std::size_t count, Value value) {
  if (array.address == 0 || count == 0) {
    return;
  }
  using Element = decltype(value(std::size_t{0}));
  const std::uint32_t begin = array.address + (first * array.stride);
  std::vector<std::uint8_t> bytes(((count - 1) * array.stride) + sizeof(Element));
  guest.bytes(begin, bytes);
  for (std::size_t i = 0; i < count; ++i) {
    const Element element = value(i);
    std::memcpy(bytes.data() + (i * array.stride), &element, sizeof element);
  }
  guest.put_bytes(begin, bytes);
}

void put_count(const GuestValues &guest, std::uint32_t address, std::size_t count) {
  if (address != 0) {
    guest.put_word(address, static_cast<std::uint32_t>(count));
  }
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
  namespace data = nx::particle_data;
  auto &fluid = call.self<NxFluid>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  const std::uint32_t wanted = guest.word(guest.word(desc + data::kCount));
  const std::uint32_t positions = guest.word(desc + data::kPosition);
  const std::uint32_t velocities = guest.word(desc + data::kVelocity);
  const std::uint32_t lives = guest.word(desc + data::kLife);
  const std::size_t before = fluid.particles.size();
  for (std::uint32_t i = 0; i < wanted; ++i) {
    const JPH::Vec3 position = guest.vec3(positions + (i * guest.word(desc + data::kPositionStride)));
    const JPH::Vec3 velocity =
        velocities == 0 ? JPH::Vec3::sZero() : guest.vec3(velocities + (i * guest.word(desc + data::kVelocityStride)));
    const float life =
        lives == 0 ? std::numeric_limits<float>::max() : guest.real(lives + (i * guest.word(desc + data::kLifeStride)));
    if (fluid.world->particles->spawn(fluid, real3(position), real3(velocity), life) == nullptr) {
      break;
    }
  }
  const std::size_t made = fluid.particles.size() - before;
  put_count(guest, fluid.buffers.created_count, made);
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
  fluid.world->particles->clear(fluid);
}

// updateParticles(const NxParticleUpdateData &): a push and flags for each particle named by ID.
void update_particles(NxCall &call) {
  namespace at = nx::particle_update;
  auto &fluid = call.self<NxFluid>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  const std::uint32_t count = guest.word(desc + at::kCount);
  const std::uint32_t forces = guest.word(desc + at::kForces);
  const std::uint32_t flags = guest.word(desc + at::kFlags);
  const std::uint32_t ids = guest.word(desc + at::kIds);
  if (forces != 0) {
    call.module.not_simulated("a force on a fluid's particles");
  }
  if (flags == 0 || ids == 0) {
    return;
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    if ((guest.word(flags + (i * guest.word(desc + at::kFlagsStride))) & nx::kParticleDelete) != 0) {
      fluid.world->particles->erase(fluid, guest.word(ids + (i * guest.word(desc + at::kIdsStride))));
    }
  }
}

std::uint32_t get_scene(NxCall &call) {
  return call.self<NxFluid>().world->address;
}

} // namespace

std::uint32_t create_fluid(NxCall &call) {
  namespace at = nx::fluid_desc;
  auto &world = call.self<NxWorld>();
  const GuestValues &guest = call.guest;
  const std::uint32_t desc = call.arg(0);
  if (world.particles == nullptr) {
    world.particles = std::make_unique<NxParticles>(world);
  }
  if (world.particles->failed()) {
    return 0;
  }
  NxFluid &fluid = call.module.adopt(
      call.process, std::make_unique<NxFluid>(), call.module.interfaces().fluid, guest.word(desc + at::kUserData));
  fluid.world = &world;
  fluid.limit = guest.word(desc + at::kMaxParticles);
  const std::uint32_t flags = guest.word(desc + at::kFlags);
  fluid.reserve = (flags & nx::kFluidPriority) != 0 ? guest.word(desc + at::kReserve) : 0;
  fluid.rest_density = guest.real(desc + at::kRestDensity);
  fluid.weightless = (flags & nx::kFluidNoGravity) != 0;
  fluid.external = real3(guest.vec3(desc + at::kAcceleration));
  fluid.buffers = buffers_of(guest, desc);
  const float spacing = 1.0f / positive(guest.real(desc + at::kRestParticlesPerMeter), 50.0f);
  const std::uint32_t method = guest.word(desc + at::kSimulationMethod);
  const bool meets_level = (guest.word(desc + at::kCollisionMethod) & nx::kFluidMeetsStatic) != 0;
  GroupsMask mask{};
  for (std::uint32_t i = 0; i < mask.size(); ++i) {
    mask.at(i) = guest.word(desc + at::kGroupsMask + (i * 4));
  }
  const float viscosity = guest.real(desc + at::kViscosity);
  fluid.settings = {
      .acceleration = {},
      .damping = guest.real(desc + at::kDamping),
      .radius = std::max(guest.real(desc + at::kCollisionDistance) * spacing, kSmallestRadius),
      .restitution = guest.real(desc + at::kRestitution),
      .dynamic_friction = guest.real(desc + at::kDynamicFriction),
      .static_friction = std::max(guest.real(desc + at::kStaticFriction), guest.real(desc + at::kDynamicFriction)),
      .motion_limit = positive(guest.real(desc + at::kMotionLimit), 3.0f) * spacing,
      .reach = method == nx::kFluidNoInteraction ? 0 : kReach * spacing,
      .viscosity = viscosity / (viscosity + kHalfViscosity),
      .level = meets_level ? world.particles->level().level_for(guest.half(desc + at::kGroup), mask) : kNoLevel};
  world.particles->add(fluid);
  lucent::debug("physics",
                "fluid {:#x}: {} particles, {} in reserve, {} m apart, method {}, collides {:#x}, flags {:#x}, radius "
                "{} m, {} m a step, restitution {}, friction {} and {}, damping {}, viscosity {}",
                fluid.address,
                fluid.limit,
                fluid.reserve,
                spacing,
                method,
                guest.word(desc + at::kCollisionMethod),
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
  fluid.world->particles->remove(fluid);
  call.module.release(call.process, fluid);
}

std::uint32_t fluid_count(NxCall &call) {
  const auto &particles = call.self<NxWorld>().particles;
  return particles == nullptr
             ? 0
             : static_cast<std::uint32_t>(std::ranges::count_if(particles->fluids(), [](const NxFluid *fluid) {
                 return fluid != nullptr;
               }));
}

void report_fluids(NxCall &call, NxWorld &world) {
  if (world.particles == nullptr) {
    return;
  }
  world.particles->collect();
  for (NxFluid *fluid : world.particles->fluids()) {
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
      slot<add_particles>(0x14, "addParticles", 2),
      slot<remove_all_particles>(0x18, "removeAllParticles"),
      slot<update_particles>(0x44, "updateParticles", 1),
      slot<get_scene>(0xe8, "getScene"),
  };
}

} // namespace bl2::physics
