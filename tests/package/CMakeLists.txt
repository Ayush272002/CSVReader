cmake_minimum_required(VERSION 3.25)

project(csvreader_consumer LANGUAGES CXX)

option(CSVREADER_CONSUMER_FETCHCONTENT "Use FetchContent instead of find_package" OFF)

if(CSVREADER_CONSUMER_FETCHCONTENT)
    include(FetchContent)
    FetchContent_Declare(csvreader SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    FetchContent_MakeAvailable(csvreader)
else()
    find_package(csvreader CONFIG REQUIRED)
endif()

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE csvreader::csvreader)
