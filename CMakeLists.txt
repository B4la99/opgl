cmake_minimum_required(VERSION 3.20)
project(game LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WARN_DEPRECATED OFF)

# Als eigenes Projekt oder per add_subdirectory(<pfad>/opgl engine) aus einem Spiel-Projekt benutzbar (siehe templates/mein_spiel)
set(ENGINE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(ENGINE_IS_TOP ON)
else()
  set(ENGINE_IS_TOP OFF)
endif()
option(ENGINE_BUILD_EXAMPLES "Beispiele, Arena und Tests mitbauen" ${ENGINE_IS_TOP})

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)  # Download-Fortschritt anzeigen

# ---- Abhaengigkeiten ---------------------------------------------------------------------------
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)

FetchContent_Declare(SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.2.30
  GIT_SHALLOW TRUE)
FetchContent_Declare(glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG 1.0.1
  GIT_SHALLOW TRUE)
FetchContent_Declare(enet
  GIT_REPOSITORY https://github.com/lsalzman/enet.git
  GIT_TAG v1.3.18
  GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(SDL3 glm enet)

# ---- Jolt (3D-Physik), optional ---------------------------------------------------------------------
option(ENGINE_PHYSICS3D "Jolt-Physik einbauen (wird per Git geladen, erster Configure/Build dauert ein paar Minuten)" OFF)
if(ENGINE_PHYSICS3D)
  set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)   # passt zu SDL/glm (/MD)
  set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
  set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
  set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
  set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
  set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
  set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
  set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
  set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
  set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
  set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
  set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(JoltPhysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.5.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR Build)
  FetchContent_MakeAvailable(JoltPhysics)
endif()

# ---- Engine-Module (jedes ein eigenes Target; "engine" zieht alle zusammen) ---------------------------
function(engine_module name)
  file(GLOB SRC CONFIGURE_DEPENDS engine/${name}/*.cpp)
  add_library(engine_${name} STATIC ${SRC} ${ARGN})
  target_include_directories(engine_${name} PUBLIC engine)
endfunction()

engine_module(core)
target_link_libraries(engine_core PUBLIC glm::glm)

engine_module(resources third_party/cgltf_impl.cpp)
target_include_directories(engine_resources PUBLIC third_party)
target_link_libraries(engine_resources PUBLIC engine_core)

engine_module(physics)
target_link_libraries(engine_physics PUBLIC engine_core)

if(ENGINE_PHYSICS3D)
  engine_module(physics3d)
  target_link_libraries(engine_physics3d PUBLIC engine_core PRIVATE Jolt)
  list(APPEND OPTIONAL_MODULES engine_physics3d)
endif()

engine_module(net)
target_include_directories(engine_net PRIVATE ${enet_SOURCE_DIR}/include)
target_link_libraries(engine_net PUBLIC engine_core PRIVATE enet)
if(WIN32)
  target_link_libraries(engine_net PRIVATE ws2_32 winmm)
endif()

# OpenGL-Funktionslader (glad2); muss unter glad/ liegen
add_library(glad STATIC glad/src/gl.c)
target_include_directories(glad PUBLIC glad/include)

engine_module(window)
target_link_libraries(engine_window PUBLIC engine_core glad SDL3::SDL3)

engine_module(renderer third_party/stb_impl.cpp)
target_link_libraries(engine_renderer PUBLIC engine_resources glad)

engine_module(audio third_party/stb_vorbis.c)
set_source_files_properties(third_party/stb_vorbis.c PROPERTIES COMPILE_DEFINITIONS STB_VORBIS_NO_STDIO)
target_link_libraries(engine_audio PUBLIC engine_resources SDL3::SDL3)

engine_module(ui)
target_link_libraries(engine_ui PUBLIC engine_window engine_renderer)

# app: bequeme Huelle (App-Klasse) ueber window + renderer
engine_module(app)
# Die Engine-Assets (Shader, Standard-Materialien) liegen immer im Engine-Ordner; ein Spiel legt eigene unter <spiel>/assets/base darueber
target_compile_definitions(engine_app PRIVATE ENGINE_ASSETS_DIR="${ENGINE_DIR}/assets/base")
target_link_libraries(engine_app PUBLIC engine_window engine_renderer engine_ui engine_audio)

add_library(engine INTERFACE)
target_compile_features(engine INTERFACE cxx_std_20)  # gilt auch fuer Spiele, die `engine` linken (sonst nur Standard des Spiel-Projekts)
target_link_libraries(engine INTERFACE engine_core engine_resources engine_physics ${OPTIONAL_MODULES} engine_net engine_window engine_renderer engine_ui engine_audio engine_app)

set(ENGINE_MODULES engine_core engine_resources engine_physics ${OPTIONAL_MODULES} engine_net engine_window engine_renderer engine_ui engine_audio engine_app)

if(ENGINE_BUILD_EXAMPLES)
# ---- Beispiele -----------------------------------------------------------------------------------
add_executable(hello examples/hello/main.cpp)
target_link_libraries(hello PRIVATE engine)

add_executable(scene examples/scene/main.cpp)
target_link_libraries(scene PRIVATE engine)

add_executable(dome examples/dome/main.cpp)
target_link_libraries(dome PRIVATE engine)
target_include_directories(dome PRIVATE examples/dome)

add_executable(editor examples/editor/main.cpp)
target_link_libraries(editor PRIVATE engine)

add_executable(shapes examples/shapes/main.cpp)
target_link_libraries(shapes PRIVATE engine)

add_executable(showcase examples/showcase/main.cpp)
target_link_libraries(showcase PRIVATE engine)

add_executable(engine_tests tests/engine_tests.cpp)
target_link_libraries(engine_tests PRIVATE engine_audio engine_resources engine_physics engine_window)
if(ENGINE_PHYSICS3D)
  target_link_libraries(engine_tests PRIVATE engine_physics3d)
  target_compile_definitions(engine_tests PRIVATE ENGINE_HAS_PHYSICS3D)
endif()
target_include_directories(engine_tests PRIVATE tests examples/dome)
enable_testing()
add_test(NAME engine COMMAND engine_tests ${ENGINE_DIR})

option(BUILD_ARENA "Arena-Beispielspiel (Host/Client/Server) mitbauen" ON)
if(BUILD_ARENA)
  file(GLOB ARENA_SIM_SOURCES CONFIGURE_DEPENDS examples/arena/sim/*.cpp)
  add_library(arena_sim STATIC ${ARENA_SIM_SOURCES})
  target_include_directories(arena_sim PUBLIC examples)
  target_link_libraries(arena_sim PUBLIC engine_core engine_resources engine_physics engine_net)

  add_executable(game examples/arena/client/main.cpp examples/arena/client/ArenaApp.cpp)
  target_link_libraries(game PRIVATE arena_sim engine)

  add_executable(arena_server examples/arena/server/main.cpp)
  target_link_libraries(arena_server PRIVATE arena_sim)

  add_executable(tests examples/arena/tests/tests.cpp)
  target_link_libraries(tests PRIVATE arena_sim)

  enable_testing()
  add_test(NAME all COMMAND tests ${ENGINE_DIR})
  set(EXTRA_TARGETS arena_sim game arena_server tests)
endif()

endif()  # ENGINE_BUILD_EXAMPLES

set(ALL_TARGETS ${ENGINE_MODULES})
if(ENGINE_BUILD_EXAMPLES)
  list(APPEND ALL_TARGETS hello scene editor shapes dome showcase engine_tests ${EXTRA_TARGETS})
endif()
if(MSVC)
  foreach(t ${ALL_TARGETS})
    target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W3 /utf-8>)
  endforeach()
  if(ENGINE_BUILD_EXAMPLES AND ENGINE_IS_TOP)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT hello)
  endif()
else()
  foreach(t ${ALL_TARGETS})
    target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
  endforeach()
endif()
