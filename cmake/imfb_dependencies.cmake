# Pinned third-party dependencies. Sources are fetched, never vendored, and the
# upstream LICENSE files stay in the fetch tree under their own terms. Nix (or
# any other system) copies of these libraries are never linked; only the flatc
# executable comes from the environment.

include_guard(GLOBAL)
include(FetchContent)

set(IMFB_FLATBUFFERS_VERSION "25.12.19")
set(IMFB_IMGUI_VERSION "1.93.1")
set(IMFB_SDL_VERSION "3.4.22")

# --- flatc -------------------------------------------------------------------

find_program(IMFB_FLATC_EXECUTABLE NAMES flatc
    DOC "flatc executable; must match the fetched FlatBuffers version")
if(NOT IMFB_FLATC_EXECUTABLE)
    message(FATAL_ERROR
        "flatc was not found. Enter the development shell with `nix develop`.")
endif()
execute_process(
    COMMAND "${IMFB_FLATC_EXECUTABLE}" --version
    OUTPUT_VARIABLE imfb_flatc_version_output
    ERROR_VARIABLE imfb_flatc_version_error
    RESULT_VARIABLE imfb_flatc_version_result
    OUTPUT_STRIP_TRAILING_WHITESPACE)
string(FIND "${imfb_flatc_version_output}" "${IMFB_FLATBUFFERS_VERSION}" imfb_flatc_version_index)
if(NOT imfb_flatc_version_result EQUAL 0 OR imfb_flatc_version_index EQUAL -1)
    message(FATAL_ERROR
        "${IMFB_FLATC_EXECUTABLE} must be version ${IMFB_FLATBUFFERS_VERSION} to match the fetched "
        "FlatBuffers runtime, but `flatc --version` reported: "
        "${imfb_flatc_version_output}${imfb_flatc_version_error}")
endif()

# --- git ---------------------------------------------------------------------

# /usr/bin/git on macOS is an xcrun shim that resolves through DEVELOPER_DIR.
# The Nix shell points DEVELOPER_DIR at an SDK-only directory without git, so
# the shim fails there. Resolve the real binary from the selected developer
# directory instead. A working or user-provided GIT_EXECUTABLE is left alone.
if(CMAKE_HOST_APPLE)
    find_program(GIT_EXECUTABLE NAMES git)
    set(imfb_git_result 1)
    if(GIT_EXECUTABLE)
        execute_process(COMMAND "${GIT_EXECUTABLE}" --version
            RESULT_VARIABLE imfb_git_result OUTPUT_QUIET ERROR_QUIET)
    endif()
    if(NOT imfb_git_result EQUAL 0)
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env --unset=DEVELOPER_DIR /usr/bin/xcode-select -p
            OUTPUT_VARIABLE imfb_developer_dir
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET)
        if(imfb_developer_dir AND EXISTS "${imfb_developer_dir}/usr/bin/git")
            set(GIT_EXECUTABLE "${imfb_developer_dir}/usr/bin/git" CACHE FILEPATH
                "Git command line client" FORCE)
            message(STATUS "Using ${GIT_EXECUTABLE} because the git on PATH does not run")
        else()
            message(WARNING
                "No working git was found, so fetching dependencies will fail. "
                "Set GIT_EXECUTABLE to a git that runs in this shell.")
        endif()
    endif()
endif()

# --- FlatBuffers -------------------------------------------------------------

set(FLATBUFFERS_BUILD_FLATLIB ON CACHE BOOL "" FORCE)
set(FLATBUFFERS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_BUILD_FLATC OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_BUILD_FLATHASH OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_BUILD_SHAREDLIB OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_BUILD_GRPCTEST OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_INSTALL OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_STRICT_MODE OFF CACHE BOOL "" FORCE)
set(FLATBUFFERS_CODE_COVERAGE OFF CACHE BOOL "" FORCE)
# Upstream defaults this to ON, which forces libc++ on every Clang.
set(FLATBUFFERS_LIBCXX_WITH_CLANG OFF CACHE BOOL "" FORCE)

FetchContent_Declare(flatbuffers
    GIT_REPOSITORY https://github.com/google/flatbuffers.git
    GIT_TAG "v${IMFB_FLATBUFFERS_VERSION}"
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(flatbuffers)

# --- Dear ImGui --------------------------------------------------------------

# Upstream has no CMake project, so this only downloads the sources.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG "v${IMFB_IMGUI_VERSION}"
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui)

# Platform and renderer backends are compiled by the sample, never here.
add_library(imfb_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp")
target_include_directories(imfb_imgui SYSTEM PUBLIC
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/misc/cpp")
target_compile_features(imfb_imgui PUBLIC cxx_std_20)
set_target_properties(imfb_imgui PROPERTIES CXX_EXTENSIONS OFF)

# --- SDL (sample only) -------------------------------------------------------

if(IMFB_BUILD_SAMPLE)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_DIALOG ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    if(EMSCRIPTEN)
        # Single-threaded WebAssembly for hosts without COOP/COEP headers.
        set(SDL_PTHREADS OFF CACHE BOOL "" FORCE)
    endif()

    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG "release-${IMFB_SDL_VERSION}"
        GIT_SHALLOW TRUE
        SYSTEM)
    FetchContent_MakeAvailable(SDL3)
endif()
