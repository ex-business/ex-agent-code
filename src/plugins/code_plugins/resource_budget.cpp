#include "worker_session.h"
#ifdef Q_OS_MACOS
#include <libproc.h>
#elif defined(Q_OS_LINUX)
#include <QFile>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#include <psapi.h>
#include <windows.h>
#endif
namespace exagent::plugins {
quint64 workerMemory(qint64 pid) {
#ifdef Q_OS_MACOS
  proc_taskinfo info{};
  return proc_pidinfo(int(pid), PROC_PIDTASKINFO, 0, &info, sizeof(info)) ==
                 sizeof(info)
             ? info.pti_resident_size
             : 0;
#elif defined(Q_OS_LINUX)
  QFile file(QString("/proc/%1/statm").arg(pid));
  if (!file.open(QIODevice::ReadOnly))
    return 0;
  return file.readAll().split(' ').value(1).toULongLong() *
         quint64(sysconf(_SC_PAGESIZE));
#elif defined(Q_OS_WIN)
  auto handle = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE,
                            DWORD(pid));
  if (!handle)
    return 0;
  PROCESS_MEMORY_COUNTERS info{};
  bool ok = GetProcessMemoryInfo(handle, &info, sizeof(info));
  CloseHandle(handle);
  return ok ? info.WorkingSetSize : 0;
#else
  Q_UNUSED(pid)
  return 0;
#endif
}
} // namespace exagent::plugins
