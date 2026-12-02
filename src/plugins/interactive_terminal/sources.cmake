# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/terminal_surface.h"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_surface.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_links.h"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_links.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_search.h"
    "${CMAKE_CURRENT_LIST_DIR}/terminal_search.cpp"
)
