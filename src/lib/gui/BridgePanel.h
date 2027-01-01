// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#pragma once
#include <QWidget>
#include <QSystemTrayIcon>
#include <QSettings>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QCheckBox>
#include <QTimer>
#include <QMenu>
#include <QMimeData>
#include <QPointer>
#include <QDialog>
#include <QTableWidget>
#include <QComboBox>
#include <QTabWidget>
#include <QElapsedTimer>

namespace bridge {
inline const QString guiSocketName = QStringLiteral("deskflow-bridge-gui-v1");
using Dispatch = int (__cdecl *)(int, const wchar_t*, wchar_t*, int);
extern Dispatch api;
int call(int op,const QString &text={});
QString query(int op);
QStringList arguments();
bool preview();
bool hasServiceCore(bool server);
QString serviceDirectory();
void initAppearance();
void showUpdates(QWidget *parent);
class Devices;
class LatencyPlot;

class Panel final : public QWidget {
public:
  Panel(QWidget *parent,QSystemTrayIcon *tray);
  void start();
  void submit(const QStringList &paths,bool confirm=false);
  void installMenu(QMenu *menu,QAction *before=nullptr);
  void personalize();
  void showFolder(int which);
  void refresh();
  bool busy() const {return call(2)&2;}
  QWidget *deviceView() const;
  void details(int tab=0);
  void showPreviewPages();
private:
  void queue();
  void pick(bool folder);
  QStringList files(const QMimeData *mime) const;
  void dragEnterEvent(QDragEnterEvent *event) override;
  void dragLeaveEvent(QDragLeaveEvent *event) override;
  void dropEvent(QDropEvent *event) override;
  void setHighlight(bool);
  void createDetails();
  void renderHistory();
  void updateDetails(bool immediate=false);
  void collectEvents();
  void trackProgress(bool transferring);
  void queueAction(bool retry);
  QSettings prefs{"DeskflowBridge","FileSharing"};
  QSystemTrayIcon *tray;
  QTimer poll;
  Devices *devices;
  QFrame *zone;
  QLabel *state,*message,*phase,*readout,*timing;
  QPushButton *selectFiles,*selectFolder,*tasks,*paste,*sharedDesktop;
  QCheckBox *drag,*fileClipboard;
  QAction *pause,*clipAction;
  QProgressBar *bar;
  QStringList metrics,history;
  QString opId,latestQueue;
  qint64 lastByte=0,lastSample=0,lastPingStamp=-1,lastDetail=0;
  double speed=0;
  QVector<int> pings;
  int flags=0;
  QPointer<QDialog> detail;
  QTabWidget *tabs=nullptr;
  QTableWidget *table=nullptr,*waiting=nullptr;
  QComboBox *filter=nullptr;
  QLabel *summary=nullptr,*health=nullptr,*lastDetailState=nullptr,*samples=nullptr;
  QPushButton *retryBtn=nullptr,*removeBtn=nullptr,*resetBtn=nullptr,*clearBtn=nullptr;
  LatencyPlot *chart=nullptr;
};
}
