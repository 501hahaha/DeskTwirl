// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QRegularExpression>
#include <QSettings>
#include <QStringList>

namespace deskflow::core::ipc {

// Only the installer writes this profile, next to the protected service
// executable. No executable, shell command, privilege or path comes from IPC.
struct ServiceProfile {
  QString operatorSid;
  QString role;
  QString command;
  bool elevated = false;

  bool valid() const { return !command.isEmpty(); }

  static ServiceProfile load(const QString &folder = QCoreApplication::applicationDirPath())
  {
    const QDir base(folder);
    const QFileInfo file(base.filePath("BridgeService.ini"));
    if (!file.isFile() || file.isSymLink())
      return {};
    QSettings settings(file.absoluteFilePath(), QSettings::IniFormat);
    settings.setFallbacksEnabled(false);
    settings.beginGroup("Service");
    ServiceProfile p;
    p.operatorSid = settings.value("OperatorSid").toString();
    p.role = settings.value("Role").toString();
    const auto name = settings.value("Computer").toString();
    const auto port = settings.value("Port").toInt();
    const auto mode = settings.value("Privilege").toString();
    if (settings.status() != QSettings::NoError ||
        !QRegularExpression(R"(^S-1-5-21-(\d+-){3}\d+\z)").match(p.operatorSid).hasMatch() ||
        !QRegularExpression(R"(^[a-zA-Z0-9_][a-zA-Z0-9_.-]{0,62}\z)").match(name).hasMatch() ||
        (p.role != "server" && p.role != "client") || port < 1 || port > 65535 ||
        (mode != "desktop" && mode != "system"))
      return {};

    p.elevated = mode == "system";
    const QFileInfo exe(base.filePath("deskflow-" + p.role + ".exe"));
    if (!exe.isFile() || exe.isSymLink() || exe.absoluteFilePath().contains('"'))
      return {};
    const QString data = QDir::fromNativeSeparators(qEnvironmentVariable("ProgramData")) + "/Deskflow/";
    if (!QDir::isAbsolutePath(data) || data.startsWith("//") || data.contains('"'))
      return {};
    auto quote = [](const QString &path) { return '"' + QDir::toNativeSeparators(path) + '"'; };
    QStringList args{quote(exe.absoluteFilePath()), "-f", "--debug", "INFO", "--name", name};
    if (!p.elevated)
      args << "--stop-on-desk-switch";
    args << "--enable-crypto" << "--tls-cert" << quote(data + "tls/deskflow.pem");
    if (p.role == "server") {
      args << "--address" << QString(":%1").arg(port) << "-c" << quote(data + "deskflow-server.conf");
    } else {
      const QHostAddress peer(settings.value("ServerIPv4").toString());
      if (peer.protocol() != QAbstractSocket::IPv4Protocol || peer.isNull() || peer.isMulticast() ||
          peer.isLoopback() || peer == QHostAddress::AnyIPv4 || peer == QHostAddress::Broadcast)
        return {};
      if (settings.value("SyncLanguage").toBool())
        args << "--sync-language";
      args << QString("%1:%2").arg(peer.toString()).arg(port);
    }
    p.command = args.join(' ');
    return p;
  }
};
} // namespace deskflow::core::ipc
