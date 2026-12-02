# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/editor_document.h"
    "${CMAKE_CURRENT_LIST_DIR}/editor_document.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/editor_page.h"
    "${CMAKE_CURRENT_LIST_DIR}/editor_page.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/editor_view_document.h"
)
