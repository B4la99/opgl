cmake_minimum_required(VERSION 3.20)
project(mein_spiel LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Pfad zur Engine (Ordner mit der CMakeLists.txt der Engine). Anpassen oder beim Configure setzen:
#   cmake -S . -B build -DENGINE_DIR=C:/Users/bela/projekte/opgl
set(ENGINE_DIR "C:/Users/bela/projekte/opgl" CACHE PATH "Ordner der Engine")
add_subdirectory(${ENGINE_DIR} engine)

add_executable(mein_spiel main.cpp)
target_link_libraries(mein_spiel PRIVATE engine)
if(MSVC)
  target_compile_options(mein_spiel PRIVATE /utf-8)
  set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT mein_spiel)
endif()
