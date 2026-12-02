# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/design_probe.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/design_probe.h"
    "${CMAKE_CURRENT_LIST_DIR}/design_selection.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/chat_design_selection.cpp"
)
