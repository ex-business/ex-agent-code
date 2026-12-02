# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/network_service.h"
    "${CMAKE_CURRENT_LIST_DIR}/network_service.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/receiver.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/scheduler.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/protocol.h"
    "${CMAKE_CURRENT_LIST_DIR}/protocol.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/journal.h"
    "${CMAKE_CURRENT_LIST_DIR}/journal.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/ssh_transport.h"
    "${CMAKE_CURRENT_LIST_DIR}/ssh_transport.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/agent_bridge.cpp"
)
