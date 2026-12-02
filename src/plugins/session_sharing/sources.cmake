# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/builtin.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/attachment_upload.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/attachment_upload.h"
    "${CMAKE_CURRENT_LIST_DIR}/shared_content.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/shared_content.h"
    "${CMAKE_CURRENT_LIST_DIR}/conversation_feed.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/conversation_feed.h"
    "${CMAKE_CURRENT_LIST_DIR}/audit_store.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/audit_store.h"
    "${CMAKE_CURRENT_LIST_DIR}/sharing_service.h"
    "${CMAKE_CURRENT_LIST_DIR}/sharing_service.cpp"
)
