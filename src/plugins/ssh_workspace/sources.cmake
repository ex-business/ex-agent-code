# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/ssh_service.h"
    "${CMAKE_CURRENT_LIST_DIR}/ssh_service.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/deployment.h"
    "${CMAKE_CURRENT_LIST_DIR}/deployment.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/file_transfer.h"
    "${CMAKE_CURRENT_LIST_DIR}/file_transfer.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/remote_workspace.h"
    "${CMAKE_CURRENT_LIST_DIR}/remote_workspace.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/remote_peer.h"
    "${CMAKE_CURRENT_LIST_DIR}/remote_peer.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/remote_agent_access.cpp"
)
