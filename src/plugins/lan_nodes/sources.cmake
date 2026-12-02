# 节点托管、发现与TLS传输作为独立内置插件，复用有界HTTP解析器与协作协议。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/node_lifecycle.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/http_worker.h" "${CMAKE_CURRENT_LIST_DIR}/http_worker.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/node_protocol.h" "${CMAKE_CURRENT_LIST_DIR}/node_protocol.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/node_store.h" "${CMAKE_CURRENT_LIST_DIR}/node_store.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/node_service.h" "${CMAKE_CURRENT_LIST_DIR}/node_service.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/node_server.cpp" "${CMAKE_CURRENT_LIST_DIR}/node_client.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/node_discovery.cpp" "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
)
