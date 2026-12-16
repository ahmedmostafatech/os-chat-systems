if(NOT WIN32)
    return()
endif()

add_library(socket_backend STATIC SocketBackend.cpp socket_protocol.cpp)
target_include_directories(socket_backend PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(socket_backend PUBLIC common_headers Threads::Threads ws2_32)
target_compile_definitions(socket_backend PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(chat_socket_server server.cpp)
target_link_libraries(chat_socket_server PRIVATE socket_backend)
target_compile_definitions(chat_socket_server PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(chat_socket_cli client.cpp)
target_link_libraries(chat_socket_cli PRIVATE socket_backend)
target_compile_definitions(chat_socket_cli PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
