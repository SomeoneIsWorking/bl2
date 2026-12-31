#pragma once

#include "win32guest/process/host_extension.hpp"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace bl2::suspend {

// What the port's own parts remember about the game besides its memory, as part of a state (plan 0061).
class KeptState final : public win32guest::process::HostExtension {
public:
  using Writer = win32guest::state::Writer;
  using Reader = win32guest::state::Reader;

  // `owner` has save(Writer &) const and load(Reader &). In the same order in every run; call before the process is
  // made. What an owner looks up again by itself it need not write.
  template <class Owner> void add(std::string name, std::shared_ptr<Owner> owner) {
    parts_.push_back({.name = std::move(name),
                      .save =
                          [owner](Writer &out) {
                            owner->save(out);
                          },
                      .load =
                          [owner](Reader &in) {
                            owner->load(in);
                          }});
  }

  void save(Writer &out, win32guest::process::Process & /*process*/) override {
    for (const Part &part : parts_) {
      out.section(part.name);
      part.save(out);
    }
  }
  void load(Reader &in, win32guest::process::Process & /*process*/) override {
    for (const Part &part : parts_) {
      in.section(part.name);
      part.load(in);
    }
  }

private:
  struct Part {
    std::string name;
    std::function<void(Writer &)> save;
    std::function<void(Reader &)> load;
  };
  std::vector<Part> parts_;
};

// A map from plain values to plain values.
template <class Map> void save_map(win32guest::state::Writer &out, const Map &map) {
  out.value(static_cast<std::uint32_t>(map.size()));
  for (const auto &[key, value] : map) {
    out.value(key);
    out.value(value);
  }
}
template <class Map> void load_map(win32guest::state::Reader &in, Map &map) {
  map.clear();
  for (auto left = in.value<std::uint32_t>(); left != 0; --left) {
    const auto key = in.value<typename Map::key_type>();
    map.emplace(key, in.value<typename Map::mapped_type>());
  }
}

} // namespace bl2::suspend
