include("${CMAKE_SOURCE_DIR}/cmake/CalendarEngine.cmake")
add_library(ex_agent_domain INTERFACE)
target_include_directories(ex_agent_domain INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ex_agent_domain INTERFACE Qt6::Core)

add_subdirectory(agent)
add_library(ex_git_worktree STATIC plugins/git_worktree/git_worktree_provider.cpp plugins/git_worktree/git_worktree_resources.cpp)
target_link_libraries(ex_git_worktree PUBLIC ex_agent_domain Qt6::Concurrent)
qt_add_resources(ex_git_worktree "worktree_setup" PREFIX "/worktree-setup"
    BASE "plugins/git_worktree" FILES plugins/git_worktree/prepare_worktree.rb)

# 通信底座只依赖Core/Network，后台模式不创建GUI或加载QML。
qt_add_library(ex_agent_ipc STATIC
    domain/content/content_block.h
    domain/ipc/protocol.h
    infrastructure/ipc/rpc_channel.h infrastructure/ipc/rpc_channel.cpp
    plugins/workbench_control/control_cli.cpp plugins/workbench_control/control_cli.h
    application/services/local_service_process.h application/services/local_service_process.cpp
    application/services/content_block_store.h application/services/content_block_store.cpp
    application/services/content_block_adapters.h application/services/content_block_adapters.cpp

)
target_include_directories(ex_agent_ipc PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ex_agent_ipc PUBLIC Qt6::Core Qt6::Network)
target_compile_options(ex_agent_ipc PRIVATE -Wall -Wextra -Wpedantic)

qt_add_library(ex_agent_worker STATIC services/local/service_worker.h services/local/service_worker.cpp)
target_link_libraries(ex_agent_worker PUBLIC ex_agent_ipc ex_agent_runtime)

qt_add_library(ex_agent_chat STATIC)
file(GLOB calendar_vendor_licenses "${ex_libical_SOURCE_DIR}/LICENSES/*.txt")
qt_add_resources(ex_agent_chat calendar_vendor_licenses PREFIX "/automation/licenses/vendor" BASE "${ex_libical_SOURCE_DIR}/LICENSES" FILES ${calendar_vendor_licenses})
qt_add_resources(ex_agent_chat calendar_licenses PREFIX "/automation/licenses" BASE plugins/automation/licenses FILES plugins/automation/licenses/MPL-2.0.txt plugins/automation/licenses/libical-notice.txt)
target_include_directories(ex_agent_chat PRIVATE "${ex_libical_BINARY_DIR}/src" "${ex_libical_BINARY_DIR}/src/libical" "${ex_libical_SOURCE_DIR}/src/libical")
qt_add_resources(ex_agent_chat notebook_kernel PREFIX "/notebook" BASE plugins/workspace_viewers/notebook FILES plugins/workspace_viewers/notebook/kernel_bridge.py)
qt_add_resources(ex_agent_chat mobile_client PREFIX "/mobile" BASE "${CMAKE_SOURCE_DIR}/ui/mobile" FILES "${CMAKE_SOURCE_DIR}/ui/mobile/index.html" "${CMAKE_SOURCE_DIR}/ui/mobile/client.js" "${CMAKE_SOURCE_DIR}/ui/mobile/style.css" "${CMAKE_SOURCE_DIR}/ui/mobile/appearance.js" "${CMAKE_SOURCE_DIR}/ui/mobile/feed.js" "${CMAKE_SOURCE_DIR}/ui/mobile/content.js" "${CMAKE_SOURCE_DIR}/ui/mobile/attachments.js")
qt_add_resources(ex_agent_chat ssh_bridge PREFIX "/ssh-workspace" BASE plugins/ssh_workspace FILES plugins/ssh_workspace/remote_host.py plugins/ssh_workspace/remote_deploy.py plugins/ssh_workspace/transfer_worker.py plugins/ssh_workspace/bridge.py plugins/ssh_workspace/remote_files.py)
qt_add_resources(ex_agent_chat "terminal_hibernation" PREFIX "/terminal-hibernation"
    BASE "plugins/session_history" FILES plugins/session_history/pi_activity.mjs plugins/session_history/pi_hibernation.mjs)
qt_add_resources(ex_agent_chat "appearance_packs" PREFIX "/appearance" BASE plugins/appearance/packs
    FILES plugins/appearance/packs/design.json plugins/appearance/packs/midnight.json plugins/appearance/packs/paper.json plugins/appearance/packs/dark.json plugins/appearance/packs/en.json plugins/appearance/packs/light.json plugins/appearance/packs/zh-CN.json)
qt_add_resources(ex_agent_chat design_element_script PREFIX "/design-mode" BASE plugins/design_mode FILES plugins/design_mode/element_probe.js)
qt_add_qml_module(ex_agent_chat
    URI ExAgent.Chat
    VERSION 1.0
    DEPENDENCIES QtWebEngine
    SOURCES
        plugins/native_chat/session_native.cpp
        plugins/terminal_conversation/console_continuation.cpp plugins/terminal_conversation/reader_registry.cpp plugins/terminal_conversation/console_sync.cpp plugins/terminal_conversation/import_conversation.cpp plugins/terminal_conversation/jsonl_reader.cpp plugins/terminal_conversation/history_reader.cpp plugins/terminal_conversation/history_reader.h plugins/terminal_conversation/session_sync.cpp
        plugins/account_profiles/account_profiles.cpp plugins/account_profiles/account_profiles.h
        plugins/account_profiles/session_accounts.cpp plugins/account_profiles/account_commands.cpp plugins/account_profiles/account_commands.h
        plugins/diff_review/session_review.cpp
        plugins/session_mail/session_mail.cpp
        plugins/workbench_control/control_host.h plugins/workbench_control/control_host.cpp
        plugins/project_groups/group_lifecycle.cpp plugins/project_groups/group_lifecycle.h
        plugins/project_groups/group_service.cpp plugins/project_groups/group_service.h plugins/project_groups/group_scan.cpp plugins/project_groups/group_scan.h
        plugins/session_sharing/attachment_upload.cpp plugins/session_sharing/attachment_upload.h
        plugins/session_sharing/shared_content.cpp plugins/session_sharing/shared_content.h
        plugins/session_sharing/conversation_feed.cpp plugins/session_sharing/conversation_feed.h
        plugins/session_sharing/audit_store.cpp plugins/session_sharing/audit_store.h
        plugins/session_sharing/sharing_service.h plugins/session_sharing/sharing_service.cpp
        plugins/mobile_gateway/http_server.h plugins/mobile_gateway/http_server.cpp plugins/mobile_gateway/mobile_service.h plugins/mobile_gateway/mobile_service.cpp
        plugins/network_workers/network_service.h plugins/network_workers/network_service.cpp
        plugins/network_workers/receiver.cpp plugins/network_workers/scheduler.cpp
        plugins/network_workers/protocol.h plugins/network_workers/protocol.cpp
        plugins/network_workers/journal.h plugins/network_workers/journal.cpp
        plugins/network_workers/ssh_transport.h plugins/network_workers/ssh_transport.cpp
        plugins/network_workers/agent_bridge.cpp
        plugins/ssh_workspace/ssh_service.h plugins/ssh_workspace/ssh_service.cpp
        plugins/ssh_workspace/deployment.h plugins/ssh_workspace/deployment.cpp
        plugins/ssh_workspace/file_transfer.h plugins/ssh_workspace/file_transfer.cpp
        plugins/ssh_workspace/remote_workspace.h plugins/ssh_workspace/remote_workspace.cpp
        plugins/ssh_workspace/remote_peer.h plugins/ssh_workspace/remote_peer.cpp
        plugins/ssh_workspace/remote_agent_access.cpp
        plugins/local_bots/bot_service.h plugins/local_bots/bot_service.cpp
        plugins/local_bots/memory_store.h plugins/local_bots/memory_store.cpp
        plugins/local_bots/execution_router.h plugins/local_bots/execution_router.cpp
        plugins/local_bots/channel_service.h plugins/local_bots/channel_service.cpp
        plugins/code_plugins/git_acquisition.h plugins/code_plugins/git_acquisition.cpp
        plugins/code_plugins/acquisition.h plugins/code_plugins/acquisition.cpp
        plugins/code_plugins/package.h plugins/code_plugins/package.cpp
        plugins/code_plugins/script_worker.h plugins/code_plugins/script_worker.cpp
        plugins/code_plugins/worker_session.h plugins/code_plugins/worker_session.cpp
        plugins/code_plugins/ui_session.h plugins/code_plugins/ui_session.cpp
        plugins/code_plugins/resource_budget.cpp
        plugins/code_plugins/runtime.h plugins/code_plugins/runtime.cpp
        plugins/plugin_lifecycle/settings_contract.cpp plugins/plugin_lifecycle/settings_contract.h
        plugins/plugin_lifecycle/manifest.cpp plugins/plugin_lifecycle/plugin_manager.h plugins/plugin_lifecycle/plugin_manager.cpp
        plugins/workbench_control/core_commands.cpp plugins/workbench_control/skill_commands.cpp
        plugins/workbench_control/automation_service.h plugins/workbench_control/automation_service.cpp
        plugins/automation/run_state.h plugins/automation/calendar.h plugins/automation/calendar.cpp
        plugins/automation/background.h plugins/automation/background.cpp
        plugins/automation/commands.cpp plugins/automation/agent_control.cpp
        plugins/supervision/supervised_tasks.cpp plugins/supervision/exchange.cpp plugins/supervision/supervised_exchange.cpp
        plugins/task_links/remote/provider.h plugins/task_links/remote/provider.cpp
        plugins/task_links/remote/github_provider.cpp plugins/task_links/remote/linear_provider.cpp plugins/task_links/remote/jira_provider.cpp
        plugins/task_links/remote/task_remote.h plugins/task_links/remote/task_remote.cpp
        plugins/task_links/remote/review_draft.h plugins/task_links/remote/review_draft.cpp
        plugins/task_links/task_provider.cpp plugins/task_links/task_provider.h
        plugins/task_links/task_status.cpp plugins/task_links/task_status.h plugins/task_links/workspace_task_links.cpp
        plugins/git_changes/git_changes.h plugins/git_changes/git_changes.cpp
        plugins/git_changes/git_actions.h plugins/git_changes/git_actions.cpp
        plugins/git_changes/untracked_preview.cpp plugins/git_changes/git_read.cpp plugins/git_changes/revision_range.cpp
        plugins/workspace_viewers/workspace_preview.h plugins/workspace_viewers/workspace_preview.cpp
        plugins/workspace_viewers/markdown_positions.h plugins/workspace_viewers/markdown_positions.cpp
        plugins/workspace_viewers/image_codec.h plugins/workspace_viewers/image_codec.cpp
        plugins/workspace_viewers/image_monitor.h plugins/workspace_viewers/image_monitor.cpp
        plugins/workspace_viewers/viewer_registry.h plugins/workspace_viewers/viewer_registry.cpp
        plugins/workspace_viewers/viewer_data.h plugins/workspace_viewers/viewer_data.cpp
        plugins/workspace_viewers/structured/text_change.h plugins/workspace_viewers/structured/text_change.cpp
        plugins/workspace_viewers/table/table_document.h plugins/workspace_viewers/table/table_document.cpp
        plugins/workspace_viewers/notebook/notebook_document.h plugins/workspace_viewers/notebook/notebook_document.cpp
        plugins/workspace_viewers/notebook/notebook_kernel.h plugins/workspace_viewers/notebook/notebook_kernel.cpp
        plugins/workspace_viewers/pdf/pdf_search.h plugins/workspace_viewers/pdf/pdf_search.cpp
        plugins/workspace_viewers/pdf/pdf_annotations.h plugins/workspace_viewers/pdf/pdf_annotations.cpp
        plugins/workspace_viewers/html/plugin.cpp plugins/workspace_viewers/html/safe_web_profile.h plugins/workspace_viewers/html/safe_web_profile.cpp
        plugins/workspace_viewers/mermaid/plugin.cpp plugins/workspace_viewers/pdf/plugin.cpp
        plugins/workspace_viewers/table/plugin.cpp plugins/workspace_viewers/notebook/plugin.cpp
        plugins/workspace_editor/editor_document.h plugins/workspace_editor/editor_document.cpp
        plugins/workspace_editor/editor_page.h plugins/workspace_editor/editor_page.cpp
        plugins/workspace_editor/editor_view_document.h
        plugins/language_services/lsp_session.h plugins/language_services/lsp_session.cpp
        plugins/language_services/snippet.h plugins/language_services/snippet.cpp
        plugins/language_services/text_edits.h plugins/language_services/text_edits.cpp
        plugins/language_services/language_document.h plugins/language_services/language_document.cpp
        plugins/language_services/language_workspace.h plugins/language_services/language_workspace.cpp
        plugins/terminal_settings/terminal_preferences.h plugins/terminal_settings/terminal_preferences.cpp
        plugins/ui_configuration/chat_configuration.h plugins/ui_configuration/chat_configuration.cpp
        plugins/ui_configuration/editor_display_preferences.h plugins/ui_configuration/editor_display_preferences.cpp
        plugins/appearance/appearance_registry.h plugins/appearance/theme_catalog.h plugins/appearance/theme_catalog.cpp
        plugins/interactive_terminal/terminal_surface.h plugins/interactive_terminal/terminal_surface.cpp
        plugins/interactive_terminal/terminal_links.h plugins/interactive_terminal/terminal_links.cpp
        plugins/interactive_terminal/terminal_search.h plugins/interactive_terminal/terminal_search.cpp
        plugins/session_history/terminal_scrollback.h plugins/session_history/terminal_scrollback.cpp
        plugins/session_history/session_console.h plugins/session_history/session_console.cpp
        plugins/session_history/terminal_hibernation.cpp plugins/session_history/history_provider.cpp plugins/session_history/terminal_backend.cpp
        domain/project/project_catalog.h domain/project/project_catalog.cpp
        application/project/project_navigator.h application/project/project_navigator.cpp application/project/project_resources.cpp application/project/project_launch_config.cpp
        infrastructure/storage/conversation_image.h infrastructure/storage/conversation_image.cpp
        infrastructure/storage/conversation_attachment.h infrastructure/storage/conversation_attachment.cpp
        infrastructure/storage/history_migration.h infrastructure/storage/history_migration.cpp
        infrastructure/storage/project_repository.h infrastructure/storage/project_repository.cpp
        application/agent/history_context.h application/agent/history_context.cpp
        application/agent/agent_controller.h application/agent/agent_controller.cpp
        plugins/design_mode/design_probe.cpp plugins/design_mode/design_probe.h
        plugins/design_mode/design_selection.cpp plugins/design_mode/chat_design_selection.cpp
        plugins/workspace_browser/browser_catalog.h plugins/workspace_browser/browser_catalog.cpp
        plugins/global_navigation/navigation_guard.h
        plugins/global_navigation/quick_file_index.h plugins/global_navigation/quick_file_index.cpp
        plugins/global_navigation/notification_center.h plugins/global_navigation/notification_center.cpp
        plugins/agent_activity/workspace_activity.cpp plugins/agent_activity/terminal_activity.cpp
        application/chat/conversation_transfer.h application/chat/conversation_transfer.cpp
        application/chat/chat_controller.h application/chat/chat_controller.cpp
        application/services/internal_content_task.h application/services/internal_content_task.cpp
        application/services/media_file_exporter.h application/services/media_file_exporter.cpp
        application/services/media_catalog.h application/services/media_catalog.cpp
        application/services/media_content_task.h application/services/media_content_task.cpp
        infrastructure/storage/session_repository.h infrastructure/storage/session_repository.cpp
        infrastructure/storage/conversation_resource_repository.h infrastructure/storage/conversation_resource_repository.cpp
        presentation/blocks/block_window_model.h
        presentation/blocks/block_view_registry.h presentation/blocks/block_view_registry.cpp
        presentation/chat/activity_group_projection.h presentation/chat/activity_group_projection.cpp
        presentation/chat/message_list_model.h presentation/chat/message_list_model.cpp
        presentation/chat/session_list_model.h presentation/chat/session_list_model.cpp
        presentation/code/code_line_model.h presentation/code/code_line_model.cpp
        presentation/code/script_preview.h presentation/code/script_preview.cpp
        presentation/code/syntax_highlighter.h presentation/code/syntax_highlighter.cpp
        presentation/text/text_selection_rules.h presentation/text/text_selection_rules.cpp
        presentation/text/rich_text_preparation.h presentation/text/rich_text_preparation.cpp
        presentation/text/presentation_publish_queue.h presentation/text/presentation_publish_queue.cpp
        presentation/text/markdown_formatter.h presentation/text/markdown_formatter.cpp
        presentation/text/selection_scroll_clock.h presentation/text/selection_scroll_clock.cpp
        presentation/text/chat_selection_tracker.h presentation/text/chat_selection_tracker.cpp
        presentation/text/chat_selection_document.h presentation/text/chat_selection_document.cpp
        presentation/text/selection_coordinator.h presentation/text/selection_coordinator.cpp
        presentation/workspace/workspace_controller.h presentation/workspace/workspace_controller.cpp
)
target_sources(ex_agent_chat PRIVATE presentation/code/code_color_span.cpp)
option(EX_AGENT_GO_AST "使用 Go 语法树和 VS Code 主题渲染代码" OFF)
if(EX_AGENT_GO_AST)
    enable_language(C)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(TreeSitter REQUIRED IMPORTED_TARGET tree-sitter>=0.22)
    include(FetchContent)
    FetchContent_Declare(ex_go_grammar
        URL https://codeload.github.com/tree-sitter/tree-sitter-go/tar.gz/refs/tags/v0.23.4
        URL_HASH SHA256=967870d7d120e9b760e538aeb8331a72f70ffcca4f1eaf1e1dea5375886d25d2
        SOURCE_SUBDIR unused)
    FetchContent_MakeAvailable(ex_go_grammar)
    add_library(ex_go_parser STATIC "${ex_go_grammar_SOURCE_DIR}/src/parser.c")
    target_sources(ex_agent_chat PRIVATE presentation/code/go_ast_highlighter.cpp presentation/code/vscode_token_theme.cpp)
    target_link_libraries(ex_agent_chat PRIVATE PkgConfig::TreeSitter ex_go_parser)
    target_compile_definitions(ex_agent_chat PRIVATE EX_AGENT_GO_AST)
    qt_add_resources(ex_agent_chat code_themes PREFIX "/code-themes" BASE presentation/code/themes
        FILES presentation/code/themes/light.json presentation/code/themes/dark.json)
endif()
option(EX_AGENT_KDE_HIGHLIGHTING "使用 KDE 语法高亮渲染 Go、C 和 Bash 代码块" OFF)
if(EX_AGENT_KDE_HIGHLIGHTING)
    find_package(KF6SyntaxHighlighting CONFIG REQUIRED)
    target_sources(ex_agent_chat PRIVATE presentation/code/kde_code_highlighter.cpp)
    target_link_libraries(ex_agent_chat PUBLIC KF6::SyntaxHighlighting)
    target_compile_definitions(ex_agent_chat PUBLIC EX_AGENT_KDE_HIGHLIGHTING)
endif()
find_package(yaml-cpp CONFIG REQUIRED)
target_link_libraries(ex_agent_chat PRIVATE yaml-cpp::yaml-cpp)
target_link_libraries(ex_agent_chat PUBLIC ex_agent_domain ex_agent_ipc ex_agent_codex ex_agent_openai ex_agent_cli Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Concurrent Qt6::WebEngineQuick Qt6::Pdf Qt6::Svg)
target_include_directories(ex_agent_chat PRIVATE plugins/ui_configuration plugins/global_navigation plugins/workspace_browser plugins/design_mode)
target_include_directories(ex_agent_chat PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/plugins/task_links/remote" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/workspace_viewers/table" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/workspace_viewers/notebook" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/workspace_viewers/pdf" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/git_changes" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/workspace_viewers" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/workspace_editor" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/terminal_settings" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/appearance" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/interactive_terminal" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/session_history" "${CMAKE_CURRENT_SOURCE_DIR}/application/agent" "${CMAKE_CURRENT_SOURCE_DIR}/application/chat" "${CMAKE_CURRENT_SOURCE_DIR}/presentation/chat" "${CMAKE_CURRENT_SOURCE_DIR}/presentation/code")
if(APPLE)
    find_path(VTERM_INCLUDE_DIR vterm.h REQUIRED)
    find_file(VTERM_ARCHIVE libvterm.a PATH_SUFFIXES lib REQUIRED)
    target_include_directories(ex_agent_chat PRIVATE "${VTERM_INCLUDE_DIR}")
    target_link_libraries(ex_agent_chat PRIVATE "${VTERM_ARCHIVE}")
endif()
target_compile_options(ex_agent_chat PRIVATE -Wall -Wextra -Wpedantic)
target_include_directories(ex_agent_chat PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/plugins/task_links" "${CMAKE_CURRENT_SOURCE_DIR}/presentation/text")
target_include_directories(ex_agent_chat PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/presentation/workspace")

qt_add_executable(ex-agent-code MACOSX_BUNDLE app/main.cpp app/profiled_application.h app/disclosure_input_filter.h app/disclosure_input_filter.cpp app/scroll_diagnostics.h app/scroll_diagnostics.cpp app/pixel_scroll_filter.h app/pixel_scroll_filter.cpp)
target_sources(ex-agent-code PRIVATE plugins/computer_use/computer_cli.cpp plugins/computer_use/cua_provider.cpp plugins/computer_use/window_action.cpp)
target_link_libraries(ex-agent-code PRIVATE ex_git_worktree ex_agent_worker ex_agent_chat ex_agent_chatplugin Qt6::Quick Qt6::QuickControls2)
if(APPLE)
    target_sources(ex_agent_chat PRIVATE plugins/workspace_viewers/pdf/pdf_process.cpp platform/macos/word_boundaries.cpp platform/macos/activity_notifications.mm)
    set_source_files_properties(platform/macos/activity_notifications.mm plugins/workspace_viewers/pdf/pdf_export_macos.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(ex_agent_chat PRIVATE "-framework UserNotifications" "-framework AppKit")
    target_link_libraries(ex_agent_chat PRIVATE "-framework CoreFoundation" "-framework ImageIO" "-framework CoreGraphics")
    add_executable(ex-pdf-worker plugins/workspace_viewers/pdf/pdf_worker.cpp plugins/workspace_viewers/pdf/pdf_export_macos.mm)
    target_link_libraries(ex-pdf-worker PRIVATE Qt6::Core Qt6::Gui "-framework AppKit" "-framework PDFKit")
    set_target_properties(ex-pdf-worker PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:ex-agent-code>" BUILD_RPATH "@executable_path/../Frameworks" INSTALL_RPATH "@executable_path/../Frameworks")
    add_dependencies(ex-agent-code ex-pdf-worker)
    target_sources(ex-agent-code PRIVATE platform/macos/window_chrome.mm platform/macos/inactive_hover.mm platform/macos/drawable_timing.mm)
    target_link_libraries(ex-agent-code PRIVATE "-framework AppKit" "-framework QuartzCore")
endif()
set_target_properties(ex-agent-code PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Pini Agent"
    MACOSX_BUNDLE_ICON_FILE "pini.icns"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.exbusiness.agentcode"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)
install(TARGETS ex-agent-code BUNDLE DESTINATION . RUNTIME DESTINATION bin)
if(APPLE)
    # 先复制完整bundle，再安装辅助程序，避免bundle副本覆盖INSTALL_RPATH。
    install(TARGETS ex-pdf-worker RUNTIME DESTINATION "ex-agent-code.app/Contents/MacOS")
endif()

qt_add_resources(ex_agent_chat viewer_assets PREFIX "/workspace-viewers" BASE plugins/workspace_viewers/mermaid/assets FILES plugins/workspace_viewers/mermaid/assets/mermaid.js plugins/workspace_viewers/mermaid/assets/mermaid.js.LEGAL.txt plugins/workspace_viewers/mermaid/assets/LICENSE.txt plugins/workspace_viewers/mermaid/assets/THIRD_PARTY_NOTICES.txt plugins/workspace_viewers/mermaid/assets/provenance.json)

target_include_directories(ex_agent_chat PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/plugins/workspace_viewers/html)

target_link_libraries(ex_agent_chat PRIVATE ical)

if(WIN32)
 target_link_libraries(ex_agent_chat PRIVATE psapi)
endif()

# macOS 从 bundle 资源读取品牌图标；保持既有 bundle 标识和数据目录兼容。
if(APPLE)
    set(pini_icon "${CMAKE_SOURCE_DIR}/ui/ExAgent/App/assets/pini.icns")
    set_source_files_properties(${pini_icon} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(ex-agent-code PRIVATE ${pini_icon})
endif()
