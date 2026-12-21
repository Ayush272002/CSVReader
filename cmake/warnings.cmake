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
        -Wdouble-promotion
        -Wformat=2
        -Wimplicit-fallthrough
        -Wmisleading-indentation
        -Wundef
        $<$<CXX_COMPILER_ID:GNU>:-Wduplicated-cond -Wduplicated-branches -Wlogical-op -Wuseless-cast>
        # GCC's -Wnull-dereference depends on the optimiser and reports false
        # positives inside libstdc++ (e.g. istreambuf_iterator at -O3), so only
        # Clang gets it.
        $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wnull-dereference>
        $<$<BOOL:${CSVREADER_WARNINGS_AS_ERRORS}>:-Werror>
    )
endif()
