cmake_minimum_required(VERSION 3.20)

# ============================================================================
# YOUR_GAME_NAME - Static Recompilation
#
# Copy this template to your game project root and customize:
#   1. Change the project name below
#   2. Set XBOXRECOMP_DIR to where you cloned xboxrecomp
#   3. Adjust source file lists as you add game-specific code
#   4. Add any game-specific compile definitions or link libraries
# ============================================================================

project(crash_tag_team_racing C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Common definitions
add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

# ── xboxrecomp toolkit ──────────────────────────────────────────
#
# Option A: xboxrecomp as a subdirectory (simplest)
#   Run tools/setup_toolkit.py to prepare the patched runtime.
#
# Option B: find_package (if you install xboxrecomp system-wide)
#   find_package(xboxrecomp REQUIRED)
#
# Adjust this path to point to your xboxrecomp clone:
set(XBOXRECOMP_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/.toolkit/xboxrecomp")
if(DEFINED ENV{XBOXRECOMP_DIR} AND NOT "$ENV{XBOXRECOMP_DIR}" STREQUAL "")
    set(XBOXRECOMP_DEFAULT "$ENV{XBOXRECOMP_DIR}")
endif()
# Migrate the previous default cache path: the submodule now contains the
# public baseline, while the validated runtime lives in the prepared checkout.
if(XBOXRECOMP_DIR STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}/xboxrecomp")
    set(XBOXRECOMP_DIR "${XBOXRECOMP_DEFAULT}" CACHE PATH
        "Path to the xboxrecomp toolkit root directory" FORCE)
endif()
set(XBOXRECOMP_DIR "${XBOXRECOMP_DEFAULT}" CACHE PATH
    "Path to the xboxrecomp toolkit root directory")
if(NOT EXISTS "${XBOXRECOMP_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Toolkit not found at ${XBOXRECOMP_DIR}. Run python tools/setup_toolkit.py or set XBOXRECOMP_DIR.")
endif()

# Add xboxrecomp as a subdirectory -- this builds all 6 runtime libraries
# and provides the 'xboxrecomp' umbrella target to link against.
add_subdirectory("${XBOXRECOMP_DIR}" "${CMAKE_BINARY_DIR}/xboxrecomp")

# ── Recompiled game executable ──────────────────────────────────

# Collect generated recompiled code.
# The recomp pipeline outputs files into src/recomp/gen/.
# With --split 1000, you get gen_0000.c, gen_0001.c, etc.
# CONFIGURE_DEPENDS so re-running the recompiler picks up added/removed files
# without a manual re-configure. A plain GLOB is evaluated once at configure
# time, so a newly generated file (an extra chunk, recomp_stubs_unresolved.c)
# is silently left out of the build and shows up as unresolved externals.
file(GLOB RECOMP_GEN_SOURCES CONFIGURE_DEPENDS "src/recomp/gen/*.c")

# Retain queue-subsystem ABI observations during bring-up. Removing this
# changes native optimization in this chunk and is being checked separately.
set_source_files_properties(src/recomp/gen/recomp_0031.c PROPERTIES
    COMPILE_DEFINITIONS RECOMP_ABI_CHECK)

# Core game sources
set(GAME_SOURCES
    src/main.c
    src/pc_settings.c
    src/pc_menu_bridge.c
    src/frame_pacing.c
    src/recomp_manual.c
    src/fiber_bridge.c
    src/gpu_bridge.c
    src/camera_bridge.c
    src/content_bridge.c
    src/content_debug_bridge.c
    src/content_progress_bridge.c
    src/content_park_bridge.c
    src/cpu_bridge.c
    src/input_bridge.c
    src/input_report_guard.c
    src/tas_bridge.c
    src/audio_bridge.c
    src/gpu_poll_wait.c
    src/recomp/observed.c
    # Add game-specific sources here, e.g.:
    # src/asset_loader.c
    # src/custom_renderer.c
)

# The recomp pipeline also generates a dispatch header and function declarations.
# These are included by the generated .c files:
#   src/recomp/gen/recomp_funcs.h    - extern declarations for all recompiled functions
#   src/recomp/recomp_dispatch.h     - binary search dispatch table
#   src/recomp/recomp_types.h        - register model, ICALL macros, MEM helpers

add_executable(${PROJECT_NAME} WIN32
    ${GAME_SOURCES}
    ${RECOMP_GEN_SOURCES}
)

# Standalone native/guest fiber context test; does not load the game.
add_executable(cttr_fiber_test EXCLUDE_FROM_ALL
    src/fiber_bridge.c src/fiber_bridge_test.c)
target_include_directories(cttr_fiber_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_executable(cttr_sample EXCLUDE_FROM_ALL src/sample_threads.c)
add_executable(cttr_settings_test EXCLUDE_FROM_ALL src/pc_settings_test.c)
add_executable(cttr_pc_menu_test EXCLUDE_FROM_ALL src/pc_menu_test.c)
add_executable(cttr_frame_pacing_test EXCLUDE_FROM_ALL src/frame_pacing_test.c)
add_executable(cttr_gpu_poll_test EXCLUDE_FROM_ALL src/gpu_poll_wait.c src/gpu_poll_wait_test.c)
target_link_libraries(cttr_gpu_poll_test PRIVATE synchronization)
add_executable(cttr_content_test EXCLUDE_FROM_ALL src/content_bridge.c src/content_bridge_test.c)
add_executable(cttr_content_park_test EXCLUDE_FROM_ALL src/content_park_bridge.c src/content_park_bridge_test.c)
target_include_directories(cttr_content_park_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XBOXRECOMP_DIR}/include)
add_executable(cttr_content_debug_test EXCLUDE_FROM_ALL src/content_debug_bridge.c src/content_debug_bridge_test.c)
target_include_directories(cttr_content_debug_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XBOXRECOMP_DIR}/include)
add_executable(cttr_content_progress_test EXCLUDE_FROM_ALL src/content_progress_bridge.c src/content_progress_bridge_test.c)
target_include_directories(cttr_content_progress_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XBOXRECOMP_DIR}/include)
target_compile_definitions(cttr_content_progress_test PRIVATE CTTR_CONTENT_PROGRESS_TEST)
add_executable(cttr_pc_input_test EXCLUDE_FROM_ALL src/pc_input_test.c)
target_include_directories(cttr_pc_input_test PRIVATE ${XBOXRECOMP_DIR}/src/input)
target_link_libraries(cttr_pc_input_test PRIVATE xbox_input)
target_include_directories(cttr_sample PRIVATE ${XBOXRECOMP_DIR}/src)
target_link_libraries(cttr_sample PRIVATE dbghelp)

add_executable(cttr_cpu_test EXCLUDE_FROM_ALL src/cpu_bridge.c src/cpu_bridge_test.c)
add_executable(cttr_display_test EXCLUDE_FROM_ALL src/camera_bridge.c src/camera_bridge_test.c)
add_executable(cttr_input_test EXCLUDE_FROM_ALL src/input_bridge.c src/input_bridge_test.c)
add_executable(cttr_input_report_test EXCLUDE_FROM_ALL src/input_report_guard.c src/input_report_guard_test.c)
target_include_directories(cttr_input_report_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XBOXRECOMP_DIR}/include)
add_executable(cttr_audio_sync_test EXCLUDE_FROM_ALL src/audio_bridge.c src/audio_bridge_test.c)
target_include_directories(cttr_input_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XBOXRECOMP_DIR}/include ${XBOXRECOMP_DIR}/src/usb)
target_include_directories(cttr_display_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${XBOXRECOMP_DIR}/include)
target_include_directories(cttr_cpu_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Link against the xboxrecomp umbrella target (all 6 runtime libraries)
target_link_libraries(${PROJECT_NAME} PRIVATE xboxrecomp)

# Include paths for generated recomp headers
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp
    ${XBOXRECOMP_DIR}/include
)

# Windows SDK libraries needed at link time
target_link_libraries(${PROJECT_NAME} PRIVATE
    d3d11
    dxgi
    dxguid
    xinput
    winmm
    # Lets the fault handler resolve the host RIP back to the generated
    # function's symbol, i.e. to the guest function that faulted.
    dbghelp
)

# MSVC-specific: large address aware, increase section limit for big generated files
if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE
        /LARGEADDRESSAWARE
    )
    # The generated code files can be very large. Increase object file section limit.
    target_compile_options(${PROJECT_NAME} PRIVATE /bigobj /MP4)
endif()

# ── Game-specific additions ─────────────────────────────────────
#
# Add any game-specific libraries, loaders, or custom renderers below.
# Examples:
#
# # Custom texture loader for your game's format
# target_sources(${PROJECT_NAME} PRIVATE src/texture_loader.c)
#
# # If your game uses RenderWare, you may need a RW bridge layer
# target_sources(${PROJECT_NAME} PRIVATE src/rw_bridge.c)
#
# # Additional compile definitions for debugging
# target_compile_definitions(${PROJECT_NAME} PRIVATE
#     ENABLE_ICALL_TRACE=1
#     VERBOSE_KERNEL_LOG=1
# )

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /Zi)
    target_link_options(${PROJECT_NAME} PRIVATE /DEBUG)
endif()
