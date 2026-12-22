find_package(benchmark CONFIG REQUIRED)
find_package(rapidcsv CONFIG REQUIRED)
find_package(vincentlaucsb-csv-parser CONFIG REQUIRED)
find_package(fast-cpp-csv-parser CONFIG REQUIRED)
find_package(DataFrame CONFIG REQUIRED)

add_library(csvreader_bench_libs INTERFACE)
target_link_libraries(csvreader_bench_libs INTERFACE
    csvreader::csvreader
    rapidcsv::rapidcsv
    vincentlaucsb-csv-parser::vincentlaucsb-csv-parser
    fast-cpp-csv-parser::fast-cpp-csv-parser
    DataFrame::DataFrame
)

add_executable(csvreader_bench bench_read.cpp)
target_link_libraries(csvreader_bench PRIVATE csvreader_bench_libs benchmark::benchmark)
target_compile_definitions(csvreader_bench PRIVATE
    CSVREADER_BENCH_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

add_executable(csvreader_peak_memory peak_memory.cpp)
target_link_libraries(csvreader_peak_memory PRIVATE csvreader_bench_libs)
