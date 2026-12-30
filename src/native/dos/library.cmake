# The handwritten side of the port in one static library, dune2_port: what
# replaces the assembly of src/dune2, the Borland library, the sound drivers
# and the machine. Every file is named here; tests/native/dos/library_check.py
# compares the list with the tree, the symbols with what is expected and the
# types with src/dune2/include. Not in it: replace/game/math.c, as the
# translated math.c has the same two functions by an adaptation.
#
# The program links dos_host (CMakeLists.txt), which brings the library. The
# translated C and the library call each other: name the objects of the
# program as such, not in a static library of their own.
#
# Do not add src/native/dos to an include path: dos.h would hide <dos.h>.
if(NOT CMAKE_CROSSCOMPILING)
    find_package(OpenAL)
    find_package(Threads)
endif()
get_filename_component(dune2_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
add_library(dune2_port STATIC
    ${CMAKE_CURRENT_LIST_DIR}/engine/files/decode.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/files/dosdrive.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/input/keyboard.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/input/keyxlat.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/input/mousedrv.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/input/mousehid.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/input/mouselim.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/input/mousemov.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/input/mousespr.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/memory/farheap.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/memory/farptr.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/memory/memxfer.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/memory/swap.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/memory/xms.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/text/dosprint.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/text/monotext.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/text/textdraw.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/time/clock.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/time/random.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/time/vretrace.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/video/gfxptrs.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/video/graphics.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/video/pagechg.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/video/palstep.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/video/remap.c
    ${CMAKE_CURRENT_LIST_DIR}/engine/video/sprite.c
    ${CMAKE_CURRENT_LIST_DIR}/game/octant.c
    ${CMAKE_CURRENT_LIST_DIR}/machine/host_clock.c
    ${CMAKE_CURRENT_LIST_DIR}/machine/machine.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/engine/files/utility.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/game/gameinit.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/game/loadgame.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/game/map.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/game/mapview.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/game/savegame.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/game/tile.c
    ${CMAKE_CURRENT_LIST_DIR}/replace/scenes/wsa.c
    ${CMAKE_CURRENT_LIST_DIR}/rtl/rtl_file.c
    ${CMAKE_CURRENT_LIST_DIR}/rtl/rtl_format.c
    ${CMAKE_CURRENT_LIST_DIR}/rtl/rtl_misc.c
    ${CMAKE_CURRENT_LIST_DIR}/rtl/rtl_scan.c
    ${CMAKE_CURRENT_LIST_DIR}/rtl/rtl_string.c
    ${CMAKE_CURRENT_LIST_DIR}/scenes/delta.c
    ${CMAKE_CURRENT_LIST_DIR}/scenes/wsaframe.c
    ${CMAKE_CURRENT_LIST_DIR}/services.c
    ${CMAKE_CURRENT_LIST_DIR}/choices.c
    ${CMAKE_CURRENT_LIST_DIR}/sound/alfxdrv.c
    ${CMAKE_CURRENT_LIST_DIR}/sound/audiodrv.c
    ${CMAKE_CURRENT_LIST_DIR}/sound/drivers.c
    ${CMAKE_CURRENT_LIST_DIR}/sound/output.c
    ${CMAKE_CURRENT_LIST_DIR}/sound/sbdig.c
    ${CMAKE_CURRENT_LIST_DIR}/sound/sounddrv.c
    ${CMAKE_CURRENT_LIST_DIR}/ui/stiprect.c
    # sound/alfx.c runs the FM driver of the game, which the player's SOUND.PAK
    # holds; tests/native/dos/alfx_check.py compares.
    ${CMAKE_CURRENT_LIST_DIR}/../sound/alfx.c
    ${CMAKE_CURRENT_LIST_DIR}/../vendor/nuked-opl3/opl3.c
)
set_target_properties(dune2_port PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_options(dune2_port PRIVATE
    -fsigned-char -fno-strict-aliasing -fwrapv -Wall -Wextra)
# The program of v1.07: DUNE2_TRANSLATED is then the translation of the v1.07
# tree (tests/native/dos/v107_tree.py, with adaptations-v107.json). The
# modules that differ between the versions are built for v1.07.
option(DUNE2_V107 "Build the library for the program of v1.07" OFF)
if(DUNE2_V107)
    target_compile_definitions(dune2_port PRIVATE DUNE2_V107)
endif()
# xms.c then holds the pool of engine/memory/xmspool.c too; the translated
# xmspool.c and ovrint.c are left out of the program.
target_compile_definitions(dune2_port PUBLIC DOS_HOST_POOL)
target_include_directories(dune2_port
    PUBLIC "${CMAKE_CURRENT_LIST_DIR}/rtl"
    PRIVATE "${CMAKE_CURRENT_LIST_DIR}/.." "${CMAKE_CURRENT_LIST_DIR}/../vendor/nuked-opl3"
            "${CMAKE_CURRENT_BINARY_DIR}/dune2_port")

# The sound device. Without OpenAL the program runs without sound.
if(TARGET OpenAL::OpenAL AND TARGET Threads::Threads)
    set(DUNE2_SOUND_DEVICE ON)
    target_sources(dune2_port PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/sound/device.c
        ${CMAKE_CURRENT_LIST_DIR}/../platform/fm_queue.c)
    target_link_libraries(dune2_port PUBLIC OpenAL::OpenAL Threads::Threads)
else()
    set(DUNE2_SOUND_DEVICE OFF)
    message(STATUS "OpenAL not found: no sound device")
endif()
