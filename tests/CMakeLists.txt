add_executable(chat_socket_test socket_backend_test.cpp ../gui/chatClient.cpp)
target_include_directories(chat_socket_test PRIVATE "${PROJECT_SOURCE_DIR}/gui")
target_link_libraries(chat_socket_test PRIVATE socket_backend)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME socket_integration
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run_socket_integration.py"
                --server "$<TARGET_FILE:chat_socket_server>"
                --cli "$<TARGET_FILE:chat_socket_cli>"
                --client "$<TARGET_FILE:chat_socket_test>"
                --gui "$<TARGET_FILE:chat_gui>")
    set_tests_properties(socket_integration PROPERTIES TIMEOUT 90)
endif()

add_test(NAME shm_auto_test COMMAND chat_shm_cli --auto-test)
set_tests_properties(shm_auto_test PROPERTIES TIMEOUT 20)
