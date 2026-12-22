# Pingus - A free Lemmings clone
# Copyright (C) 2015 Ingo Ruhnke <grumbel@gmail.com>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

cmake_minimum_required(VERSION 3.15)
project(pingus)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

# Version from VERSION file (Nix/postPatch may overwrite it).
if(EXISTS "${CMAKE_SOURCE_DIR}/VERSION")
  file(STRINGS "${CMAKE_SOURCE_DIR}/VERSION" _pingus_version LIMIT_COUNT 1)
  string(STRIP "${_pingus_version}" _pingus_version)
  string(REGEX REPLACE "^v" "" _pingus_version "${_pingus_version}")
else()
  set(_pingus_version "unknown-version")
endif()
set(PROJECT_VERSION "${_pingus_version}")
message(STATUS "Project Version: ${PROJECT_VERSION}")

option(WARNINGS "Enable extra compiler warnings" OFF)
option(WERROR "Treat warnings as errors" OFF)
option(BUILD_TESTS "Build test cases" OFF)
option(BUILD_EXTRA "Build extra tools under extra/" OFF)

set(WARNINGS_CXX_FLAGS "")
if(WERROR)
  list(APPEND WARNINGS_CXX_FLAGS -Werror)
endif()
if(WARNINGS)
  list(APPEND WARNINGS_CXX_FLAGS -Wall -Wextra -Wpedantic)
endif()
# Unused parameters are common in overrides / stubs; never fail the build on them.
list(APPEND WARNINGS_CXX_FLAGS -Wno-unused-parameter)

# Port / packaging options (used by mk/wasm, mk/r36s, distro builds).
# Override install datadir baked into the binary (default: <prefix>/share/pingus).
set(DATA_PREFIX "" CACHE PATH "Runtime data directory hardcoded as PINGUS_DEFAULT_DATADIR")
if(NOT PROJECT_VERSION_FULL)
  set(PROJECT_VERSION_FULL "${PROJECT_VERSION}" CACHE STRING "Full version string" FORCE)
endif()

option(WITH_COMMUNITY "Add the Community menu (needs Python 3 with coincurve, websockets and Pillow)" OFF)
if(WITH_COMMUNITY)
  # The game starts this helper for networking and signing, see
  # doc/community-levels.md.
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" -c "import coincurve, websockets, PIL"
    RESULT_VARIABLE _pingus_community_result)
  if(NOT _pingus_community_result EQUAL 0)
    message(FATAL_ERROR "WITH_COMMUNITY: ${Python3_EXECUTABLE} lacks coincurve, websockets or Pillow")
  endif()
  set(PINGUS_COMMUNITY_DIR "${CMAKE_INSTALL_FULL_LIBEXECDIR}/${PROJECT_NAME}" CACHE PATH
    "Runtime directory of the community helper")
  message(STATUS "Community helper: ${Python3_EXECUTABLE} ${PINGUS_COMMUNITY_DIR}/community.py")
endif()

option(PINGUS_USE_GLES "Prefer OpenGL ES (Emscripten / some embedded)" OFF)
option(PINGUS_NO_XDGCPP "Skip xdgcpp (embedded ports without XDG Base Dir)" OFF)
if(EMSCRIPTEN)
  set(PINGUS_USE_GLES ON)
  message(STATUS "Emscripten: enabling PINGUS_USE_GLES")
endif()

# C++ exceptions are required (raise_error, priocpp ReaderError, SDL fallback).
# Without -fexceptions, throw becomes abort() — that was the bare "Aborted" on
# R36S/ArkOS PortMaster builds after SDL_CreateWindow failed.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
  add_compile_options(-fexceptions)
endif()

find_package(PkgConfig REQUIRED)
find_path(STB_INCLUDE_DIR stb_truetype.h PATH_SUFFIXES stb)
if(NOT STB_INCLUDE_DIR OR NOT EXISTS "${STB_INCLUDE_DIR}/stb_rect_pack.h")
  message(FATAL_ERROR "stb_truetype.h and stb_rect_pack.h are required to render TrueType fonts")
endif()

if(PINGUS_USE_GLES OR EMSCRIPTEN)
  # GLES / WebGL path — still uses the existing fixed-function-ish client in
  # places; full ES2 rewrite is future work. Find GLES2 when available.
  find_library(PINGUS_GLESV2_LIB GLESv2)
  find_library(PINGUS_EGL_LIB EGL)
  if(EMSCRIPTEN)
    # Emscripten provides GL via link flags (-sUSE_WEBGL2 / FULL_ES2).
    set(PINGUS_GL_LIBS "")
  elseif(PINGUS_GLESV2_LIB)
    set(PINGUS_GL_LIBS ${PINGUS_GLESV2_LIB})
    if(PINGUS_EGL_LIB)
      list(APPEND PINGUS_GL_LIBS ${PINGUS_EGL_LIB})
      message(STATUS "GLES: linking GLESv2 + EGL")
    else()
      message(WARNING
        "PINGUS_USE_GLES: libGLESv2 found but libEGL was not. "
        "SDL KMSDRM needs libEGL at runtime to create window surfaces "
        "(ldd may still omit it if SDL dlopens it). Install a matching "
        "libEGL next to libGLESv2 (e.g. mali or mesa).")
    endif()
  else()
    message(WARNING "PINGUS_USE_GLES set but GLESv2 not found; falling back to OpenGL")
    set(OpenGL_GL_PREFERENCE "LEGACY")
    find_package(OpenGL REQUIRED)
    set(PINGUS_GL_LIBS OpenGL::GL)
  endif()
else()
  if(WIN32)
    # MinGW/MSVC: link the system OpenGL import lib. find_package(OpenGL) is
    # unreliable under pkgsCross.mingw* (empty/wrong OpenGL::GL → undefined
    # gl* at link of the final .exe against static libpingus).
    set(PINGUS_GL_LIBS opengl32)
  else()
    set(OpenGL_GL_PREFERENCE "LEGACY")
    find_package(OpenGL REQUIRED)
    set(PINGUS_GL_LIBS OpenGL::GL)
  endif()
endif()

# SDL3 and SDL3_image ship CMake package configs. Cross builds (wasm,
# R36S, Windows) point at prebuilt ones with -DSDL3_DIR=<prefix>/lib/cmake/SDL3
# and -DSDL3_image_DIR=<prefix>/lib/cmake/SDL3_image; SDL3::SDL3 resolves to
# the shared or the static library, whichever the prefix has.
find_package(SDL3 3.2 REQUIRED CONFIG COMPONENTS SDL3)
find_package(SDL3_image 3.2 REQUIRED CONFIG)
message(STATUS "SDL3 ${SDL3_VERSION}: ${SDL3_DIR}")
message(STATUS "SDL3_image ${SDL3_image_VERSION}: ${SDL3_image_DIR}")
set(PINGUS_SDL_LIBS SDL3_image::SDL3_image SDL3::SDL3)

# Optional / platform-variable deps
set(PINGUS_OPTIONAL_LIBS "")

# glm is header-only; allow explicit include dir for cross builds without
# a cmake package config in the target sysroot (R36S / Android-style).
if(PINGUS_GLM_INCLUDE_DIR)
  message(STATUS "Using glm headers: ${PINGUS_GLM_INCLUDE_DIR}")
  if(NOT TARGET glm::glm)
    add_library(glm::glm INTERFACE IMPORTED)
    set_target_properties(glm::glm PROPERTIES
      INTERFACE_INCLUDE_DIRECTORIES "${PINGUS_GLM_INCLUDE_DIR}")
  endif()
else()
  find_package(glm REQUIRED)
endif()

if(WIN32)
  # Fix for this issue:
  # include/mcfgthread/fwd.h:24:4: error:
  # #error Please define _WIN32_WINNT to at least Windows 7.
  add_definitions(-D_WIN32_WINNT=0x0601)
endif()

option(PINGUS_ENABLE_SOUND "Build wstsound-backed audio (use Emscripten OpenAL on wasm)" ON)
if(EMSCRIPTEN)
  # Sound is optional on wasm: enable via -DPINGUS_ENABLE_SOUND=ON once
  # wstsound + libmodplug are on CMAKE_PREFIX_PATH (see nix/wasm.nix mkApp).
  add_definitions(-DPINGUS_EMSCRIPTEN=1)
  if(PINGUS_USE_GLES)
    add_definitions(-DPINGUS_USE_GLES=1)
  endif()
endif()
if(NOT PINGUS_ENABLE_SOUND)
  add_definitions(-DPINGUS_NO_SOUND=1)
  message(STATUS "PINGUS_ENABLE_SOUND=OFF — dummy audio only")
endif()
if(PINGUS_USE_GLES)
  add_definitions(-DPINGUS_USE_GLES=1)
elseif(NOT WIN32)
  # Desktop GL 3.3 path: expose shader/VBO prototypes from system glext headers.
  # Windows loads these via SDL_GL_GetProcAddress (opengl_wgl_load.cpp).
  add_definitions(-DGL_GLEXT_PROTOTYPES=1)
endif()
if(PINGUS_NO_XDGCPP)
  add_definitions(-DPINGUS_NO_XDGCPP=1)
endif()

if(BUILD_TESTS)
  # add 'make test' target, use 'make test ARGS="-V"' or 'ctest -V' for verbose
  enable_testing()
endif(BUILD_TESTS)

function(build_dependencies)
  # Prefer vendored external/<dir> when present (monorepo / flake source
  # tree). find_package is only for distro builds that strip external/.
  # Directory names match the repo/Nix package names (*cpp where applicable);
  # CMake package/target names remain the short forms (geom::geom, …).
  #
  # Order matters: sexp + logmich before prio (priocpp links them and checks
  # TARGET …::…).
  #
  # Do not inherit Pingus warning/error flags into the helpers. The parent
  # already put -Werror into WARNINGS_CXX_FLAGS; subdirs share that list
  # even if WERROR is forced OFF. Clear the flag vars in this function
  # scope so add_subdirectory sees a clean slate (helpers apply their own
  # MaximumWarnings from their WERROR/WARNINGS options).
  #
  # BUILD_TESTS and WERROR are set as function-scoped normal variables, not
  # cache entries: forcing the cache would also switch off Pingus' own
  # tests and -Werror on every reconfigure. CMP0077 makes the helpers'
  # option() calls honor the normal variable.
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(BUILD_TESTS OFF)
  set(WERROR OFF)
  set(TINYGETTEXT_WITH_SDL3 ON CACHE BOOL "" FORCE)
  set(WARNINGS_CXX_FLAGS "")
  set(TINYCMMC_WARNINGS_CXX_FLAGS "")

  macro(_pingus_dep _pkg _dir)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/${_dir}/CMakeLists.txt")
      message(STATUS "Using external/${_dir} for ${_pkg}")
      add_subdirectory(external/${_dir} EXCLUDE_FROM_ALL)
    else()
      find_package(${_pkg} REQUIRED)
      message(STATUS "Found ${_pkg}: ${${_pkg}_DIR}")
    endif()
  endmacro()

  _pingus_dep(uitest uitest)
  _pingus_dep(tinygettext tinygettext)
  _pingus_dep(argpp argpp)
  _pingus_dep(geom geomcpp)
  _pingus_dep(logmich logmich)
  _pingus_dep(sexp sexpcpp)
  if(EMSCRIPTEN OR PINGUS_NO_XDGCPP)
    # jsoncpp is not in the emscripten/ArkOS sysroots; game data uses sexp paths.
    set(PRIO_USE_JSONCPP OFF CACHE BOOL "" FORCE)
  endif()
  _pingus_dep(prio priocpp)
  _pingus_dep(strut strutcpp)
  if(PINGUS_ENABLE_SOUND)
    if(EMSCRIPTEN OR ANDROID)
      # Stock Pingus data is WAV + modules only; wstsound leaves Vorbis on.
      set(WSTSOUND_WITH_VORBIS OFF)
    endif()
    _pingus_dep(wstsound wstsound)
  else()
    add_library(wstsound INTERFACE)
    add_library(wstsound::wstsound ALIAS wstsound)
  endif()
  # Desktop XDG Base Dir helper; not needed on Windows/wasm/Android/R36S.
  if(WIN32 OR EMSCRIPTEN OR ANDROID OR PINGUS_NO_XDGCPP)
    add_library(xdgcpp INTERFACE)
  else()
    _pingus_dep(xdgcpp xdgcpp)
  endif()
endfunction()
build_dependencies()

# Build Pingus
add_library(libpingus STATIC
  src/editor/action_properties.cpp
  src/editor/button.cpp
  src/editor/checkbox.cpp
  src/editor/combobox.cpp
  src/editor/editor_level.cpp
  src/editor/editor_recovery.cpp
  src/editor/editor_screen.cpp
  src/editor/file_dialog.cpp
  src/editor/file_list.cpp
  src/editor/generic_level_obj.cpp
  src/editor/group_level_obj.cpp
  src/editor/gui_style.cpp
  src/editor/icon_button.cpp
  src/editor/inputbox.cpp
  src/editor/label.cpp
  src/editor/level_obj_factory.cpp
  src/editor/level_properties.cpp
  src/editor/message_box.cpp
  src/editor/minimap.cpp
  src/editor/object_properties.cpp
  src/editor/object_selector.cpp
  src/editor/object_selector_list.cpp
  src/editor/object_selector_set.cpp
  src/editor/panel.cpp
  src/editor/viewport.cpp

  src/engine/display/blitter.cpp
  src/engine/display/camera2d.cpp
  src/engine/display/display.cpp
  src/engine/display/drawing_context.cpp
  src/engine/display/font.cpp
  src/engine/display/font_description.cpp
  src/engine/display/framebuffer_surface.cpp
  src/engine/display/framebuffer_type.cpp
  src/engine/display/graphic_context_state.cpp
  src/engine/display/null_framebuffer.cpp
  src/engine/display/resource_modifier.cpp
  src/engine/display/scene_context.cpp
  src/engine/display/screenshot.cpp
  src/engine/display/sdl_framebuffer.cpp
  src/engine/display/sdl_framebuffer_surface_impl.cpp
  src/engine/display/sdl_window.cpp
  src/engine/display/sprite.cpp
  src/engine/display/sprite_description.cpp
  src/engine/display/sprite_impl.cpp
  src/engine/display/surface.cpp
  src/engine/display/truetype_font.cpp

  src/engine/display/opengl/opengl_framebuffer.cpp
  src/engine/display/opengl/opengl_framebuffer_surface_impl.cpp
  src/engine/display/opengl/opengl_program.cpp
  src/engine/display/opengl/opengl_wgl_load.cpp

  src/engine/gui/component.cpp
  src/engine/gui/group_component.cpp
  src/engine/gui/gui_manager.cpp
  src/engine/gui/surface_button.cpp

  src/engine/input/controller.cpp
  src/engine/input/controller_description.cpp
  src/engine/input/core_driver.cpp
  src/engine/input/driver_factory.cpp
  src/engine/input/manager.cpp
  src/engine/input/pinch.cpp
  src/engine/input/sdl_driver.cpp

  src/engine/screen/gui_screen.cpp
  src/engine/screen/screen_manager.cpp
  src/engine/screen/screen_stack.cpp
  src/engine/screen/screen_transition.cpp

  src/engine/sound/sound.cpp
  src/engine/sound/sound_dummy.cpp

  src/engine/system/sdl_system.cpp

  src/math/math.cpp
  src/math/origin.cpp
  src/math/random.cpp

  src/pingus/action_holder.cpp
  src/pingus/action_name.cpp
  src/pingus/animation_clock.cpp
  src/pingus/animation_set.cpp
  src/pingus/application.cpp
  src/pingus/capture_rectangle.cpp
  src/pingus/collider.cpp
  src/pingus/collision_map.cpp
  src/pingus/collision_mask.cpp
  src/pingus/community_client.cpp
  src/pingus/config_manager.cpp
  src/pingus/direction.cpp
  src/pingus/fonts.cpp
  src/pingus/fps_counter.cpp
  src/pingus/game_history.cpp
  src/pingus/game_time.cpp
  src/pingus/gettext.cpp
  src/pingus/global_event.cpp
  src/pingus/globals.cpp
  src/pingus/goal_manager.cpp
  src/pingus/ground_map.cpp
  src/pingus/groundtype.cpp
  src/pingus/layer_manager.cpp
  src/pingus/levelset.cpp
  src/pingus/mover.cpp
  src/pingus/object_schema.cpp
  src/pingus/options.cpp
  src/pingus/path_manager.cpp
  src/pingus/pingu.cpp
  src/pingus/pingu_action.cpp
  src/pingus/pingu_holder.cpp
  src/pingus/pingus_demo.cpp
  src/pingus/pingus_level.cpp
  src/pingus/pingus_main.cpp
  src/pingus/plf_res_mgr.cpp
  src/pingus/prefab_file.cpp
  src/pingus/res_descriptor.cpp
  src/pingus/resource.cpp
  src/pingus/resource_manager.cpp
  src/pingus/resume_state.cpp
  src/pingus/savegame.cpp
  src/pingus/savegame_manager.cpp
  src/pingus/server.cpp
  src/pingus/server_event.cpp
  src/pingus/simulation_snapshot.cpp
  src/pingus/smallmap_image.cpp
  src/pingus/sound_event.cpp
  src/pingus/stat_manager.cpp
  src/pingus/state_hash.cpp
  src/pingus/state_sprite.cpp
  src/pingus/string_format.cpp
  src/pingus/world.cpp
  src/pingus/worldobj_renderer.cpp

  src/pingus/actions/angel.cpp
  src/pingus/actions/basher.cpp
  src/pingus/actions/blocker.cpp
  src/pingus/actions/boarder.cpp
  src/pingus/actions/bomber.cpp
  src/pingus/actions/bridger.cpp
  src/pingus/actions/climber.cpp
  src/pingus/actions/digger.cpp
  src/pingus/actions/drown.cpp
  src/pingus/actions/exiter.cpp
  src/pingus/actions/faller.cpp
  src/pingus/actions/floater.cpp
  src/pingus/actions/jumper.cpp
  src/pingus/actions/laser_kill.cpp
  src/pingus/actions/miner.cpp
  src/pingus/actions/slider.cpp
  src/pingus/actions/smashed.cpp
  src/pingus/actions/splashed.cpp
  src/pingus/actions/superman.cpp
  src/pingus/actions/waiter.cpp
  src/pingus/actions/walker.cpp

  src/pingus/colliders/pingu_collider.cpp

  src/pingus/components/action_button.cpp
  src/pingus/components/button_panel.cpp
  src/pingus/components/chalk_button.cpp
  src/pingus/components/check_box.cpp
  src/pingus/components/choice_box.cpp
  src/pingus/components/label.cpp
  src/pingus/components/level_list.cpp
  src/pingus/components/menu_button.cpp
  src/pingus/components/pingus_counter.cpp
  src/pingus/components/playfield.cpp
  src/pingus/components/slider_box.cpp
  src/pingus/components/smallmap.cpp
  src/pingus/components/time_display.cpp

  src/pingus/ecs/effects.cpp
  src/pingus/ecs/object_factory.cpp
  src/pingus/ecs/objects.cpp
  src/pingus/ecs/pingus.cpp
  src/pingus/ecs/systems.cpp
  src/pingus/ecs/traps.cpp
  src/pingus/ecs/weather.cpp

  src/pingus/movers/linear_mover.cpp

  src/pingus/particles/pingu_particle_holder.cpp
  src/pingus/particles/rain_particle_holder.cpp
  src/pingus/particles/smoke_particle_holder.cpp
  src/pingus/particles/snow_particle_holder.cpp

  src/pingus/screens/addon_menu.cpp
  src/pingus/screens/community_screen.cpp
  src/pingus/screens/credits.cpp
  src/pingus/screens/demo_session.cpp
  src/pingus/screens/font_test_screen.cpp
  src/pingus/screens/game_session.cpp
  src/pingus/screens/level_menu.cpp
  src/pingus/screens/option_menu.cpp
  src/pingus/screens/pingus_menu.cpp
  src/pingus/screens/playback.cpp
  src/pingus/screens/result_screen.cpp
  src/pingus/screens/sprite_viewer_screen.cpp
  src/pingus/screens/start_screen.cpp
  src/pingus/screens/story_screen.cpp

  src/pingus/worldmap/dot.cpp
  src/pingus/worldmap/dot_factory.cpp
  src/pingus/worldmap/drawable_factory.cpp
  src/pingus/worldmap/graph.cpp
  src/pingus/worldmap/level_dot.cpp
  src/pingus/worldmap/path.cpp
  src/pingus/worldmap/path_drawable.cpp
  src/pingus/worldmap/path_graph.cpp
  src/pingus/worldmap/pingus.cpp
  src/pingus/worldmap/pingus_worldmap.cpp
  src/pingus/worldmap/sprite_drawable.cpp
  src/pingus/worldmap/story_dot.cpp
  src/pingus/worldmap/worldmap.cpp
  src/pingus/worldmap/worldmap_component.cpp
  src/pingus/worldmap/worldmap_screen.cpp
  src/pingus/worldmap/worldmap_story.cpp

  src/util/pathname.cpp
  src/util/reader.cpp
  src/util/snapshot.cpp
  src/util/system.cpp
  src/util/writer.cpp)
set_target_properties(libpingus PROPERTIES OUTPUT_NAME pingus)
target_include_directories(libpingus PUBLIC src/)
target_include_directories(libpingus SYSTEM PRIVATE "${STB_INCLUDE_DIR}")
target_compile_options(libpingus PRIVATE ${WARNINGS_CXX_FLAGS})
target_compile_definitions(libpingus PUBLIC
  -DPROJECT_VERSION="${PROJECT_VERSION_FULL}"
  -DPROJECT_NAME="${PROJECT_NAME}")
if(DATA_PREFIX)
  set(_pingus_default_datadir "${DATA_PREFIX}")
else()
  set(_pingus_default_datadir "${CMAKE_INSTALL_FULL_DATADIR}/${PROJECT_NAME}")
endif()
target_compile_definitions(libpingus PUBLIC
  -DPINGUS_DEFAULT_DATADIR="${_pingus_default_datadir}")
message(STATUS "PINGUS_DEFAULT_DATADIR=${_pingus_default_datadir}")
if(WITH_COMMUNITY)
  set_source_files_properties(src/pingus/community_client.cpp PROPERTIES COMPILE_DEFINITIONS
    "PINGUS_COMMUNITY_PYTHON=\"${Python3_EXECUTABLE}\";PINGUS_COMMUNITY_SCRIPT=\"${PINGUS_COMMUNITY_DIR}/community.py\"")
endif()
if(EMSCRIPTEN)
  # Guaranteed on libpingus sources (add_definitions alone is easy to miss with
  # some emcmake/Ninja generators).
  target_compile_definitions(libpingus PUBLIC PINGUS_EMSCRIPTEN=1)
  if(PINGUS_USE_GLES)
    target_compile_definitions(libpingus PUBLIC PINGUS_USE_GLES=1)
  endif()
endif()
if(NOT PINGUS_ENABLE_SOUND)
  target_compile_definitions(libpingus PUBLIC PINGUS_NO_SOUND=1)
endif()
target_link_libraries(libpingus PUBLIC
  argpp::argpp
  geom::geom
  logmich::logmich
  prio::prio
  tinygettext
  strut::strut
  xdgcpp
  glm::glm
  ${PINGUS_SDL_LIBS}
  ${PINGUS_OPTIONAL_LIBS}
  ${PINGUS_GL_LIBS})
if(PINGUS_ENABLE_SOUND)
  target_sources(libpingus PRIVATE src/engine/sound/sound_real.cpp)
  target_link_libraries(libpingus PUBLIC wstsound::wstsound)
endif()

set(PINGUS_MAIN_SOURCES_CXX src/main.cpp)
if(WIN32)
  list(APPEND PINGUS_MAIN_SOURCES_CXX
    src/win32/console.cpp
    src/win32/pingus.rc)
endif()
add_executable(pingus ${PINGUS_MAIN_SOURCES_CXX})
set_target_properties(libpingus PROPERTIES OUTPUT_NAME pingus)
target_compile_options(pingus PRIVATE ${WARNINGS_CXX_FLAGS})
target_link_libraries(pingus libpingus)
if(WIN32)
  # Static libpingus does not always pull INTERFACE libs through to the
  # .exe under MinGW; re-state SDL + OpenGL on the executable.
  target_link_libraries(pingus ${PINGUS_SDL_LIBS} ${PINGUS_GL_LIBS})
endif()
# Optional ABI shims when linking a newer compiler against an older libstdc++
# (R36S / ArkOS sysroot).
if(PINGUS_CXXABI_SHIM)
  target_sources(pingus PRIVATE "${PINGUS_CXXABI_SHIM}")
endif()

if(EMSCRIPTEN)
  # Produce pingus.html / .js / .wasm; link flags come from the wasm build script.
  set_target_properties(pingus PROPERTIES SUFFIX ".html")
  if(DEFINED EMSCRIPTEN_LINK_FLAGS)
    # cmake -DEMSCRIPTEN_LINK_FLAGS="..." may be a single string of flags.
    separate_arguments(_pingus_em_link NATIVE_COMMAND "${EMSCRIPTEN_LINK_FLAGS}")
    target_link_options(pingus PRIVATE ${_pingus_em_link})
  endif()
endif()

file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/data
  DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

if(BUILD_EXTRA)
  foreach(EXTRA_SOURCE IN ITEMS
    extra/image-info.cpp
    extra/pingus-headless.cpp
    extra/pingus-level-resave.cpp
    extra/pingus-level-resource-check.cpp
    extra/pingus-level.cpp
    extra/pingus-level2png.cpp
    extra/pingus-levelset.cpp
    extra/pingus-po-extract.cpp)
    get_filename_component(EXTRA_EXE ${EXTRA_SOURCE} NAME_WLE)
    add_executable(${EXTRA_EXE} ${EXTRA_SOURCE})
    set_target_properties(${EXTRA_EXE} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "extra/")
    target_compile_options(${EXTRA_EXE} PRIVATE ${WARNINGS_CXX_FLAGS})
    target_link_libraries(${EXTRA_EXE} libpingus)
  endforeach(EXTRA_SOURCE)
endif()

if(BUILD_TESTS)
  find_package(GTest REQUIRED)

  # build interactive tests
  add_executable(uitest_pingus
    uitest/sound_test.cpp
    uitest/system_test.cpp)
  target_link_libraries(uitest_pingus libpingus uitest uitest_main)

  foreach(TEST_SOURCE IN ITEMS
    test/frame_layer_test.cpp
    test/input_test.cpp
    test/pathname_opendir_recursive_util.cpp
    test/pathname_opendir_util.cpp
    test/system_write_file_util.cpp)
    get_filename_component(TEST_EXE ${TEST_SOURCE} NAME_WLE)
    add_executable(${TEST_EXE} ${TEST_SOURCE})
    set_target_properties(${TEST_EXE} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "test/")
    target_compile_options(${TEST_EXE} PRIVATE ${WARNINGS_CXX_FLAGS})
    target_link_libraries(${TEST_EXE} libpingus)
  endforeach(TEST_SOURCE)

  add_executable(test_pingus
    tests/animation_clock_test.cpp
    tests/animation_set_test.cpp
    tests/camera2d_test.cpp
    tests/community_client_test.cpp
    tests/editor_level_test.cpp
    tests/font_test.cpp
    tests/glm_test.cpp
    tests/gui_focus_test.cpp
    tests/list_scroll_test.cpp
    tests/music_test.cpp
    tests/object_schema_test.cpp
    tests/pinch_test.cpp
    tests/playback_test.cpp
    tests/random_test.cpp
    tests/registry_test.cpp
    tests/savegame_test.cpp
    tests/screen_stack_test.cpp
    tests/snapshot_test.cpp
    tests/system_test.cpp
    tests/translation_test.cpp
    tests/ui_scale_test.cpp
    tests/user_directories_test.cpp
    tests/world_test.cpp
    tests/write_file_test.cpp)
  target_include_directories(test_pingus PUBLIC src/ tests/)
  target_link_libraries(test_pingus libpingus GTest::GTest GTest::Main ${CMAKE_THREAD_LIBS_INIT})
  target_compile_options(test_pingus PRIVATE ${WARNINGS_CXX_FLAGS})

  add_test(NAME test_pingus
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMAND test_pingus)

  add_test(NAME test_pingus_desktop
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMAND desktop-file-validate pingus.desktop)

  find_program(APPSTREAMCLI appstreamcli)
  if(APPSTREAMCLI)
    add_test(NAME test_pingus_metainfo
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
      COMMAND ${APPSTREAMCLI} validate --no-net org.seul.pingus.Pingus.metainfo.xml)
  endif()

  if(BUILD_EXTRA)
    add_test(NAME test_level_resources
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
      COMMAND ${CMAKE_COMMAND}
        -DCHECKER=$<TARGET_FILE:pingus-level-resource-check>
        -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/resource-check
        -DSOUND=${PINGUS_ENABLE_SOUND}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/resource_check.cmake)

    # Smoke test: run the tutorial levels through the simulation without
    # a display, fails if a level does not load or the game crashes.
    file(GLOB PINGUS_HEADLESS_LEVELS ${CMAKE_CURRENT_SOURCE_DIR}/data/levels/tutorial/*.pingus)
    add_test(NAME test_pingus_headless
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
      COMMAND pingus-headless ${PINGUS_HEADLESS_LEVELS})

    file(GLOB WINNING_DEMOS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/demos/wins/*.pingus-demo")
    file(GLOB PERFECT_DEMOS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/demos/perfect/*.pingus-demo")
    add_test(NAME winning_demos
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
      COMMAND pingus-headless --require-win --repeat 2 ${WINNING_DEMOS})
    add_test(NAME perfect_demos
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
      COMMAND pingus-headless --require-all --repeat 2 ${PERFECT_DEMOS})
  endif()
endif(BUILD_TESTS)

# Binary + data under the normal FHS prefix. Datadir is baked into the
# binary as PINGUS_DEFAULT_DATADIR (overridable with --datadir).
install(TARGETS pingus
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(DIRECTORY data/ DESTINATION ${CMAKE_INSTALL_DATADIR}/${PROJECT_NAME}
  PATTERN "*~" EXCLUDE)

if(WITH_COMMUNITY)
  install(FILES
    tools/community/community.py
    tools/community/identity.py
    tools/community/level.py
    tools/community/protocol.py
    tools/community/relay.py
    tools/community/ui.py
    DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/${PROJECT_NAME})
endif()

install(FILES
  ${CMAKE_CURRENT_SOURCE_DIR}/doc/man/pingus.6
  DESTINATION ${CMAKE_INSTALL_MANDIR}/man6)

install(FILES
  pingus.desktop
  DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(FILES org.seul.pingus.Pingus.metainfo.xml
  DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)

install(DIRECTORY data/icons/
  DESTINATION ${CMAKE_INSTALL_DATADIR}/icons)

# EOF #
