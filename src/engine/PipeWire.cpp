// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/PipeWire.h"

#include <QtGlobal>

#ifdef Q_OS_LINUX
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace chobi {

#ifdef Q_OS_LINUX
namespace {

constexpr const char* kPlugins = "SPA_PLUGIN_DIR";
constexpr const char* kNoPlugins = "/dev/null/chobi";  // can't exist
constexpr const char* kLog = "PIPEWIRE_DEBUG";

// The socket file alone says nothing: it stays behind when PipeWire crashes.
bool answers(const QByteArray& socketPath) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (socketPath.size() >= static_cast<qsizetype>(sizeof address.sun_path)) return false;
  qstrncpy(address.sun_path, socketPath.constData(), sizeof address.sun_path);
  const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (fd < 0) return true;  // can't tell
  const bool connected = connect(fd, reinterpret_cast<const sockaddr*>(&address),
                                 sizeof address) == 0 ||
                         errno == EAGAIN;  // it is there, but busy
  close(fd);
  return connected;
}

}  // namespace

void avoidMissingPipeWire(const QByteArray& systemFolder) {
  // From the Chobi that started this one, after an update. PipeWire may run by now.
  if (qgetenv(kPlugins) == kNoPlugins) {
    qunsetenv(kPlugins);
    if (qgetenv(kLog) == "0") qunsetenv(kLog);
  }
  if (!qEnvironmentVariableIsEmpty("PIPEWIRE_REMOTE")) return;  // chosen by hand

  // Where libpipewire looks, in its order.
  QByteArray folder = qgetenv("PIPEWIRE_RUNTIME_DIR");
  if (folder.isEmpty()) folder = qgetenv("XDG_RUNTIME_DIR");
  if (!folder.isEmpty() && answers(folder + "/pipewire-0")) return;
  if (answers(systemFolder + "/pipewire-0")) return;
  // Without its plugins libpipewire gives up before it starts the thread.
  qputenv(kPlugins, kNoPlugins);
  // It would say so on the terminal for each video.
  if (qEnvironmentVariableIsEmpty(kLog)) qputenv(kLog, "0");
}
#else
void avoidMissingPipeWire(const QByteArray&) {}
#endif

}  // namespace chobi
