# 资源前缀保持兼容，路径基准由宿主 src 目录提供。
qt_add_resources(ex_agent_chat ssh_bridge PREFIX "/ssh-workspace" BASE plugins/ssh_workspace FILES plugins/ssh_workspace/remote_host.py plugins/ssh_workspace/remote_deploy.py plugins/ssh_workspace/transfer_worker.py plugins/ssh_workspace/bridge.py plugins/ssh_workspace/remote_files.py)
