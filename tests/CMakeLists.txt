set(schema_dir "${CMAKE_CURRENT_BINARY_DIR}/schemas")
set(schemas
    "${PROJECT_SOURCE_DIR}/schemas/demo.fbs"
    "${PROJECT_SOURCE_DIR}/schemas/notes.fbs"
    schemas/coverage.fbs
    schemas/current.fbs
    schemas/legacy.fbs
    schemas/optional.fbs
    schemas/union.fbs
    schemas/union_vector.fbs
    schemas/fixed_array.fbs)

foreach(schema IN LISTS schemas)
    get_filename_component(name "${schema}" NAME_WE)
    get_filename_component(source "${schema}" ABSOLUTE)
    set(output "${schema_dir}/${name}.bfbs")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${schema_dir}"
        COMMAND "${IMFB_FLATC_EXECUTABLE}" --binary --schema -o "${schema_dir}" "${source}"
        DEPENDS "${source}" "${IMFB_FLATC_EXECUTABLE}"
        VERBATIM)
    list(APPEND binary_schemas "${output}")
endforeach()

add_executable(imfb_tests document_tests.cpp ${binary_schemas})
target_link_libraries(imfb_tests PRIVATE imflatbuffers)
add_test(NAME imfb_tests COMMAND imfb_tests "${schema_dir}")
