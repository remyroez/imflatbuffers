cmake_minimum_required(VERSION 3.24)
project(imflatbuffers VERSION 0.1.0 LANGUAGES CXX)

# Preparation tree. The reflection editor, tests, and SDL3 sample are not
# implemented yet. This file only publishes the C++20 include surface.

option(IMFB_BUILD_TESTS "Build tests (sources arrive in a later change)" OFF)
option(IMFB_BUILD_SAMPLE "Build the SDL3 sample (sources arrive in a later change)" OFF)
option(IMFB_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(IMFB_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(imflatbuffers INTERFACE)
target_include_directories(imflatbuffers INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
target_compile_features(imflatbuffers INTERFACE cxx_std_20)

if(IMFB_BUILD_TESTS OR IMFB_BUILD_SAMPLE)
    message(FATAL_ERROR
        "IMFB_BUILD_TESTS and IMFB_BUILD_SAMPLE are reserved for the implementation milestone. "
        "Leave both OFF until sources exist.")
endif()
