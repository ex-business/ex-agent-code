# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/http_server.h"
    "${CMAKE_CURRENT_LIST_DIR}/http_server.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/mobile_service.h"
    "${CMAKE_CURRENT_LIST_DIR}/mobile_service.cpp"
)
