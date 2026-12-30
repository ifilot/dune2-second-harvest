# The translated program as engines inside the launcher (../CMakeLists.txt):
#
#   add_translated_engine(TARGET dune2 ID classic100 VERSION v100)
#
# puts all of it into TARGET, with one entry, classic100_host_play (host/embed.h).
#
# NAMES. Every engine is the same few hundred files with the same names. So
# each of its files is compiled with a header of lines
#   #define unit_create classic100_unit_create
# for all external names of the engine. The list is not kept anywhere: the
# files are compiled once without the header and without optimization, nm
# names what they define (engine_names.py), and the second pass gets the
# header. This is plain C for any compiler. Changing the finished objects with
# objcopy or ld -r would save the first pass, but on Windows it leaves
# .rdata$.refptr.NAME sections, which the linker merges by name: one engine
# would then read the other's variables.
#
# FENCES. The objects of an engine stand between two files that mark the ends
# of its data, for a fresh start each time (host/embed.c). embed.c itself
# comes after them, and so does backdrop.c, the battle behind the menu, whose
# thread outlives the runs. It is in the engine of v1.0 only.
#
# CLASSIC100_TRANSLATED and CLASSIC107_TRANSLATED name the output of
# tools/dune2_port_lower.py when it was made elsewhere, as for a build on
# Windows without its Python modules.
include("${CMAKE_CURRENT_LIST_DIR}/library.cmake")
# Not linked itself; its list of files and its folders serve the engines.
set_target_properties(dune2_port PROPERTIES EXCLUDE_FROM_ALL TRUE)
set(engine_dir "${CMAKE_CURRENT_LIST_DIR}")
if(NOT CMAKE_NM)
    message(FATAL_ERROR "nm is needed for the names of the engines")
endif()

function(translate_engine id version result)
    string(TOUPPER "${id}" upper)
    set(${upper}_TRANSLATED "" CACHE PATH "Translated C of ${id}; empty: made by CMake")
    if(${upper}_TRANSLATED)
        set(${result} "${${upper}_TRANSLATED}" PARENT_SCOPE)
        return()
    endif()
    set(out "${CMAKE_CURRENT_BINARY_DIR}/translated-${version}")
    set(config "${engine_dir}/adaptations.json")
    set(trees "${dune2_root}/src/dune2/*.[ch]")
    if(version STREQUAL "v107")
        set(config "${engine_dir}/adaptations-v107.json")
        list(APPEND trees "${dune2_root}/src/dune2-v107/*.[ch]")
    endif()
    file(GLOB_RECURSE inputs CONFIGURE_DEPENDS ${trees})
    file(GLOB helpers CONFIGURE_DEPENDS "${engine_dir}/include/*" "${dune2_root}/tools/dune2_port_*.py")
    list(FILTER helpers EXCLUDE REGEX "/borland$")
    list(APPEND inputs ${helpers} "${config}" "${engine_dir}/translate.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${inputs})
    set(stamp "${out}/report.json")
    set(old FALSE)
    foreach(input ${inputs})
        if("${input}" IS_NEWER_THAN "${stamp}") # also when there is no stamp
            set(old TRUE)
            break()
        endif()
    endforeach()
    if(old)
        message(STATUS "Translating the program of ${version}")
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" "${engine_dir}/translate.py" ${version} "${out}"
            OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE status)
        if(status)
            message(FATAL_ERROR "The translation of ${version} failed (it needs pycparser):\n${said}")
        endif()
    endif()
    set(${result} "${out}" PARENT_SCOPE)
endfunction()

# The three kinds of files of an engine as object libraries NAME_code,
# NAME_library and NAME_host.
function(engine_objects name version translated)
    set(common -fsigned-char -fwrapv -fno-strict-aliasing ${ARGN})

    file(GLOB_RECURSE code CONFIGURE_DEPENDS "${translated}/*.c")
    if(NOT code)
        message(FATAL_ERROR "${translated}: no translated files")
    endif()
    # They see the declarations of the game. facts.c: what the commands facts,
    # until and answer of a script ask it.
    list(APPEND code "${engine_dir}/host/facts.c")
    if(version STREQUAL "v100")
        list(APPEND code "${engine_dir}/host/backdrop_game.c")
    endif()
    add_library(${name}_code OBJECT ${code})
    # Nothing but its own folders to search, and no warnings of code written
    # for Borland; see CMakeLists.txt here for the loops.
    target_include_directories(${name}_code PRIVATE "${translated}/include" "${engine_dir}/include")
    target_compile_options(${name}_code PRIVATE ${common} -w -fno-aggressive-loop-optimizations)

    get_target_property(library dune2_port SOURCES)
    add_library(${name}_library OBJECT ${library})
    target_include_directories(${name}_library PRIVATE
        $<TARGET_PROPERTY:dune2_port,INCLUDE_DIRECTORIES>)
    target_compile_definitions(${name}_library PRIVATE DOS_HOST_POOL
        $<$<STREQUAL:${version},v107>:DUNE2_V107>)
    target_compile_options(${name}_library PRIVATE ${common} -Wall -Wextra)

    set(host main script capture window embed)
    if(version STREQUAL "v100")
        list(APPEND host backdrop)
    endif()
    list(TRANSFORM host PREPEND "${engine_dir}/host/")
    list(TRANSFORM host APPEND ".c")
    add_library(${name}_host OBJECT ${host} "${engine_dir}/../platform/events.c")
    target_include_directories(${name}_host PRIVATE "${engine_dir}/rtl")
    target_compile_definitions(${name}_host PRIVATE DOS_HOST_POOL HOST_EMBEDDED
        $<$<BOOL:${DUNE2_SOUND_DEVICE}>:HOST_SOUND>)
    target_compile_options(${name}_host PRIVATE ${common} -Wall -Wextra)
    target_link_libraries(${name}_host PRIVATE glfw GLEW::GLEW OpenGL::GL)
    if(DUNE2_SOUND_DEVICE)
        target_link_libraries(${name}_library PRIVATE OpenAL::OpenAL Threads::Threads)
    endif()

    foreach(part begin end)
        add_library(${name}_${part} OBJECT "${engine_dir}/host/fence.c")
        target_compile_definitions(${name}_${part} PRIVATE FENCE=${part})
    endforeach()
    foreach(part code library host begin end)
        set_target_properties(${name}_${part} PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON
            C_EXTENSIONS ON INTERPROCEDURAL_OPTIMIZATION OFF)
    endforeach()
endfunction()

function(add_translated_engine)
    cmake_parse_arguments(e "" "TARGET;ID;VERSION" "" ${ARGN})
    translate_engine(${e_ID} ${e_VERSION} translated)
    string(TOUPPER "${e_ID}" upper)
    # The library of the other version under a program shows that a check sees
    # it (launcher_check.py); there is no other use for this.
    set(${upper}_LIBRARY ${e_VERSION} CACHE STRING "Version of the library under ${e_ID}")
    mark_as_advanced(${upper}_LIBRARY)

    # First pass, for the names only.
    set(first ${e_ID}_first)
    engine_objects(${first} ${${upper}_LIBRARY} "${translated}" -O0 -w)
    set(objects)
    foreach(part code library host begin end)
        list(APPEND objects $<TARGET_OBJECTS:${first}_${part}>)
    endforeach()
    set(list "${CMAKE_CURRENT_BINARY_DIR}/${e_ID}/objects-$<CONFIG>.txt")
    set(names "${CMAKE_CURRENT_BINARY_DIR}/${e_ID}/names.h")
    file(GENERATE OUTPUT "${list}" CONTENT "$<JOIN:${objects},\n>\n")
    add_custom_command(OUTPUT "${names}"
        COMMAND Python3::Interpreter "${engine_dir}/engine_names.py" "${CMAKE_NM}" "${e_ID}_"
                "${list}" "${names}"
        DEPENDS "${engine_dir}/engine_names.py" ${objects}
        COMMENT "Names of ${e_ID}" VERBATIM)
    add_custom_target(${e_ID}_names DEPENDS "${names}")

    # Second pass, the engine. Optimized also where no build type is named.
    engine_objects(${e_ID} ${${upper}_LIBRARY} "${translated}" "$<$<CONFIG:>:-O2;-g>")
    foreach(part code library host begin end)
        target_compile_options(${e_ID}_${part} PRIVATE "SHELL:-include \"${names}\"")
        add_dependencies(${e_ID}_${part} ${e_ID}_names)
    endforeach()
    link_engine(${e_TARGET} ${e_ID})
endfunction()

# Put the objects of an engine into a program. A test can have them too, and
# one of its programs can have a fault for a rejection case:
#   link_engine(TARGET ID NAME FILE DEFINITION)
# takes host/FILE.c compiled with DEFINITION in place of the right one, FILE
# being embed or backdrop. So a fault costs one more file, not another build.
function(link_engine target id)
    set(outside "/(embed|backdrop)\\.c\\.o(bj)?$")
    set(last "$<FILTER:$<TARGET_OBJECTS:${id}_host>,INCLUDE,${outside}>")
    if(ARGC GREATER 2)
        list(POP_FRONT ARGN name file definition)
        add_library(${id}_${name} OBJECT "${engine_dir}/host/${file}.c")
        foreach(property INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES
                C_STANDARD C_STANDARD_REQUIRED C_EXTENSIONS INTERPROCEDURAL_OPTIMIZATION)
            get_target_property(value ${id}_host ${property})
            if(value OR value STREQUAL "OFF")
                set_property(TARGET ${id}_${name} PROPERTY ${property} "${value}")
            endif()
        endforeach()
        target_compile_definitions(${id}_${name} PRIVATE ${definition})
        add_dependencies(${id}_${name} ${id}_names)
        set_target_properties(${id}_${name} PROPERTIES EXCLUDE_FROM_ALL TRUE)
        set(last "$<FILTER:${last},EXCLUDE,/${file}\\.c\\.o(bj)?$>" "$<TARGET_OBJECTS:${id}_${name}>")
    endif()
    # In this order: the fences around all but those two.
    target_sources(${target} PRIVATE
        $<TARGET_OBJECTS:${id}_begin>
        $<TARGET_OBJECTS:${id}_code>
        $<TARGET_OBJECTS:${id}_library>
        "$<FILTER:$<TARGET_OBJECTS:${id}_host>,EXCLUDE,${outside}>"
        $<TARGET_OBJECTS:${id}_end>
        ${last})
endfunction()
