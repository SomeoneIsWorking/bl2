cmake_minimum_required(VERSION 3.20)
project(bl2 C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(ANDROID)
  # Every phone whose GPU runs DXVK has it; its atomics are single instructions, not calls.
  add_compile_options(-march=armv8.2-a)
endif()
# Linked as PIE too: guest code on the host CPU needs the host addresses below 4 GiB free.
include(CheckPIESupported)
check_pie_supported()

# Shared repositories and the DXVK prefix are resolved by tools/bl2/shared_repos.py and passed in; there is no default.
foreach(dir BL2_X86PORT_DIR BL2_JITCOMMON_DIR BL2_LUCENT_DIR BL2_GAME_SUSPEND_DIR BL2_WIN32GUEST_DIR BL2_SYMBOL_CONSTANTS_DIR BL2_TOUCH_UI_DIR)
  if(NOT ${dir} OR NOT EXISTS "${${dir}}/CMakeLists.txt")
    message(FATAL_ERROR "${dir} is not set to a checkout. Configure through "
                        "`uv run --frozen python tools/build.py`, which resolves the pinned shared repositories.")
  endif()
endforeach()

set(WIN32GUEST_D3D9 ON CACHE BOOL "Direct3D 9 over DXVK native" FORCE)
set(X86PORT_JITCOMMON_DIR "${BL2_JITCOMMON_DIR}" CACHE PATH "jit-common checkout consumed by x86port" FORCE)
add_subdirectory("${BL2_X86PORT_DIR}" "${CMAKE_BINARY_DIR}/x86port" EXCLUDE_FROM_ALL)
# The talk between copies in one session is lucent::online's, on OpenSSL.
set(LUCENT_BUILD_ONLINE ON CACHE BOOL "lucent option" FORCE)
add_subdirectory("${BL2_LUCENT_DIR}" "${CMAKE_BINARY_DIR}/lucent" EXCLUDE_FROM_ALL)
add_subdirectory("${BL2_GAME_SUSPEND_DIR}" "${CMAKE_BINARY_DIR}/game-suspend" EXCLUDE_FROM_ALL)
add_subdirectory("${BL2_WIN32GUEST_DIR}" "${CMAKE_BINARY_DIR}/win32guest" EXCLUDE_FROM_ALL)

# The controls drawn for a touch screen, with the art they show.
find_package(SDL3 3.4 CONFIG REQUIRED COMPONENTS SDL3-shared)
set(TOUCH_UI_PORT_ASSETS_DIR "${BL2_PORT_ASSETS_DIR}" CACHE PATH "port-assets checkout consumed by touch-ui" FORCE)
add_subdirectory("${BL2_TOUCH_UI_DIR}" "${CMAKE_BINARY_DIR}/touch-ui" EXCLUDE_FROM_ALL)

# The game's addresses and structure offsets, from the decomp's maps (plan 0016): bl2::symbols::<image>.
include("${BL2_SYMBOL_CONSTANTS_DIR}/cmake/symbol_constants.cmake")
symbol_constants(bl2_symbols IMAGES "${CMAKE_CURRENT_SOURCE_DIR}/external/bl2-decomp/config/images.toml"
                 NAMESPACE bl2::symbols)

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

# The GPU solver of particles and cloth: its shaders as SPIR-V in a header, and Jolt's Vulkan compute layer. Jolt's own switch for
# that layer also builds its hair shaders, into its source tree, so its sources are compiled here instead.
find_path(BL2_VULKAN_INCLUDE_DIR vulkan/vulkan.h)
find_program(BL2_GLSLANG glslangValidator)
if(NOT BL2_VULKAN_INCLUDE_DIR OR NOT BL2_GLSLANG)
  message(FATAL_ERROR "The Vulkan headers and glslangValidator are required: sudo dnf install vulkan-headers glslang "
                      "(Fedora) or sudo apt install libvulkan-dev glslang-tools (Debian/Ubuntu).")
endif()
set(shader_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/physics/shaders")
set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(GLOB shader_headers CONFIGURE_DEPENDS "${shader_dir}/*.glsl")
foreach(shader particles_apply particles_clear particles_grid particles_density particles_move cloth_apply cloth_step)
  add_custom_command(
    OUTPUT "${generated_dir}/${shader}.spv"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated_dir}"
    # Vulkan 1.0's SPIR-V marks storage buffers the way Jolt's reader of the bindings expects.
    COMMAND "${BL2_GLSLANG}" --quiet --target-env vulkan1.0 --auto-map-bindings "-I${shader_dir}" -V
            "${shader_dir}/${shader}.comp" -o "${generated_dir}/${shader}.spv"
    DEPENDS "${shader_dir}/${shader}.comp" ${shader_headers}
    VERBATIM)
  list(APPEND solver_spirv "${generated_dir}/${shader}.spv")
endforeach()
list(JOIN solver_spirv "," solver_spirv_list)
add_custom_command(
  OUTPUT "${generated_dir}/solver_shaders.hpp"
  COMMAND "${CMAKE_COMMAND}" "-DSHADERS=${solver_spirv_list}" "-DOUTPUT=${generated_dir}/solver_shaders.hpp"
          -P "${shader_dir}/embed.cmake"
  DEPENDS ${solver_spirv} "${shader_dir}/embed.cmake"
  VERBATIM)
set(jolt_vulkan "${BL2_JOLT_DIR}/Jolt/Compute/VK")
add_library(bl2solver STATIC
  src/physics/cloth_mesh.cpp
  src/physics/cloth_passes.cpp
  src/physics/fluid_passes.cpp
  src/physics/gpu_context.cpp
  src/physics/gpu_solver.cpp
  "${generated_dir}/solver_shaders.hpp"
  "${jolt_vulkan}/ComputeBufferVK.cpp"
  "${jolt_vulkan}/ComputeQueueVK.cpp"
  "${jolt_vulkan}/ComputeShaderVK.cpp"
  "${jolt_vulkan}/ComputeSystemVK.cpp"
  "${jolt_vulkan}/ComputeSystemVKImpl.cpp"
  "${jolt_vulkan}/ComputeSystemVKWithAllocator.cpp")
target_include_directories(bl2solver PUBLIC src PRIVATE "${generated_dir}")
target_include_directories(bl2solver SYSTEM PRIVATE "${BL2_VULKAN_INCLUDE_DIR}")
target_compile_definitions(bl2solver PRIVATE JPH_USE_VK)
target_link_libraries(bl2solver PUBLIC Jolt PRIVATE lucent::lucent)

# The solver against scenes with known answers; needs a GPU. `cmake --build build/agent --target gpu_solver_test`.
add_executable(gpu_solver_test EXCLUDE_FROM_ALL tests/gpu_solver_test.cpp)
target_link_libraries(gpu_solver_test PRIVATE bl2solver)

# What a call from the guest to the host costs; needs no game, GPU or display.
# `cmake --build build/agent --target guest_call_bench`.
find_package(PkgConfig REQUIRED)
pkg_check_modules(BL2_DXVK REQUIRED IMPORTED_TARGET dxvk-d3d9)
add_executable(guest_call_bench EXCLUDE_FROM_ALL tests/guest_call_bench.cpp)
target_link_libraries(guest_call_bench PRIVATE win32guest::win32guest win32guest::d3d9 PkgConfig::BL2_DXVK)

# The game's hot functions written for the host (native_functions.hpp). A sum fused with its product would round
# otherwise than the game's own.
add_library(bl2functions STATIC
  src/title/native/device_state.cpp
  src/title/native/frustum_ranges.cpp
  src/title/native/material_constants.cpp
  src/title/native/material_lookups.cpp
  src/title/native/mesh_visibility.cpp
  src/title/native/native_functions.cpp
  src/title/native/scene_passes.cpp
  src/title/native/shadow_maps.cpp
  src/title/native/shader_constants.cpp
  src/title/native/static_draw_list.cpp)
target_include_directories(bl2functions PUBLIC src "${BL2_WIN32GUEST_DIR}/src")
target_link_libraries(bl2functions PUBLIC x86port_runtime PRIVATE bl2_symbols)
if(MSVC)
  target_compile_options(bl2functions PRIVATE /W4 /WX /fp:precise)
else()
  target_compile_options(bl2functions PRIVATE -Wall -Wextra -Werror -ffp-contract=off)
endif()

# Those functions against recordings of the game's own code, without the game (x86port's tools/slice); a recording holds
# the game's code and data, so it stays with whoever made it. `cmake --build build/agent --target native_replay`.
if(TARGET x86port_slice_replay)
  add_executable(native_replay EXCLUDE_FROM_ALL tests/native_replay.cpp)
  target_link_libraries(native_replay PRIVATE bl2functions x86port_slice_replay)
endif()

# And those no recording holds, on random inputs beside the game's own from the player's executable.
add_executable(native_check EXCLUDE_FROM_ALL tests/native_check.cpp)
target_link_libraries(native_check PRIVATE bl2functions bl2_symbols)

set(bl2native_sources
  src/app/main.cpp
  src/config/player_settings.cpp
  src/config/run_config.cpp
  src/config/steam_start.cpp
  src/control/control_server.cpp
  src/control/virtual_pad.cpp
  src/image/png_image.cpp
  src/physics/guest_values.cpp
  src/physics/jolt_runtime.cpp
  src/physics/level_bricks.cpp
  src/physics/force_fields.cpp
  src/physics/moving_shapes.cpp
  src/physics/nx_actor_slots.cpp
  src/physics/nx_body_slots.cpp
  src/physics/nx_census.cpp
  src/physics/nx_cloth_slots.cpp
  src/physics/nx_cloths.cpp
  src/physics/nx_contacts.cpp
  src/physics/nx_filter_slots.cpp
  src/physics/nx_fluid_slots.cpp
  src/physics/nx_force_field_slots.cpp
  src/physics/nx_geometry.cpp
  src/physics/nx_gpu_scene.cpp
  src/physics/nx_joint_slots.cpp
  src/physics/nx_joints.cpp
  src/physics/nx_material_slots.cpp
  src/physics/nx_module.cpp
  src/physics/nx_particles.cpp
  src/physics/nx_saved.cpp
  src/physics/nx_saved_world.cpp
  src/physics/nx_scene_slots.cpp
  src/physics/nx_shape_slots.cpp
  src/physics/nx_slots.cpp
  src/physics/nx_wheel_slots.cpp
  src/physics/nx_wheels.cpp
  src/physics/nx_world.cpp
  src/report/bug_report_form.cpp
  src/report/bug_reports.cpp
  src/report/form_window.cpp
  src/suspend/build_identity.cpp
  src/suspend/opensu_link.cpp
  src/suspend/suspension.cpp
  src/steam/app_manifest.cpp
  src/steam/key_values.cpp
  src/steam/steam_account.cpp
  src/steam/steam_api_services.cpp
  src/steam/steam_host.cpp
  src/steam/steam_saves.cpp
  src/title/call_trace.cpp
  src/title/display_modes.cpp
  src/title/display_overrides.cpp
  src/title/dlc_installation.cpp
  src/title/engine_arrays.cpp
  src/title/engine_objects.cpp
  src/title/guest_frame.cpp
  src/title/input_overrides.cpp
  src/title/memory_statistics.cpp
  src/title/movie_overrides.cpp
  src/title/native/native_code.cpp
  src/title/movie_backdrops.cpp
  src/title/movie_file.cpp
  src/title/larger_movies.cpp
  src/title/opened_movies.cpp
  src/title/leaving_save.cpp
  src/title/object_flags.cpp
  src/title/physics_row.cpp
  src/title/play_state.cpp
  src/title/player_tick.cpp
  src/title/script_call.cpp
  src/title/aim_help.cpp
  src/title/fire_key.cpp
  src/title/option_rows.cpp
  src/title/frame_rates.cpp
  src/title/outline_strength.cpp
  src/title/quality_level.cpp
  src/title/quiet_menus.cpp
  src/title/script_events.cpp
  src/title/skippable_scenes.cpp
  src/title/skippable_speech.cpp
  src/title/every_frame.cpp
  src/title/game_commands.cpp
  src/title/player_seats.cpp
  src/title/question.cpp
  src/title/behavior_numbers.cpp
  src/title/engine_stops.cpp
  src/title/session_talk.cpp
  src/title/travel_rules.cpp
  src/title/playing_alone.cpp
  src/title/screen_shape.cpp
  src/title/split_screen.cpp
  src/title/startup_overrides.cpp
  src/title/object_mark.cpp
  src/title/torn_cloth.cpp
  src/title/loading_half.cpp
  src/title/pickups_by_themselves.cpp
  src/title/region_sound.cpp
  src/title/shared_halves.cpp
  src/title/shared_missions.cpp
  src/title/stations.cpp
  src/title/world_objects.cpp
  src/title/worlds.cpp
  src/title/worlds_journeys.cpp
  src/title/worlds_network.cpp
  src/session/links.cpp
  src/session/messages.cpp
  src/title/retail_build.cpp
  src/app/start_picture.cpp
  src/touch/frame_painter.cpp
  src/touch/menu_touch.cpp
  src/touch/touch_controls.cpp)
if(ANDROID)
  # SDL's Activity loads libmain.so and calls its main.
  add_library(bl2native SHARED ${bl2native_sources})
  set_target_properties(bl2native PROPERTIES OUTPUT_NAME main)
  # BL2_ANDROID_PORT_DIR: the checkout tools/bl2/android_build.py keeps at the pin.
  target_sources(bl2native PRIVATE src/app/handed_game.cpp)
  target_include_directories(bl2native SYSTEM PRIVATE ${BL2_ANDROID_PORT_DIR}/android_port/native)
else()
  add_executable(bl2native ${bl2native_sources})
endif()
target_include_directories(bl2native PRIVATE src)
find_package(ZLIB REQUIRED)
target_link_libraries(bl2native PRIVATE ZLIB::ZLIB touch_ui::touch_ui PkgConfig::BL2_DXVK bl2_symbols bl2functions win32guest::win32guest win32guest::d3d9 bl2solver lucent::lucent lucent::online game_suspend::game_suspend Jolt SDL3::SDL3-shared)
if(CMAKE_SYSTEM_NAME MATCHES "^(Linux|Android)$")
  target_link_options(bl2native PRIVATE -Wl,--build-id=sha1) # src/suspend/build_identity.cpp
endif()
# openSU's port kit (src/suspend/opensu_link.cpp): two MIT files of its public repository and the JSON header they need, each
# pinned by its hash. openSU is a Linux program, so no other build has it.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(opensu_port "${CMAKE_BINARY_DIR}/opensu-port")
  set(opensu_port_url
    "https://raw.githubusercontent.com/SomeoneIsWorking/opensu/aa2541c02830113a3cbd4bb92999f32866abc789/sdk/port")
  file(DOWNLOAD "${opensu_port_url}/port.hpp" "${opensu_port}/port.hpp"
    EXPECTED_HASH SHA256=b76625b41dd0e8526dda30f674e54cb54a07bc8f0267d3778163c5d35e5e6000)
  file(DOWNLOAD "${opensu_port_url}/port.cpp" "${opensu_port}/port.cpp"
    EXPECTED_HASH SHA256=2b7f16bdf5538b663e9cbda1667a771fb3457c94ebb343b819be83363b59084a)
  file(DOWNLOAD "https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp"
    "${opensu_port}/nlohmann/json.hpp"
    EXPECTED_HASH SHA256=aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63)
  find_package(Threads REQUIRED)
  add_library(bl2_opensu_port STATIC "${opensu_port}/port.cpp")
  target_include_directories(bl2_opensu_port SYSTEM PUBLIC "${opensu_port}")
  target_compile_features(bl2_opensu_port PUBLIC cxx_std_20)
  target_link_libraries(bl2_opensu_port PRIVATE Threads::Threads)
  target_link_libraries(bl2native PRIVATE bl2_opensu_port)
  set_source_files_properties(src/suspend/opensu_link.cpp src/app/main.cpp PROPERTIES COMPILE_DEFINITIONS BL2_OPENSU)
endif()
if(MSVC)
  target_compile_options(bl2native PRIVATE /W4 /WX)
else()
  target_compile_options(bl2native PRIVATE -Wall -Wextra -Werror)
endif()
