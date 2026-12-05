# Pini Agent 架构设计

> 架构内容按源码基线 `39446f2` 核对，品牌名称和图标说明更新至 `d721576`。Pini Agent 是新品牌名称；显示名称已更新为 Pini Agent；QML 模块、构建目标、Bundle ID 和存储标识仍保持兼容。

## 产品结构

项目是主入口。业务组织为“项目 → 需求 → 任务 → 执行”；工作区／Git 工作树提供执行目录，会话承载讨论与执行记录。团队角色关联模型、技能和访问范围，不用会话替代项目或任务。文件、代码、终端及工具围绕当前项目工作，既有记录和草稿保留。

官网介绍与截图位于仓库 README。截图是本地官网预览，不是桌面 UI，网站的模型选择与模拟运行不代表真实 Agent 调用。

## 分层与依赖

```mermaid
flowchart TD
  UI[Qt Quick 项目工作台] --> P[Presentation 展示适配]
  P --> A[Application 用例与调度]
  A --> D[Domain 领域契约]
  A --> I[Infrastructure 存储与 IPC]
  A --> PL[Plugins 功能模块]
  PL --> R[Agent Runtime 执行契约]
  R --> C[Codex / OpenAI / Pi / Claude 适配]
  I --> W[独立服务与 worker]
```

| 目录 | 实际职责 |
|---|---|
| `ui/ExAgent/App` | QML 窗口、导航、项目工作台、设置及内容控件 |
| `src/presentation` | 文本、代码、内容块及工作区的展示适配 |
| `src/application` | 项目、会话、Agent、后台服务的用例编排 |
| `src/domain` | 项目目录、会话、内容块、Agent 与 IPC 契约 |
| `src/infrastructure` | 本地资源存储、迁移与 RPC 通道 |
| `src/agent` | 运行契约、执行注册与各 Agent 协议适配 |
| `src/plugins` | 工作树、终端、编辑器、查看器、共享、SSH、Bot 等功能模块 |
| `src/platform/macos` | macOS 窗口、光标与 Metal 诊断等平台适配 |

依赖方向以现有 CMake 为准。当前插件既有编译进宿主的模块，也有独立 JS worker 扩展，不能把全部 `plugins` 目录宣称为可动态加载插件。

## 进程与通信

宿主负责交互、窗口和展示；Agent、Shell、语言服务器、远程桥接及部分插件使用独立进程。GUI、场景同步和渲染线程仍遵守 Qt Quick 的线程模型，不等同于完全独立于 GUI 的原生动画引擎。

本地通信契约位于 `src/domain/ipc/protocol.h`，RPC 实现在 `src/infrastructure/ipc`。当前协议版本 1：单帧最多 1 MiB、队列最多 4 MiB、待响应请求最多 64、事件窗口 32、重放历史 128。后续改动必须同时核对生产者、消费者、断线恢复与限流，不能只修改一端。

远程 SSH、共享和网络 worker 保留各自协议，不能视为同一个本地 IPC 端口。关键业务状态沿用各领域的数字枚举，不混用状态值。

## 项目与会话资源

`ProjectRepository` 使用 `project-index.json` 索引项目、工作区及会话；会话目录为：

```text
<data-root>/
├── project-index.json
├── project-index.lock
└── projects/<SHA-256(projectId)>/
    └── conversations/<SHA-256(sessionId)>/
```

摘要用于路径安全，业务 ID 原样保存在记录中。历史快照由现有 `sessions.json`／`history-N.json` 机制管理；消息附件由资源仓库处理，禁止把开发机绝对路径当作可分发资源。

索引单写者锁防止两个宿主同时修改同一目录；保存先写会话再发布索引。新品牌不能直接更换组织名、应用名或数据根目录，否则会使旧会话看似丢失。迁移需另行设计兼容与恢复流程。

## 功能模块边界

| 模块组 | 源码 |
|---|---|
| 工作树与项目组 | `git_worktree`、`project_groups` |
| 编辑与语言服务 | `workspace_editor`、`language_services` |
| 终端与续接 | `interactive_terminal`、`terminal_settings`、`terminal_conversation` |
| 文件查看 | `workspace_viewers`、`workspace_browser` |
| Git 与任务 | `git_changes`、`diff_review`、`task_links` |
| Agent 与账号 | `native_chat`、`session_history`、`account_profiles`、`agent_activity` |
| 协作与远程 | `session_sharing`、`session_mail`、`network_workers`、`ssh_workspace`、`mobile_gateway` |
| 自动任务 | `automation`、`supervision`、`local_bots` |
| 配置与扩展 | `appearance`、`ui_configuration`、`plugin_lifecycle`、`code_plugins` |

模块存在不等于所有第三方平台与物理跨机验收已完成；各项结论必须注明验收环境。

## 渲染与性能边界

沿用 Qt Quick 富文本、代码展示和内容块组件。后台准备与限额发布减少 GUI 一次性工作；滚动、选区、阅读锚点和组件复用必须一起核对。整体 30ms 与局部闪烁尚无完整达标结论，不因一次构建或静态检查宣称解决。

## 维护要求

变更依赖、协议、目录、状态、插件边界、资源布局或默认行为时，同步修改本文；使用入口变化同步修改 [使用说明](USAGE.md)，每次记录在 [更新记录](CHANGELOG.md)。文档写清已实现、已验证和待验证，不记录密钥或账号凭据。

【合规性待确认】指定 Confluence 开发规范正文尚未成功读取，本文不代表已完成该来源的全文核对。
