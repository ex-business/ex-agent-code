# 资源前缀保持兼容，路径基准由宿主 src 目录提供。
qt_add_resources(ex_agent_chat notebook_kernel PREFIX "/notebook" BASE plugins/workspace_viewers/notebook FILES plugins/workspace_viewers/notebook/kernel_bridge.py)
