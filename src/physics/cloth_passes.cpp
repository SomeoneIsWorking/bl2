#include "physics/cloth_passes.hpp"

#include <cmath>

namespace bl2::physics {
namespace {

constexpr float kCut = 1.0f / (60.0f * static_cast<float>(kClothCuts));
constexpr std::uint32_t kMostCuts = 4 * kClothCuts;

} // namespace

ClothPasses::ClothPasses(GpuContext &gpu)
    : gpu_(gpu), apply_(gpu.shader("cloth_apply")), step_(gpu.shader("cloth_step")) {
  put_edges({});
}

void ClothPasses::queue(const ClothStep &step, float seconds, std::vector<ClothVertex> &vertices) {
  queued_ = step.slots != 0;
  if (!queued_) {
    return;
  }
  if (step.slots > slots_) {
    grow(step.slots, vertices);
  }
  if (step.edges) {
    put_edges(*step.edges);
  }
  gpu_.upload(commands_, std::span(step.commands));
  gpu_.upload(inputs_, std::span(step.inputs));
  gpu_.upload(cloths_, std::span(step.cloths));
  const auto wanted = static_cast<std::uint32_t>(std::ceil((seconds / kCut) - 1.0e-2f));
  const std::uint32_t cuts = std::clamp(wanted, 1u, kMostCuts);
  StepConstants constants{.slots = step.slots,
                          .commands = static_cast<std::uint32_t>(step.commands.size()),
                          .seconds = std::min(seconds / static_cast<float>(cuts), kCut),
                          .cuts = cuts};
  JPH::ComputeQueue &queue = gpu_.queue();
  if (constants.commands != 0) {
    gpu_.use(apply_, constants);
    queue.SetBuffer("gCommands", commands_);
    queue.SetRWBuffer("gVertices", vertices_);
    gpu_.dispatch(constants.commands);
  }
  gpu_.use(step_, constants);
  gpu_.use_surroundings();
  queue.SetBuffer("gCloths", cloths_);
  queue.SetBuffer("gInputs", inputs_);
  queue.SetBuffer("gRuns", runs_);
  queue.SetBuffer("gEdges", edges_);
  queue.SetRWBuffer("gVertices", vertices_);
  queue.SetRWBuffer("gStretch", stretch_);
  gpu_.dispatch_groups(static_cast<std::uint32_t>(step.cloths.size()));
  queue.ScheduleReadback(vertices_back_, vertices_);
  if (edge_count_ != 0) {
    queue.ScheduleReadback(stretch_back_, stretch_);
  }
}

void ClothPasses::finish(std::vector<ClothVertex> &vertices, std::vector<float> &stretch) {
  if (queued_) {
    GpuContext::read(vertices_back_, slots_, vertices);
    GpuContext::read(stretch_back_, edge_count_, stretch);
  }
}

void ClothPasses::put_edges(const ClothEdges &edges) {
  gpu_.upload(edges_, std::span(edges.edges));
  gpu_.upload(runs_, std::span(edges.runs));
  edge_count_ = static_cast<std::uint32_t>(edges.edges.size());
  if (stretch_ == nullptr || stretch_->GetSize() < edge_count_) {
    const std::size_t room = std::bit_ceil(std::max<std::size_t>(edge_count_, kGroup));
    stretch_ = gpu_.make(BufferType::RWBuffer, room, sizeof(float));
    stretch_back_ = gpu_.make(BufferType::ReadbackBuffer, room, sizeof(float));
  }
}

void ClothPasses::grow(std::uint32_t slots, std::vector<ClothVertex> &vertices) {
  constexpr std::uint32_t kFewestSlots = 256;
  slots_ = std::bit_ceil(std::max(slots, kFewestSlots));
  vertices.resize(slots_);
  vertices_ = gpu_.make(BufferType::RWBuffer, slots_, sizeof(ClothVertex), vertices.data());
  vertices_back_ = gpu_.make(BufferType::ReadbackBuffer, slots_, sizeof(ClothVertex));
}

} // namespace bl2::physics
