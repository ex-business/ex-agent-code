#include "editor_display_preferences.h"
#include "domain/ipc/protocol.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
namespace exagent {
namespace {
QJsonObject defaults() { return {{"version",1},{"revision",0},{"fontSize",13},{"wrapMode",0}}; }
bool valid(const QJsonObject &data) {
    return data.size()==4 && data["version"]==1 &&
        ipc::integer(data["revision"],0,1000000000) &&
        ipc::integer(data["fontSize"],10,24) && ipc::integer(data["wrapMode"],0,1);
}
QJsonObject read(const QString &path) {
    QFile file(path);
    if(QFileInfo(path).isSymLink() || !file.open(QIODevice::ReadOnly)) return {};
    const auto bytes=file.read(4097);
    if(bytes.size()>4096 || file.error()!=QFileDevice::NoError) return {};
    return QJsonDocument::fromJson(bytes).object();
}
bool write(const QString &path,const QJsonObject &data) {
    if(QFileInfo(path).isSymLink()) return false;
    QSaveFile file(path);file.setDirectWriteFallback(false);
    const auto bytes=QJsonDocument(data).toJson();
    return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner|QFile::WriteOwner) && file.write(bytes)==bytes.size() && file.commit();
}
}
EditorDisplayPreferences::EditorDisplayPreferences(QObject *parent):QObject(parent),m_values(defaults()) {
    m_path=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/configuration/editor-display.json";
    if(!QFile::exists(m_path) && QDir().mkpath(QFileInfo(m_path).absolutePath())) {
        QLockFile lock(m_path+".lock");
        if(lock.tryLock(0) && !QFile::exists(m_path)) write(m_path,m_values);
    }
    reload();
    auto *timer=new QTimer(this);timer->setInterval(1000);
    connect(timer,&QTimer::timeout,this,&EditorDisplayPreferences::reload);timer->start();
}
void EditorDisplayPreferences::reload() {
    const auto data=read(m_path);
    if(!valid(data)) {
        m_valid=false;
        const auto error=QStringLiteral("编辑器显示配置无法读取，已保留上次有效设置。");
        if(m_error!=error){m_error=error;emit changed();}
        return;
    }
    const bool recovered=!m_valid;m_valid=true;
    if(recovered)m_error.clear();
    if(data!=m_values){emit changing();m_values=data;emit changed();}
    else if(recovered)emit changed();
}
QString EditorDisplayPreferences::save(int fontSize,int wrapMode,int expectedRevision) {
    auto next=m_values;next["fontSize"]=fontSize;next["wrapMode"]=wrapMode;
    if(!valid(next))return QStringLiteral("编辑器字号或换行方式超出允许范围。");
    QLockFile lock(m_path+".lock");
    if(!lock.tryLock(0))return QStringLiteral("编辑器显示配置正在保存，请稍后重试。");
    const auto disk=read(m_path);
    if(!m_valid || !valid(disk))return QStringLiteral("编辑器显示配置不可写，原数据保留。");
    // 用磁盘和内存修订号共同防止多窗口旧草稿覆盖新配置。
    if(expectedRevision!=disk["revision"].toInt() || expectedRevision!=m_values["revision"].toInt() || expectedRevision>=1000000000)
        return QStringLiteral("编辑器显示配置已变化，请重新打开设置。");
    next["revision"]=expectedRevision+1;
    if(!write(m_path,next))return QStringLiteral("编辑器显示配置保存失败，原数据保留。");
    emit changing();m_values=next;m_error.clear();emit changed();return {};
}
}

#include <QTextDocument>
#include <QTextOption>
#include <QFontMetricsF>
namespace exagent {
qreal EditorDisplayFormat::apply(QQuickTextDocument *view,const QFont &font) {
    const auto tabWidth=QFontMetricsF(font).horizontalAdvance(QLatin1Char(' '))*4;
    if(!view || !view->textDocument())return tabWidth;
    auto *document=view->textDocument();
    const bool modified=document->isModified();
    // 默认字体和Tab仅改变排版，不能使干净文档变成待保存文件，也不重建撤销栈。
    if(document->defaultFont()!=font)document->setDefaultFont(font);
    auto options=document->defaultTextOption();
    if(options.tabStopDistance()!=tabWidth){options.setTabStopDistance(tabWidth);document->setDefaultTextOption(options);}
    document->setModified(modified);
    return tabWidth;
}
}
