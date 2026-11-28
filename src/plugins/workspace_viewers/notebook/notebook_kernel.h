#pragma once
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
namespace exagent {
class NotebookKernel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("由Notebook文档创建")
  Q_PROPERTY(int state READ state NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QString python READ python NOTIFY changed)
  Q_PROPERTY(QString kernelName READ kernelName NOTIFY changed)
  Q_PROPERTY(qint64 kernelProcessId READ kernelProcessId NOTIFY changed)
  Q_PROPERTY(qint64 processId READ processId NOTIFY changed)
public:
  enum State {
    Off = 0,
    Starting = 1,
    Idle = 2,
    Busy = 3,
    Failed = 4,
    Stopping = 5
  };
  Q_ENUM(State)
  explicit NotebookKernel(QString directory, QObject *parent = nullptr);
  ~NotebookKernel() override;
  int state() const { return m_state; }
  QString error() const { return m_error; }
  QString python() const { return m_python; }
  QString kernelName() const { return m_name; }
  qint64 kernelProcessId() const { return m_kernelPid; }
  qint64 processId() const { return m_process.processId(); }
  bool active() const {
    return m_state == Starting || m_state == Busy || m_state == Stopping;
  }
  Q_INVOKABLE bool configure(const QString &python, const QString &name);
  Q_INVOKABLE bool start();
  Q_INVOKABLE void interrupt();
  Q_INVOKABLE void restart();
  Q_INVOKABLE void shutdown();
  quint64 execute(const QString &code);
signals:
  void changed();
  void output(quint64 run, const QJsonObject &output, bool clear);
  void finished(quint64 run, int executionCount);

private:
  void send(const QJsonObject &command);
  void receive();
  void fail(QString error);
  QProcess m_process;
  QTimer m_startTimeout;
  QByteArray m_input;
  QString m_directory, m_python, m_name, m_error;
  qint64 m_kernelPid = 0;
  int m_state = Off;
  quint64 m_sequence = 0, m_run = 0;
};
} // namespace exagent
