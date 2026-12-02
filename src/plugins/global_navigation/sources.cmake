# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/navigation_guard.h"
    "${CMAKE_CURRENT_LIST_DIR}/quick_file_index.h"
    "${CMAKE_CURRENT_LIST_DIR}/quick_file_index.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/notification_center.h"
    "${CMAKE_CURRENT_LIST_DIR}/notification_center.cpp"
)
