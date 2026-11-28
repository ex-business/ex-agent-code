#pragma once
#include <QJsonObject>
namespace exagent::plugins {
QString manifestHash(const QJsonObject &);
QString packageDirectory(const QString &hash);
bool freezePackage(const QString &source, const QJsonObject &manifest,
                   QString *error);
QByteArray packageFile(const QJsonObject &, const QString &path,
                       QString *error);
bool packageAvailable(const QJsonObject &, QString *error);
} // namespace exagent::plugins
