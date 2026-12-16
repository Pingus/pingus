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

file(GLOB PINGUS_SOURCES_CXX RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
  src/editor/*.cpp
  src/engine/display/*.cpp
  src/engine/display/delta/*.cpp
  src/engine/display/opengl/*.cpp
  src/engine/gui/*.cpp
  src/engine/input/*.cpp
  src/engine/resource/*.cpp
  src/engine/screen/*.cpp
  src/engine/sound/*.cpp
  src/engine/system/*.cpp
  src/math/*.cpp
  src/pingus/*.cpp
  src/pingus/actions/*.cpp
  src/pingus/colliders/*.cpp
  src/pingus/components/*.cpp
  src/pingus/ecs/*.cpp
  src/pingus/movers/*.cpp
  src/pingus/particles/*.cpp
  src/pingus/screens/*.cpp
  src/pingus/worldmap/*.cpp
  src/util/*.cpp
  )

if(NOT PINGUS_ENABLE_SOUND)
  list(FILTER PINGUS_SOURCES_CXX EXCLUDE REGEX ".*/sound_real\.cpp$")
endif()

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
add_library(libpingus STATIC ${PINGUS_SOURCES_CXX})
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
  file(GLOB PINGUS_EXTRA_SOURCES_CXX RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    extra/*.cpp)
  foreach(EXTRA_SOURCE ${PINGUS_EXTRA_SOURCES_CXX})
    string(REGEX REPLACE ".*/\([^/]*\).cpp" "\\1" EXTRA_EXE ${EXTRA_SOURCE})
    add_executable(${EXTRA_EXE} ${EXTRA_SOURCE})
    set_target_properties(${EXTRA_EXE} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "extra/")
    target_compile_options(${EXTRA_EXE} PRIVATE ${WARNINGS_CXX_FLAGS})
    target_link_libraries(${EXTRA_EXE} libpingus)
  endforeach(EXTRA_SOURCE)
endif()

if(BUILD_TESTS)
  find_package(GTest REQUIRED)

  # build interactive tests
  file(GLOB UITEST_PINGUS_SOURCES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} uitest/*_test.cpp)
  add_executable(uitest_pingus ${UITEST_PINGUS_SOURCES})
  target_link_libraries(uitest_pingus libpingus uitest uitest_main)

  file(GLOB PINGUS_TEST_SOURCES_CXX RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    test/*_test.cpp)
  foreach(TEST_SOURCE ${PINGUS_TEST_SOURCES_CXX})
    string(REGEX REPLACE ".*/\([^/]*\).cpp" "\\1" TEST_EXE ${TEST_SOURCE})
    add_executable(${TEST_EXE} ${TEST_SOURCE})
    set_target_properties(${TEST_EXE} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "test/")
    target_compile_options(${TEST_EXE} PRIVATE ${WARNINGS_CXX_FLAGS})
    target_link_libraries(${TEST_EXE} libpingus)
  endforeach(TEST_SOURCE)

  file(GLOB PINGUS_UTIL_SOURCES_CXX RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    test/*_util.cpp)
  foreach(UTIL_SOURCE ${PINGUS_UTIL_SOURCES_CXX})
    string(REGEX REPLACE ".*/\([^/]*\).cpp" "\\1" UTIL_EXE ${UTIL_SOURCE})
    add_executable(${UTIL_EXE} ${UTIL_SOURCE})
    set_target_properties(${UTIL_EXE} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "test/")
    target_compile_options(${UTIL_EXE} PRIVATE ${WARNINGS_CXX_FLAGS})
    target_link_libraries(${UTIL_EXE} libpingus)
  endforeach(UTIL_SOURCE)

  file(GLOB TEST_PINGUS_SOURCES_CXX RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    tests/*_test.cpp)
  add_executable(test_pingus ${TEST_PINGUS_SOURCES_CXX})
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
