# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/bot_service.h"
    "${CMAKE_CURRENT_LIST_DIR}/bot_service.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/memory_store.h"
    "${CMAKE_CURRENT_LIST_DIR}/memory_store.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/execution_router.h"
    "${CMAKE_CURRENT_LIST_DIR}/execution_router.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/channel_service.h"
    "${CMAKE_CURRENT_LIST_DIR}/channel_service.cpp"
)
