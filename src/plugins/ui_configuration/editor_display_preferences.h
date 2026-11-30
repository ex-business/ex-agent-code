#pragma once
#include <QObject>
#include <QJsonObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
namespace exagent {
// 编辑显示独立于文件内容、语言服务和终端设置，默认保持原来的13px及不换行。
class EditorDisplayPreferences final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit EditorDisplayPreferences(QObject *parent=nullptr);
    QVariantMap values() const { return m_values.toVariantMap(); }
    QString error() const { return m_error; }
    Q_INVOKABLE QString save(int fontSize, int wrapMode, int expectedRevision);
    Q_INVOKABLE void reload();
signals:
    void changing();
    void changed();
private:
    QString m_path, m_error;
    QJsonObject m_values;
    bool m_valid=false;
};
}

#include <QFont>
#include <QQuickTextDocument>
namespace exagent {
// 外部QTextDocument挂载后显式同步显示字体，独立于配置存储。
class EditorDisplayFormat final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit EditorDisplayFormat(QObject *parent=nullptr):QObject(parent){}
    Q_INVOKABLE qreal apply(QQuickTextDocument *view,const QFont &font);
};
}
