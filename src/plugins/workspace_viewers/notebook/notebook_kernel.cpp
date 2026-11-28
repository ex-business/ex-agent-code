#include "notebook_kernel.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
namespace exagent {
NotebookKernel::NotebookKernel(QString directory, QObject *parent)
    : QObject(parent), m_directory(std::move(directory)) {
  QSettings settings;
  m_python = settings
                 .value("notebook/python",
                        QStandardPaths::findExecutable(
                            "python3", {"/opt/homebrew/bin", "/usr/local/bin",
                                        "/usr/bin"}))
                 .toString();
  m_name = settings.value("notebook/kernel", "python3").toString();
  m_startTimeout.setSingleShot(true);
  m_startTimeout.setInterval(30000);
  connect(&m_startTimeout, &QTimer::timeout, this, [this] {
    fail(QStringLiteral("内核启动超时，请检查Python依赖和内核名称。"));
    m_process.terminate();
  });
  connect(&m_process, &QProcess::readyReadStandardOutput, this,
          &NotebookKernel::receive);
  connect(&m_process, &QProcess::readyReadStandardError, this,
          [this] { m_process.readAllStandardError(); });
  connect(&m_process, &QProcess::errorOccurred, this,
          [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
              fail(QStringLiteral("无法启动Python内核桥，请检查可执行文件。"));
          });
  connect(&m_process, &QProcess::finished, this,
          [this](int code, QProcess::ExitStatus status) {
            m_startTimeout.stop();
            m_kernelPid = 0;
            if (m_state != Failed) {
              if ((m_state == Busy || m_state == Starting || m_state == Idle) &&
                  (code != 0 || status == QProcess::CrashExit)) {
                m_error = QStringLiteral("内核桥意外退出，未完成输出已保留。");
                m_state = Failed;
              } else
                m_state = Off;
            }
            emit changed();
          });
}
NotebookKernel::~NotebookKernel() {
  if (m_process.state() != QProcess::NotRunning) {
    shutdown();
    if (!m_process.waitForFinished(1500)) {
      m_process.terminate();
      if (!m_process.waitForFinished(800)) {
        m_process.kill();
        m_process.waitForFinished(300);
      }
    }
  }
}
bool NotebookKernel::configure(const QString &python, const QString &name) {
  if (m_process.state() != QProcess::NotRunning) {
    m_error = QStringLiteral("请先停止内核，再修改连接配置。");
    emit changed();
    return false;
  }
  if (!QFileInfo(python).isAbsolute() || !QFileInfo(python).isExecutable() ||
      !QFileInfo(python).isFile() ||
      !QRegularExpression("^[A-Za-z0-9._-]{1,64}$").match(name).hasMatch()) {
    m_error = QStringLiteral("Python路径或内核名称无效。");
    emit changed();
    return false;
  }
  m_python = python;
  m_name = name;
  m_error.clear();
  QSettings s;
  s.setValue("notebook/python", python);
  s.setValue("notebook/kernel", name);
  emit changed();
  return true;
}
bool NotebookKernel::start() {
  if (m_process.state() != QProcess::NotRunning)
    return m_state == Idle;
  if (!configure(m_python, m_name))
    return false;
  QFile script(":/notebook/kernel_bridge.py");
  if (!script.open(QIODevice::ReadOnly)) {
    fail(QStringLiteral("内核桥资源不可读取。"));
    return false;
  }
  m_input.clear();
  m_error.clear();
  m_state = Starting;
  emit changed();
  // 隔离导入路径，防止工作区同名模块在连接阶段冒充jupyter_client。
  m_process.setProgram(m_python);
  m_process.setArguments({"-I", "-u", "-c", QString::fromUtf8(script.readAll()),
                          "--cwd", m_directory, "--kernel", m_name});
  m_process.setWorkingDirectory(m_directory);
  m_process.start();
  m_startTimeout.start();
  return true;
}
void NotebookKernel::send(const QJsonObject &value) {
  if (m_process.state() == QProcess::Running &&
      m_process.bytesToWrite() < 2 * 1024 * 1024)
    m_process.write(QJsonDocument(value).toJson(QJsonDocument::Compact) + '\n');
  else
    fail(QStringLiteral("内核通道不可写或发送队列已满。"));
}
quint64 NotebookKernel::execute(const QString &code) {
  if (m_state != Idle || code.size() > 262144)
    return 0;
  m_run = ++m_sequence;
  m_state = Busy;
  m_error.clear();
  emit changed();
  send({{"op", "execute"}, {"id", qint64(m_run)}, {"code", code}});
  return m_run;
}
void NotebookKernel::interrupt() {
  if (m_state == Busy)
    send({{"op", "interrupt"}});
}
void NotebookKernel::restart() {
  if (m_state != Idle)
    return;
  m_state = Starting;
  emit changed();
  send({{"op", "restart"}});
  m_startTimeout.start();
}
void NotebookKernel::shutdown() {
  if (m_process.state() == QProcess::Running) {
    m_state = Stopping;
    emit changed();
    send({{"op", "shutdown"}});
  } else if (m_process.state() == QProcess::Starting)
    m_process.terminate();
}
void NotebookKernel::fail(QString message) {
  m_startTimeout.stop();
  m_error = std::move(message);
  m_state = Failed;
  emit changed();
  if (m_process.state() == QProcess::Running)
    m_process.terminate();
}
void NotebookKernel::receive() {
  m_input += m_process.readAllStandardOutput();
  if (m_input.size() > 8 * 1024 * 1024) {
    fail(QStringLiteral("内核响应超过容量限制。"));
    m_process.terminate();
    return;
  }
  while (m_input.contains('\n')) {
    const auto end = m_input.indexOf('\n');
    const auto line = m_input.left(end);
    m_input.remove(0, end + 1);
    QJsonParseError parse;
    const auto value = QJsonDocument::fromJson(line, &parse).object();
    if (parse.error != QJsonParseError::NoError) {
      fail(QStringLiteral("内核响应格式无效。"));
      m_process.terminate();
      return;
    }
    const int type = value.value("type").toInt();
    if (type == 1) {
      const int state = value.value("state").toInt(-1);
      if (state == Off || state == Starting || state == Idle) {
        if (value.contains("pid"))
          m_kernelPid = value.value("pid").toInteger();
        if (m_state != Failed && m_state != Stopping)
          m_state = state;
        if (state == Idle)
          m_startTimeout.stop();
        emit changed();
      }
    } else if (type == 2 && quint64(value.value("id").toInteger()) == m_run)
      emit output(m_run, value.value("output").toObject(),
                  value.value("clear").toBool());
    else if (type == 3 && quint64(value.value("id").toInteger()) == m_run)
      emit finished(m_run, value.value("execution_count").toInt());
    else if (type == 4 && m_state != Stopping)
      fail(value.value("message").toString().left(1200));
  }
}
} // namespace exagent
