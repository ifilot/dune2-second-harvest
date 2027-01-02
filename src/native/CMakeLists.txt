cmake_minimum_required(VERSION 3.21)
project(dune2_native VERSION 0.4.0 LANGUAGES C)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
find_package(OpenGL REQUIRED)
find_package(glfw3 3.3 REQUIRED)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # WSL may expose a Windows GLEWConfig via PATH. Use native pkg-config.
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GLEW REQUIRED IMPORTED_TARGET glew)
    add_library(GLEW::GLEW ALIAS PkgConfig::GLEW)
else()
    find_package(GLEW REQUIRED)
endif()
find_package(OpenAL REQUIRED)
find_package(Threads REQUIRED)
include(CTest)

set(root "${CMAKE_CURRENT_SOURCE_DIR}/../..")
# What makes the files of one version from those of the other (app/patches.c),
# so that a folder of either gives both. Each patch has 13 to 16 KB of the game
# in it; without one, that version needs a folder of its own.
option(DUNE2_V107_PATCH "Build the patch from v1.0 to v1.07 in" ON)
option(DUNE2_V100_PATCH "Build the patch from v1.07 to v1.0 in" ON)
foreach(patch v100-v107 v107-v100)
    add_custom_command(OUTPUT ${patch}.inc
        COMMAND Python3::Interpreter "${root}/tools/dune2_store_patch.py" c
                "${CMAKE_CURRENT_SOURCE_DIR}/patches/${patch}.bin" ${patch}.inc
        DEPENDS "${root}/tools/dune2_store_patch.py" patches/${patch}.bin
        VERBATIM)
endforeach()

# The corrections of the files of v1.07 that 1.0.7+ has (app/rules.c).
add_custom_command(OUTPUT classic107plus.inc
    COMMAND Python3::Interpreter "${root}/tools/dune2_classic107plus.py" c classic107plus.inc
    DEPENDS "${root}/tools/dune2_classic107plus.py" patches/classic107plus.json
    VERBATIM)

# The maps of Enhanced (app/maps.c), in the order of the menu.
set(maps "")
foreach(map four-corners canyons basin divide crossroads islands spiral desert)
    list(APPEND maps "${CMAKE_CURRENT_SOURCE_DIR}/maps/${map}.map")
endforeach()
add_custom_command(OUTPUT maps.inc
    COMMAND Python3::Interpreter "${root}/tools/dune2_second_maps.py" maps.inc ${maps}
    DEPENDS "${root}/tools/dune2_second_maps.py" ${maps}
    VERBATIM)

# Nuked OPL3 is in the sound library of the engines.
install(FILES vendor/nuked-opl3/LICENSE DESTINATION . RENAME LICENSE-Nuked-OPL3.txt)
# The player's files and settings, for any program. No file of the game takes
# part in the build: they are read when the program runs.
add_library(dune_files STATIC ui/surface.c app/pieces.c app/title.c app/settings.c app/maps.c app/saved.c app/store.c app/patches.c app/rules.c
    v100-v107.inc v107-v100.inc classic107plus.inc maps.inc)
target_include_directories(dune_files PUBLIC . PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
# The launcher without its window.
add_library(dune_core STATIC app/menu.c app/look.c app/blur.c app/engines.c)
target_link_libraries(dune_core PUBLIC dune_files)
if(UNIX)
    target_link_libraries(dune_core PUBLIC m)
endif()
set(window_files platform/display.c platform/events.c platform/pacing.c)
add_executable(dune2 app/main.c app/rehearse.c app/screen.c app/backdrop.c ${window_files})
if(WIN32)
    enable_language(RC)
    target_sources(dune2 PRIVATE app/icon.rc)
    set_source_files_properties(app/icon.rc PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/app"
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/app/second-harvest.ico;${CMAKE_CURRENT_SOURCE_DIR}/app/dune2.manifest")
endif()
foreach(option DUNE2_V107_PATCH DUNE2_V100_PATCH)
    if(${option})
        target_compile_definitions(dune_files PRIVATE ${option})
    endif()
endforeach()
target_compile_definitions(dune_files PUBLIC DUNE_VERSION="${PROJECT_VERSION}")
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(dune_files PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(dune_core PRIVATE -Wall -Wextra -Wpedantic)
    # Some 25 MB of SHA-256 at every start.
    set_source_files_properties(app/store.c PROPERTIES COMPILE_OPTIONS -O2)
    # Some 30 pictures a second.
    set_source_files_properties(app/blur.c PROPERTIES COMPILE_OPTIONS -O3)
endif()
target_link_libraries(dune2 PRIVATE dune_core enhanced_play glfw GLEW::GLEW OpenGL::GL OpenAL::OpenAL Threads::Threads)
# The map shows that the data of an engine lies in one piece (dos/engines.cmake).
target_link_options(dune2 PRIVATE "LINKER:-Map=dune2.map")

# The translated program, twice: the engines classic100 and classic107.
include(dos/engines.cmake)
add_translated_engine(TARGET dune2 ID classic100 VERSION v100)
add_translated_engine(TARGET dune2 ID classic107 VERSION v107)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(dune2 PRIVATE "$<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Wpedantic>")
endif()

# The battle behind the menu without a window (tests/native/dos/backdrop_check.py),
# and the same program with one fault, for the rejection cases of that check:
# the engine is not set back, the pictures come too slowly, a variable of two
# threads is read without the lock.
# dune2_whole is the launcher with a camera that moves by whole pixels, for
# camera_check.py.
option(BACKDROP_CHECKS "Have the targets backdrop_checks, backdrop_checks_FAULT and dune2_whole" OFF)
if(BACKDROP_CHECKS)
    function(add_backdrop_checks target)
        add_executable(${target} EXCLUDE_FROM_ALL "${root}/tests/native/dos/backdrop_test.c"
            app/backdrop.c ${window_files})
        # It sums every picture: slower than the battle without this.
        target_compile_options(${target} PRIVATE -O2 -Wall -Wextra)
        target_link_libraries(${target} PRIVATE dune_core enhanced_play glfw GLEW::GLEW OpenGL::GL OpenAL::OpenAL Threads::Threads)
        link_engine(${target} classic100 ${ARGN})
        link_engine(${target} classic107)
    endfunction()
    add_backdrop_checks(backdrop_checks)
    add_backdrop_checks(backdrop_checks_no_reset no_reset embed EMBED_NO_RESET)
    add_backdrop_checks(backdrop_checks_slow slow backdrop PICTURES=8)
    add_backdrop_checks(backdrop_checks_race race backdrop BACKDROP_RACE)
    add_executable(dune2_whole EXCLUDE_FROM_ALL app/main.c app/rehearse.c app/screen.c app/backdrop.c ${window_files})
    target_compile_definitions(dune2_whole PRIVATE CAMERA_WHOLE)
    target_link_libraries(dune2_whole PRIVATE dune_core enhanced_play glfw GLEW::GLEW OpenGL::GL OpenAL::OpenAL Threads::Threads)
    link_engine(dune2_whole classic100)
    link_engine(dune2_whole classic107)
endif()

install(TARGETS dune2 RUNTIME DESTINATION .)
if(MINGW)
    # Allow launching the local UCRT64 build from Explorer.
    get_filename_component(bin "${CMAKE_C_COMPILER}" DIRECTORY)
    foreach(dll glfw3 glew32 libopenal-1 libgcc_s_seh-1 libstdc++-6 libwinpthread-1)
        install(FILES "${bin}/${dll}.dll" DESTINATION .)
        add_custom_command(TARGET dune2 POST_BUILD COMMAND ${CMAKE_COMMAND} -E
            copy_if_different "${bin}/${dll}.dll" "$<TARGET_FILE_DIR:dune2>" VERBATIM)
    endforeach()
endif()

# The letter pairs of the packed texts. The rest comes from the player's files
# when the program runs.
add_custom_command(OUTPUT text_tables.inc
    COMMAND Python3::Interpreter "${root}/tools/dune2_native_tables.py" "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS "${root}/tools/dune2_native_tables.py" "${root}/tools/dune2_text_table.py"
    VERBATIM)

# Enhanced, the engine of Second Harvest itself (ENHANCED.md): the rules without
# a screen, what the player sees of them, the match in a window, which the
# launcher starts too, and a program of its own to work on it.
add_library(enhanced_rules STATIC enhanced/build.c enhanced/fight.c enhanced/harvest.c enhanced/match.c enhanced/move.c
    enhanced/air.c enhanced/worm.c enhanced/path.c enhanced/rules.c enhanced/terrain.c enhanced/computer.c enhanced/skirmish.c enhanced/record.c)
target_include_directories(enhanced_rules PUBLIC enhanced)
add_library(enhanced_view STATIC enhanced/view.c enhanced/cursors.c enhanced/paint.c enhanced/blasts.c enhanced/panel.c enhanced/art.c enhanced/sounds.c enhanced/pause.c enhanced/music.c enhanced/demo.c
    sound/alfx.c vendor/nuked-opl3/opl3.c
    assets/decode.c text_tables.inc)
target_include_directories(enhanced_view PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(enhanced_view PUBLIC enhanced_rules dune_files)
if(UNIX)
    target_link_libraries(enhanced_view PUBLIC m)
endif()
# The program has the window_files.
add_library(enhanced_play STATIC enhanced/play.c enhanced/layers.c enhanced/speaker.c)
target_link_libraries(enhanced_play PUBLIC enhanced_view glfw GLEW::GLEW OpenGL::GL OpenAL::OpenAL)
add_executable(enhanced enhanced/main.c ${window_files})
target_link_libraries(enhanced PRIVATE enhanced_play)
if(WIN32)
    target_sources(enhanced PRIVATE app/icon.rc)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    foreach(target enhanced_rules enhanced_view enhanced_play enhanced)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Wpedantic>")
    endforeach()
endif()

option(TEST_DISPLAY "Exercise a hidden GLFW context and OpenAL Soft" OFF)
if(BUILD_TESTING)
    # A test that reads the game: from the folder DUNE2_GAME, or
    # binaries/game-v1.0. Without one it is not run.
    function(add_game_test name)
        list(POP_FRONT ARGN program)
        if(TARGET ${program})
            set(program "$<TARGET_FILE:${program}>")
        endif()
        add_test(NAME ${name} COMMAND Python3::Interpreter "${root}/tests/native/with_game.py" "${program}" ${ARGN})
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
    endfunction()
    # The files of the game in memory. Without the game: not run.
    add_executable(store_checks "${root}/tests/native/store.c")
    target_link_libraries(store_checks PRIVATE dune_files)
    add_test(NAME asset_store COMMAND Python3::Interpreter
        "${root}/tests/native/store_check.py" "$<TARGET_FILE:store_checks>")
    set_tests_properties(asset_store PROPERTIES SKIP_RETURN_CODE 77)
    add_executable(menu_checks "${root}/tests/native/menu.c")
    target_link_libraries(menu_checks PRIVATE dune_core)
    add_game_test(menu menu_checks)
    add_test(NAME reject_engine COMMAND dune2 --engine missing)
    set_tests_properties(reject_engine PROPERTIES WILL_FAIL TRUE)
    foreach(name rules view travel economy combat special air fog capture worm team maps computer sounds saving pause music)
        add_executable(enhanced_${name}_checks "${root}/tests/native/enhanced/${name}.c")
        target_link_libraries(enhanced_${name}_checks PRIVATE enhanced_view)
    endforeach()
    add_test(NAME enhanced_rules COMMAND enhanced_rules_checks)
    add_test(NAME enhanced_travel COMMAND enhanced_travel_checks)
    add_test(NAME enhanced_economy COMMAND enhanced_economy_checks)
    add_test(NAME enhanced_combat COMMAND enhanced_combat_checks)
    add_test(NAME enhanced_special COMMAND enhanced_special_checks)
    add_test(NAME enhanced_air COMMAND enhanced_air_checks)
    add_test(NAME enhanced_fog COMMAND enhanced_fog_checks)
    add_test(NAME enhanced_capture COMMAND enhanced_capture_checks)
    add_test(NAME enhanced_worm COMMAND enhanced_worm_checks)
    add_test(NAME enhanced_team COMMAND enhanced_team_checks)
    add_test(NAME enhanced_maps COMMAND enhanced_maps_checks)
    add_test(NAME enhanced_computer COMMAND enhanced_computer_checks)
    add_test(NAME enhanced_saving COMMAND enhanced_saving_checks)
    add_test(NAME enhanced_pause COMMAND enhanced_pause_checks)
    add_test(NAME enhanced_values COMMAND Python3::Interpreter
        "${root}/tests/native/enhanced/values_check.py" $<TARGET_FILE:enhanced_economy_checks>)
    foreach(map 1 7 1234 31337)
        add_test(NAME enhanced_crossing_${map} COMMAND enhanced_rules_checks ${map})
    endforeach()
    add_game_test(enhanced_view enhanced_view_checks "{game}")
    add_game_test(enhanced_sounds enhanced_sounds_checks "{game}")
    add_game_test(enhanced_music enhanced_music_checks "{game}")
    if(TEST_DISPLAY)
        if(WIN32)
            add_executable(event_checks "${root}/tests/native/events.c" platform/events.c)
            target_include_directories(event_checks PRIVATE .)
            target_link_libraries(event_checks PRIVATE glfw)
            add_test(NAME message_burst COMMAND event_checks)
            set_tests_properties(message_burst PROPERTIES TIMEOUT 20)
        endif()
        add_game_test(enhanced_window enhanced --game "{game}" --map 1234 --try)
        set_tests_properties(enhanced_window PROPERTIES ENVIRONMENT "ALSOFT_DRIVERS=null")
        add_test(NAME menu_display COMMAND Python3::Interpreter
            "${root}/tests/native/menu_display.py" $<TARGET_FILE:dune2>)
        set_tests_properties(menu_display PROPERTIES ENVIRONMENT "ALSOFT_DRIVERS=null" TIMEOUT 60)
    endif()
endif()
