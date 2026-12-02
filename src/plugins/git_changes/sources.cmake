# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/git_changes.h"
    "${CMAKE_CURRENT_LIST_DIR}/git_changes.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/git_actions.h"
    "${CMAKE_CURRENT_LIST_DIR}/git_actions.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/untracked_preview.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/git_read.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/revision_range.cpp"
)
