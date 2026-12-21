option(CSVREADER_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

add_library(csvreader_warnings INTERFACE)
add_library(csvreader::warnings ALIAS csvreader_warnings)

if(MSVC)
    target_compile_options(csvreader_warnings INTERFACE
        /W4
        /permissive-
        $<$<BOOL:${CSVREADER_WARNINGS_AS_ERRORS}>:/WX>
    )
else()
    target_compile_options(csvreader_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wnon-virtual-dtor
        -Wold-style-cast
        -Wcast-align
        -Wunused
        -Woverloaded-virtual
        -Wconversion
        -Wsign-conversion
        -Wnull-dereference
        -Wdouble-promotion
        -Wformat=2
        -Wimplicit-fallthrough
        -Wmisleading-indentation
        -Wundef
        $<$<CXX_COMPILER_ID:GNU>:-Wduplicated-cond -Wduplicated-branches -Wlogical-op -Wuseless-cast>
        $<$<BOOL:${CSVREADER_WARNINGS_AS_ERRORS}>:-Werror>
    )
endif()
