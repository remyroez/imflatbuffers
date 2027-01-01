# 3.25 for FetchContent_Declare(SYSTEM), which keeps dependency headers out of
# this project's warnings.
cmake_minimum_required(VERSION 3.25)
project(imflatbuffers VERSION 0.1.0 LANGUAGES CXX)

option(IMFB_BUILD_TESTS "Build the host tests in tests/" OFF)
option(IMFB_BUILD_SAMPLE "Build the SDL3 sample in samples/sdl3/" OFF)
option(IMFB_WARNINGS_AS_ERRORS "Treat compiler warnings as errors in this project's targets" ON)
option(IMFB_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

# Checked before the dependencies are fetched, so a missing file fails fast.
if(IMFB_BUILD_TESTS AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    message(FATAL_ERROR "IMFB_BUILD_TESTS is ON, but tests/CMakeLists.txt does not exist.")
endif()
if(IMFB_BUILD_SAMPLE AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/samples/sdl3/CMakeLists.txt")
    message(FATAL_ERROR
        "IMFB_BUILD_SAMPLE is ON, but samples/sdl3/CMakeLists.txt does not exist.")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/imfb_dependencies.cmake)

# Set after the dependencies so they keep their own language settings.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(imflatbuffers STATIC
    src/codec.cpp
    src/document.cpp
    src/editor.cpp
    src/schema_model.cpp)
target_include_directories(imflatbuffers
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(imflatbuffers PUBLIC cxx_std_20)
target_link_libraries(imflatbuffers PUBLIC flatbuffers imfb_imgui)

if(IMFB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(IMFB_BUILD_SAMPLE)
    add_subdirectory(samples/sdl3)
endif()

# Warnings cover this project's targets only, never the dependencies.
foreach(target IN ITEMS imflatbuffers imfb_tests imfb_sample)
    if(TARGET ${target})
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic
            $<$<BOOL:${IMFB_WARNINGS_AS_ERRORS}>:-Werror>)
    endif()
endforeach()

# The sample compiles two upstream ImGui backends into its own target. Their
# warnings are not ours to fix, so they must not fail the build.
if(TARGET imfb_sample)
    set_source_files_properties(
        "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
        "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
        TARGET_DIRECTORY imfb_sample
        PROPERTIES COMPILE_OPTIONS "-w")
endif()

if(IMFB_ENABLE_SANITIZERS)
    if(EMSCRIPTEN)
        message(FATAL_ERROR "IMFB_ENABLE_SANITIZERS is only supported on native host builds.")
    endif()
    # Without no-recover, UBSan prints a report and the process still exits 0.
    foreach(target IN ITEMS flatbuffers imflatbuffers imfb_tests imfb_sample)
        if(TARGET ${target})
            target_compile_options(${target} PRIVATE
                -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE
                -fsanitize=address,undefined -fno-sanitize-recover=all)
        endif()
    endforeach()
endif()
