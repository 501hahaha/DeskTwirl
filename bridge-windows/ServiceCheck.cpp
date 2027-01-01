// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Read-only smoke check for the installed service using the regular GUI client.
#include "gui/ipc/DaemonIpcClient.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <cstdio>
int main(int argc,char **argv){
  QCoreApplication instance(argc,argv);
  deskflow::gui::ipc::DaemonIpcClient client;
  if(!client.connectToServer())return 2;
  if(!QFileInfo(client.requestLogPath()).isFile())return 3;
  std::puts("PASS service handshake and log path");
  return 0;
}
