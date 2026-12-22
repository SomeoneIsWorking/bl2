cmake_minimum_required(VERSION 3.20)
project(bl2 C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Linked as PIE too: guest code on the host CPU needs the host addresses below 4 GiB free.
include(CheckPIESupported)
check_pie_supported()

# Shared repositories and the DXVK prefix are resolved by tools/bl2/shared_repos.py and passed in; there is no default.
foreach(dir BL2_X86PORT_DIR BL2_JITCOMMON_DIR BL2_LUCENT_DIR BL2_WIN32GUEST_DIR)
  if(NOT ${dir} OR NOT EXISTS "${${dir}}/CMakeLists.txt")
    message(FATAL_ERROR "${dir} is not set to a checkout. Configure through "
                        "`uv run --frozen python tools/build.py`, which resolves the pinned shared repositories.")
  endif()
endforeach()

set(WIN32GUEST_D3D9 ON CACHE BOOL "Direct3D 9 over DXVK native" FORCE)
set(X86PORT_JITCOMMON_DIR "${BL2_JITCOMMON_DIR}" CACHE PATH "jit-common checkout consumed by x86port" FORCE)
add_subdirectory("${BL2_X86PORT_DIR}" "${CMAKE_BINARY_DIR}/x86port" EXCLUDE_FROM_ALL)
add_subdirectory("${BL2_LUCENT_DIR}" "${CMAKE_BINARY_DIR}/lucent" EXCLUDE_FROM_ALL)
add_subdirectory("${BL2_WIN32GUEST_DIR}" "${CMAKE_BINARY_DIR}/win32guest" EXCLUDE_FROM_ALL)

# Jolt Physics, the solver behind the game's PhysX interface. SSE4.2 is the least a player's CPU needs.
if(NOT BL2_JOLT_DIR OR NOT EXISTS "${BL2_JOLT_DIR}/Build/CMakeLists.txt")
  message(FATAL_ERROR "BL2_JOLT_DIR is not set to a checkout; configure through `uv run --frozen python tools/build.py`.")
endif()
foreach(option USE_AVX USE_AVX2 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD ENABLE_ALL_WARNINGS ENABLE_INSTALL ENABLE_OBJECT_STREAM
               OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION GENERATE_DEBUG_SYMBOLS
               DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE
               JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE)
  set(${option} OFF CACHE BOOL "Jolt option" FORCE)
endforeach()
# Our listeners derive from Jolt's classes and are compiled with both.
set(CPP_RTTI_ENABLED ON CACHE BOOL "Jolt option" FORCE)
set(CPP_EXCEPTIONS_ENABLED ON CACHE BOOL "Jolt option" FORCE)
add_subdirectory("${BL2_JOLT_DIR}/Build" "${CMAKE_BINARY_DIR}/jolt" EXCLUDE_FROM_ALL)
# Its headers are not held to this project's warnings.
get_target_property(jolt_includes Jolt INTERFACE_INCLUDE_DIRECTORIES)
set_target_properties(Jolt PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${jolt_includes}")

add_executable(bl2native
  src/app/main.cpp
  src/config/run_config.cpp
  src/control/control_server.cpp
  src/image/png_image.cpp
  src/physics/guest_values.cpp
  src/physics/jolt_runtime.cpp
  src/physics/nx_actor_slots.cpp
  src/physics/nx_body_slots.cpp
  src/physics/nx_census.cpp
  src/physics/nx_contacts.cpp
  src/physics/nx_filter_slots.cpp
  src/physics/nx_geometry.cpp
  src/physics/nx_joint_slots.cpp
  src/physics/nx_joints.cpp
  src/physics/nx_material_slots.cpp
  src/physics/nx_module.cpp
  src/physics/nx_scene_slots.cpp
  src/physics/nx_shape_slots.cpp
  src/physics/nx_slots.cpp
  src/physics/nx_world.cpp
  src/report/bug_report_form.cpp
  src/report/bug_reports.cpp
  src/report/form_window.cpp
  src/steam/app_manifest.cpp
  src/steam/steam_api_services.cpp
  src/steam/steam_host.cpp
  src/title/call_trace.cpp
  src/title/dlc_installation.cpp
  src/title/engine_objects.cpp
  src/title/guest_frame.cpp
  src/title/movie_overrides.cpp
  src/title/startup_overrides.cpp
  src/title/retail_build.cpp)
target_include_directories(bl2native PRIVATE src)
find_package(SDL3 3.4 CONFIG REQUIRED COMPONENTS SDL3-shared)
target_link_libraries(bl2native PRIVATE win32guest::win32guest win32guest::d3d9 Jolt SDL3::SDL3-shared)
if(MSVC)
  target_compile_options(bl2native PRIVATE /W4 /WX)
else()
  target_compile_options(bl2native PRIVATE -Wall -Wextra -Werror)
endif()
