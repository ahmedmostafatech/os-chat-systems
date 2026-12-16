cmake_minimum_required(VERSION 3.16)
project(os_chat_systems LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

include(CTest)

add_library(common_headers INTERFACE)
target_include_directories(common_headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/common")

find_package(Threads REQUIRED)
add_subdirectory(shm)

add_subdirectory(socket)
add_subdirectory(gui)

if(BUILD_TESTING AND WIN32)
    add_subdirectory(tests)
endif()
