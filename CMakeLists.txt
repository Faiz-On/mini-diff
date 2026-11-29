cmake_minimum_required(VERSION 3.15)
project(DiffViz CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Command-line diff tool and the test/benchmark program (no raylib needed)
add_executable(mydiff main.cpp diff.hpp)
add_executable(tests  tests.cpp diff.hpp)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mydiff PRIVATE -Wall -Wextra)
  target_compile_options(tests  PRIVATE -Wall -Wextra)
endif()

# GUI: needs raylib. Point RAYLIB_DIR at the folder that contains src/raylib.h
set(RAYLIB_DIR "C:/raylib/raylib" CACHE PATH "raylib root folder (contains src/)")
find_library(RAYLIB_LIB raylib PATHS "${RAYLIB_DIR}/src" NO_DEFAULT_PATH)

if(RAYLIB_LIB AND EXISTS "${RAYLIB_DIR}/src/raylib.h")
  add_executable(diffviz gui.cpp diff.hpp)
  target_include_directories(diffviz PRIVATE "${RAYLIB_DIR}/src")
  target_link_libraries(diffviz PRIVATE "${RAYLIB_LIB}")
  if(WIN32)
    target_link_libraries(diffviz PRIVATE opengl32 gdi32 winmm)
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(diffviz PRIVATE -Wall -Wextra)
  endif()
else()
  message(WARNING "raylib not found in ${RAYLIB_DIR}/src (need raylib.h and libraylib.a). "
                  "Skipping the diffviz target; mydiff and tests still build.")
endif()

enable_testing()
add_test(NAME diff_tests COMMAND tests)
