// SPDX-FileCopyrightText: 2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#pragma once
#include "gui/BridgeVisuals.h"
#include "gui/BridgePanel.h"
#include "AboutDialog.h"
#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

namespace bridge {

// A check box keeps native keyboard, focus and accessibility semantics.
class PreferenceSwitch final : public QCheckBox {
public:
  PreferenceSwitch(const QString &title, const QString &hint, QWidget *parent)
      : QCheckBox(title,parent), m_hint(hint) {
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(title);
    setAccessibleDescription(hint);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
  }
  QSize sizeHint() const override { return {300,m_hint.isEmpty()?42:60}; }
  QSize minimumSizeHint() const override { return sizeHint(); }
protected:
  bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    if (!isEnabled()) p.setOpacity(.56);
    const int y = height()/2, room = width()-60;
    p.setFont(typeface(14,500));
    p.setPen(ink());
    p.drawText(QRect(2,m_hint.isEmpty()?y-11:y-21,room,22),Qt::AlignVCenter,
               p.fontMetrics().elidedText(text(),Qt::ElideRight,room));
    if (!m_hint.isEmpty()) {
      p.setFont(typeface(12));
      p.setPen(muted());
      p.drawText(QRect(2,y+1,room,18),Qt::AlignVCenter,
                 p.fontMetrics().elidedText(m_hint,Qt::ElideRight,room));
    }
    auto fill=isChecked()?primaryFill():tone("#abb9cb","#53677d");
    if (underMouse() && isEnabled()) fill=fill.lighter(108);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(QRectF(width()-38,y-10,36,20),10,10);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(width()-(isChecked()?12:28),y),7,7);
    if (hasFocus()) {
      p.setBrush(Qt::NoBrush);
      p.setPen(QPen(accent(),1,Qt::DotLine));
      p.drawRoundedRect(rect().adjusted(0,1,-1,-2),6,6);
    }
  }
private:
  QString m_hint;
};

// Only the form changes. SettingsDialog remains the owner of values, permissions
// and signals. Upstream builds continue to use the Designer form.
struct SettingsForm {
  QTabWidget *tabWidget;
  QDialogButtonBox *buttonBox;
  QCheckBox *cbPreventSleep, *cbLanguageSync, *cbScrollDirection, *cbCloseToTray, *cbAutoHide;
  QCheckBox *cbLogToFile, *cbRequireClientCert, *cbStopOnDeskSwitch, *cbElevateDaemon;
  QCheckBox *groupSecurity, *groupService;
  QFrame *serviceCard, *securityFields;
  QWidget *widgetLogFilename, *widgetTlsCert;
  QLabel *portable, *lblTlsKeyLength, *lblTlsCertInfo, *lblTlsCert, *managedNotice;
  QLineEdit *lineLogFilename, *lineTlsCertPath, *lineInterface;
  QComboBox *comboTlsKeyLength, *comboLogLevel;
  QComboBox *language;
  QCheckBox *autoUpdates;
  QSpinBox *sbPort;
  QPushButton *btnTlsRegenCert, *btnTlsCertPath, *btnBrowseLog;

  static QLabel *label(const QString &text,int px=13,int weight=400,bool secondary=false) {
    auto l=new QLabel(text);
    l->setFont(typeface(px,weight));
    if (secondary) l->setObjectName("Muted");
    return l;
  }

  static QVBoxLayout *card(QVBoxLayout *page,const QString &title) {
    page->addWidget(label(title,14,600));
    auto frame=new QFrame;
    frame->setObjectName("Well");
    auto box=new QVBoxLayout(frame);
    box->setContentsMargins(16,4,16,4);
    box->setSpacing(0);
    page->addWidget(frame);
    return box;
  }

  static void divider(QVBoxLayout *layout) {
    auto rule=new QFrame;
    rule->setObjectName("Line");
    rule->setFixedHeight(1);
    layout->addWidget(rule);
  }

  static QCheckBox *option(QVBoxLayout *box,const QString &name,const QString &text,
                           const QString &hint={}) {
    if (box->count()) divider(box);
    auto toggle=new PreferenceSwitch(text,hint,box->parentWidget());
    toggle->setObjectName(name);
    box->addWidget(toggle);
    return toggle;
  }

  static QHBoxLayout *row(QVBoxLayout *box) {
    auto line=new QHBoxLayout;
    line->setContentsMargins(2,7,2,7);
    line->setSpacing(10);
    box->addLayout(line);
    return line;
  }

  static QPushButton *browse(const QString &text) {
    auto button=new QPushButton(symbol("folder"),"");
    button->setFixedWidth(38);
    button->setAccessibleName(text);
    button->setToolTip(text);
    button->setAutoDefault(false);
    button->setCursor(Qt::PointingHandCursor);
    return button;
  }

  QVBoxLayout *page(const QString &title) {
    auto scroll=new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto body=new QWidget;
    auto layout=new QVBoxLayout(body);
    layout->setContentsMargins(24,21,24,18);
    layout->setSpacing(9);
    layout->setAlignment(Qt::AlignTop);
    layout->addWidget(label(title,22,650));
    layout->addSpacing(4);
    scroll->setWidget(body);
    tabWidget->addTab(scroll,title);
    return layout;
  }

  void general() {
    auto body=page(bridge::uiText("常规"));
    auto prefs=card(body,uiText("界面语言"));
    auto picker=row(prefs);
    language=new QComboBox;
    language->setObjectName("interfaceLanguage");
    language->setAccessibleName(uiText("界面语言"));
    language->addItem(uiText("跟随系统"),"auto");
    language->addItem("简体中文","zh-CN");
    language->addItem("繁體中文","zh-TW");
    language->addItem("English","en");
    language->addItem("日本語","ja");
    language->addItem("한국어","ko");
    language->setCurrentIndex(qMax(0,language->findData(query(27))));
    picker->addWidget(language,1);
    picker->addWidget(label(uiText("下次启动时生效"),12,400,true));
    autoUpdates=option(prefs,"autoUpdates",uiText("启动时检查更新"),uiText("仅检查，不会自动安装"));
    autoUpdates->setChecked(call(29)!=0);
    auto app=card(body,bridge::uiText("启动与窗口"));
    cbAutoHide=option(app,"cbAutoHide",bridge::uiText("启动时隐藏主窗口"),bridge::uiText("可从系统托盘打开 DeskTwirl"));
    cbCloseToTray=option(app,"cbCloseToTray",bridge::uiText("关闭窗口后保留在系统托盘"));
    cbPreventSleep=option(app,"cbPreventSleep",bridge::uiText("阻止本机自动休眠"));
    body->addSpacing(5);
    auto keys=card(body,bridge::uiText("键鼠行为"));
    cbLanguageSync=option(keys,"cbLanguageSync",bridge::uiText("跟随主机的输入语言"),bridge::uiText("使用对方键鼠时生效"));
    cbScrollDirection=option(keys,"cbScrollDirection",bridge::uiText("反转鼠标滚轮方向"),bridge::uiText("仅影响来自主机的滚动输入"));
    body->addStretch();
  }

  void network() {
    auto body=page(bridge::uiText("连接与安全"));
    auto network=card(body,bridge::uiText("网络连接"));
    auto host=row(network);
    sbPort=new QSpinBox;
    sbPort->setObjectName("sbPort");
    sbPort->setRange(0,65535);
    sbPort->setButtonSymbols(QAbstractSpinBox::NoButtons);
    sbPort->setMinimumWidth(94);
    sbPort->setAccessibleName(bridge::uiText("端口"));
    host->addWidget(label(bridge::uiText("端口")));
    host->addWidget(sbPort);
    host->addSpacing(6);
    host->addWidget(label(bridge::uiText("绑定地址")));
    lineInterface=new QLineEdit;
    lineInterface->setObjectName("lineInterface");
    lineInterface->setPlaceholderText(bridge::uiText("默认地址"));
    lineInterface->setAccessibleName(bridge::uiText("绑定地址"));
    host->addWidget(lineInterface,1);
    body->addSpacing(5);
    auto security=card(body,bridge::uiText("传输安全"));
    groupSecurity=option(security,"groupSecurity",bridge::uiText("启用 TLS 加密"),bridge::uiText("用于键鼠与原生剪贴板连接"));
    divider(security);
    securityFields=new QFrame;
    auto fields=new QVBoxLayout(securityFields);
    fields->setContentsMargins(0,0,0,0);
    fields->setSpacing(0);
    security->addWidget(securityFields);
    widgetTlsCert=new QWidget;
    fields->addWidget(widgetTlsCert);
    auto path=new QHBoxLayout(widgetTlsCert);
    path->setContentsMargins(2,9,2,2);
    path->setSpacing(8);
    lblTlsCert=label(bridge::uiText("证书文件"));
    lblTlsCertInfo=label("");
    lineTlsCertPath=new QLineEdit;
    lineTlsCertPath->setObjectName("lineTlsCertPath");
    lineTlsCertPath->setAccessibleName(bridge::uiText("证书文件"));
    btnTlsCertPath=browse(bridge::uiText("选择证书文件"));
    path->addWidget(lblTlsCert);
    path->addWidget(lineTlsCertPath,1);
    path->addWidget(btnTlsCertPath);
    auto key=row(fields);
    lblTlsKeyLength=label(bridge::uiText("密钥长度"));
    comboTlsKeyLength=new QComboBox;
    comboTlsKeyLength->setObjectName("comboTlsKeyLength");
    comboTlsKeyLength->addItems({"1024","2048","4096"});
    comboTlsKeyLength->setAccessibleName(bridge::uiText("密钥长度"));
    comboTlsKeyLength->setMinimumWidth(110);
    btnTlsRegenCert=new QPushButton(symbol("retry"),bridge::uiText("重新生成证书"));
    btnTlsRegenCert->setAutoDefault(false);
    btnTlsRegenCert->setToolTip(bridge::uiText("生成后需重新核对两端的证书指纹"));
    key->addWidget(lblTlsKeyLength);
    key->addWidget(comboTlsKeyLength);
    key->addWidget(lblTlsCertInfo);
    key->addStretch();
    key->addWidget(btnTlsRegenCert);
    cbRequireClientCert=option(fields,"cbRequireClientCert",bridge::uiText("校验客户端证书"));
    managedNotice=label(bridge::uiText("连接和证书设置由 Windows 后台服务管理。"),12,400,true);
    body->addWidget(managedNotice);
    body->addStretch();
  }

  void advanced() {
    auto body=page(bridge::uiText("日志与服务"));
    auto logs=card(body,bridge::uiText("运行日志"));
    auto level=row(logs);
    comboLogLevel=new QComboBox;
    comboLogLevel->setAccessibleName(bridge::uiText("日志级别"));
    comboLogLevel->addItems({bridge::uiText("信息"),bridge::uiText("调试"),bridge::uiText("调试 1"),bridge::uiText("调试 2")});
    comboLogLevel->setMinimumWidth(123);
    level->addWidget(label(bridge::uiText("日志级别")));
    level->addStretch();
    level->addWidget(comboLogLevel);
    cbLogToFile=option(logs,"cbLogToFile",bridge::uiText("将日志写入文件"));
    widgetLogFilename=new QWidget;
    logs->addWidget(widgetLogFilename);
    auto path=new QHBoxLayout(widgetLogFilename);
    path->setContentsMargins(2,0,2,8);
    lineLogFilename=new QLineEdit;
    lineLogFilename->setObjectName("lineLogFilename");
    lineLogFilename->setAccessibleName(bridge::uiText("日志文件"));
    btnBrowseLog=browse(bridge::uiText("选择日志文件"));
    path->addWidget(label(bridge::uiText("日志文件")));
    path->addWidget(lineLogFilename,1);
    path->addWidget(btnBrowseLog);
    body->addSpacing(5);
    auto service=card(body,bridge::uiText("Windows 服务"));
    serviceCard=qobject_cast<QFrame*>(service->parentWidget());
    groupService=option(service,"groupService",bridge::uiText("使用 Windows 后台服务"));
    cbStopOnDeskSwitch=option(service,"cbStopOnDeskSwitch",bridge::uiText("仅在登录和 UAC 提示时使用系统权限"));
    cbElevateDaemon=option(service,"cbElevateDaemon",bridge::uiText("始终使用系统权限"));
    portable=label(bridge::uiText("当前使用独立配置文件。后台服务选项仅在系统配置模式下可用。"),13,400,true);
    portable->setObjectName("PortableInfo");
    portable->setWordWrap(true);
    portable->setContentsMargins(16,16,16,16);
    body->addWidget(portable);
    body->addStretch();
  }

  void setupUi(QDialog *dialog) {
    dialog->setObjectName("DeskTwirlSettings");
    dialog->setWindowTitle(bridge::uiText("DeskTwirl 设置"));
    dialog->setWindowIcon(appIcon());
    dialog->setMinimumSize(688,396);
    auto layout=new QHBoxLayout(dialog);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    auto sidebar=new QFrame;
    sidebar->setObjectName("SettingsSidebar");
    sidebar->setFixedWidth(compactLanguage()?182:202);
    auto nav=new QVBoxLayout(sidebar);
    nav->setContentsMargins(12,24,12,18);
    nav->setSpacing(6);
    auto mark=label("");
    mark->setPixmap(logo(37,dialog->devicePixelRatioF()));
    mark->setAccessibleName("DeskTwirl");
    mark->setAlignment(Qt::AlignCenter);
    nav->addWidget(mark);
    nav->addSpacing(22);
    layout->addWidget(sidebar);
    auto main=new QVBoxLayout;
    main->setSpacing(0);
    layout->addLayout(main,1);
    tabWidget=new QTabWidget;
    tabWidget->setObjectName("SettingsPages");
    tabWidget->tabBar()->hide();
    tabWidget->setDocumentMode(true);
    main->addWidget(tabWidget,1);
    general();
    network();
    advanced();

    auto group=new QButtonGroup(dialog);
    const QStringList icons={"tune","lock","signal"};
    for(int index=0;index<tabWidget->count();++index) {
      auto button=new QPushButton(symbol(icons[index]),"  "+tabWidget->tabText(index));
      button->setAccessibleName(tabWidget->tabText(index));
      button->setObjectName("SettingsNav");
      button->setCursor(Qt::PointingHandCursor);
      button->setIconSize({18,18});
      button->setCheckable(true);
      button->setAutoDefault(false);
      QObject::connect(button,&QPushButton::toggled,button,[button,key=icons[index]](bool active){
        button->setIcon(symbol(key,active?accent():muted()));
      });
      group->addButton(button,index);
      nav->addWidget(button);
    }
    group->button(0)->setChecked(true);
    QObject::connect(group,&QButtonGroup::idClicked,tabWidget,&QTabWidget::setCurrentIndex);
    QObject::connect(tabWidget,&QTabWidget::currentChanged,group,[group](int index){
      if (auto button=group->button(index)) button->setChecked(true);
    });
    nav->addStretch();
    divider(nav);
    auto about=new QPushButton(symbol("help"),bridge::uiText("  关于 DeskTwirl"));
    about->setObjectName("SettingsNav");
    about->setCursor(Qt::PointingHandCursor);
    about->setAutoDefault(false);
    QObject::connect(about,&QPushButton::clicked,dialog,[dialog]{
      AboutDialog info(dialog);
      info.exec();
    });
    nav->addWidget(about);
    auto footer=new QHBoxLayout;
    footer->setContentsMargins(24,13,24,16);
    footer->setSpacing(8);
    divider(main);
    main->addLayout(footer);
    buttonBox=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    auto save=buttonBox->button(QDialogButtonBox::Save);
    save->setDefault(true);
    save->setObjectName("Primary");
    save->setText(bridge::uiText("保存设置"));
    buttonBox->button(QDialogButtonBox::Cancel)->setText(bridge::uiText("取消"));
    for(auto b:buttonBox->buttons()){
      b->setMinimumWidth(82);
      b->setCursor(Qt::PointingHandCursor);
    }
    footer->addStretch();
    footer->addWidget(buttonBox);
  }
};
} // namespace bridge
