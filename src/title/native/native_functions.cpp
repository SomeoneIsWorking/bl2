#include "title/native/native_functions.hpp"

#include "borderlands2_symbols.hpp"
#include "title/native/device_state.hpp"
#include "title/native/frustum_ranges.hpp"
#include "title/native/guest_function.hpp"
#include "title/native/material_constants.hpp"
#include "title/native/material_lookups.hpp"
#include "title/native/mesh_visibility.hpp"
#include "title/native/shader_constants.hpp"
#include "title/native/static_draw_list.hpp"

#include <array>
#include <span>
#include <vector>

namespace bl2::title::native {
namespace {

namespace exe = symbols::borderlands2;

constexpr std::array kFunctions{
    Function{exe::Frustum_TestBox, "Frustum_TestBox", frustum_test_box},
    Function{exe::Frustum_TouchesBox, "Frustum_TouchesBox", frustum_touches_box},
    Function{exe::Frustum_ClassifyBox, "Frustum_ClassifyBox", frustum_classify_box},
    Function{exe::PrimitiveProxy_IsShownIn, "PrimitiveProxy_IsShownIn", primitive_proxy_shown_in},
    Function{exe::PrimitiveProxy_CastsShadowIn, "PrimitiveProxy_CastsShadowIn", primitive_proxy_casts_shadow_in},
    Function{exe::StaticMeshVisibility_Add, "StaticMeshVisibility_Add", static_mesh_visibility_add},
    Function{exe::MaterialUses_Both, "MaterialUses_Both", material_uses_both},
    Function{kMaterialPixelConstants, "MaterialPixelConstants_Set", material_pixel_constants_set},
    Function{kMaterialVertexConstants, "MaterialVertexConstants_Set", material_vertex_constants_set},
    Function{exe::VertexFactory_SetStreams, "VertexFactory_SetStreams", vertex_factory_set_streams},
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
    Function{exe::D3D9Device_SetVertexConstants, "D3D9Device_SetVertexConstants", d3d9_set_vertex_constants},
    Function{exe::D3D9Device_SetPixelConstants, "D3D9Device_SetPixelConstants", d3d9_set_pixel_constants},
    Function{exe::D3D9Device_SetSampler, "D3D9Device_SetSampler", d3d9_set_sampler},
    Function{exe::D3D9Device_SetVertexStream, "D3D9Device_SetVertexStream", d3d9_set_vertex_stream},
    Function{exe::D3D9Device_SetScissor, "D3D9Device_SetScissor", d3d9_set_scissor},
    Function{exe::D3D9Device_SetRasterState, "D3D9Device_SetRasterState", d3d9_set_raster_state},
    Function{exe::D3D9Device_ClearPixelTextures, "D3D9Device_ClearPixelTextures", d3d9_clear_pixel_textures},
    Function{exe::D3D9Device_ClearVertexTextures, "D3D9Device_ClearVertexTextures", d3d9_clear_vertex_textures},
    Function{kSetTargetsClearsTextures, "D3D9Device_SetTargets", d3d9_set_targets_clears_textures},
    Function{exe::D3D9Device_SetDepthState, "D3D9Device_SetDepthState", d3d9_set_depth_state},
    Function{exe::D3D9Device_SetStencilState, "D3D9Device_SetStencilState", d3d9_set_stencil_state},
    Function{exe::D3D9Device_SetBlendState, "D3D9Device_SetBlendState", d3d9_set_blend_state},
    Function{exe::D3D9Device_SendVertexConstants, "D3D9Device_SendVertexConstants", d3d9_send_vertex_constants},
    Function{exe::D3D9Device_SendPixelConstants, "D3D9Device_SendPixelConstants", d3d9_send_pixel_constants},
    Function{exe::D3D9Device_DrawIndexed, "D3D9Device_DrawIndexed", d3d9_draw_indexed},
    Function{exe::D3D9Device_DrawIndexedFromMemory, "D3D9Device_DrawIndexedFromMemory", d3d9_draw_indexed_from_memory},
    Function{
        exe::LocalVertexFactoryConstants_SetMesh, "LocalVertexFactoryConstants_SetMesh", local_vertex_factory_set_mesh},
};

} // namespace

std::span<const Function> native_functions() {
  static const std::vector<Function> kAll = [] {
    std::vector<Function> all(kFunctions.begin(), kFunctions.end());
    const std::vector<Function> walks = static_draw_list_functions();
    all.insert(all.end(), walks.begin(), walks.end());
    return all;
  }();
  return kAll;
}

std::span<const Patch> native_patches() {
  static const std::vector<Patch> kAll = [] {
    std::vector<Patch> all = static_draw_list_patches();
    const std::vector<Patch> device = device_state_patches();
    all.insert(all.end(), device.begin(), device.end());
    const std::span<const Patch> constants = material_constants_patches();
    all.insert(all.end(), constants.begin(), constants.end());
    return all;
  }();
  return kAll;
}

void bind_native_functions(const Host &host) {
  guest_memory = host.memory;
  host_leaf = host.leaf;
  device_states = host.device_states;
  before_rectangle = host.before_rectangle;
}

} // namespace bl2::title::native
