set(CSVREADER_SANITIZE "off" CACHE STRING
    "Sanitizers: off, or a comma-separated list of address, undefined, leak")
set_property(CACHE CSVREADER_SANITIZE PROPERTY STRINGS
    off address undefined "address,undefined" leak)

add_library(csvreader_sanitizers INTERFACE)
add_library(csvreader::sanitizers ALIAS csvreader_sanitizers)

if(CSVREADER_SANITIZE AND NOT CSVREADER_SANITIZE STREQUAL "off")
    string(REPLACE "," ";" _csvreader_sanitizers "${CSVREADER_SANITIZE}")
    foreach(_sanitizer IN LISTS _csvreader_sanitizers)
        if(NOT _sanitizer MATCHES "^(address|undefined|leak)$")
            message(FATAL_ERROR
                "CSVREADER_SANITIZE: unknown sanitizer '${_sanitizer}' "
                "(expected address, undefined or leak)")
        endif()
    endforeach()

    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(WARNING "CSVREADER_SANITIZE=${CSVREADER_SANITIZE} is not supported "
                        "with ${CMAKE_CXX_COMPILER_ID}; ignoring.")
    else()
        set(_csvreader_sanitize_flags
            -fsanitize=${CSVREADER_SANITIZE}
            -fno-sanitize-recover=all
            -fno-omit-frame-pointer
            -g
        )
        target_compile_options(csvreader_sanitizers INTERFACE ${_csvreader_sanitize_flags})
        target_link_options(csvreader_sanitizers INTERFACE ${_csvreader_sanitize_flags})
        message(STATUS "csvreader: sanitizers ${CSVREADER_SANITIZE}")
    endif()
endif()
