# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/completion_edit.h"
    "${CMAKE_CURRENT_LIST_DIR}/completion_edit.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/snippet_context.h"
    "${CMAKE_CURRENT_LIST_DIR}/snippet_context.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/lsp_session.h"
    "${CMAKE_CURRENT_LIST_DIR}/lsp_session.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/snippet.h"
    "${CMAKE_CURRENT_LIST_DIR}/snippet.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/text_edits.h"
    "${CMAKE_CURRENT_LIST_DIR}/text_edits.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/language_document.h"
    "${CMAKE_CURRENT_LIST_DIR}/language_document.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/language_workspace.h"
    "${CMAKE_CURRENT_LIST_DIR}/language_workspace.cpp"
)
