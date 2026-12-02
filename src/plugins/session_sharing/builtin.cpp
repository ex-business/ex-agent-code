#include "sharing_service.h"
namespace exagent::builtin {
// 保留既有构造与 QObject 归属，不改变注册顺序或权限边界。
void install_session_sharing(control::Host &host) { new sharing::Service(host); }
}
