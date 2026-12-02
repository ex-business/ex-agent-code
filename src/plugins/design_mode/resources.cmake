# 资源前缀保持兼容，路径基准由宿主 src 目录提供。
qt_add_resources(ex_agent_chat design_element_script PREFIX "/design-mode" BASE plugins/design_mode FILES plugins/design_mode/element_probe.js)
