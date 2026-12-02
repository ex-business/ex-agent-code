#include "plugins/account_profiles/account_profiles.h"
#include "plugins/workbench_control/control_host.h"
#include <QJsonArray>
namespace exagent::builtin {
void install_model_gateway(control::Host &host) {
  host.add("models.providers", {}, [](const QJsonObject &, QString *) {
    return QJsonObject{
        {"items",
         QJsonArray{
             QJsonObject{
                 {"id", "google"},
                 {"baseUrl",
                  "https://generativelanguage.googleapis.com/v1beta/openai/"},
                 {"protocol", 1}},
             QJsonObject{{"id", "xai"},
                         {"baseUrl", "https://api.x.ai/v1/"},
                         {"protocol", 1}},
             QJsonObject{{"id", "custom"}, {"protocol", 1}}}}};
  });
  host.add("models.create", {"name", "credentialFile", "model", "gateway"},
           [&host](const QJsonObject &p, QString *error) {
             auto *profiles = qobject_cast<accounts::Profiles *>(
                 host.chat.agent()->accountProfiles());
             const auto id = profiles->createGateway(
                 p["name"].toString(), p["credentialFile"].toString(),
                 p["model"].toString(), p["gateway"].toObject().toVariantMap());
             if (id.isEmpty())
               *error = profiles->error();
             return QJsonObject{{"id", id}};
           });
}
} // namespace exagent::builtin
