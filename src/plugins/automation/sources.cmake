# 内置插件自行维护源码贡献；宿主保留 QML 类型注册以兼容既有 URI。
list(APPEND EX_BUILTIN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/run_state.h"
    "${CMAKE_CURRENT_LIST_DIR}/calendar.h"
    "${CMAKE_CURRENT_LIST_DIR}/calendar.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/background.h"
    "${CMAKE_CURRENT_LIST_DIR}/background.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/commands.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/agent_control.cpp"
)
