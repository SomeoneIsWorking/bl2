#include "physics/nx_contacts.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <vector>

namespace bl2::physics {
namespace {

// The one method of NxUserContactReport, and NxUserNotify's first.
constexpr std::uint32_t kOnContactNotify = 0x00;
constexpr std::uint32_t kOnJointBreak = 0x00;

class ContactStream {
public:
  void word(std::uint32_t value) {
    words_.push_back(value);
  }
  void real(float value) {
    words_.push_back(std::bit_cast<std::uint32_t>(value));
  }
  void vec3(JPH::Vec3Arg value) {
    for (int axis = 0; axis < 3; ++axis) {
      real(value[axis]);
    }
  }
  [[nodiscard]] const std::vector<std::uint32_t> &words() const {
    return words_;
  }

private:
  std::vector<std::uint32_t> words_;
};

// NxContactStream: the shape pairs; for each the two shapes and its patches; for each patch its normal and points.
ContactStream stream_of(std::span<const NxContact> contacts) {
  ContactStream stream;
  stream.word(static_cast<std::uint32_t>(contacts.size()));
  for (const NxContact &contact : contacts) {
    stream.word(contact.shapes[0]->address);
    stream.word(contact.shapes[1]->address);
    stream.word(1); // one patch, no flags
    stream.vec3(contact.normal);
    stream.word(static_cast<std::uint32_t>(contact.points.size()));
    for (const JPH::Vec3 point : contact.points) {
      stream.vec3(point);
      stream.real(contact.separation);
    }
  }
  return stream;
}

std::uint32_t events_of(const NxWorld &world, const NxActor &a, const NxActor &b) {
  const std::uint32_t wanted = world.actor_group_flags(a.group, b.group) | world.pair_flags(a, b);
  return wanted & (nx::kPairTouch | nx::kPairTouchThreshold);
}

} // namespace

void report_contacts(const NxCall &call, NxWorld &world) {
  const std::vector<NxContact> contacts = world.take_contacts();
  if (world.contact_report == 0) {
    return;
  }
  for (std::size_t begin = 0; begin < contacts.size();) {
    NxActor &first = *contacts[begin].shapes[0]->actor;
    NxActor &second = *contacts[begin].shapes[1]->actor;
    std::size_t end = begin;
    JPH::Vec3 normal_force = JPH::Vec3::sZero();
    JPH::Vec3 friction_force = JPH::Vec3::sZero();
    while (end < contacts.size() && contacts[end].shapes[0]->actor == &first &&
           contacts[end].shapes[1]->actor == &second) {
      normal_force += contacts[end].normal_force;
      friction_force += contacts[end].friction_force;
      ++end;
    }
    const ContactStream stream = stream_of(std::span(contacts).subspan(begin, end - begin));
    begin = end;

    constexpr std::uint32_t kPairWords = nx::contact_pair::kBytes / 4;
    const auto words = static_cast<std::uint32_t>(stream.words().size());
    const std::uint32_t pair = call.module.scratch(call.process, kPairWords + words);
    const std::uint32_t data = pair + nx::contact_pair::kBytes;
    call.guest.put_word(pair + nx::contact_pair::kActors, first.address);
    call.guest.put_word(pair + nx::contact_pair::kActors + 4, second.address);
    call.guest.put_word(pair + nx::contact_pair::kStream, data);
    call.guest.put_vec3(pair + nx::contact_pair::kNormalForce, normal_force);
    call.guest.put_vec3(pair + nx::contact_pair::kFrictionForce, friction_force);
    call.guest.put_word(pair + nx::contact_pair::kDeleted, 0);
    for (std::uint32_t i = 0; i < words; ++i) {
      call.guest.put_word(data + i * 4, stream.words()[i]);
    }
    const std::array<std::uint32_t, 2> arguments{pair, events_of(world, first, second)};
    call.call_slot(world.contact_report, kOnContactNotify, arguments);
  }
}

void report_broken_joints(const NxCall &call, NxWorld &world) {
  for (const auto &[joint, impulse] : world.take_broken()) {
    if (world.user_notify == 0) {
      continue;
    }
    const std::array<std::uint32_t, 2> arguments{std::bit_cast<std::uint32_t>(impulse), joint->address};
    if ((call.call_slot(world.user_notify, kOnJointBreak, arguments) & 0xffu) != 0) {
      world.remove(*joint);
      call.module.release(call.process, *joint);
    }
  }
}

} // namespace bl2::physics
