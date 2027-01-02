# Writes THIRD_PARTY_LICENSES.txt for the Web demo from the license files of
# the sources that were actually built. Any missing or empty input fails the
# build.
#
#   cmake -DOUTPUT=<file> -D<INPUT>=<path>... -P collect_licenses.cmake
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS
        OUTPUT PROJECT_LICENSE FLATBUFFERS_LICENSE IMGUI_LICENSE IMGUI_DRAW
        SDL_LICENSE YUV2RGB_LICENSE EMSCRIPTEN_LICENSE MUSL_COPYRIGHT)
    if(NOT DEFINED ${variable} OR "${${variable}}" STREQUAL "")
        message(FATAL_ERROR "collect_licenses.cmake: ${variable} is not set.")
    endif()
endforeach()

# A failed run must not leave an older file behind.
file(REMOVE "${OUTPUT}")

function(read_required path out_var)
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "License source is missing: ${path}")
    endif()
    file(READ "${path}" content)
    string(REPLACE "\r\n" "\n" content "${content}")
    string(STRIP "${content}" stripped)
    if("${stripped}" STREQUAL "")
        message(FATAL_ERROR "License source is empty: ${path}")
    endif()
    set(${out_var} "${content}" PARENT_SCOPE)
endfunction()

function(add_section title body)
    string(APPEND text "\n=== ${title} ===\n\n${body}\n")
    set(text "${text}" PARENT_SCOPE)
endfunction()

function(add_file_section title path)
    read_required("${path}" content)
    add_section("${title}" "${content}")
    set(text "${text}" PARENT_SCOPE)
endfunction()

# The embedded fonts carry their notices only in the comment block that heads
# their data in imgui_draw.cpp.
function(add_font_section font source)
    set(rule "//-----+\n")
    string(REGEX MATCH
        "${rule}// \\[SECTION\\] Default font data \\(${font}[^\n]*\n${rule}(//[^\n]*\n)+"
        notice "${source}")
    if(NOT notice MATCHES "Copyright \\(c\\)")
        message(FATAL_ERROR
            "No copyright notice for the embedded ${font} font in ${IMGUI_DRAW}")
    endif()
    add_section("${font} (font embedded in Dear ImGui)" "${notice}")
    set(text "${text}" PARENT_SCOPE)
endfunction()

set(text "License notices for the ImFlatBuffers Web demo and the code compiled into it.\n")

add_file_section("ImFlatBuffers" "${PROJECT_LICENSE}")
add_file_section("FlatBuffers" "${FLATBUFFERS_LICENSE}")
add_file_section("Dear ImGui" "${IMGUI_LICENSE}")
read_required("${IMGUI_DRAW}" imgui_draw_source)
add_font_section("ProggyClean" "${imgui_draw_source}")
add_font_section("ProggyForever" "${imgui_draw_source}")
add_file_section("SDL" "${SDL_LICENSE}")
add_file_section("yuv2rgb (bundled with SDL)" "${YUV2RGB_LICENSE}")
add_file_section("Emscripten runtime" "${EMSCRIPTEN_LICENSE}")
add_file_section("musl libc" "${MUSL_COPYRIGHT}")

file(WRITE "${OUTPUT}" "${text}")
