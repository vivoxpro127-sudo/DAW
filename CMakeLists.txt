cmake_minimum_required(VERSION 3.24)
project(SongWorkbench VERSION 0.5.0 LANGUAGES C CXX)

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
  target_compile_options(engine_options INTERFACE -ffp-contract=off -fno-fast-math -Wall -Wextra -Wno-misleading-indentation -Wno-missing-field-initializers)
endif()

file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS engine/src/*.cpp engine/src/*.h)
add_library(engine STATIC ${ENGINE_SOURCES} engine/thirdparty/fdlibm/fdlibm.cpp engine/thirdparty/fdlibm/fdlibm.h)
target_include_directories(engine PUBLIC engine/src engine/thirdparty/fdlibm)
target_link_libraries(engine PUBLIC engine_options)

# Songs, their files and folders, undo and saving. Like the engine, it knows nothing about screens or sound cards.
file(GLOB PROJECT_SOURCES CONFIGURE_DEPENDS project/src/*.cpp project/src/*.h)
add_library(songs STATIC ${PROJECT_SOURCES} project/thirdparty/basic-pitch/Numbers.cpp project/thirdparty/basic-pitch/Numbers.h)
target_include_directories(songs PUBLIC project/src)
target_link_libraries(songs PUBLIC engine)

enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp tests/*.h)
add_executable(engine_tests ${TEST_SOURCES})
target_link_libraries(engine_tests PRIVATE songs)
target_compile_definitions(engine_tests PRIVATE TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data" SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME engine_tests COMMAND engine_tests)

if(WORKBENCH_APP)
  # JUCE draws the window and talks to the sound card. Nothing in the engine or the song files depends on it.
  # JUCE_FOLDER: a copy of JUCE 9.0.7 on this computer. Left empty, it is fetched from its makers' page.
  set(JUCE_FOLDER "" CACHE PATH "Folder holding JUCE 9.0.7; empty to fetch it")
  if(JUCE_FOLDER)
    add_subdirectory("${JUCE_FOLDER}" juce EXCLUDE_FROM_ALL)
  else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
  endif()

  # Pieces of JUCE that change sample rates may never be used here. The build stops if one appears.
  file(GLOB APP_SOURCES CONFIGURE_DEPENDS app/src/*.cpp app/src/*.h)
  add_custom_target(rate_rule ALL COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/tools/rate-rule.cmake COMMENT "Checking that nothing can change a sample rate")

  # Everything but the few lines that start the program, so that the tests of the screen use the very same pieces.
  file(GLOB APP_FONTS CONFIGURE_DEPENDS app/assets/fonts/*.ttf)
  file(GLOB APP_ASSETS CONFIGURE_DEPENDS app/assets/*.txt app/assets/fonts/*.ttf)
  juce_add_binary_data(app_assets SOURCES ${APP_ASSETS})
  list(FILTER APP_SOURCES EXCLUDE REGEX "/Main\\.cpp$")
  add_library(screen STATIC ${APP_SOURCES})
  add_dependencies(screen rate_rule)
  target_include_directories(screen PUBLIC app/src INTERFACE $<TARGET_PROPERTY:screen,INCLUDE_DIRECTORIES>)
  target_compile_definitions(screen PRIVATE $<$<BOOL:${APP_FONTS}>:WORKBENCH_FONTS=1>
    PUBLIC WORKBENCH_VERSION="${PROJECT_VERSION}" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_WASAPI=1 JUCE_ASIO=1 JUCE_DIRECTSOUND=0 JUCE_USE_MP3AUDIOFORMAT=0 JUCE_USE_FLAC=0 JUCE_USE_OGGVORBIS=0 JUCE_REPORT_APP_USAGE=0
    INTERFACE $<TARGET_PROPERTY:screen,COMPILE_DEFINITIONS>)
  target_link_libraries(screen PRIVATE app_assets juce::juce_gui_basics juce::juce_audio_devices PUBLIC songs juce::juce_recommended_config_flags)
  if(NOT MSVC)
    target_compile_options(screen PRIVATE -Wno-misleading-indentation -Wno-missing-field-initializers)
  endif()

  juce_add_gui_app(SongWorkbench PRODUCT_NAME "Song Workbench" COMPANY_NAME "Song Workbench" VERSION ${PROJECT_VERSION} ICON_BIG "${CMAKE_SOURCE_DIR}/app/assets/icon.png")
  target_sources(SongWorkbench PRIVATE app/src/Main.cpp)
  if(NOT MSVC)
    target_compile_options(SongWorkbench PRIVATE -Wno-misleading-indentation -Wno-missing-field-initializers)
  endif()
  if(WIN32 AND NOT MSVC)        # Microsoft's linker does this by itself; without it Windows refuses to start the program
    target_sources(SongWorkbench PRIVATE tools/windows-from-linux/needs.rc)
    set_source_files_properties(tools/windows-from-linux/needs.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/tools/windows-from-linux/needs.manifest")
    # Wine starts a program even if Windows lacks a function it asks for. Windows does not, so the build stops if one is missing.
    if(EXISTS "$ENV{WINDOWS_KIT}/lists")
      add_custom_command(TARGET SongWorkbench POST_BUILD COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/windows-from-linux/check-functions.py "$<TARGET_FILE:SongWorkbench>" "$ENV{WINDOWS_KIT}/lists" VERBATIM)
    else()
      message(WARNING "Without Microsoft's lists of functions, nothing checks that this program can start on real Windows. See prepare.sh.")
    endif()
  endif()
  target_link_libraries(SongWorkbench PRIVATE screen)

  # Presses the real buttons of the real screen by their names, and looks at what became of the song.
  juce_add_gui_app(screen_tests PRODUCT_NAME "screen_tests")
  target_sources(screen_tests PRIVATE tests/screen/ScreenTests.cpp)
  target_link_libraries(screen_tests PRIVATE screen)
endif()
