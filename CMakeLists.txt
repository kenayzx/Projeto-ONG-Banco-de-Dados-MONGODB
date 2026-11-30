cmake_minimum_required(VERSION 3.15)
project(adocao C)

set(CMAKE_C_STANDARD 11)

find_package(mongoc CONFIG REQUIRED)
add_executable(adocao main.c)
target_link_libraries(adocao PRIVATE mongoc::mongoc)
if(MSVC)
    target_compile_options(adocao PRIVATE /utf-8)
endif()