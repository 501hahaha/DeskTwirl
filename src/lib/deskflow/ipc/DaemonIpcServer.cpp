// Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 Symless Ltd.
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DaemonIpcServer.h"

#include "base/Log.h"
#include "common/Constants.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>
#include <qt_windows.h>
#include <sddl.h>
#include <array>

namespace deskflow::core::ipc {

const auto kAckMessage = "ok\n";
const auto kErrorMessage = "error\n";

DaemonIpcServer::DaemonIpcServer(QObject *parent, const QString &logFilename)
    : QObject(parent),
      m_logFilename(logFilename),
      m_server{new QLocalServer(this)} // NOSONAR - Qt memory
{
}

DaemonIpcServer::~DaemonIpcServer()
{
  m_server->close();
}

void DaemonIpcServer::listen(const QString &name)
{
  if (!m_profile.valid()) {
    LOG_ERR("IPC disabled: invalid protected profile");
    return;
  }
  // Qt creates the pipe as SYSTEM. Check the OS token of every sender
  // after reading and before dispatching anything, including log queries.
  m_server->setSocketOptions(name.isEmpty() ? QLocalServer::WorldAccessOption : QLocalServer::UserAccessOption);

  connect(m_server, &QLocalServer::newConnection, this, &DaemonIpcServer::handleNewConnection);
  if (m_server->listen(name.isEmpty() ? QString::fromLatin1(kDaemonIpcName) : name)) {
    LOG_DEBUG("ipc server listening on: %s", kDaemonIpcName);
  } else {
    LOG_ERR("ipc server failed to listen on: %s", kDaemonIpcName);
  }
}

void DaemonIpcServer::handleNewConnection()
{
  QLocalSocket *clientSocket = m_server->nextPendingConnection();
  if (!clientSocket) {
    LOG_ERR("ipc server failed to get new connection");
    return;
  }

  LOG_DEBUG("ipc server got new connection");
  if (m_clients.size() >= 12) {
    clientSocket->abort();
    clientSocket->deleteLater();
    return;
  }
  clientSocket->setReadBufferSize(256);
  m_clients.insert(clientSocket);
  QTimer::singleShot(5000, clientSocket, [clientSocket]{
    if (!clientSocket->property("approved").toBool())
      clientSocket->abort();
  });

  connect(clientSocket, &QLocalSocket::readyRead, this, &DaemonIpcServer::handleReadyRead);
  connect(clientSocket, &QLocalSocket::disconnected, this, &DaemonIpcServer::handleDisconnected);
  connect(clientSocket, &QLocalSocket::errorOccurred, this, &DaemonIpcServer::handleErrorOccurred);
}

bool DaemonIpcServer::authorized(QLocalSocket *client) const
{
  const auto pipe = reinterpret_cast<HANDLE>(client->socketDescriptor());
  const DWORD console = WTSGetActiveConsoleSessionId();
  ULONG session = 0;
  if (console == 0 || console == 0xffffffff || !GetNamedPipeClientSessionId(pipe, &session) || session != console)
    return false;
  if (!ImpersonateNamedPipeClient(pipe))
    return false;
  HANDLE token = nullptr;
  const BOOL opened = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &token);
  if (!RevertToSelf())
    std::terminate();
  if (!opened)
    return false;
  DWORD bytes = 0, tokenSession = 0;
  alignas(TOKEN_USER) std::array<unsigned char, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE> buffer{};
  const bool valid = GetTokenInformation(token, TokenSessionId, &tokenSession, sizeof(tokenSession), &bytes) &&
      tokenSession == console && GetTokenInformation(token, TokenUser, buffer.data(), DWORD(buffer.size()), &bytes);
  CloseHandle(token);
  if (!valid)
    return false;
  LPWSTR user = nullptr;
  if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid, &user))
    return false;
  const bool permitted = QString::fromWCharArray(user) == m_profile.operatorSid;
  LocalFree(user);
  return permitted;
}

void DaemonIpcServer::handleReadyRead()
{
  auto *client = qobject_cast<QLocalSocket *>(sender());
  while (client->canReadLine()) {
    const auto line = client->readLine(256);
    if (!line.endsWith('\n') || line.size() > 128 || !authorized(client)) {
      client->abort();
      return;
    }
    client->setProperty("approved", true);
    processMessage(client, QString::fromUtf8(line.chopped(1)));
  }
  if (client->bytesAvailable() > 128)
    client->abort();
}

void DaemonIpcServer::handleDisconnected()
{
  const auto clientSocket = qobject_cast<QLocalSocket *>(sender());
  LOG_DEBUG("ipc server client disconnected");
  m_clients.remove(clientSocket);
  clientSocket->deleteLater();
}

void DaemonIpcServer::handleErrorOccurred()
{
  const auto clientSocket = qobject_cast<QLocalSocket *>(sender());
  LOG_ERR("ipc server client error: %s", clientSocket->errorString().toUtf8().constData());
  m_clients.remove(clientSocket);
  clientSocket->deleteLater();
}

void DaemonIpcServer::processMessage(QLocalSocket *clientSocket, const QString &message)
{
  if (message == "hello") {
    clientSocket->write("hello\n");
  } else if (message == "noop") {
    clientSocket->write(kAckMessage);
  } else if (message.startsWith("logLevel=")) {
    processLogLevel(clientSocket, message.split('='));
  } else if (message == "startProfile=" + m_profile.role) {
    Q_EMIT startProcessRequested();
    clientSocket->write(kAckMessage);
  } else if (message == "stop") {
    Q_EMIT stopProcessRequested();
    clientSocket->write(kAckMessage);
  } else if (message == "logPath") {
    clientSocket->write("logPath=" + m_logFilename.toUtf8());
  } else if (message == "clearSettings") {
    Q_EMIT clearSettingsRequested();
    clientSocket->write(kAckMessage);
  } else {
    clientSocket->write(kErrorMessage);
  }
  clientSocket->flush();
}

void DaemonIpcServer::processLogLevel(QLocalSocket *&clientSocket, const QStringList &messageParts)
{
  if (messageParts.size() != 2) {
    LOG_ERR("ipc server got invalid log level message");
    clientSocket->write(kErrorMessage);
    return;
  }

  const auto &logLevel = messageParts[1];
  static const QStringList levels{"FATAL","ERROR","WARNING","NOTE","INFO","DEBUG","DEBUG1","DEBUG2","DEBUG3","DEBUG4","DEBUG5"};
  if (!levels.contains(logLevel)) {
    LOG_ERR("ipc server got empty log level");
    clientSocket->write(kErrorMessage);
    return;
  }

  LOG_DEBUG("ipc server got new log level: %s", logLevel.toUtf8().constData());
  Q_EMIT logLevelChanged(logLevel);
  clientSocket->write(kAckMessage);
}

} // namespace deskflow::core::ipc
