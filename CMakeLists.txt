cmake_minimum_required(VERSION 3.16)
project(mumeez_eink LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

# Core hardware-independent library
add_library(eink_core STATIC
    src/gfx/framebuffer.cpp
    src/gfx/font.cpp
    src/gfx/dither.cpp
    src/art/coast.cpp
    src/markdown/document.cpp
    src/markdown/parser.cpp
    src/markdown/renderer.cpp
    src/epub/zip_reader.cpp
    src/epub/epub_reader.cpp
    src/epub/cover_cache.cpp
    src/core/state.cpp
    src/core/os.cpp
    src/apps/reader/reader_app.cpp
    src/apps/writer/writer_app.cpp
    src/apps/notes/notes_app.cpp
    src/apps/desk/desk_app.cpp
    src/apps/stats/stats_app.cpp
    src/apps/launcher/launcher_app.cpp
    src/apps/wifidrop/wifidrop_app.cpp
    src/apps/settings/settings_app.cpp
    src/hal/esp32/crowpanel_protocol.cpp
    src/hal/esp32/ble_hid_keymap.cpp
    src/hal/esp32/manifest_builder.cpp
)
target_include_directories(eink_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
target_link_libraries(eink_core PUBLIC z)
target_compile_options(eink_core PRIVATE -Wall -Wextra -Wpedantic)

# Unit test runner
add_executable(test_eink
    tests/test_main.cpp
    tests/test_framebuffer.cpp
    tests/test_font.cpp
    tests/test_coast.cpp
    tests/test_markdown.cpp
    tests/test_epub_and_covers.cpp
    tests/test_state_and_os.cpp
    tests/test_reader_app.cpp
    tests/test_writer_and_notes.cpp
    tests/test_esp32_driver_logic.cpp
)
target_link_libraries(test_eink PRIVATE eink_core)
add_test(NAME test_eink COMMAND test_eink)

# macOS SDL2 Simulator
find_package(SDL2 CONFIG QUIET)
if(NOT SDL2_FOUND)
    execute_process(
        COMMAND sdl2-config --cflags
        OUTPUT_VARIABLE SDL2_CFLAGS_RAW
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    execute_process(
        COMMAND sdl2-config --libs
        OUTPUT_VARIABLE SDL2_LIBS_RAW
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    string(REPLACE "-lSDL2main" "" SDL2_LIBS_RAW "${SDL2_LIBS_RAW}")
    separate_arguments(SDL2_CFLAGS_LIST UNIX_COMMAND "${SDL2_CFLAGS_RAW}")
    separate_arguments(SDL2_LIBS_LIST UNIX_COMMAND "${SDL2_LIBS_RAW}")
endif()

add_executable(mumeez_sim
    src/hal/sim/sim_hal.cpp
    src/main_sim.cpp
)
target_link_libraries(mumeez_sim PRIVATE eink_core)
if(APPLE)
    target_link_libraries(mumeez_sim PRIVATE "-framework CoreGraphics")
endif()
if(TARGET SDL2::SDL2)
    target_link_libraries(mumeez_sim PRIVATE SDL2::SDL2)
else()
    target_compile_options(mumeez_sim PRIVATE ${SDL2_CFLAGS_LIST})
    target_link_libraries(mumeez_sim PRIVATE ${SDL2_LIBS_LIST})
endif()
