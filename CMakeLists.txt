cmake_minimum_required(VERSION 3.16)

project(InferServer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
find_package(CURL REQUIRED)

add_executable(server src/server.cpp)

target_compile_options(server PRIVATE -Wall -Wextra)

target_link_libraries(server PRIVATE
    Threads::Threads
    CURL::libcurl
)