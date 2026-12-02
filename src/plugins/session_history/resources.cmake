# 资源前缀保持兼容，路径基准由宿主 src 目录提供。
qt_add_resources(ex_agent_chat "terminal_hibernation" PREFIX "/terminal-hibernation"
    BASE "plugins/session_history" FILES plugins/session_history/pi_activity.mjs plugins/session_history/pi_hibernation.mjs)
