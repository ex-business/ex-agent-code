#pragma once
namespace exagent::control { class Host; }
namespace exagent::builtin {
// 按历史顺序安装内置服务；宿主负责通信，插件负责注册自身能力。
void installHostPlugins(control::Host &host);
}
