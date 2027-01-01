# Native SDL3 sample. Warnings and sanitizers for imfb_sample are added by the
# top-level CMakeLists.txt.

# demo.bfbs is generated at build time and embedded, so the executable does not
# depend on its working directory.
set(imfb_demo_fbs "${PROJECT_SOURCE_DIR}/schemas/demo.fbs")
set(imfb_demo_bfbs "${CMAKE_CURRENT_BINARY_DIR}/demo.bfbs")
set(imfb_demo_header "${CMAKE_CURRENT_BINARY_DIR}/generated/demo_bfbs.hpp")

add_custom_command(
    OUTPUT "${imfb_demo_bfbs}"
    COMMAND "${IMFB_FLATC_EXECUTABLE}" --binary --schema
            -o "${CMAKE_CURRENT_BINARY_DIR}" "${imfb_demo_fbs}"
    DEPENDS "${imfb_demo_fbs}"
    COMMENT "Compiling demo.fbs to demo.bfbs"
    VERBATIM)
add_custom_command(
    OUTPUT "${imfb_demo_header}"
    COMMAND "${CMAKE_COMMAND}"
            "-DINPUT=${imfb_demo_bfbs}" "-DOUTPUT=${imfb_demo_header}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_bfbs.cmake"
    DEPENDS "${imfb_demo_bfbs}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_bfbs.cmake"
    COMMENT "Embedding demo.bfbs"
    VERBATIM)

add_executable(imfb_sample
    app.cpp
    file_dialogs.cpp
    main.cpp
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
    "${imfb_demo_header}")
target_include_directories(imfb_sample PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_include_directories(imfb_sample SYSTEM PRIVATE "${imgui_SOURCE_DIR}/backends")
target_link_libraries(imfb_sample PRIVATE imflatbuffers SDL3::SDL3)
