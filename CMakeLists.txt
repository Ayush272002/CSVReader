cmake_minimum_required(VERSION 3.25)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" CSVREADER_VERSION LIMIT_COUNT 1)

project(csvreader
    VERSION ${CSVREADER_VERSION}
    DESCRIPTION "Fast, type-safe CSV reader and columnar DataFrame for C++23"
    HOMEPAGE_URL "https://github.com/Ayush272002/CSVReader"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CSVREADER_BUILD_TESTS "Build the csvreader tests" ${PROJECT_IS_TOP_LEVEL})
option(CSVREADER_BUILD_EXAMPLES "Build the csvreader examples" ${PROJECT_IS_TOP_LEVEL})
option(CSVREADER_BUILD_BENCHMARKS "Build the benchmarks against other CSV libraries" OFF)
option(CSVREADER_HEADER_CHECK "Compile every public header on its own" ${PROJECT_IS_TOP_LEVEL})
option(CSVREADER_INSTALL "Generate the csvreader install target" ${PROJECT_IS_TOP_LEVEL})

file(GLOB_RECURSE CSVREADER_HEADERS CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/include/csvreader/*.hpp"
)

configure_file(
    "${PROJECT_SOURCE_DIR}/include/csvreader/version.hpp.in"
    "${PROJECT_BINARY_DIR}/include/csvreader/version.hpp"
    @ONLY
)

add_library(csvreader INTERFACE)
add_library(csvreader::csvreader ALIAS csvreader)

target_compile_features(csvreader INTERFACE cxx_std_23)

target_sources(csvreader INTERFACE
    FILE_SET HEADERS
    BASE_DIRS
        "${PROJECT_SOURCE_DIR}/include"
        "${PROJECT_BINARY_DIR}/include"
    FILES
        ${CSVREADER_HEADERS}
        "${PROJECT_BINARY_DIR}/include/csvreader/version.hpp"
)

include(cmake/warnings.cmake)
include(cmake/sanitizers.cmake)
include(cmake/coverage.cmake)

if(CSVREADER_HEADER_CHECK)
    include(cmake/header_check.cmake)
    csvreader_add_header_check()
endif()

if(CSVREADER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(CSVREADER_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(CSVREADER_BUILD_BENCHMARKS)
    add_subdirectory(benchmark)
endif()

if(CSVREADER_INSTALL)
    include(cmake/install.cmake)
endif()
