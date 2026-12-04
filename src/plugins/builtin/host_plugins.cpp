#include "host_plugins.h"
namespace exagent::builtin {
void install_local_bots(control::Host &host);
void install_ssh_workspace(control::Host &host);
void install_project_groups(control::Host &host);
void install_mobile_gateway(control::Host &host);
void install_session_sharing(control::Host &host);
void install_plugin_lifecycle(control::Host &host);
void install_team_directory(control::Host &host);
void install_lan_nodes(control::Host &host);
void install_model_gateway(control::Host &host);
void install_acp_agent(control::Host &host);
void installHostPlugins(control::Host &host)
{
    // 注册顺序沿用旧 Host，避免插件构造时依赖前序命令的行为变化。
    install_local_bots(host);
    install_ssh_workspace(host);
    install_project_groups(host);
    install_mobile_gateway(host);
    install_session_sharing(host);
    install_plugin_lifecycle(host);
    install_team_directory(host);
    install_lan_nodes(host);
    install_model_gateway(host);
    install_acp_agent(host);
}
}
