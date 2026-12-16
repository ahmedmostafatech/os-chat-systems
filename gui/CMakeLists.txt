if(NOT WIN32)
    return()
endif()

add_library(chat_imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp
    third_party/imgui/backends/imgui_impl_dx11.cpp
)
target_include_directories(chat_imgui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
target_link_libraries(chat_imgui PRIVATE d3dcompiler dwmapi gdi32 imm32)

add_executable(chat_gui WIN32
    main.cpp
    chatClient.cpp
    screens/modeScreen.cpp
    screens/chatScreen.cpp
)
target_link_libraries(chat_gui PRIVATE shm_core socket_backend chat_imgui d3d11 dxgi)
