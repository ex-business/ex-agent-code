# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/console_continuation.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/reader_registry.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/console_sync.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/import_conversation.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/jsonl_reader.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/history_reader.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/history_reader.h"
    "${CMAKE_CURRENT_LIST_DIR}/session_sync.cpp"
)
