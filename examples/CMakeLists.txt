add_executable(csvreader_quickstart quickstart.cpp)

target_link_libraries(csvreader_quickstart PRIVATE
    csvreader::csvreader
    csvreader::warnings
    csvreader::sanitizers
    csvreader::coverage
)

if(CSVREADER_BUILD_TESTS)
    add_test(NAME example.quickstart
        COMMAND csvreader_quickstart "${PROJECT_SOURCE_DIR}/tests/data/housing.csv")
    set_tests_properties(example.quickstart PROPERTIES
        PASS_REGULAR_EXPRESSION "\\[545 rows x 13 columns\\]")
endif()
