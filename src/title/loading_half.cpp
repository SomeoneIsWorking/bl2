#include "title/loading_half.hpp"

#include "title/engine_objects.hpp"
#include "title/object_flags.hpp"
#include "title/script_call.hpp"

#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <string_view>

namespace bl2::title {
namespace {

using win32guest::memory::AddressSpace;
using win32guest::services::load32;
using win32guest::services::store32;

constexpr std::uint32_t kWhite = 0xffffffff;
constexpr std::uint32_t kDim = 0xffa0a0a0;
constexpr float kNameHeight = 0.07F; // of a line of text, as a part of the window's height
constexpr float kLoadingHeight = 0.045F;

struct Area {
  float left = 0;
  float top = 0;
  float width = 0;
  float height = 0;
};

std::uint32_t bits(float value) {
  return std::bit_cast<std::uint32_t>(value);
}

float float_at(const AddressSpace &memory, std::uint32_t address) {
  return std::bit_cast<float>(load32(memory, address));
}

class Painter {
public:
  Painter(const Frame &frame, std::uint32_t canvas) : frame_(frame), canvas_(canvas) {}

  // What is drawn from here on counts from this corner; its other corner still counts from the window's.
  void enter(const Area &area) {
    run("SetOrigin", std::array{bits(area.left), bits(area.top)});
    run("SetClip", std::array{bits(area.left + area.width), bits(area.top + area.height)});
  }

  void cover(const Area &area) {
    run("SetPos", std::array{bits(0), bits(0)});
    const std::uint32_t plain = value_of(memory(), canvas_, "DefaultTexture");
    // The texture, the size, the part of the texture, and an opaque black.
    run("DrawTile",
        std::array{plain,
                   bits(area.width),
                   bits(area.height),
                   bits(0),
                   bits(0),
                   bits(1),
                   bits(1),
                   bits(0),
                   bits(0),
                   bits(0),
                   bits(1)});
  }

  // A line of text across the middle of `area`, its top `top` from the area's.
  struct Line {
    std::uint32_t text = 0; // where an engine string is
    float top = 0;
    float height = 0;
    std::uint32_t colour = kWhite;
  };
  void write(const Area &area, const Line &line) {
    const std::array<std::uint32_t, 3> text{
        load32(memory(), line.text), load32(memory(), line.text + 4), load32(memory(), line.text + 8)};
    if (text[1] <= 1) {
      return;
    }
    ParameterBlock block(frame_.process);
    const std::uint32_t measured = block.put(std::array<std::uint32_t, 5>{text[0], text[1], text[2]});
    run_script(frame_.process, frame_.thread_id, canvas_, "TextSize", measured);
    const float width = float_at(memory(), measured + 12);
    const float height = float_at(memory(), measured + 16);
    if (width <= 0 || height <= 0) {
      return;
    }
    const float scale = std::min(line.height / height, area.width * 0.9F / width);
    store32(memory(), place_of(memory(), canvas_, "DrawColor"), line.colour);
    run("SetPos", std::array{bits((area.width - width * scale) / 2), bits(line.top)});
    run("DrawText", std::array{text[0], text[1], text[2], 0U, bits(scale), bits(scale)});
  }

private:
  template <std::size_t Words> void run(std::string_view function, const std::array<std::uint32_t, Words> &arguments) {
    ParameterBlock block(frame_.process);
    run_script(frame_.process, frame_.thread_id, canvas_, function, block.put(arguments));
  }
  [[nodiscard]] AddressSpace &memory() const {
    return frame_.process.memory();
  }

  const Frame &frame_;
  std::uint32_t canvas_;
};

} // namespace

void draw_loading_half(const Frame &frame, const Traveller &traveller, std::uint32_t canvas) {
  AddressSpace &memory = frame.process.memory();
  const std::uint32_t size = place_of(memory, traveller.player, "Size");
  const std::uint32_t origin = place_of(memory, traveller.player, "Origin");
  const auto width = static_cast<float>(load32(memory, canvas + exe::Canvas_sizeX));
  const auto height = static_cast<float>(load32(memory, canvas + exe::Canvas_sizeY));
  const Area half{.left = float_at(memory, origin) * width,
                  .top = float_at(memory, origin + 4) * height,
                  .width = float_at(memory, size) * width,
                  .height = float_at(memory, size + 4) * height};

  ParameterBlock block(frame.process);
  const std::uint32_t font = block.put(std::array<std::uint32_t, 1>{0});
  run_script(frame.process, frame.thread_id, load32(memory, exe::g_Engine), "GetSubtitleFont", font);
  store32(memory, place_of(memory, canvas, "Font"), load32(memory, font));

  Painter painter(frame, canvas);
  painter.enter(half);
  painter.cover(half);
  const float middle = half.height / 2;
  painter.write(half,
                {.text = place_of(memory, traveller.station, "StationDisplayName"),
                 .top = middle - kNameHeight * height,
                 .height = kNameHeight * height});
  const std::uint32_t client = value_of(memory, traveller.player, "ViewportClient");
  painter.write(half,
                {.text = place_of(memory, client, "LoadingMessage"),
                 .top = middle + kLoadingHeight * height / 2,
                 .height = kLoadingHeight * height,
                 .colour = kDim});
}

} // namespace bl2::title
