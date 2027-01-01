// Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2024 Chris Rizzitello <sithord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 - 2024 Symless Ltd.
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "common/Constants.h"
#include "common/UrlConstants.h"
#include "gui/Diagnostic.h"
#include "gui/DotEnv.h"
#include "gui/Logger.h"
#include "gui/MainWindow.h"
#include "gui/Messages.h"
#include "gui/StyleUtils.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QLocalSocket>
#include <QMessageBox>
#include <QSharedMemory>

#if defined(Q_OS_MAC)
#include <Carbon/Carbon.h>
#include <cstdlib>
#endif

#if defined(Q_OS_UNIX) && defined(QT_DEBUG)
#include <QLoggingCategory>
#endif

using namespace deskflow::gui;

#if defined(Q_OS_MAC)
bool checkMacAssistiveDevices();
#endif

#ifdef DESKFLOW_BRIDGE
#include "gui/BridgeText.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>
#include <qt_windows.h>
#include <iterator>

// Explorer gives the new process foreground permission. Pass it only to
// the already-running copy of this executable, before requesting activation.
static void grantBridgeForeground(QLocalSocket &peer)
{
  ULONG pid = 0;
  if (!GetNamedPipeServerProcessId(reinterpret_cast<HANDLE>(peer.socketDescriptor()), &pid))
    return;
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!process)
    return;
  wchar_t path[32768];
  DWORD size = DWORD(std::size(path));
  if (QueryFullProcessImageNameW(process, 0, path, &size) &&
      QFileInfo(QString::fromWCharArray(path, size)) == QFileInfo(QCoreApplication::applicationFilePath()))
    AllowSetForegroundWindow(pid);
  CloseHandle(process);
}

static bool activateBridge(const QStringList &args)
{
  // The first process can still be constructing MainWindow after taking
  // the single-instance lock. Retry connection only, never replay a send.
  QElapsedTimer startup;
  startup.start();
  QLocalSocket peer;
  while (true) {
    peer.connectToServer(bridge::guiSocketName);
    if (peer.waitForConnected(250))
      break;
    if (startup.elapsed() >= 3000)
      return false;
    peer.abort();
    QThread::msleep(60);
  }
  grantBridgeForeground(peer);
  const auto request = QJsonDocument(QJsonArray::fromStringList(args)).toJson(QJsonDocument::Compact) + '\n';
  if (peer.write(request) != request.size())
    return false;
  peer.flush();
  return (peer.bytesAvailable() || peer.waitForReadyRead(3500)) && peer.read(1) == "1";
}

static int runGui(int argc,char **argv);
extern "C" __declspec(dllexport) int __cdecl BridgeMain(bridge::Dispatch callback)
{
  bridge::api=callback;
  char name[]="DeskTwirl.exe";
  // Use Qt's bundled outline rasterizer for this UI only. Respect a caller's
  // QPA override and leave the keyboard service's environment unchanged.
  char platform[]="-platform";
  char backend[]="windows:fontengine=freetype";
  char *argv[]={name,platform,backend,nullptr};
  if (!qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
    argv[1]=nullptr;
    return runGui(1,argv);
  }
  return runGui(3,argv);
}
static int runGui(int argc,char **argv)
#else
int main(int argc, char *argv[])
#endif
{
#if defined(Q_OS_UNIX) && defined(QT_DEBUG)
  // Fixes Fedora bug where qDebug() messages aren't printed.
  QLoggingCategory::setFilterRules(QStringLiteral("*.debug=true\nqt.*=false"));
#endif

  QCoreApplication::setApplicationName(kAppName);
  QCoreApplication::setOrganizationName(kAppName);
  QCoreApplication::setApplicationVersion(kVersion);
  QCoreApplication::setOrganizationDomain(kOrgDomain); // used in prefix, can't be a url
  QGuiApplication::setDesktopFileName(QStringLiteral("org.deskflow.deskflow"));

  QApplication app(argc, argv);

#ifdef DESKFLOW_BRIDGE
  const auto args=bridge::arguments();
  app.setApplicationDisplayName("DeskTwirl");
  app.setApplicationVersion(kDisplayVersion);
  app.setQuitOnLastWindowClosed(false);
  QSharedMemory memory("DeskflowBridge-1-QtGUI");
  if(!bridge::preview()&&!memory.create(1)){
    if (args.value(0) == "--tray" || activateBridge(args))
      return 0;
    bridge::loadLanguage(bridge::query(26));
    QMessageBox::warning(nullptr, app.applicationDisplayName(), bridge::uiText("未收到主窗口的响应。请从系统托盘打开 DeskTwirl。"));
    return 4;
  }
#else
  // Add Command Line Options
  QCommandLineOption helpOption = QCommandLineOption("help", "Display Help on the command line");
  QCommandLineOption versionOption = QCommandLineOption("version", "Display version information");
  QCommandLineOption noResetOption =
      QCommandLineOption("no-reset", "Prevent settings reset if DESKFLOW_RESET_ALL is set");

  QCommandLineParser parser;
  parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
  parser.addOption(helpOption);
  parser.addOption(versionOption);
  parser.addOption(noResetOption);
  parser.parse(QCoreApplication::arguments());

  const auto header = QStringLiteral("%1: %2\n").arg(kAppName, kDisplayVersion);
  if (parser.isSet(helpOption) || !parser.unknownOptionNames().isEmpty() || !parser.errorText().isEmpty()) {
    QTextStream(stdout) << header << QStringLiteral("  %1\n\n").arg(kAppDescription)
                        << parser.helpText().replace(QApplication::applicationFilePath(), kAppId);
    return 0;
  }

  if (parser.isSet(versionOption)) {
    QTextStream(stdout) << header << kCopyright << Qt::endl;
    return 0;
  }

  // Create a shared memory segment with a unique key
  // This is to prevent a new instance from running if one is already running
  QSharedMemory sharedMemory("deskflow-gui");

  // Attempt to attach first and detach in order to clean up stale shm chunks
  // This can happen if the previous instance was killed or crashed
  if (sharedMemory.attach())
    sharedMemory.detach();

  // If we can create 1 byte of SHM we are the only instance
  if (!sharedMemory.create(1)) {
    // Ping the running instance to have it show itself
    QLocalSocket socket;
    socket.connectToServer("deskflow-gui", QLocalSocket::ReadOnly);
    if (!socket.waitForConnected()) {
      // If we can't connect to the other instance tell the user its running.
      // This should never happen but just incase we should show something
      QMessageBox::information(nullptr, QObject::tr("Deskflow"), QObject::tr("Deskflow is already running"));
    }
    socket.disconnectFromServer();
    return 0;
  }

#endif
#if !defined(Q_OS_MAC)
  // causes dark mode to be used on some DE's
  if (qEnvironmentVariable("XDG_CURRENT_DESKTOP") != QLatin1String("KDE")) {
    QApplication::setStyle("fusion");
  }
#endif

  // Sets the fallback icon path
  setIconFallbackPaths();

  qInstallMessageHandler(deskflow::gui::messages::messageHandler);
  qInfo("%s v%s", kAppName, qPrintable(kVersion));

  dotenv();
  Logger::instance().loadEnvVars();

#if defined(Q_OS_MAC)

  if (app.applicationDirPath().startsWith("/Volumes/")) {
    QString msgBody = QStringLiteral(
        "Please drag %1 to the Applications folder, "
        "and open it from there."
    );
    QMessageBox::information(NULL, kAppName, msgBody.arg(kAppName));
    return 1;
  }

  if (!checkMacAssistiveDevices()) {
    return 1;
  }
#endif

  // --no-reset
  #ifndef DESKFLOW_BRIDGE
  const auto resetEnvVar = QVariant(qEnvironmentVariable("DESKFLOW_RESET_ALL")).toBool();
  if (resetEnvVar && !parser.isSet(noResetOption)) {
    diagnostic::clearSettings(false);
  }

  #endif
#ifdef DESKFLOW_BRIDGE
  bridge::initAppearance();
#endif
  MainWindow mainWindow;
  mainWindow.open();

#ifdef DESKFLOW_BRIDGE
  if(bridge::preview()){
    QTimer::singleShot(700,&mainWindow,[&]{
      mainWindow.grab().save(QDir(QCoreApplication::applicationDirPath()).filePath("preview.png"));
      QApplication::quit();
    });
  }
#endif
  return QApplication::exec();
}

#if defined(Q_OS_MAC)
bool checkMacAssistiveDevices()
{
  // new in mavericks, applications are trusted individually
  // with use of the accessibility api. this call will show a
  // prompt which can show the security/privacy/accessibility
  // tab, with a list of allowed applications. deskflow should
  // show up there automatically, but will be unchecked.

  if (AXIsProcessTrusted()) {
    return true;
  }

  const void *keys[] = {kAXTrustedCheckOptionPrompt};
  const void *trueValue[] = {kCFBooleanTrue};
  CFDictionaryRef options = CFDictionaryCreate(NULL, keys, trueValue, 1, NULL, NULL);

  bool result = AXIsProcessTrustedWithOptions(options);
  CFRelease(options);
  return result;
}
#endif
