#include "node_service.h"
namespace exagent::builtin {
void install_lan_nodes(control::Host &host) { new lan::Service(host); }
} // namespace exagent::builtin
