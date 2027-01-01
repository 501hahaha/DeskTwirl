// Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 Symless Ltd.
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QObject>
#include <QSet>
#include "ServiceProfile.h"

class QLocalServer;
class QLocalSocket;

namespace deskflow::core::ipc {

class DaemonIpcServer : public QObject
{
  Q_OBJECT

public:
  explicit DaemonIpcServer(QObject *parent, const QString &logFilename);
  ~DaemonIpcServer() override;

  void listen(const QString &name = {});

signals:
  void logLevelChanged(const QString &logLevel);
  void startProcessRequested();
  void stopProcessRequested();
  void clearSettingsRequested();

private:
  void processMessage(QLocalSocket *clientSocket, const QString &message);
  void processLogLevel(QLocalSocket *&clientSocket, const QStringList &messageParts);
  bool authorized(QLocalSocket *clientSocket) const;

private slots:
  void handleNewConnection();
  void handleReadyRead();
  void handleDisconnected();
  void handleErrorOccurred();

private:
  const QString m_logFilename;
  const ServiceProfile m_profile = ServiceProfile::load();
  QLocalServer *m_server;
  QSet<QLocalSocket *> m_clients;
};

} // namespace deskflow::core::ipc
