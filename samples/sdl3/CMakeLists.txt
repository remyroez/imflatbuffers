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

# Compile all sample schemas under schemas/ into <build>/samples/sdl3/schemas/*.bfbs
# so they are ready to open directly from the sample UI.
set(imfb_sample_schema_out_dir "${CMAKE_CURRENT_BINARY_DIR}/schemas")
set(imfb_sample_schema_files
    "${PROJECT_SOURCE_DIR}/schemas/demo.fbs"
    "${PROJECT_SOURCE_DIR}/schemas/scalars.fbs"
    "${PROJECT_SOURCE_DIR}/schemas/notes.fbs"
    "${PROJECT_SOURCE_DIR}/schemas/settings.fbs"
    "${PROJECT_SOURCE_DIR}/schemas/unsupported_union.fbs")
set(imfb_sample_bfbs_outputs "")
foreach(imfb_fbs IN LISTS imfb_sample_schema_files)
    get_filename_component(imfb_name "${imfb_fbs}" NAME_WE)
    set(imfb_bfbs "${imfb_sample_schema_out_dir}/${imfb_name}.bfbs")
    add_custom_command(
        OUTPUT "${imfb_bfbs}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${imfb_sample_schema_out_dir}"
        COMMAND "${IMFB_FLATC_EXECUTABLE}" --binary --schema
                -o "${imfb_sample_schema_out_dir}" "${imfb_fbs}"
        DEPENDS "${imfb_fbs}"
        COMMENT "Compiling ${imfb_name}.fbs to schemas/${imfb_name}.bfbs"
        VERBATIM)
    list(APPEND imfb_sample_bfbs_outputs "${imfb_bfbs}")
endforeach()
add_custom_target(imfb_sample_schemas ALL DEPENDS ${imfb_sample_bfbs_outputs})
add_dependencies(imfb_sample imfb_sample_schemas)

if(EMSCRIPTEN)
    set_target_properties(imfb_sample PROPERTIES
        OUTPUT_NAME "index"
        SUFFIX ".html"
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shell.html;${imfb_sample_bfbs_outputs}")
    target_link_options(imfb_sample PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sFILESYSTEM=1"
        "-sENVIRONMENT=web"
        "-sEXPORTED_RUNTIME_METHODS=FS,UTF8ToString,ccall"
        "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/shell.html"
        "--preload-file=${imfb_sample_schema_out_dir}@/schemas")

    # THIRD_PARTY_LICENSES.txt is published next to index.html. It is assembled
    # from the fetched sources and the Emscripten SDK, never copied by hand.
    set(imfb_licenses_txt "${CMAKE_CURRENT_BINARY_DIR}/THIRD_PARTY_LICENSES.txt")
    set(imfb_license_inputs
        "PROJECT_LICENSE=${PROJECT_SOURCE_DIR}/LICENSE"
        "FLATBUFFERS_LICENSE=${flatbuffers_SOURCE_DIR}/LICENSE"
        "IMGUI_LICENSE=${imgui_SOURCE_DIR}/LICENSE.txt"
        "IMGUI_DRAW=${imgui_SOURCE_DIR}/imgui_draw.cpp"
        "SDL_LICENSE=${sdl3_SOURCE_DIR}/LICENSE.txt"
        "YUV2RGB_LICENSE=${sdl3_SOURCE_DIR}/src/video/yuv2rgb/LICENSE"
        "EMSCRIPTEN_LICENSE=${EMSCRIPTEN_ROOT_PATH}/LICENSE"
        "MUSL_COPYRIGHT=${EMSCRIPTEN_ROOT_PATH}/system/lib/libc/musl/COPYRIGHT")
    set(imfb_license_arguments "")
    set(imfb_license_files "")
    foreach(imfb_input IN LISTS imfb_license_inputs)
        string(REGEX REPLACE "^[^=]+=" "" imfb_license_file "${imfb_input}")
        if(NOT EXISTS "${imfb_license_file}")
            message(FATAL_ERROR "License source is missing: ${imfb_license_file}")
        endif()
        list(APPEND imfb_license_arguments "-D${imfb_input}")
        list(APPEND imfb_license_files "${imfb_license_file}")
    endforeach()
    add_custom_command(
        OUTPUT "${imfb_licenses_txt}"
        COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${imfb_licenses_txt}" ${imfb_license_arguments}
                -P "${CMAKE_CURRENT_SOURCE_DIR}/collect_licenses.cmake"
        DEPENDS ${imfb_license_files} "${CMAKE_CURRENT_SOURCE_DIR}/collect_licenses.cmake"
        COMMENT "Collecting THIRD_PARTY_LICENSES.txt"
        VERBATIM)
    add_custom_target(imfb_sample_licenses DEPENDS "${imfb_licenses_txt}")
    add_dependencies(imfb_sample imfb_sample_licenses)
endif()
