#include "physics/gpu_context.hpp"

#include "solver_shaders.hpp"

#include <string_view>

namespace bl2::physics {
namespace {

static_assert(sizeof(Particle) == 48);
static_assert(sizeof(FluidSettings) == 48);
static_assert(sizeof(ParticleCommand) == 64);
static_assert(sizeof(LevelBrick) == 32);
static_assert(sizeof(LevelTriangle) == 48);
static_assert(sizeof(MovingShape) == 64);
static_assert(sizeof(ForceField) == 256);
static_assert(sizeof(ClothVertex) == 48);
static_assert(sizeof(ClothSettings) == 48);
static_assert(sizeof(EdgeRun) == 8);
static_assert(sizeof(ClothCommand) == 64);
static_assert(sizeof(ClothInput) == 16);
static_assert(sizeof(ClothEdge) == 16);
static_assert(sizeof(StepConstants) == 48);

template <class Result> auto made(const Result &result) {
  if (!result.IsValid()) {
    throw std::runtime_error(result.HasError() ? std::string(result.GetError()) : "the GPU gave no reason");
  }
  return result.Get();
}

std::uint32_t mixed(const Cell &cell, std::uint32_t salt) {
  const std::uint32_t h = (static_cast<std::uint32_t>(cell[0]) * 73856093u) ^
                          (static_cast<std::uint32_t>(cell[1]) * 19349663u) ^
                          (static_cast<std::uint32_t>(cell[2]) * 83492791u) ^ (salt * 2654435761u);
  return h ^ (h >> 15u);
}

// The bricks as the open-addressing table the shader looks them up in, at most half full.
std::vector<LevelBrick> table_of(const std::vector<LevelBrick> &bricks) {
  std::vector<LevelBrick> table(std::bit_ceil(std::max<std::size_t>(bricks.size() * 2, 64)));
  const std::size_t mask = table.size() - 1;
  for (const LevelBrick &brick : bricks) {
    std::size_t at = mixed(brick.cell, brick.level) & mask;
    while (table[at].level != kNoLevel) {
      at = (at + 1) & mask;
    }
    table[at] = brick;
  }
  return table;
}

} // namespace

GpuContext::GpuContext() : system_(made(JPH::CreateComputeSystemVK())) {
  system_->mShaderLoader = [](const char *name, JPH::Array<JPH::uint8> &data, JPH::String &error) {
    for (const shaders::Shader &shader : shaders::kSolver) {
      if (shader.name == std::string_view(name)) {
        const auto bytes = std::as_bytes(shader.words);
        data.resize(bytes.size());
        std::memcpy(data.data(), bytes.data(), bytes.size());
        return true;
      }
    }
    error = "no such shader";
    return false;
  };
  queue_ = made(system_->CreateComputeQueue());
  put_surroundings({.level = LevelPiece{}});
}

GpuShader GpuContext::shader(const char *name) {
  return made(system_->CreateComputeShader(name, kGroup));
}

GpuBuffer GpuContext::make(BufferType type, std::size_t count, std::size_t stride, const void *values) {
  return made(system_->CreateComputeBuffer(type, count, static_cast<JPH::uint>(stride), values));
}

void GpuContext::put_surroundings(const SolverStep &step) {
  if (step.level) {
    const std::vector<LevelBrick> table = table_of(step.level->bricks);
    brick_slots_ = static_cast<std::uint32_t>(table.size());
    upload(bricks_, std::span(table));
    upload(triangles_, std::span(step.level->triangles));
  }
  moving_ = static_cast<std::uint32_t>(step.moving.shapes.size());
  field_count_ = static_cast<std::uint32_t>(step.fields.fields.size());
  // The fields' shapes follow those that move, in the same lists.
  MovingShapes shapes = step.moving;
  const auto first_plane = static_cast<std::uint32_t>(shapes.planes.size());
  for (MovingShape shape : step.fields.within.shapes) {
    shape.first_plane += first_plane;
    shapes.shapes.push_back(shape);
  }
  shapes.planes.insert(shapes.planes.end(), step.fields.within.planes.begin(), step.fields.within.planes.end());
  std::vector<ForceField> fields = step.fields.fields;
  for (ForceField &field : fields) {
    field.first_shape += moving_;
  }
  upload(shapes_, std::span<const MovingShape>(shapes.shapes));
  upload(planes_, std::span<const MovingPlane>(shapes.planes));
  upload(fields_, std::span<const ForceField>(fields));
}

void GpuContext::use(const GpuShader &shader, StepConstants constants) {
  if (used_ == constants_.size()) {
    constants_.push_back(make(BufferType::ConstantBuffer, 1, sizeof(StepConstants)));
  }
  const GpuBuffer &buffer = constants_[used_++];
  constants.brick_slots = brick_slots_;
  constants.moving = moving_;
  constants.fields = field_count_;
  *buffer->Map<StepConstants>(JPH::ComputeBuffer::EMode::Write) = constants;
  buffer->Unmap();
  queue_->SetShader(shader);
  queue_->SetConstantBuffer("gStep", buffer);
}

void GpuContext::use_surroundings() {
  queue_->SetBuffer("gBricks", bricks_);
  queue_->SetBuffer("gTriangles", triangles_);
  queue_->SetBuffer("gShapes", shapes_);
  queue_->SetBuffer("gPlanes", planes_);
  queue_->SetBuffer("gFields", fields_);
}

void GpuContext::run() {
  queue_->ExecuteAndWait();
  used_ = 0;
}

} // namespace bl2::physics
