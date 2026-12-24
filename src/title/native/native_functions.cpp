#include "title/native/native_functions.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/device_state.hpp"
#include "title/native/frustum_ranges.hpp"
#include "title/native/guest_function.hpp"
#include "title/native/material_lookups.hpp"
#include "title/native/shader_constants.hpp"
#include "title/native/static_draw_list.hpp"

#include <array>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

constexpr std::array kFunctions{
    Function{exe::Frustum_TestBox, "Frustum_TestBox", frustum_test_box},
    Function{exe::IndexRangeTree_CollectAll, "IndexRangeTree_CollectAll", index_range_tree_collect_all},
    Function{
        exe::IndexRangeTree_CollectInFrustum, "IndexRangeTree_CollectInFrustum", index_range_tree_collect_in_frustum},
    Function{exe::MaterialUses_OnlyBit, "MaterialUses_OnlyBit", material_uses_only_bit},
    Function{exe::MaterialUses_SetBit, "MaterialUses_SetBit", material_uses_set_bit},
    Function{exe::MaterialInstanceProxy_FindVector, "MaterialInstanceProxy_FindVector", material_instance_find_vector},
    Function{exe::MaterialInstanceProxy_FindScalar, "MaterialInstanceProxy_FindScalar", material_instance_find_scalar},
    Function{
        exe::MaterialInstanceProxy_FindTexture, "MaterialInstanceProxy_FindTexture", material_instance_find_texture},
    Function{exe::MaterialProxy_FindVector, "MaterialProxy_FindVector", material_instance_find_vector},
    Function{exe::MaterialProxy_FindScalar, "MaterialProxy_FindScalar", material_instance_find_scalar},
    Function{exe::MaterialProxy_FindTexture, "MaterialProxy_FindTexture", material_instance_find_texture},
    Function{exe::D3D9Device_SetVertexConstantsToo, "D3D9Device_SetVertexConstantsToo", d3d9_set_vertex_constants},
    Function{exe::D3D9Device_SetPixelConstantsToo, "D3D9Device_SetPixelConstantsToo", d3d9_set_pixel_constants},
    Function{kStaticDrawListFirst, "StaticDrawList_FirstVisible", static_draw_list_first},
    Function{kStaticDrawListNext, "StaticDrawList_NextVisible", static_draw_list_next},
    Function{exe::D3D9Device_SetVertexConstants, "D3D9Device_SetVertexConstants", d3d9_set_vertex_constants},
    Function{exe::D3D9Device_SetPixelConstants, "D3D9Device_SetPixelConstants", d3d9_set_pixel_constants},
    Function{exe::D3D9Device_SetSampler, "D3D9Device_SetSampler", d3d9_set_sampler},
    Function{exe::D3D9Device_SetVertexStream, "D3D9Device_SetVertexStream", d3d9_set_vertex_stream},
    Function{exe::D3D9Device_SetScissor, "D3D9Device_SetScissor", d3d9_set_scissor},
    Function{exe::D3D9Device_SetRasterState, "D3D9Device_SetRasterState", d3d9_set_raster_state},
    Function{exe::D3D9Device_SendVertexConstants, "D3D9Device_SendVertexConstants", d3d9_send_vertex_constants},
    Function{exe::D3D9Device_SendPixelConstants, "D3D9Device_SendPixelConstants", d3d9_send_pixel_constants},
    Function{exe::D3D9Device_DrawIndexed, "D3D9Device_DrawIndexed", d3d9_draw_indexed},
    Function{
        exe::LocalVertexFactoryConstants_SetMesh, "LocalVertexFactoryConstants_SetMesh", local_vertex_factory_set_mesh},
};

} // namespace

std::span<const Function> native_functions() {
  return kFunctions;
}

std::span<const Patch> native_patches() {
  return static_draw_list_patches();
}

void bind_native_functions(std::uint8_t *memory, int (*leaf)(X86pCpu *cpu)) {
  guest_memory = memory;
  host_leaf = leaf;
}

} // namespace bl2::title::native
