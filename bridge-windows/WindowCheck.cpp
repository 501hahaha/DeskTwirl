// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Run next to the built UI DLL. Preview mode skips the file agent and the
// single-instance listener, so a running Bridge can stay connected.
#include <QApplication>
#include <QMainWindow>
#include <QMenuBar>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QTimer>
#include <cstdio>
#include <cwchar>

using Dispatch = int (__cdecl *)(int, const wchar_t *, wchar_t *, int);
extern "C" __declspec(dllimport) int __cdecl BridgeMain(Dispatch);
static bool passed = false;

static void checkWindow()
{
  QMainWindow *window = nullptr;
  for (auto *widget : QApplication::topLevelWidgets())
    if (auto *main = qobject_cast<QMainWindow *>(widget))
      window = main;
  if (!window || !window->testAttribute(Qt::WA_DontShowOnScreen))
    return;
  auto *tray = window->findChild<QSystemTrayIcon *>();
  if (!tray)
    return;
  window->hide();
  tray->activated(QSystemTrayIcon::Context);
  if (window->isVisible())
    return;
  tray->activated(QSystemTrayIcon::DoubleClick);
  if (!window->isVisible())
    return;
  window->hide();
  tray->activated(QSystemTrayIcon::Trigger);
  tray->activated(QSystemTrayIcon::DoubleClick);
  tray->activated(QSystemTrayIcon::Trigger);
  if (!window->isVisible())
    return;
  window->showMinimized();
  tray->activated(QSystemTrayIcon::Trigger);
  if (!window->isVisible() || window->isMinimized())
    return;
  std::puts("PASS tray context, double click, mixed notifications, restore");

  auto *bar = window->menuBar();
  const QStringList labels{"文件", "互传", "设置", "帮助"};
  const auto actions = bar->actions();
  if (actions.size() != labels.size())
    return;
  int right = 0;
  for (int i = 0; i < actions.size(); ++i) {
    auto *action = actions[i];
    auto *menu = action->menu();
    const auto rect = bar->actionGeometry(action);
    if (!menu || menu->isEmpty() || action->text() != labels[i] ||
        rect.left() < right || rect.width() < bar->fontMetrics().horizontalAdvance(labels[i]) + 34 ||
        bar->actionAt(rect.center()) != action)
      return;
    right = rect.right();
    menu->setAttribute(Qt::WA_DontShowOnScreen);
    menu->ensurePolished();
    menu->adjustSize();
    menu->setActiveAction(menu->actions().constFirst());
    menu->grab().save(QString("menu-%1.png").arg(i));
  }
  std::puts("PASS menu titles, dropdown actions, spacing and hit testing");
  passed = true;
}

static int __cdecl preview(int op, const wchar_t *, wchar_t *result, int capacity)
{
  static bool scheduled = false;
  if (op == 10 && result && capacity >= 10) {
    if (!scheduled) {
      scheduled = true;
      QTimer::singleShot(100, qApp, checkWindow);
    }
    std::wcscpy(result, L"--preview");
    return 9;
  }
  return 0;
}

int main()
{
  const int rc = BridgeMain(preview);
  return passed && rc == 0 ? 0 : 1;
}
