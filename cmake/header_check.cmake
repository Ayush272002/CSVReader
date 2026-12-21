function(csvreader_add_header_check)
    file(GLOB_RECURSE _headers CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/include/csvreader/*.hpp"
    )

    set(_gen_dir "${PROJECT_BINARY_DIR}/header_check")
    set(_sources "")
    foreach(_header IN LISTS _headers)
        file(RELATIVE_PATH _rel "${PROJECT_SOURCE_DIR}/include" "${_header}")
        string(REGEX REPLACE "[/.]" "_" _stem "${_rel}")
        set(_source "${_gen_dir}/${_stem}.cpp")
        file(CONFIGURE OUTPUT "${_source}" CONTENT "#include <${_rel}>\n" @ONLY)
        list(APPEND _sources "${_source}")
    endforeach()

    add_library(csvreader_header_check OBJECT ${_sources})
    target_link_libraries(csvreader_header_check PRIVATE
        csvreader::csvreader
        csvreader::warnings
    )
endfunction()
