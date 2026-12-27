cmake_minimum_required(VERSION 4.4)
project(wyszukiwarka)

set(CMAKE_CXX_STANDARD 20)

include(FetchContent)

include_directories(.)

add_executable(wyszukiwarka
        main.cpp
        main.h)

target_include_directories(wyszukiwarka PRIVATE
        third_party/utfcpp/source
)

include(CTest)

if(BUILD_TESTING)
    add_executable(search_engine_tests
            tests/search_tests.cpp)

    target_include_directories(search_engine_tests PRIVATE
            third_party/utfcpp/source
    )

    add_test(NAME search_engine_behavior COMMAND search_engine_tests)
endif()