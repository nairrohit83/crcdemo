cmake_minimum_required(VERSION 3.10)

project(crc_server)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(crc_server src/main.cpp)

target_include_directories(crc_server PUBLIC 
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/websocketpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/nlohmann/include"
    "/usr/include"
)

target_link_libraries(crc_server PRIVATE Threads::Threads)

target_compile_definitions(crc_server PRIVATE ASIO_STANDALONE)
target_compile_options(crc_server PRIVATE -Wall -Wextra -Wpedantic)