cmake_minimum_required(VERSION 3.15)
project(DiffPlusPlus CXX)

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

# Windows icon + version info. windres cannot cope with spaces in paths (e.g. "D:/Mini diff"),
# so the .rc and .ico are copied into the build folder and windres runs there with relative names.
set(DIFFPP_SOURCES gui.cpp filedialog.cpp diff.hpp)
set(DIFFPP_RES_OBJ "")
# project layout:  <root>/src (this file)   <root>/assets (icon)   <root>/test   <root>/build
get_filename_component(DIFFPP_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/../assets" ABSOLUTE)
if(WIN32)
  find_program(WINDRES_EXE windres)
  if(WINDRES_EXE AND NOT EXISTS "${DIFFPP_ASSETS}/diffpp.ico")
    message(WARNING "Icon not found at ${DIFFPP_ASSETS}/diffpp.ico: building without it")
  elseif(WINDRES_EXE)
    configure_file(app.rc "${CMAKE_CURRENT_BINARY_DIR}/app.rc" COPYONLY)
    configure_file("${DIFFPP_ASSETS}/diffpp.ico" "${CMAKE_CURRENT_BINARY_DIR}/diffpp.ico" COPYONLY)
    set(DIFFPP_RES_OBJ "${CMAKE_CURRENT_BINARY_DIR}/app_res.o")
    add_custom_command(
      OUTPUT "${DIFFPP_RES_OBJ}"
      COMMAND "${WINDRES_EXE}" -O coff app.rc app_res.o
      WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
      DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/app.rc" "${CMAKE_CURRENT_BINARY_DIR}/diffpp.ico"
      COMMENT "Compiling icon and version resources")
    set_source_files_properties("${DIFFPP_RES_OBJ}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    list(APPEND DIFFPP_SOURCES "${DIFFPP_RES_OBJ}")
  else()
    message(STATUS "windres not found: building without the icon resource")
  endif()
endif()

# ---- GUI: raylib from a manual folder (needs src/raylib.h and src/libraylib.a) ----
set(RAYLIB_DIR "C:/raylib/raylib" CACHE PATH "raylib root folder (contains src/)")
unset(RAYLIB_LIB CACHE)   # forget any earlier failed lookup
find_library(RAYLIB_LIB NAMES raylib libraylib PATHS "${RAYLIB_DIR}/src" NO_DEFAULT_PATH)

if(RAYLIB_LIB AND EXISTS "${RAYLIB_DIR}/src/raylib.h")
  message(STATUS "raylib header : ${RAYLIB_DIR}/src/raylib.h")
  message(STATUS "raylib library: ${RAYLIB_LIB}")
  add_executable(diffpp ${DIFFPP_SOURCES})
  target_include_directories(diffpp PRIVATE "${RAYLIB_DIR}/src")
  target_link_libraries(diffpp PRIVATE "${RAYLIB_LIB}")
  if(WIN32)
    target_link_libraries(diffpp PRIVATE opengl32 gdi32 winmm shell32 comdlg32)
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(diffpp PRIVATE -Wall -Wextra)
  endif()
else()
  message(WARNING "diffpp skipped. Looked in: ${RAYLIB_DIR}/src\n"
                  "${RAYLIB_DIR}/src/raylib.h must exist\n"
                  "  libraylib.a found: ${RAYLIB_LIB}\n"
                  "Fix the path with -DRAYLIB_DIR=... (folder that contains src/).")
endif()

enable_testing()
add_test(NAME diff_tests COMMAND tests)