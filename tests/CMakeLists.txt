find_package(GTest CONFIG REQUIRED)

file(GLOB CSVREADER_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_executable(csvreader_tests ${CSVREADER_TEST_SOURCES})

target_link_libraries(csvreader_tests PRIVATE
    csvreader::csvreader
    csvreader::sanitizers
    csvreader::coverage
    csvreader::warnings
    GTest::gtest_main
)

target_compile_definitions(csvreader_tests PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

include(GoogleTest)
gtest_discover_tests(csvreader_tests DISCOVERY_MODE PRE_TEST)
