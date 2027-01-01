// Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2024 - 2025 Chris Rizzitello <sithord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 - 2024 Symless Ltd.
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "MainWindow.h"
#include "ui_MainWindow.h"

#include "Diagnostic.h"
#include "StyleUtils.h"

#include "dialogs/AboutDialog.h"
#include "dialogs/FingerprintDialog.h"
#include "dialogs/ServerConfigDialog.h"
#include "dialogs/SettingsDialog.h"

#include "base/String.h"
#include "common/Settings.h"
#include "common/UrlConstants.h"
#include "gui/Logger.h"
#include "gui/Messages.h"
#include "gui/Styles.h"
#include "gui/core/CoreProcess.h"
#include "gui/ipc/DaemonIpcClient.h"
#include "net/FingerprintDatabase.h"
#include "platform/Wayland.h"

#if defined(Q_OS_LINUX)
#include "Config.h"
#endif

#include <QApplication>
#include <QDesktopServices>
#include <QFileDialog>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollBar>

#include <memory>

#if defined(Q_OS_MAC)
#include <ApplicationServices/ApplicationServices.h>
#endif

using namespace deskflow::gui;

using CoreConnectionState = CoreProcess::ConnectionState;
using CoreProcessState = CoreProcess::ProcessState;

#ifdef DESKFLOW_BRIDGE
#include "gui/BridgeVisuals.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QScreen>
#include <QVBoxLayout>
#include <qt_windows.h>
#include <algorithm>
#endif
MainWindow::MainWindow()
    : ui{std::make_unique<Ui::MainWindow>()},
      m_serverConfig(*this),
      m_coreProcess(m_serverConfig),
      m_serverConnection(this, m_serverConfig),
      m_clientConnection(this),
      m_tlsUtility(this),
      m_trayIcon{new QSystemTrayIcon(this)},
      m_guiDupeChecker{new QLocalServer(this)},
      m_daemonIpcClient{new ipc::DaemonIpcClient(this)},
      m_lblSecurityStatus{new QLabel(this)},
      m_lblStatus{new QLabel(this)},
      m_btnFingerprint{new QToolButton(this)},
      m_btnUpdate{new QPushButton(this)},
      m_actionAbout{new QAction(this)},
      m_actionClearSettings{new QAction(tr("Clear settings"), this)},
      m_actionReportBug{new QAction(tr("Report a Bug"), this)},
      m_actionMinimize{new QAction(tr("&Minimize to tray"), this)},
      m_actionQuit{new QAction(tr("&Quit"), this)},
      m_actionTrayQuit{new QAction(tr("&Quit"), this)},
      m_actionRestore{new QAction(tr("&Open Deskflow"), this)},
      m_actionSettings{new QAction(tr("Preferences"), this)},
      m_actionStartCore{new QAction(tr("&Start"), this)},
      m_actionStopCore{new QAction(tr("S&top"), this)}
{
  const auto themeName = QStringLiteral("deskflow-%1").arg(iconMode());
  if (QIcon::themeName().isEmpty())
    QIcon::setThemeName(themeName);
  else
    QIcon::setFallbackThemeName(themeName);

  ui->setupUi(this);

  // Setup Actions
  m_actionAbout->setText(tr("About %1...").arg(kAppName));
  m_actionAbout->setMenuRole(QAction::AboutRole);
  m_actionAbout->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout));

#ifndef Q_OS_WIN
  m_actionQuit->setShortcut(QKeySequence::Quit);
  m_actionTrayQuit->setShortcut(QKeySequence::Quit);
#else
  m_actionQuit->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
  m_actionTrayQuit->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
#endif
  m_actionQuit->setMenuRole(QAction::QuitRole);

  m_actionQuit->setIcon(QIcon(QIcon::fromTheme("application-exit")));
  m_actionTrayQuit->setIcon(QIcon(QIcon::fromTheme("application-exit")));

  m_actionClearSettings->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear-all")));

  m_actionSettings->setMenuRole(QAction::PreferencesRole);
  m_actionSettings->setIcon(QIcon::fromTheme(QStringLiteral("configure")));

  m_actionStartCore->setShortcut(QKeySequence(tr("Ctrl+S")));
  m_actionStartCore->setIcon(QIcon::fromTheme(QStringLiteral("system-run")));

  m_actionStopCore->setShortcut(QKeySequence(tr("Ctrl+T")));
  m_actionStopCore->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::ProcessStop));

  m_actionReportBug->setIcon(QIcon(QIcon::fromTheme(QStringLiteral("tools-report-bug"))));

#ifdef Q_OS_MAC
  ui->btnToggleLog->setFixedHeight(ui->lblLog->height() * 0.6);
#endif

#ifdef DESKFLOW_BRIDGE
  m_guiDupeChecker->setSocketOptions(QLocalServer::UserAccessOption);
  if (!bridge::preview() && !m_guiDupeChecker->listen(bridge::guiSocketName))
    qWarning() << "Cannot listen for Bridge launches:" << m_guiDupeChecker->errorString();
#else
  m_guiDupeChecker->removeServer(m_guiSocketName);
  m_guiDupeChecker->listen(m_guiSocketName);
#endif

  createMenuBar();
  setupControls();
  connectSlots();

  setupTrayIcon();
#ifdef DESKFLOW_BRIDGE
  bridgeInitialize();
#endif

  updateScreenName();
  applyConfig();
  restoreWindow();

  qDebug().noquote() << "active settings path:" << Settings::settingsPath();

  updateSize();

#ifdef DESKFLOW_BRIDGE
  // An off-screen UI preview must not generate a certificate for this machine.
  if (bridge::preview()) return;
#endif
  // Force generation of SHA256 for the localhost
  if (Settings::value(Settings::Security::TlsEnabled).toBool()) {
    if (!QFile::exists(Settings::tlsLocalDb())) {
      regenerateLocalFingerprints();
      return;
    }

    deskflow::FingerprintDatabase db;
    db.read(Settings::tlsLocalDb().toStdString());
    if (db.fingerprints().size() != kTlsDbSize) {
      regenerateLocalFingerprints();
    }
  }
}

MainWindow::~MainWindow()
{
  m_guiDupeChecker->close();
  m_coreProcess.cleanup();
}

void MainWindow::restoreWindow()
{
#ifdef DESKFLOW_BRIDGE
  const auto available=QGuiApplication::primaryScreen()->availableGeometry().adjusted(12,20,-12,-25);
  auto saved=QSettings("DeskflowBridge","Window").value("frame13").toRect();
  auto desired=saved.isValid()?saved.size():QSize(818,ui->textLog->isHidden()?550:700);
  desired=desired.boundedTo(available.size()).expandedTo(minimumSizeHint());
  resize(desired);
  auto pos=saved.isValid()?saved.topLeft():available.center()-rect().center();
  bool fits=false;
  for(auto screen:QGuiApplication::screens())if(screen->availableGeometry().contains(QRect(pos,QSize(200,70))))fits=true;
  move(fits?pos:available.center()-rect().center());
  return;
#else
  const auto windowGeometry = Settings::value(Settings::Gui::WindowGeometry).toRect();
  if (!windowGeometry.isValid()) {
    // center main window in middle of screen
    const auto screen = QGuiApplication::primaryScreen();
    QRect screenGeometry = screen->geometry();
    move(screenGeometry.center() - rect().center());
    return;
  }

  m_expandedSize = windowGeometry.size();

  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  const auto screens = QGuiApplication::screens();
  for (auto screen : screens) {
    auto geo = screen->geometry();
    x = std::min(geo.x(), x);
    y = std::min(geo.y(), y);
    w = std::max(geo.x() + geo.width(), w);
    h = std::max(geo.y() + geo.height(), h);
  }
  const QRect screensGeometry(x, y, w, h);
  if (screensGeometry.contains(windowGeometry)) {
    qDebug() << "restoring main window position";
    move(windowGeometry.topLeft());
  }
#endif
}

void MainWindow::setupControls()
{
  setWindowTitle(kAppName);

  secureSocket(false);

  ui->btnConfigureServer->setIcon(QIcon::fromTheme(QStringLiteral("configure")));
  ui->lblIpAddresses->setText(tr("This computer's IP addresses: %1").arg(getIPAddresses()));

  if (Settings::value(Settings::Core::LastVersion).toString() != kVersion) {
    Settings::setValue(Settings::Core::LastVersion, kVersion);
  }

  // Setup the log toggle, set its initial state to closed
  ui->btnToggleLog->setStyleSheet(kStyleFlatButton);
#ifdef DESKFLOW_BRIDGE
  if (QSettings("DeskflowBridge","Window").value("log",false).toBool()) {
#else
  if (Settings::value(Settings::Gui::LogExpanded).toBool()) {
#endif
    ui->btnToggleLog->setArrowType(Qt::DownArrow);
    ui->textLog->setVisible(true);
    ui->btnToggleLog->click();
  } else {
    ui->textLog->setVisible(false);
  }

  ui->serverOptions->setVisible(false);
  ui->clientOptions->setVisible(false);

  const auto coreMode = Settings::value(Settings::Core::CoreMode).value<Settings::CoreMode>();
  ui->rbModeClient->setChecked(coreMode == Settings::CoreMode::Client);
  ui->rbModeServer->setChecked(coreMode == Settings::CoreMode::Server);

  if (coreMode != Settings::CoreMode::None)
    updateModeControls(coreMode == Settings::CoreMode::Server);

  ui->lineEditName->setValidator(new QRegularExpressionValidator(m_nameRegEx, this));
  ui->lineEditName->setVisible(false);

#if defined(Q_OS_MAC)

  ui->rbModeServer->setAttribute(Qt::WA_MacShowFocusRect, 0);
  ui->rbModeClient->setAttribute(Qt::WA_MacShowFocusRect, 0);

#endif

  const auto trayItemSize = QSize(24, 24);
  m_btnFingerprint->setStyleSheet(kStyleFlatButtonHoverable);
  m_btnFingerprint->setIcon(QIcon::fromTheme(QStringLiteral("fingerprint")));
  m_btnFingerprint->setFixedSize(trayItemSize);
  m_btnFingerprint->setIconSize(trayItemSize);
  m_btnFingerprint->setAutoRaise(true);
  m_btnFingerprint->setToolTip(tr("View local fingerprint"));
  ui->statusBar->insertPermanentWidget(0, m_btnFingerprint);

  m_lblSecurityStatus->setVisible(false);
  m_lblSecurityStatus->setFixedSize(trayItemSize);
  m_lblSecurityStatus->setScaledContents(true);
  ui->statusBar->insertPermanentWidget(1, m_lblSecurityStatus);

  ui->statusBar->insertPermanentWidget(2, m_lblStatus, 1);

  m_btnUpdate->setVisible(false);
  m_btnUpdate->setStyleSheet(kStyleFlatButtonHoverable);
  m_btnUpdate->setFlat(true);
  m_btnUpdate->setText(tr("Update available"));
  m_btnUpdate->setLayoutDirection(Qt::RightToLeft);
  m_btnUpdate->setIcon(QIcon::fromTheme(QStringLiteral("software-updates-release")));
  m_btnUpdate->setFixedHeight(24);
  m_btnUpdate->setIconSize(trayItemSize);
  ui->statusBar->insertPermanentWidget(3, m_btnUpdate);
}

//////////////////////////////////////////////////////////////////////////////
// Begin slots
//////////////////////////////////////////////////////////////////////////////

// remember: using queued connection allows the render loop to run before
// executing the slot. the default is to instantly call the slot when the
// signal is emitted from the thread that owns the receiver's object.
void MainWindow::connectSlots()
{
  connect(&Logger::instance(), &Logger::newLine, this, &MainWindow::handleLogLine);

  connect(this, &MainWindow::shown, this, &MainWindow::firstShown, Qt::QueuedConnection);

  connect(Settings::instance(), &Settings::serverSettingsChanged, this, &MainWindow::serverConfigSaving);
  connect(Settings::instance(), &Settings::settingsChanged, this, &MainWindow::settingsChanged);

  connect(&m_coreProcess, &CoreProcess::starting, this, &MainWindow::coreProcessStarting, Qt::DirectConnection);
  connect(&m_coreProcess, &CoreProcess::error, this, &MainWindow::coreProcessError);
  connect(&m_coreProcess, &CoreProcess::logLine, this, &MainWindow::handleLogLine);
  connect(&m_coreProcess, &CoreProcess::processStateChanged, this, &MainWindow::coreProcessStateChanged);
  connect(&m_coreProcess, &CoreProcess::connectionStateChanged, this, &MainWindow::coreConnectionStateChanged);
  connect(&m_coreProcess, &CoreProcess::secureSocket, this, &MainWindow::secureSocket);

  connect(m_actionAbout, &QAction::triggered, this, &MainWindow::openAboutDialog);
  connect(m_actionClearSettings, &QAction::triggered, this, &MainWindow::clearSettings);
  connect(m_actionReportBug, &QAction::triggered, this, &MainWindow::openHelpUrl);
  connect(m_actionMinimize, &QAction::triggered, this, &MainWindow::hide);

  connect(m_actionQuit, &QAction::triggered, this, &MainWindow::close);
  connect(m_actionTrayQuit, &QAction::triggered, this, &MainWindow::close);
  connect(m_actionRestore, &QAction::triggered, this, &MainWindow::showAndActivate);
  connect(m_actionSettings, &QAction::triggered, this, &MainWindow::openSettings);
  connect(m_actionStartCore, &QAction::triggered, this, &MainWindow::startCore);
  connect(m_actionStopCore, &QAction::triggered, this, &MainWindow::stopCore);

  connect(&m_versionChecker, &VersionChecker::updateFound, this, &MainWindow::versionCheckerUpdateFound);

// Mac os tray will only show a menu
#ifndef Q_OS_MAC
  connect(m_trayIcon, &QSystemTrayIcon::activated, this, &MainWindow::trayIconActivated);
#endif

  connect(&m_serverConnection, &ServerConnection::configureClient, this, &MainWindow::serverConnectionConfigureClient);

  connect(&m_serverConnection, &ServerConnection::messageShowing, this, &MainWindow::showAndActivate);
  connect(&m_clientConnection, &ClientConnection::messageShowing, this, &MainWindow::showAndActivate);

  connect(ui->btnToggleCore, &QPushButton::clicked, m_actionStartCore, &QAction::trigger, Qt::UniqueConnection);
  connect(ui->btnApplySettings, &QPushButton::clicked, this, &MainWindow::resetCore);
  connect(ui->btnConnect, &QPushButton::clicked, this, &MainWindow::resetCore);

  connect(ui->lineHostname, &QLineEdit::returnPressed, ui->btnConnect, &QPushButton::click);
  connect(ui->lineHostname, &QLineEdit::textChanged, &m_coreProcess, &deskflow::gui::CoreProcess::setAddress);

  connect(ui->btnSaveServerConfig, &QPushButton::clicked, this, &MainWindow::saveServerConfig);
  connect(ui->btnConfigureServer, &QPushButton::clicked, this, [this] { showConfigureServer(""); });
  connect(ui->lblComputerName, &QLabel::linkActivated, this, &MainWindow::openSettings);
  connect(m_btnFingerprint, &QToolButton::clicked, this, &MainWindow::showMyFingerprint);

  connect(ui->rbModeServer, &QRadioButton::toggled, this, &MainWindow::coreModeToggled);
  connect(ui->rbModeClient, &QRadioButton::toggled, this, &MainWindow::coreModeToggled);

  connect(ui->btnToggleLog, &QAbstractButton::toggled, this, &MainWindow::toggleLogVisible);

  connect(m_btnUpdate, &QPushButton::clicked, this, &MainWindow::openGetNewVersionUrl);

#ifdef DESKFLOW_BRIDGE
  connect(m_guiDupeChecker,&QLocalServer::newConnection,this,&MainWindow::bridgeSecondInstance);
#else
  connect(m_guiDupeChecker, &QLocalServer::newConnection, this, &MainWindow::showAndActivate);
#endif

  connect(ui->btnEditName, &QPushButton::clicked, this, &MainWindow::showHostNameEditor);

  connect(ui->lineEditName, &QLineEdit::editingFinished, this, &MainWindow::setHostName);
}

void MainWindow::toggleLogVisible(bool visible)
{
  if (visible) {
    ui->btnToggleLog->setArrowType(Qt::DownArrow);
  } else {
    ui->btnToggleLog->setArrowType(Qt::RightArrow);
    m_expandedSize = size();
  }
  ui->textLog->setVisible(visible);
#ifdef DESKFLOW_BRIDGE
  QSettings("DeskflowBridge","Window").setValue("log",visible);
  if(isVisible()){
    auto avail=screen()->availableGeometry();
    if(visible){
      resize(width(),qMin(avail.height()-36,qMax(height()+145,m_expandedSize.height())));
      if(frameGeometry().bottom()>avail.bottom())move(x(),qMax(avail.top(),avail.bottom()-frameGeometry().height()));
    }else resize(width(),qMax(490,height()-155));
  }
#else
  Settings::setValue(Settings::Gui::LogExpanded, visible);
#endif
  // 15 ms delay is to make sure we have left the function before calling updateSize
  QTimer::singleShot(15, this, &MainWindow::updateSize);
}

void MainWindow::firstShown()
{
  // if a critical error was shown just before the main window (i.e. on app
  // load), it will be hidden behind the main window. therefore we need to raise
  // it up in front of the main window.
  // HACK: because the `onShown` event happens just as the window is shown, the
  // message box has a chance of being raised under the main window. to solve
  // this we delay the error dialog raise by a split second. this seems a bit
  // hacky and fragile, so maybe there's a better approach.
  const auto kCriticalDialogDelay = 100;
  QTimer::singleShot(kCriticalDialogDelay, this, &messages::raiseCriticalDialog);
}

void MainWindow::settingsChanged(const QString &key)
{
  if (key == Settings::Log::Level) {
    m_coreProcess.applyLogLevel();
    return;
  }

  if (key == Settings::Core::ScreenName)
    updateScreenName();

  if ((key == Settings::Security::Certificate) || (key == Settings::Security::KeySize) ||
      (key == Settings::Security::TlsEnabled) || (key == Settings::Security::CheckPeers)) {
    const auto certificate = Settings::value(Settings::Security::Certificate).toString();
    if (m_tlsUtility.isEnabled() && !QFile::exists(certificate)) {
      m_tlsUtility.generateCertificate();
    }
    updateSecurityIcon(m_lblSecurityStatus->isVisible());
    return;
  }
}

void MainWindow::serverConfigSaving()
{
  m_serverConfig.commit();
}

void MainWindow::trayIconActivated(QSystemTrayIcon::ActivationReason reason)
{
#ifdef DESKFLOW_BRIDGE
  // Windows can deliver Trigger and DoubleClick for the same gesture.
  if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
    showAndActivate();
#else
  if (reason != QSystemTrayIcon::Trigger)
    return;
  isVisible() ? hide() : showAndActivate();
#endif
}

void MainWindow::versionCheckerUpdateFound(const QString &version)
{
  m_btnUpdate->setVisible(true);
  m_btnUpdate->setToolTip(tr("A new version v%1 is available").arg(version));
}

void MainWindow::coreProcessError(CoreProcess::Error error)
{
  if (error == CoreProcess::Error::AddressMissing) {
    QMessageBox::warning(
        this, tr("Address missing"), tr("Please enter the hostname or IP address of the other computer.")
    );
  } else if (error == CoreProcess::Error::StartFailed) {
    show();
    QMessageBox::warning(
        this, tr("Core cannot be started"),
        "The Core executable could not be successfully started, "
        "although it does exist. "
        "Please check if you have sufficient permissions to run this program."
    );
  }
}

void MainWindow::startCore()
{
  m_clientConnection.setShowMessage();
  m_coreProcess.start();
}

void MainWindow::stopCore()
{
  qDebug() << "stopping core process";
  m_coreProcess.stop();
}

void MainWindow::clearSettings()
{
  if (!messages::showClearSettings(this)) {
    qDebug() << "clear settings cancelled";
    return;
  }

  m_coreProcess.stop();
  m_coreProcess.clearSettings();

  m_saveOnExit = false;
  diagnostic::clearSettings(true);
}

bool MainWindow::saveServerConfig()
{
  QString fileName = QFileDialog::getSaveFileName(this, tr("Save server configuration as..."));

  if (!fileName.isEmpty() && !m_serverConfig.save(fileName)) {
    QMessageBox::warning(this, tr("Save failed"), tr("Could not save server configuration to file."));
    return true;
  }

  return false;
}

void MainWindow::openAboutDialog()
{
  AboutDialog about(this);
  about.exec();
}

void MainWindow::openHelpUrl() const
{
  QDesktopServices::openUrl(QUrl(kUrlHelp));
}

void MainWindow::openGetNewVersionUrl() const
{
  QDesktopServices::openUrl(kUrlDownload);
}

void MainWindow::openSettings()
{
#ifdef DESKFLOW_BRIDGE
  const auto oldLanguage=bridge::query(27);
#endif
  auto dialog = SettingsDialog(this, m_serverConfig, m_coreProcess);

  if (dialog.exec() == QDialog::Accepted) {
    Settings::save();

#ifdef DESKFLOW_BRIDGE
    if(!bridge::preview() && bridge::query(27)!=oldLanguage && !m_bridge->busy() &&
       QMessageBox::question(this,bridge::uiText("界面语言"),bridge::uiText("是否重启 DeskTwirl 以切换语言？"),
           QMessageBox::Yes|QMessageBox::No,QMessageBox::Yes)==QMessageBox::Yes && bridge::call(35)==1){
      QApplication::quit();return;
    }
#endif
    applyConfig();

    if (m_coreProcess.isStarted()) {
      m_coreProcess.restart();
    }
  }
}

void MainWindow::resetCore()
{
  m_clientConnection.setShowMessage();
  m_coreProcess.restart();
}

void MainWindow::updateSize()
{
#ifdef DESKFLOW_BRIDGE
  setMaximumSize(QWIDGETSIZE_MAX,QWIDGETSIZE_MAX);
  setMinimumHeight(ui->textLog->isHidden()?480:590);
#else
  if (Settings::value(Settings::Gui::LogExpanded).toBool()) {
    setMaximumSize(16777215,16777215);
    resize(m_expandedSize);
  } else {
    adjustSize();
    setMaximumSize(width(),height());
  }
#endif
}

void MainWindow::showMyFingerprint()
{
  if (!QFile::exists(Settings::tlsLocalDb())) {
    if (regenerateLocalFingerprints())
      showMyFingerprint();
    return;
  }

  deskflow::FingerprintDatabase db;
  db.read(Settings::tlsLocalDb().toStdString());
  if (db.fingerprints().size() != kTlsDbSize) {
    if (regenerateLocalFingerprints())
      showMyFingerprint();
    return;
  }

  QList<deskflow::FingerprintData> fingerprints;
  fingerprints.reserve(db.fingerprints().size());
  std::copy(db.fingerprints().begin(), db.fingerprints().end(), std::back_inserter(fingerprints));

  FingerprintDialog fingerprintDialog(this, fingerprints);
  fingerprintDialog.exec();
}

void MainWindow::coreModeToggled()
{
  auto serverMode = ui->rbModeServer->isChecked();

  const auto mode = serverMode ? QStringLiteral("server enabled") : QStringLiteral("client enabled");
  qDebug() << mode;

  const auto coreMode = serverMode ? Settings::CoreMode::Server : Settings::CoreMode::Client;
  Settings::setValue(Settings::Core::CoreMode, coreMode);

  Settings::save();
  updateModeControls(serverMode);
}

void MainWindow::updateModeControls(bool serverMode)
{
  ui->serverOptions->setVisible(serverMode);
  ui->clientOptions->setVisible(!serverMode);
  ui->lblNoMode->setVisible(false);
  ui->btnToggleCore->setEnabled(true);
  m_actionStartCore->setEnabled(true);
  auto expectedCoreMode = serverMode ? Settings::CoreMode::Server : Settings::CoreMode::Client;
  if (m_coreProcess.isStarted() && m_coreProcess.mode() != expectedCoreMode)
    m_coreProcess.stop();
  m_coreProcess.setMode(expectedCoreMode);
  if (serverMode) {
    // The server can run without any clients configured, and this is actually
    // what you'll want to do the first time since you'll be prompted when an
    // unrecognized client tries to connect.
    const auto startedBefore = Settings::value(Settings::Core::StartedBefore).toBool();
    if (!startedBefore && !m_coreProcess.isStarted()) {
#ifdef DESKFLOW_BRIDGE
      if(bridge::preview() || bridge::call(15)==1 || bridge::hasServiceCore(true))return;
#endif
      qDebug() << "auto-starting core server for first time";
      m_coreProcess.start();
      messages::showFirstServerStartMessage(this);
    }
  }
}

void MainWindow::updateSecurityIcon(bool visible)
{
  m_lblSecurityStatus->setVisible(visible);
  if (!visible)
    return;

  bool secureSocket = Settings::value(Settings::Security::TlsEnabled).toBool();

  const auto txt =
      secureSocket ? tr("%1 Encryption Enabled").arg(m_coreProcess.secureSocketVersion()) : tr("Encryption Disabled");
  m_lblSecurityStatus->setToolTip(txt);

  const auto icon = QIcon::fromTheme(secureSocket ? QIcon::ThemeIcon::SecurityHigh : QIcon::ThemeIcon::SecurityLow);
  m_lblSecurityStatus->setPixmap(icon.pixmap(QSize(32, 32)));
}

void MainWindow::serverConnectionConfigureClient(const QString &clientName)
{
  Settings::setValue(Settings::Server::ConfigVisible, true);
  ServerConfigDialog dialog(this, m_serverConfig);
  if (dialog.addClient(clientName) && dialog.exec() == QDialog::Accepted) {
    m_coreProcess.restart();
  }
  Settings::setValue(Settings::Server::ConfigVisible, false);
}

//////////////////////////////////////////////////////////////////////////////
// End slots
//////////////////////////////////////////////////////////////////////////////

void MainWindow::open()
{
#ifdef DESKFLOW_BRIDGE
  m_bridge->start();
  auto args=bridge::arguments();
  if(bridge::preview()){
    setAttribute(Qt::WA_DontShowOnScreen,true);
    m_trayIcon->hide();
    show();
    return;
  }
  const bool alreadyConnected=bridge::call(15)==1;
  // A running Windows service can own a core in a session we cannot inspect.
  // Do not issue a start command over an active keyboard connection.
  if(!m_coreProcess.attachService(alreadyConnected) && !alreadyConnected && Settings::value(Settings::Core::StartedBefore).toBool()){
    if(Settings::value(Settings::Core::ProcessMode).value<Settings::ProcessMode>()==Settings::ProcessMode::Desktop)
      m_coreProcess.start();
    else
      QTimer::singleShot(4500,this,[this]{
        const bool connected=bridge::call(15)==1;
        if(!m_coreProcess.isStarted() && !m_coreProcess.attachService(connected) && !connected && !bridge::serviceDirectory().isEmpty())m_coreProcess.start();
      });
  }
  auto sync=new QTimer(this);
  connect(sync,&QTimer::timeout,this,[this]{m_coreProcess.syncService((bridge::call(2)&4)!=0);});
  sync->start(2400);
  if(bridge::call(29))QTimer::singleShot(12000,this,[]{bridge::call(36);});
  if(args.value(0)=="--tray")hide();else showAndActivate();
  if(args.value(0)=="--send")QTimer::singleShot(800,this,[this,args]{m_bridge->submit(args.mid(1),true);});
#else

  if (!Settings::value(Settings::Gui::AutoUpdateCheck).isValid()) {
    showAndActivate();
    Settings::setValue(Settings::Gui::AutoUpdateCheck, messages::showUpdateCheckOption(this));
  }

  if (Settings::value(Settings::Gui::AutoUpdateCheck).toBool()) {
    m_versionChecker.checkLatest();
  } else {
    qDebug() << "update check disabled";
  }

  m_coreProcess.applyLogLevel();

  if (Settings::value(Settings::Core::StartedBefore).toBool()) {
    m_coreProcess.start();
  }

  Settings::value(Settings::Gui::Autohide).toBool() ? hide() : showAndActivate();
#endif
}

void MainWindow::coreProcessStarting()
{
  if (deskflow::platform::isWayland()) {
    m_waylandWarnings.showOnce(this);
  }
  saveSettings();
}

void MainWindow::setStatus(const QString &status)
{
#ifdef DESKFLOW_BRIDGE
  m_lblStatus->setText(QString(status).replace("Deskflow is connected",bridge::uiText("键鼠已连接")).replace("Deskflow is disconnected",bridge::uiText("键鼠已断开"))
    .replace("Deskflow is waiting for clients",bridge::uiText("等待对方连接")).replace("Deskflow is connecting...",bridge::uiText("正在连接主机…"))
    .replace("Deskflow will retry in a moment...",bridge::uiText("即将重试…")).replace("Deskflow is not running",bridge::uiText("键鼠共享未启动")).replace("Deskflow is starting...",bridge::uiText("正在启动…")).replace("Deskflow is stopping...",bridge::uiText("正在停止…")));
#else
  m_lblStatus->setText(status);
#endif
}

void MainWindow::createMenuBar()
{
  auto menuFile = new QMenu(tr("File"), this);
  menuFile->addAction(m_actionStartCore);
  menuFile->addAction(m_actionStopCore);
  menuFile->addSeparator();
  menuFile->addAction(m_actionQuit);

  auto menuEdit = new QMenu(tr("Edit"), this);
  menuEdit->addAction(m_actionSettings);

  auto menuHelp = new QMenu(tr("Help"), this);
  menuHelp->addAction(m_actionAbout);
  menuHelp->addAction(m_actionReportBug);
  menuHelp->addSeparator();
  menuHelp->addAction(m_actionClearSettings);

#ifdef DESKFLOW_BRIDGE
  auto menuBar = new bridge::MenuBar(this);
  menuFile->menuAction()->setProperty("bridgeGlyph", "folder");
  menuEdit->menuAction()->setProperty("bridgeGlyph", "gear");
  menuHelp->menuAction()->setProperty("bridgeGlyph", "help");
#else
  auto menuBar = new QMenuBar(this);
#endif
  menuBar->addMenu(menuFile);
  menuBar->addMenu(menuEdit);
  menuBar->addMenu(menuHelp);

  setMenuBar(menuBar);
}

void MainWindow::setupTrayIcon()
{
  auto trayMenu = new QMenu(this);
  trayMenu->addActions({m_actionStartCore, m_actionStopCore, m_actionMinimize, m_actionRestore, m_actionTrayQuit});
  trayMenu->insertSeparator(m_actionMinimize);
  trayMenu->insertSeparator(m_actionTrayQuit);
  m_trayIcon->setContextMenu(trayMenu);

  setIcon();
#ifdef DESKFLOW_BRIDGE
  if (!bridge::preview())
#endif
  m_trayIcon->show();
}

void MainWindow::applyConfig()
{
  const bool managed = Settings::value(Settings::Core::ProcessMode).value<Settings::ProcessMode>() ==
                       Settings::ProcessMode::Service;
  ui->lineHostname->setReadOnly(managed);
  ui->rbModeServer->setEnabled(!managed);
  ui->rbModeClient->setEnabled(!managed);
  ui->btnEditName->setEnabled(!managed);
  if (managed) {
    const auto tip = bridge::uiText("当前角色、主机地址和权限由安装目录中的 BridgeService.ini 管理。");
    ui->lineHostname->setToolTip(tip);
    ui->rbModeServer->setToolTip(tip);
    ui->rbModeClient->setToolTip(tip);
  }
  ui->lineHostname->setText(Settings::value(Settings::Client::RemoteHost).toString());
  updateLocalFingerprint();
  setIcon();

  const auto coreMode = Settings::value(Settings::Core::CoreMode).value<Settings::CoreMode>();

  if (coreMode == Settings::CoreMode::None)
    return;
  updateModeControls(coreMode == Settings::CoreMode::Server);
}

void MainWindow::saveSettings()
{
  if (ui->rbModeClient->isChecked()) {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Client);
  } else if (ui->rbModeServer->isChecked()) {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Server);
  }
  Settings::setValue(Settings::Client::RemoteHost, ui->lineHostname->text());
  Settings::save();
}

void MainWindow::setIcon()
{
#ifdef DESKFLOW_BRIDGE
  // Ignore the legacy symbolic tray preference, including saved profiles.
  const auto icon = bridge::appIcon();
  QApplication::setWindowIcon(icon);
  m_trayIcon->setIcon(icon);
#else
  const bool symbolicIcon = Settings::value(Settings::Gui::SymbolicTrayIcon).toBool();
#ifndef Q_OS_MAC
  // Use the packed resource path when theme lookup yields an invisible icon.
  QString iconString = QStringLiteral(":/icons/deskflow-%1/apps/64/deskflow").arg(iconMode());
  if (symbolicIcon)
    iconString.append(QStringLiteral("-symbolic"));
  m_trayIcon->setIcon(QIcon(iconString));
#else
  if (symbolicIcon) {
    auto icon = QIcon::fromTheme(QStringLiteral("deskflow-symbolic"));
    icon.setIsMask(true);
    m_trayIcon->setIcon(icon);
  } else {
    m_trayIcon->setIcon(QIcon::fromTheme(QStringLiteral("deskflow")));
  }
#endif
#endif
}

void MainWindow::handleLogLine(const QString &line)
{
#ifdef DESKFLOW_BRIDGE
  if(line.contains("switch from ") || line.endsWith("leaving screen"))
    bridge::call(19,line.trimmed());
#endif
  const int kScrollBottomThreshold = 2;

  QScrollBar *verticalScroll = ui->textLog->verticalScrollBar();
  int currentScroll = verticalScroll->value();
  int maxScroll = verticalScroll->maximum();
  const auto scrollAtBottom = qAbs(currentScroll - maxScroll) <= kScrollBottomThreshold;

  // only trim end instead of the whole line to prevent tab-indented debug
  // filenames from losing their indentation.
  ui->textLog->appendPlainText(line.trimmed());

  if (scrollAtBottom) {
    verticalScroll->setValue(verticalScroll->maximum());
    ui->textLog->horizontalScrollBar()->setValue(0);
  }

  updateFromLogLine(line);
}

void MainWindow::updateFromLogLine(const QString &line)
{
  checkConnected(line);
  checkFingerprint(line);
}

void MainWindow::checkConnected(const QString &line)
{
  if (ui->rbModeServer->isChecked()) {
    m_serverConnection.handleLogLine(line);
  } else {
    m_clientConnection.handleLogLine(line);
  }
}

void MainWindow::checkFingerprint(const QString &line)
{
  static const QRegularExpression re(R"(.*peer fingerprint: \(SHA1\) ([A-F0-9:]+) \(SHA256\) ([A-F0-9:]+))");
  auto match = re.match(line);
  if (!match.hasMatch()) {
    return;
  }

  const deskflow::FingerprintData sha1 = {
      deskflow::fingerprintTypeToString(deskflow::FingerprintType::SHA1),
      deskflow::string::fromHex(match.captured(1).toStdString())
  };

  const auto sha256Text = match.captured(2);

  const deskflow::FingerprintData sha256 = {
      deskflow::fingerprintTypeToString(deskflow::FingerprintType::SHA256),
      deskflow::string::fromHex(sha256Text.toStdString())
  };

  const bool isClient = m_coreProcess.mode() == CoreMode::Client;

  if ((isClient && m_checkedServers.contains(sha256Text)) || (!isClient && m_checkedClients.contains(sha256Text))) {
    qDebug("ignoring fingerprint, already handled");
    return;
  }

  deskflow::FingerprintDatabase db;
  db.read(trustedFingerprintDb().toStdString());

  if (db.isTrusted(sha256)) {
    qDebug("fingerprint is trusted");
    return;
  }

  if (isClient) {
    m_checkedServers.append(sha256Text);
    m_coreProcess.stop();
  } else {
    m_checkedClients.append(sha256Text);
  }

  auto dialogMode = isClient ? FingerprintDialogMode::Client : FingerprintDialogMode::Server;

  FingerprintDialog fingerprintDialog(this, {sha1, sha256}, dialogMode);
  connect(&fingerprintDialog, &FingerprintDialog::requestLocalPrintsDialog, this, &MainWindow::showMyFingerprint);

  if (fingerprintDialog.exec() == QDialog::Accepted) {
    db.addTrusted(sha256);
    db.write(trustedFingerprintDb().toStdString());
    if (isClient) {
      m_checkedServers.removeAll(sha256Text);
      m_coreProcess.start();
    } else {
      m_checkedClients.removeAll(sha256Text);
    }
  }
}

QString MainWindow::getTimeStamp() const
{
  return QStringLiteral("[%1]").arg(QDateTime::currentDateTime().toString(Qt::ISODate));
}

void MainWindow::showEvent(QShowEvent *event)
{
  QMainWindow::showEvent(event);
  Q_EMIT shown();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
#ifdef DESKFLOW_BRIDGE
  if(!bridge::preview() && !isMaximized() && !isMinimized())
    QSettings("DeskflowBridge","Window").setValue("frame13",QRect(pos(),size()));
#endif
  if (Settings::value(Settings::Gui::CloseToTray).toBool() && event->spontaneous()) {
    if (Settings::value(Settings::Gui::CloseReminder).toBool()) {
      messages::showCloseReminder(this);
      Settings::setValue(Settings::Gui::CloseReminder, false);
    }
    qDebug() << "hiding to tray";
    hide();
    event->ignore();
    return;
  }

#ifdef DESKFLOW_BRIDGE
  if(m_bridge && m_bridge->busy()){
    if(QMessageBox::question(this,bridge::uiText("文件正在传输"),bridge::uiText("退出将中断当前任务，仍要退出吗？"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes){
      event->ignore();return;
    }
  }
#endif
  if (m_saveOnExit) {
#ifdef DESKFLOW_BRIDGE
    if(m_bridge)m_bridge->refresh();
#else
    Settings::setValue(Settings::Gui::WindowGeometry, frameGeometry());
#endif
  }
  qDebug() << "quitting application";
  event->accept();
  QApplication::quit();
}

void MainWindow::showFirstConnectedMessage()
{
  if (Settings::value(Settings::Core::StartedBefore).toBool())
    return;
  Settings::setValue(Settings::Core::StartedBefore, true);

  const auto isServer = m_coreProcess.mode() == CoreMode::Server;
  const auto closeToTray = Settings::value(Settings::Gui::CloseToTray).toBool();

  using ProcessMode = Settings::ProcessMode;
  const auto enableService = Settings::value(Settings::Core::ProcessMode).value<ProcessMode>() == ProcessMode::Service;
  messages::showFirstConnectedMessage(this, closeToTray, enableService, isServer);
}

void MainWindow::updateStatus()
{
  const auto connection = m_coreProcess.connectionState();
  const auto process = m_coreProcess.processState();

  updateSecurityIcon(false);
  switch (process) {
    using enum CoreProcessState;

  case Starting:
    setStatus(tr("%1 is starting...").arg(kAppName));
    break;

  case RetryPending:
    setStatus(tr("%1 will retry in a moment...").arg(kAppName));
    break;

  case Stopping:
    setStatus(tr("%1 is stopping...").arg(kAppName));
    break;

  case Stopped:
    setStatus(tr("%1 is not running").arg(kAppName));
    break;

  case Started: {
    switch (connection) {
      using enum CoreConnectionState;

    case Listening: {
      if (m_coreProcess.mode() == CoreMode::Server) {
        updateSecurityIcon(true);
        setStatus(tr("%1 is waiting for clients").arg(kAppName));
      }

      break;
    }

    case Connecting:
      setStatus(tr("%1 is connecting...").arg(kAppName));
      break;

    case Connected: {
      updateSecurityIcon(true);
      setStatus(tr("%1 is connected").arg(kAppName));
      break;
    }

    case Disconnected:
      setStatus(tr("%1 is disconnected").arg(kAppName));
      break;
    }
  } break;
  }
}

void MainWindow::coreProcessStateChanged(CoreProcessState state)
{
  updateStatus();

  if (state == CoreProcessState::Started) {
    qDebug() << "recording that core has started";
    Settings::setValue(Settings::Core::StartedBefore, true);
  }

  if (state == CoreProcessState::Started || state == CoreProcessState::Starting ||
      state == CoreProcessState::RetryPending) {
    disconnect(ui->btnToggleCore, &QPushButton::clicked, m_actionStartCore, &QAction::trigger);
    connect(ui->btnToggleCore, &QPushButton::clicked, m_actionStopCore, &QAction::trigger, Qt::UniqueConnection);

#ifdef DESKFLOW_BRIDGE
    ui->btnToggleCore->setText(bridge::uiText("停止键鼠共享"));
    ui->btnToggleCore->setIcon(m_actionStopCore->icon());
#else
    ui->btnToggleCore->setText(tr("&Stop"));
    ui->btnToggleCore->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::ProcessStop));
#endif

    ui->btnApplySettings->setEnabled(true);

    m_actionStartCore->setEnabled(false);
    m_actionStopCore->setEnabled(true);

  } else {
    disconnect(ui->btnToggleCore, &QPushButton::clicked, m_actionStopCore, &QAction::trigger);
    connect(ui->btnToggleCore, &QPushButton::clicked, m_actionStartCore, &QAction::trigger, Qt::UniqueConnection);

#ifdef DESKFLOW_BRIDGE
    ui->btnToggleCore->setText(bridge::uiText("启动键鼠共享"));
    ui->btnToggleCore->setIcon(m_actionStartCore->icon());
#else
    ui->btnToggleCore->setText(tr("&Start"));
    ui->btnToggleCore->setIcon(QIcon::fromTheme(QStringLiteral("system-run")));
#endif

    ui->btnApplySettings->setEnabled(false);

    m_actionStartCore->setEnabled(true);
    m_actionStopCore->setEnabled(false);
  }
}

void MainWindow::coreConnectionStateChanged(CoreConnectionState state)
{
  qDebug() << "core connection state changed: " << static_cast<int>(state);

  updateStatus();

  // always assume connection is not secure when connection changes
  // to anything except connected. the only way the padlock shows is
  // when the correct TLS version string is detected.
  if (state != CoreConnectionState::Connected) {
    secureSocket(false);
  } else if (isVisible()) {
    showFirstConnectedMessage();
  }
}

QString MainWindow::getIPAddresses() const
{
  QStringList result;
  bool hinted = false;
  const auto localnet = QHostAddress::parseSubnet("192.168.0.0/16");
  const QList<QHostAddress> addresses = QNetworkInterface::allAddresses();

  for (const auto &address : addresses) {
    if (address.protocol() == QAbstractSocket::IPv4Protocol && address != QHostAddress(QHostAddress::LocalHost) &&
        !address.isInSubnet(QHostAddress::parseSubnet("169.254.0.0/16"))) {

      // usually 192.168.x.x is a useful ip for the user, so indicate
      // this by making it bold.
      if (!hinted && address.isInSubnet(localnet)) {
        QString format = R"(<span style="color:%1;">%2</span>)";
        result.append(format.arg(kColorTertiary, address.toString()));
        hinted = true;
      } else {
        result.append(address.toString());
      }
    }
  }

  if (result.isEmpty()) {
    result.append("Unknown");
  }

  return result.join(", ");
}

void MainWindow::updateLocalFingerprint()
{
  const bool tlsEnabled = Settings::value(Settings::Security::TlsEnabled).toBool();
  m_btnFingerprint->setVisible(tlsEnabled && QFile::exists(Settings::tlsLocalDb()));
}

void MainWindow::autoAddScreen(const QString name)
{

  int r = m_serverConfig.autoAddScreen(name);
  if (r != kAutoAddScreenOk) {
    switch (r) {
    case kAutoAddScreenManualServer:
      showConfigureServer(
          tr("Please add the server (%1) to the grid.").arg(Settings::value(Settings::Core::ScreenName).toString())
      );
      break;

    case kAutoAddScreenManualClient:
      showConfigureServer(
          tr("Please add the server (%1) to the grid.").arg(Settings::value(Settings::Core::ScreenName).toString())
      );
      break;
    }
  }
}

void MainWindow::hide()
{
#ifdef Q_OS_MAC
  macOSNativeHide();
#else
  QMainWindow::hide();
#endif
  m_actionRestore->setVisible(true);
  m_actionMinimize->setVisible(false);
}

void MainWindow::showConfigureServer(const QString &message)
{
  ServerConfigDialog dialog(this, serverConfig());
  dialog.message(message);
  if ((dialog.exec() == QDialog::Accepted) && m_coreProcess.isStarted()) {
    m_coreProcess.restart();
  }
}

void MainWindow::secureSocket(bool secureSocket)
{
  m_secureSocket = secureSocket;
  updateSecurityIcon(m_lblSecurityStatus->isVisible());
}

void MainWindow::updateScreenName()
{
  const auto screenName = Settings::value(Settings::Core::ScreenName).toString();
  ui->lblComputerName->setText(screenName);
  ui->lineEditName->setText(screenName);
  m_serverConfig.updateServerName();
}

void MainWindow::showAndActivate()
{
#ifdef Q_OS_MAC
  forceAppActive();
#endif
#ifdef DESKFLOW_BRIDGE
  if (isMinimized())
    setWindowState(windowState() & ~Qt::WindowMinimized);
  show();
  // The saved monitor may have been disconnected while we were in the tray.
  if (!isMaximized()) {
    const auto frame = frameGeometry();
    const auto screens = QGuiApplication::screens();
    const bool reachable = std::any_of(screens.begin(), screens.end(), [&frame](QScreen *screen) {
      const auto visible = screen->availableGeometry().intersected(frame);
      return visible.width() >= 200 && visible.height() >= 70 && visible.top() <= frame.top() + 12;
    });
    if (!reachable)
      move(QGuiApplication::primaryScreen()->availableGeometry().center() - QRect(QPoint(), frame.size()).center());
  }
  QWidget *target = QApplication::activeModalWidget();
  if (!target)
    target = this;
  if (target->isMinimized())
    target->setWindowState(target->windowState() & ~Qt::WindowMinimized);
  // STARTF_USESHOWWINDOW + SW_HIDE can suppress the first native show even
  // though Qt now considers the widget visible. Another QWidget::show()
  // would then be a no-op on every subsequent launch.
  auto ensureShown = [](QWidget *widget) {
    if (widget->testAttribute(Qt::WA_DontShowOnScreen))
      return;
    const HWND hwnd = reinterpret_cast<HWND>(widget->winId());
    if (IsIconic(hwnd))
      ShowWindow(hwnd, SW_RESTORE);
    else if (!IsWindowVisible(hwnd))
      ShowWindow(hwnd, widget->isMaximized() ? SW_SHOWMAXIMIZED : SW_SHOW);
  };
  ensureShown(this);
  if (target != this)
    ensureShown(target);
  target->raise();
  target->activateWindow();
  if (!target->testAttribute(Qt::WA_DontShowOnScreen))
    SetForegroundWindow(reinterpret_cast<HWND>(target->winId()));
#else
  showNormal();
  raise();
  activateWindow();
#endif
  m_actionRestore->setVisible(false);
  m_actionMinimize->setVisible(true);
}

void MainWindow::showHostNameEditor()
{
  ui->lineEditName->show();
  ui->lblComputerName->hide();
  ui->btnEditName->hide();
  ui->lineEditName->setFocus();
}

void MainWindow::setHostName()
{
  ui->lineEditName->hide();
  ui->lblComputerName->show();
  ui->btnEditName->show();

  QString text = ui->lineEditName->text();
  const auto screenName = Settings::value(Settings::Core::ScreenName).toString();
  bool existingScreen = serverConfig().screenExists(text) && (text != screenName);

  if (!ui->lineEditName->hasAcceptableInput() || text.isEmpty() || existingScreen) {
    blockSignals(true);
    ui->lineEditName->setText(screenName);
    blockSignals(false);

    const auto title = tr("Invalid Screen Name");
    QString body;
    if (existingScreen) {
      body = tr("Screen name already exists");
    } else {
      body =
          tr("The name you have chosen is invalid.\n\n"
             "Valid names:\n"
             "• Use letters and numbers\n"
             "• May also use _ or -\n"
             "• Are between 1 and 255 characters");
    }
    QMessageBox::information(this, title, body);
    return;
  }

  ui->lblComputerName->setText(ui->lineEditName->text());
  Settings::setValue(Settings::Core::ScreenName, ui->lineEditName->text());
  applyConfig();
}

QString MainWindow::trustedFingerprintDb()
{
  const bool isClient = m_coreProcess.mode() == CoreMode::Client;
  return isClient ? Settings::tlsTrustedServersDb() : Settings::tlsTrustedClientsDb();
}

bool MainWindow::regenerateLocalFingerprints()
{
  const auto certificate = Settings::value(Settings::Security::Certificate).toString();
  if (!QFile::exists(certificate) && !m_tlsUtility.generateCertificate()) {
    return false;
  }

  TlsCertificate tls;
  if (!tls.generateFingerprint(certificate)) {
    return false;
  }

  updateLocalFingerprint();
  return true;
}


#ifdef DESKFLOW_BRIDGE
void MainWindow::bridgeInitialize()
{
  // Windows appends the application display name to a distinct window title.
  setWindowTitle(QApplication::applicationDisplayName());
  auto logo=new QLabel(menuBar());
  logo->setAccessibleName(QApplication::applicationDisplayName());
  logo->setPixmap(bridge::logo(28,devicePixelRatioF()));
  logo->setContentsMargins(8,2,14,2);
  menuBar()->setCornerWidget(logo,Qt::TopRightCorner);
  setMinimumWidth(bridge::compactLanguage()?728:850);
  ui->lblIpAddresses->setWordWrap(true);
  ui->groupBox->setStyleSheet({});
  ui->btnToggleLog->setToolTip(bridge::uiText("展开或收起运行日志"));
  ui->labelComputerName->setText(bridge::uiText("本机名称"));
  ui->lblIpAddresses->setText(bridge::uiText("本机地址   ")+getIPAddresses());
  ui->rbModeServer->setText(bridge::uiText("共享本机键鼠（主机）"));
  ui->rbModeClient->setText(bridge::uiText("使用对方键鼠（客户端）"));
  ui->btnConfigureServer->setText(bridge::uiText("屏幕布局与规则"));
  ui->btnEditName->setToolTip(bridge::uiText("编辑本机名称"));
  ui->btnSaveServerConfig->setToolTip(bridge::uiText("导出主机配置"));
  ui->m_pLabelServerName->setText(bridge::uiText("主机地址"));
  ui->lineHostname->setToolTip(bridge::uiText("输入主机名或 IP 地址"));
  ui->btnConnect->setText(bridge::uiText("连接"));
  ui->lblLog->setText(bridge::uiText("运行日志"));
  ui->btnApplySettings->setText(bridge::uiText("应用设置"));
  ui->btnToggleCore->setText(bridge::uiText("启动键鼠共享"));
  m_btnFingerprint->setToolTip(bridge::uiText("查看本机证书指纹"));
  m_actionSettings->setText(bridge::uiText("DeskTwirl 设置…"));
  m_actionStartCore->setText(bridge::uiText("启动键鼠共享"));
  m_actionStopCore->setText(bridge::uiText("停止键鼠共享"));
  m_actionMinimize->setText(bridge::uiText("最小化到托盘"));
  m_actionRestore->setText(bridge::uiText("打开 ")+QApplication::applicationDisplayName());
  m_actionQuit->setText(bridge::uiText("退出"));
  m_actionTrayQuit->setText(bridge::uiText("退出"));
  m_actionAbout->setText(bridge::uiText("关于 ")+QApplication::applicationDisplayName());
  m_actionClearSettings->setText(bridge::uiText("清除设置"));
  m_actionReportBug->setText(bridge::uiText("Deskflow 上游帮助"));
  m_actionStartCore->setIcon(bridge::symbol("start"));
  m_actionStopCore->setIcon(bridge::symbol("stop"));
  m_actionQuit->setIcon(bridge::symbol("exit"));
  m_actionTrayQuit->setIcon(m_actionQuit->icon());
  m_actionSettings->setIcon(bridge::symbol("gear"));
  m_actionAbout->setIcon(bridge::symbol("help"));
  m_actionReportBug->setIcon(bridge::symbol("external"));
  m_actionClearSettings->setIcon(bridge::symbol("retry"));
  auto menus=menuBar()->actions();
  if(menus.size()>=3){menus[0]->setText(bridge::uiText("文件"));menus[1]->setText(bridge::uiText("设置"));menus[2]->setText(bridge::uiText("帮助"));}
  auto menu=new QMenu(bridge::uiText("互传"),this);
  menu->menuAction()->setProperty("bridgeGlyph","transfer");
  menuBar()->insertMenu(menus.at(1),menu);
  m_bridge=new bridge::Panel(ui->topLevelWidget,m_trayIcon);
  m_bridge->installMenu(menu);
  m_bridge->installMenu(m_trayIcon->contextMenu(),m_actionMinimize);
  auto layout=qobject_cast<QVBoxLayout*>(ui->topLevelWidget->layout());
  layout->insertWidget(layout->indexOf(ui->frameLog),m_bridge);
  layout->setContentsMargins(16,7,16,8);
  layout->setSpacing(12);
  layout->setStretchFactor(m_bridge,1);
  ui->topLevelWidget->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);

  // The existing radio buttons, layout dialog, core controls and service settings
  // retain their original signal connections.
  auto modes=qobject_cast<QVBoxLayout*>(ui->groupBox->layout());
  modes->removeWidget(ui->widgetModeSelection);modes->removeWidget(ui->widgetModeOptions);
  auto controls=new QHBoxLayout();
  controls->setContentsMargins(0,0,0,0);controls->setSpacing(12);
  for(auto w:{ui->widgetModeSelection,ui->widgetModeOptions,ui->serverOptions,ui->clientOptions}){
    w->layout()->setContentsMargins(0,0,0,0);w->layout()->setSpacing(10);
  }
  ui->widgetModeSelection->layout()->setSpacing(18);
  ui->rbModeServer->setText(bridge::uiText("共享本机键鼠"));ui->rbModeClient->setText(bridge::uiText("使用对方键鼠"));
  ui->btnSaveServerConfig->setObjectName("softTool");ui->btnSaveServerConfig->setFixedSize(36,32);
  ui->btnSaveServerConfig->setIconSize(QSize(16,16));
  ui->btnSaveServerConfig->setStyleSheet("padding: 1px;");
  ui->m_pLabelServerName->setText(bridge::uiText("主机"));
  ui->lineHostname->setMinimumWidth(115);ui->lineHostname->setMaximumWidth(260);
  ui->btnConfigureServer->setIcon(bridge::symbol("gear"));
  ui->btnConfigureServer->setText(bridge::uiText("屏幕布局与规则"));
  ui->btnToggleCore->setObjectName("Stop");
  ui->btnToggleCore->setToolTip(bridge::uiText("启动或停止键鼠共享，文件连接也会随之变化"));
  ui->btnApplySettings->setText(bridge::uiText("应用"));
  controls->addWidget(ui->widgetModeSelection);controls->addStretch();controls->addWidget(ui->widgetModeOptions);
  modes->setContentsMargins(18,6,18,12);
  modes->setSpacing(8);
  modes->addWidget(m_bridge->deviceView());
  auto divider=new QFrame(ui->groupBox);divider->setObjectName("Line");divider->setFixedHeight(1);
  modes->addWidget(divider);modes->addLayout(controls);
  ui->widget->hide();ui->lblIpAddresses->hide();
  auto appearance=menus.at(1)->menu()->addAction(bridge::symbol("tune"),bridge::uiText("个性化…"));
  connect(appearance,&QAction::triggered,this,[this]{m_bridge->personalize();});
  menus.at(1)->menu()->addSeparator();
  auto identity=menus.at(1)->menu()->addAction(bridge::uiText("本机名称与全部 IP 地址"));
  identity->setCheckable(true);
  connect(identity,&QAction::toggled,this,[this](bool on){
    ui->widget->setVisible(on); ui->lblIpAddresses->setVisible(on);
    if(on)ui->lblIpAddresses->setText(bridge::uiText("本机地址    ")+getIPAddresses());
  });
  auto diag=menus.at(2)->menu()->addAction(bridge::symbol("signal"),bridge::uiText("连接诊断"));
  auto updates=menus.at(2)->menu()->addAction(bridge::symbol("retry"),bridge::uiText("检查更新…"));
  m_trayIcon->contextMenu()->insertAction(m_actionTrayQuit,updates);
  connect(updates,&QAction::triggered,this,[this]{bridge::showUpdates(this);});
  connect(diag,&QAction::triggered,this,[this]{m_bridge->details(2);});
  ui->frameLog->layout()->setContentsMargins(0,0,0,0);
  ui->frameLog->setFrameShape(QFrame::NoFrame);
  ui->textLog->setMaximumBlockCount(1800);
  auto logFont=bridge::typeface(12);
  logFont.setFamilies({"Consolas","Microsoft YaHei UI"});
  ui->textLog->setFont(logFont);ui->textLog->setMinimumHeight(100);
  ui->textLog->setPlaceholderText(bridge::uiText("等待新的键鼠和连接事件…"));
  ui->statusBar->setMinimumHeight(34);
  m_lblStatus->setStyleSheet("font-size:12px;padding-left:3px;");
  auto info=new QPushButton(bridge::symbol("signal"),bridge::uiText("连接诊断"),ui->statusBar);
  info->setObjectName("Quiet");info->setCursor(Qt::PointingHandCursor);
  connect(info,&QPushButton::clicked,this,[this]{m_bridge->details(2);});
  ui->statusBar->addPermanentWidget(info);
  if(bridge::preview()){
    QTimer::singleShot(380,this,[this]{
      m_bridge->personalize();
      m_bridge->showPreviewPages();
      bridge::showUpdates(this);
      SettingsDialog dialog(this,m_serverConfig,m_coreProcess);
      dialog.setAttribute(Qt::WA_DontShowOnScreen,true);dialog.show();
      const auto dir=QCoreApplication::applicationDirPath();
      AboutDialog about(this);
      about.setAttribute(Qt::WA_DontShowOnScreen,true);
      about.show();
      about.grab().save(dir+"/about.png");
      if (auto credits=about.findChild<QPushButton*>("AboutCredits")){
        credits->click();
        about.grab().save(dir+"/credits.png");
      }
      m_trayIcon->icon().pixmap(QSize(64,64),1.0).save(dir+"/tray.png");
      about.hide();
      QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
      dialog.grab().save(dir+"/preferences.png");
      if(auto pages=dialog.findChild<QTabWidget*>("SettingsPages")){
        pages->setCurrentIndex(1);
        dialog.grab().save(dir+"/connection.png");
        pages->setCurrentIndex(2);
        dialog.grab().save(dir+"/advanced.png");
      }
      dialog.hide();
      if(m_coreProcess.mode()==CoreMode::Server){
        ServerConfigDialog layout(this,m_serverConfig);
        layout.setAttribute(Qt::WA_DontShowOnScreen,true);
        layout.show();layout.adjustSize();
        layout.grab().save(dir+"/layout.png");layout.hide();
      }
    });
  }else if(bridge::arguments().contains("--inspect-ui")){
    // Only render our own hidden widgets during an explicit post-install smoke test.
    QTimer::singleShot(12500,this,[this]{
      if(isVisible() || m_bridge->busy() || !ui->textLog->isHidden())return;
      m_bridge->refresh();
      grab().save(QCoreApplication::applicationDirPath()+"/live-bridge.png");
      m_bridge->showPreviewPages();
    });
  }
}
void MainWindow::bridgeSecondInstance()
{
  while(auto peer=m_guiDupeChecker->nextPendingConnection()){
    peer->setParent(this);
    auto receive=[this,peer]{
      if(peer->property("handled").toBool())return;
      if(peer->bytesAvailable()>262144){peer->abort();return;}
      if(!peer->canReadLine())return;
      peer->setProperty("handled",true);
      const auto request=QJsonDocument::fromJson(peer->readLine());
      if(!request.isArray()){peer->abort();return;}
      const auto data=request.array();
      const bool trayOnly=!data.isEmpty() && data.first().toString()=="--tray";
      if(!trayOnly)showAndActivate();
      // Acknowledge before opening the modal Send To confirmation dialog.
      const auto hwnd=reinterpret_cast<HWND>(winId());
      peer->write(trayOnly || (IsWindowVisible(hwnd) && !IsIconic(hwnd)) ? "1" : "0",1);
      peer->flush();
      if(data.isEmpty() || data.first().toString()!="--send")return;
      QStringList files;
      for(qsizetype i=1;i<data.size();i++)if(data.at(i).isString())files<<data.at(i).toString();
      if(!files.isEmpty())m_bridge->submit(files,true);
    };
    connect(peer,&QLocalSocket::readyRead,this,receive);
    connect(peer,&QLocalSocket::disconnected,peer,&QObject::deleteLater);
    QTimer::singleShot(6000,peer,&QObject::deleteLater);
    receive();
  }
}
#endif
