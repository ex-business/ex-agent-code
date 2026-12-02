# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/builtin_catalog.h"
    "${CMAKE_CURRENT_LIST_DIR}/builtin_catalog.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/settings_contract.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/settings_contract.h"
    "${CMAKE_CURRENT_LIST_DIR}/manifest.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/plugin_manager.h"
    "${CMAKE_CURRENT_LIST_DIR}/plugin_manager.cpp"
)
