cmake_minimum_required(VERSION 4.0)

set(CMAKE_PROJECT_TOP_LEVEL_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/cmake/conan.cmake)

project(CSVReader)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(GTest REQUIRED)

add_library(csvreader INTERFACE)
target_include_directories(csvreader INTERFACE ${PROJECT_SOURCE_DIR}/include)
target_compile_features(csvreader INTERFACE cxx_std_23)

add_executable(example main.cpp)
target_link_libraries(example PRIVATE csvreader)

# Unit Tests
enable_testing()

file(GLOB TEST_SOURCES tests/*.cpp)
add_executable(csvreader_tests ${TEST_SOURCES})
target_link_libraries(csvreader_tests PRIVATE csvreader GTest::gtest_main)

target_compile_definitions(csvreader_tests
        PRIVATE TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data"
)

include(GoogleTest)
gtest_discover_tests(csvreader_tests)
