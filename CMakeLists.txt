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