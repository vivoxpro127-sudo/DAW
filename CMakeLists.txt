cmake_minimum_required(VERSION 3.24)
project(SongWorkbench VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(WORKBENCH_APP "Build the program itself, not only the engine and its tests" ON)

# Every sum must come out the same on every computer: no reordering, no merging of steps.
add_library(engine_options INTERFACE)
if(MSVC)
  target_compile_options(engine_options INTERFACE /fp:precise /utf-8 /permissive- /W4 /wd4244 /wd4267 /wd4305)
else()
  target_compile_options(engine_options INTERFACE -ffp-contract=off -fno-fast-math -Wall -Wextra)
endif()

file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS engine/src/*.cpp engine/src/*.h)
add_library(engine STATIC ${ENGINE_SOURCES} engine/thirdparty/fdlibm/fdlibm.cpp engine/thirdparty/fdlibm/fdlibm.h)
target_include_directories(engine PUBLIC engine/src engine/thirdparty/fdlibm)
target_link_libraries(engine PUBLIC engine_options)

# Songs, their files and folders, undo and saving. Like the engine, it knows nothing about screens or sound cards.
file(GLOB PROJECT_SOURCES CONFIGURE_DEPENDS project/src/*.cpp project/src/*.h)
add_library(songs STATIC ${PROJECT_SOURCES})
target_include_directories(songs PUBLIC project/src)
target_link_libraries(songs PUBLIC engine)

enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp tests/*.h)
add_executable(engine_tests ${TEST_SOURCES})
target_link_libraries(engine_tests PRIVATE songs)
target_compile_definitions(engine_tests PRIVATE TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data" SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME engine_tests COMMAND engine_tests)
