# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/terminal_scrollback.h"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_scrollback.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/session_console.h"
    "${CMAKE_CURRENT_LIST_DIR}/session_console.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_hibernation.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/history_provider.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_backend.cpp"
)
