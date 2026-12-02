# 资源前缀保持兼容，路径基准由宿主 src 目录提供。
qt_add_resources(ex_agent_chat calendar_licenses PREFIX "/automation/licenses" BASE plugins/automation/licenses FILES plugins/automation/licenses/MPL-2.0.txt plugins/automation/licenses/libical-notice.txt)
