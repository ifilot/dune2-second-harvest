# The port of the whole recovered program: the library of its handwritten
# side (library.cmake), the host around it, and a stand-in for the program to
# try the host with.
#
#   cmake -S src/native/dos -B build/dos -G Ninja && cmake --build build/dos
#
# The same command builds for Windows in the UCRT64 shell of MSYS2. With the
# cross compiler of Linux add
#   -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc
# The window needs GLFW 3.3, GLEW and OpenGL; without them, or with
# -DWINDOW=OFF, only --headless is there. A cross build has no window unless
# asked for: WSL offers it the libraries of MSYS2, which are for another C
# runtime.
cmake_minimum_required(VERSION 3.21)
project(dune2_dos LANGUAGES C)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON) # getcwd, mkdir and the like
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()
if(CMAKE_CROSSCOMPILING)
    set(window OFF)
else()
    set(window ON)
endif()
option(WINDOW "Build the window (GLFW, GLEW, OpenGL)" ${window})
set(SANITIZE OFF CACHE STRING "AddressSanitizer and UBSan: OFF, ON, REPORT")

get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

add_library(options INTERFACE)
# Borland's char is signed, and its arithmetic wraps.
target_compile_options(options INTERFACE -Wall -Wextra -fsigned-char -fwrapv -fno-strict-aliasing)
if(SANITIZE STREQUAL "REPORT") # say it and go on; ASAN_OPTIONS=halt_on_error=0
    target_compile_options(options INTERFACE -fsanitize=address,undefined -fsanitize-recover=address)
elseif(SANITIZE)
    target_compile_options(options INTERFACE -fsanitize=address,undefined -fno-sanitize-recover)
    # The game reads and writes unaligned words all over; x86 allows it.
    target_compile_options(options INTERFACE
        $<$<STREQUAL:$<TARGET_PROPERTY:NAME>,dune2_translated>:-fno-sanitize=alignment>)
endif()
if(SANITIZE)
    target_link_options(options INTERFACE -fsanitize=address,undefined)
endif()
if(MINGW)
    target_link_options(options INTERFACE -static-libgcc)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/library.cmake")
# A test program that follows a recording of DOS (tests/native/dos/pin.c).
set(DUNE2_PIN "" CACHE FILEPATH "Source that delivers the interrupts; empty: the machine does")
if(DUNE2_PIN)
    target_compile_definitions(options INTERFACE MACHINE_MANUAL)
    set(pin_options -O1 -fno-inline -fno-ipa-icf -fno-optimize-sibling-calls -finstrument-functions
        "-finstrument-functions-exclude-file-list=/native/dos/machine/,/native/dos/host/,/native/dos/sound/,/native/sound/"
        "-finstrument-functions-exclude-function-list=row64_,lower_")
    target_compile_options(dune2_port PRIVATE ${pin_options})
endif()
target_link_libraries(dune2_port PUBLIC options)
# Other names of the one library.
add_library(dos_machine ALIAS dune2_port)
add_library(dos_rtl ALIAS dune2_port)

# Objects, because the program and the host call each other.
add_library(dos_host OBJECT host/main.c host/script.c host/capture.c)
target_link_libraries(dos_host PUBLIC dune2_port)
if(DUNE2_SOUND_DEVICE)
    target_compile_definitions(dos_host PRIVATE HOST_SOUND)
endif()
if(WINDOW)
    find_package(OpenGL)
    find_package(glfw3 3.3)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(PkgConfig)
        if(PkgConfig_FOUND)
            pkg_check_modules(GLEW IMPORTED_TARGET glew)
        endif()
        if(TARGET PkgConfig::GLEW)
            add_library(GLEW::GLEW ALIAS PkgConfig::GLEW)
        endif()
    else()
        find_package(GLEW)
    endif()
endif()
if(WINDOW AND TARGET OpenGL::GL AND TARGET glfw AND TARGET GLEW::GLEW)
    target_sources(dos_host PRIVATE host/window.c ../platform/events.c)
    target_link_libraries(dos_host PUBLIC glfw GLEW::GLEW OpenGL::GL)
    message(STATUS "Host with a window")
else()
    target_compile_definitions(dos_host PUBLIC HOST_NO_WINDOW)
    message(STATUS "Host without a window")
endif()

add_executable(host_demo "${root}/tests/native/dos/host_demo.c")
target_link_libraries(host_demo PRIVATE dos_host)
# The game: the C that tools/dune2_port_lower.py wrote. DUNE2_TRANSLATED is its
# folder (build/port/v100), DUNE2_LOWER_INCLUDE the folder of dos_lower.h.
set(DUNE2_TRANSLATED "" CACHE PATH "Translated C of the game; empty: no program dune2")
set(DUNE2_LOWER_INCLUDE "${CMAKE_CURRENT_LIST_DIR}/include" CACHE PATH "Folder of dos_lower.h")
if(DUNE2_TRANSLATED)
    file(GLOB_RECURSE translated CONFIGURE_DEPENDS "${DUNE2_TRANSLATED}/*.c")
    # Objects with nothing but their own folders to search: <dos.h> is Borland's
    # there and must not be the dos.h of this directory.
    add_library(dune2_translated OBJECT ${translated})
    target_include_directories(dune2_translated PRIVATE
        "${DUNE2_TRANSLATED}/include" "${DUNE2_LOWER_INCLUDE}")
    target_link_libraries(dune2_translated PRIVATE options)
    # Generated from code for Borland C++: its warnings are not looked at here.
    # The program reads one element beside a table here and there and does not use
    # it; GCC must not conclude from that that a loop ends earlier or never.
    target_compile_options(dune2_translated PRIVATE -w -fno-aggressive-loop-optimizations)
    # What the commands facts, until and answer of a script ask the game.
    target_sources(dune2_translated PRIVATE host/facts.c)
    add_executable(dune2 $<TARGET_OBJECTS:dune2_translated> ${DUNE2_PIN})
    if(DUNE2_PIN)
        target_compile_options(dune2_translated PRIVATE ${pin_options} -fsanitize-coverage=trace-pc)
        target_link_options(dune2 PRIVATE -no-pie)
    endif()
    target_link_libraries(dune2 PRIVATE dos_host)
endif()

if(MINGW AND NOT CMAKE_CROSSCOMPILING AND TARGET glfw)
    # So that it starts outside the shell of MSYS2 too.
    get_filename_component(bin "${CMAKE_C_COMPILER}" DIRECTORY)
    foreach(dll glfw3 glew32)
        add_custom_command(TARGET host_demo POST_BUILD COMMAND ${CMAKE_COMMAND} -E
            copy_if_different "${bin}/${dll}.dll" "$<TARGET_FILE_DIR:host_demo>" VERBATIM)
    endforeach()
endif()
