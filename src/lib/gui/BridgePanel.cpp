// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#include "BridgePanel.h"
#include "BridgeVisuals.h"
#include "BridgeText.h"
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QInputDialog>
#include <QUrl>
#include <QVBoxLayout>
#include <QStyle>
#include <windows.h>
#include <tlhelp32.h>

namespace bridge {
Dispatch api=nullptr;
int call(int op,const QString &text){
  return api ? api(op,reinterpret_cast<const wchar_t*>(text.utf16()),nullptr,0) : 0;
}
QString query(int op){
  if(!api)return {};
  std::wstring result(op==26?262144:op==10||op==12?65536:2048,0);
  int count=api(op,L"",result.data(),static_cast<int>(result.size()));
  if(count<=0)return {};
  return QString::fromWCharArray(result.c_str());
}
QStringList arguments(){return query(10).split('\n',Qt::SkipEmptyParts);}
bool preview(){return arguments().value(0)=="--preview";}
QString serviceDirectory(){
  QSettings service(R"(HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Services\Deskflow)",QSettings::NativeFormat);
  const auto path=service.value("ImagePath").toString().remove('"');
  if(!path.endsWith("deskflow-daemon.exe",Qt::CaseInsensitive)||!QFileInfo(path).isFile())return {};
  return QFileInfo(path).absolutePath();
}
bool hasServiceCore(bool server){
  const auto name=server?L"deskflow-server.exe":L"deskflow-client.exe";
  HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
  if(list==INVALID_HANDLE_VALUE)return false;
  DWORD ours=0,session=0;
  ProcessIdToSessionId(GetCurrentProcessId(),&ours);
  PROCESSENTRY32W item{};item.dwSize=sizeof(item);
  bool ok=false;
  for(BOOL more=Process32FirstW(list,&item);more;more=Process32NextW(list,&item)){
    if(!_wcsicmp(item.szExeFile,name)&&ProcessIdToSessionId(item.th32ProcessID,&session)&&ours==session){ok=true;break;}
  }
  CloseHandle(list);
  return ok;
}

void initAppearance(){
  loadLanguage(query(26));
  qApp->installTranslator(new InterfaceTranslator(qApp));
  // Keep glyphs in logical pixels at each screen's DPI. Grayscale coverage
  // avoids colored edges when Windows scales or composites the UI.
  QFont font(QStringList{"Segoe UI", "Microsoft YaHei UI"});
  font.setPixelSize(13);
  font.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::NoSubpixelAntialias |
                                             QFont::PreferOutline | QFont::PreferQuality));
  font.setHintingPreference(QFont::PreferVerticalHinting);
  QApplication::setFont(font);
  // Let the off-screen preview render both versions without changing Windows.
  if(preview()){
    const auto args=arguments();
    if(args.contains("--dark") || args.contains("--light")){
      auto base=QApplication::palette();
      base.setColor(QPalette::Window,args.contains("--dark")?Qt::black:Qt::white);
      QApplication::setPalette(base);
    }
  }
  const bool dark=night();
  auto palette=QApplication::palette();
  palette.setColor(QPalette::Window,tone("#f2f5f9","#111b29"));
  palette.setColor(QPalette::WindowText,ink());
  palette.setColor(QPalette::Text,ink());
  palette.setColor(QPalette::PlaceholderText,muted());
  palette.setColor(QPalette::ButtonText,ink());
  palette.setColor(QPalette::Base,tone("#ffffff","#192638"));
  palette.setColor(QPalette::Button,tone("#ffffff","#1d2b3e"));
  palette.setColor(QPalette::Highlight,primaryFill());
  palette.setColor(QPalette::HighlightedText,Qt::white);
  palette.setColor(QPalette::Link,accent());
  palette.setColor(QPalette::LinkVisited,accent());
  for(auto role:{QPalette::Text,QPalette::ButtonText,QPalette::WindowText})
    palette.setColor(QPalette::Disabled,role,tone("#8997a9","#79899d"));
  QApplication::setPalette(palette);
  QString sheet=R"(
    QMenuBar { background:@surface; color:@ink; padding:7px 14px 2px; spacing:4px; border:none; }
    QMenuBar::item {
      background:transparent; color:@ink; padding:6px 12px 6px 34px;
      border-radius:7px; font-weight:500;
    }
    QMenuBar::item:selected { background:@base; color:@accent; }
    QMenuBar::item:pressed { background:@armed; color:@accent; }
    QMenu { background:@base; color:@ink; border:1px solid @border; padding:5px; }
    QMenu::item { padding:7px 18px 7px 13px; border-radius:5px; }
    QMenu::icon, QMenu::indicator { left:6px; width:16px; height:16px; }
    QMenu::item:selected { background:@tint; color:@accent; }
    QMenu::item:disabled { color:@off; }
    QMenu::separator{height:1px;background:@border;margin:4px 7px;}
    QDialog { background:@surface; }
    QGroupBox#groupBox,QWidget#TransferPanel,QFrame#Well {
      border:1px solid @border; border-radius:10px;background:@base;
    }
    QFrame#Zone { border:1px dashed @dash;border-radius:8px;background:@tint; }
    QFrame#Zone[armed="true"] { background:@armed; border:2px solid @accent; }
    QFrame#Line { color:@border; border:0; background:@border;max-height:1px; }
    QFrame#DragSample { background:@tint; border:1px solid @dash; border-radius:10px; }
    QDialog QPushButton#DragChoice {padding:8px 12px;background:@base;color:@muted;}
    QDialog QPushButton#DragChoice:hover {background:@tint;border-color:@dash;}
    QDialog QPushButton#DragChoice:checked {background:@armed;border-color:@accent;color:@accent;font-weight:600;}
    QDialog QPushButton#DragChoice:focus {border-color:@accent;}
    QLabel#Muted {color:@muted;}
    QLabel#Heading {font-weight:700;font-size:17px;color:@ink;}
    QLabel#DropTitle { font-size:15px;font-weight:700;color:@ink; }
    QLabel#Readout { font-size:12px;color:@muted; }
    QLabel#Chip { padding:3px 9px;border-radius:9px;font-weight:700;font-size:12px; }
    QMainWindow QPushButton,QDialog QPushButton,QDialog QComboBox,QDialog QSpinBox,QDialog QLineEdit,
    QMainWindow QLineEdit,QMainWindow QToolButton#softTool {
      border:1px solid @border; background:@base; border-radius:6px;padding:6px 11px;min-height:18px;
    }
    QMainWindow QPushButton:hover,QDialog QPushButton:hover,QMainWindow QToolButton#softTool:hover{
      color:@accent;background:@tint;border-color:@dash;
    }
    QMainWindow QPushButton:pressed,QDialog QPushButton:pressed{background:@armed;}
    QMainWindow QPushButton:focus,QDialog QPushButton:focus,QLineEdit:focus,QPlainTextEdit:focus{border-color:@accent;}
    QMainWindow QPushButton:disabled,QDialog QPushButton:disabled {background:@surface;color:@off;border:1px solid @border;}
    QPushButton#Primary:enabled,QDialog QPushButton:default:enabled {color:white;background:@primary;border-color:@primary;}
    QPushButton#Primary:hover,QDialog QPushButton:default:hover{color:white;background:#00665e;border-color:#00665e;}
    QMainWindow QPushButton#Quiet {background:transparent;border:1px solid transparent;color:@muted;padding:4px 7px;}
    QMainWindow QPushButton#Quiet:hover {background:@tint;color:@accent;}
    QMainWindow QPushButton#Quiet:disabled {color:@off;}
    QMainWindow QPushButton#Quiet:focus {border-color:@accent;}
    QMainWindow QPushButton#Stop:hover{background:@redbg;border-color:#ed9b9b;color:@red;}
    QRadioButton {spacing:7px;padding:3px 0;}
    QMainWindow QRadioButton:checked { color:@accent;font-weight:600; }
    QProgressBar {border:none;border-radius:3px;background:@border;}
    QProgressBar::chunk {background:#00b9aa;border-radius:3px;}
    QMainWindow QStatusBar {background:@base; border-top:1px solid @border;color:@muted;}
    QStatusBar::item {border:0;}
    QStatusBar QLabel {color:@muted;font-size:12px;}
    QPlainTextEdit,QTextBrowser,QTableWidget,QListWidget {background:@base;color:@ink;selection-color:white;selection-background-color:@primary;border:1px solid @border;border-radius:6px;padding:5px;}
    QTableWidget {gridline-color:@border;border:none;padding:0px;alternate-background-color:@surface;}
    QHeaderView::section {background:@surface;color:@muted;border:none;border-bottom:1px solid @border;padding:8px 6px;font-weight:700;}
    QTabWidget::pane{border:1px solid @border;border-radius:8px;background:@base;}
    QTabBar::tab{border:none;border-bottom:2px solid transparent;background:transparent;padding:8px 16px;min-width:58px;color:@muted;}
    QComboBox::drop-down { border:none;width:24px; }
    QComboBox::down-arrow { image:url(:/bridge-chevron.svg);width:14px;height:14px; }
    QDialog QComboBox{padding-right:23px;}
    QTabBar::tab:selected{color:@accent;border-bottom:2px solid @accent;font-weight:700;}
    QTabBar::tab:hover{color:@accent;}
    QDialog QGroupBox {font-weight:700; border:1px solid @border;border-radius:7px;margin-top:10px;padding-top:9px;}
    QDialog QGroupBox::title {subcontrol-origin:margin;left:10px;padding:0 5px;}
    QDialog#DeskTwirlAbout {background:@base;}
    QDialog#DeskTwirlAbout QScrollArea, QDialog#DeskTwirlAbout QScrollArea > QWidget > QWidget {background:@base;border:none;}
    QDialog#DeskTwirlAbout QPushButton#AboutCredits {color:@muted;background:transparent;border:1px solid transparent;padding:6px 4px;}
    QDialog#DeskTwirlAbout QPushButton#AboutCredits:hover {background:@tint;color:@accent;}
    QDialog#DeskTwirlAbout QPushButton#AboutCredits:focus {border-color:@dash;}
    QDialog#DeskTwirlSettings QScrollBar:vertical,QDialog#DeskTwirlAbout QScrollBar:vertical {
      background:transparent;width:8px;margin:2px;
    }
    QDialog#DeskTwirlSettings QScrollBar::handle:vertical,QDialog#DeskTwirlAbout QScrollBar::handle:vertical {
      background:@border;min-height:30px;border-radius:2px;
    }
    QDialog#DeskTwirlSettings QScrollBar::add-line:vertical,QDialog#DeskTwirlSettings QScrollBar::sub-line:vertical,
    QDialog#DeskTwirlAbout QScrollBar::add-line:vertical,QDialog#DeskTwirlAbout QScrollBar::sub-line:vertical {
      height:0px;background:transparent;
    }
    QDialog#DeskTwirlSettings QScrollBar::add-page:vertical,QDialog#DeskTwirlSettings QScrollBar::sub-page:vertical,
    QDialog#DeskTwirlAbout QScrollBar::add-page:vertical,QDialog#DeskTwirlAbout QScrollBar::sub-page:vertical {background:transparent;}
    QFrame#SettingsSidebar { background:@base;border:0;border-right:1px solid @border; }
    QDialog QPushButton#SettingsNav {text-align:left;border:1px solid transparent;background:transparent;
        color:@muted;padding:10px 12px;font-size:14px;border-radius:8px;}
    QDialog QPushButton#SettingsNav:hover {background:@surface;color:@ink;}
    QDialog QPushButton#SettingsNav:checked {background:@armed;color:@accent;font-weight:600;}
    QDialog QPushButton#SettingsNav:focus {border-color:@dash;}
    QTabWidget#SettingsPages::pane {background:transparent;border:none;}
    QTabWidget#SettingsPages QScrollArea, QTabWidget#SettingsPages QScrollArea > QWidget > QWidget {background:@surface;border:0;}
    QLabel#PortableInfo {background:@tint;border-radius:8px;color:@muted;}
    QDialog#DeskTwirlSettings QSpinBox {padding:6px 4px 6px 9px;}
    QDialog#DeskTwirlSettings QDialogButtonBox QPushButton {padding:7px 12px;}
    QToolTip {background:@base;color:@ink;padding:5px;border:1px solid @border;}
  )";
  auto put=[&](QString name,QColor c){sheet.replace(name,c.name());};
  put("@primary",primaryFill());
  put("@base",palette.color(QPalette::Base));put("@ink",ink());put("@muted",muted());put("@accent",accent());put("@border",border());
  put("@off",palette.color(QPalette::Disabled,QPalette::Text));put("@surface",palette.color(QPalette::Window));
  put("@tint",dark?"#16343e":"#eefaf8");put("@armed",dark?"#17474c":"#d4f4ef");put("@dash",dark?"#368581":"#77bdb6");
  put("@redbg",dark?"#512735":"#fff3f2");put("@red",dark?"#ffc0bf":"#b63738");
  qApp->setStyleSheet(sheet);
}

static QPushButton *button(QWidget *parent,const QString &label,const QString &key,bool quiet=false){
  auto b=new QPushButton(symbol(key),label,parent);
  b->setIconSize({17,17});b->setCursor(Qt::PointingHandCursor);
  if(quiet)b->setObjectName("Quiet");return b;
}
static QLabel *plain(QWidget *parent,QString name,QString s){
  auto b=new QLabel(s,parent);b->setObjectName(name);b->setTextFormat(Qt::PlainText);return b;
}
static void chip(QLabel *l,bool ok,QString s){
  if(l->text()==s)return;
  l->setText(s);
  const auto bg=ok?tone("#def7ed","#153e38"):tone("#eaf0f7","#27384d");
  l->setStyleSheet("background:"+bg.name()+";color:"+(ok?green():muted()).name()+";");
}
QWidget *Panel::deviceView() const{return devices;}
Panel::Panel(QWidget *parent,QSystemTrayIcon *icon):QWidget(parent),tray(icon){
  setObjectName("TransferPanel");setAttribute(Qt::WA_StyledBackground);setAcceptDrops(true);
  setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
  devices=new Devices(parent);
  devices->inspect=[this]{details(2);};
  if(!preview())history=prefs.value("activity").toStringList().mid(0,100);
  auto box=new QVBoxLayout(this);box->setContentsMargins(18,12,18,12);box->setSpacing(10);
  auto top=new QHBoxLayout;top->setSpacing(10);
  auto swap=new QLabel(this);swap->setPixmap(symbol("transfer",accent()).pixmap(22,22));
  top->addWidget(swap);top->addWidget(plain(this,"Heading",bridge::uiText("文件互传")));
  state=plain(this,"Chip","");top->addWidget(state);top->addStretch();
  fileClipboard=new Switch(bridge::uiText("文件复制粘贴"),this);
  fileClipboard->setChecked(prefs.value("clipboard",false).toBool());
  fileClipboard->setToolTip(bridge::uiText("在另一台电脑上右键粘贴或按 Ctrl+V。无法直接移动时会保留源文件。"));
  drag=new Switch(bridge::uiText("跨屏拖放"),this);drag->setChecked(prefs.value("drag",true).toBool());
  drag->setToolTip(bridge::uiText("从两台电脑相邻的屏幕边缘拖放文件，按 Esc 可取消。"));
  top->addWidget(fileClipboard);top->addSpacing(8);top->addWidget(drag);box->addLayout(top);
  zone=new QFrame(this);zone->setObjectName("Zone");
  auto drop=new QHBoxLayout(zone);drop->setSpacing(12);drop->setContentsMargins(12,12,17,12);
  drop->addWidget(new FolderArt(zone));
  auto text=new QVBoxLayout;text->setSpacing(4);text->setContentsMargins(0,0,0,0);
  auto hint=plain(zone,"DropTitle",bridge::uiText("拖入文件或文件夹"));text->addStretch();text->addWidget(hint);
  auto tip=plain(zone,"Muted","");tip->setWordWrap(true);text->addWidget(tip);text->addStretch();
  auto explain=[this,tip]{
    tip->setText(fileClipboard->isChecked()?bridge::uiText("或复制文件，切屏后右键粘贴或按 Ctrl+V"):drag->isChecked()?bridge::uiText("也可拖到相邻屏幕，松手复制到目标位置"):bridge::uiText("文件将按批次保存到对方收件箱"));
  };
  connect(fileClipboard,&QCheckBox::toggled,this,explain);connect(drag,&QCheckBox::toggled,this,explain);explain();
  drop->addLayout(text,1);
  selectFiles=button(zone,bridge::uiText("发送文件"),"up");
  selectFiles->setObjectName("Primary");
  auto upload=symbol("up",Qt::white);
  upload.addPixmap(symbol("up",muted()).pixmap(20,20),QIcon::Disabled);
  selectFiles->setIcon(upload);
  selectFolder=button(zone,bridge::uiText("发送文件夹"),"folder");
  drop->addWidget(selectFiles);drop->addWidget(selectFolder);
  box->addWidget(zone,1);
  auto row=new QHBoxLayout;row->setSpacing(6);
  auto inbox=button(this,bridge::uiText("收件箱"),"inbox",true);
  inbox->setToolTip(query(8));paste=button(this,bridge::uiText("发送已复制项"),"clip",true);
  sharedDesktop=button(this,bridge::uiText("对方桌面"),"link",true);sharedDesktop->setToolTip(bridge::uiText("打开对方已有的 Windows 共享桌面"));
  tasks=button(this,bridge::uiText("传输记录"),"history",true);
  row->addWidget(inbox);row->addWidget(paste);row->addWidget(sharedDesktop);row->addStretch();row->addWidget(tasks);
  box->addLayout(row);
  auto footer=new QHBoxLayout;footer->setSpacing(6);
  message=plain(this,"Muted",bridge::uiText("正在连接…"));message->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
  phase=plain(this,"DropTitle","");readout=plain(this,"Readout","");timing=plain(this,"Readout","");
  footer->addWidget(phase);footer->addWidget(message,1);footer->addWidget(readout);footer->addWidget(timing);
  box->addLayout(footer);
  bar=new QProgressBar(this);bar->setRange(0,100);bar->setTextVisible(false);bar->setFixedHeight(6);box->addWidget(bar);bar->hide();
  connect(selectFiles,&QPushButton::clicked,this,[this]{pick(false);});
  connect(selectFolder,&QPushButton::clicked,this,[this]{pick(true);});
  connect(paste,&QPushButton::clicked,this,[this]{submit(files(QApplication::clipboard()->mimeData()));});
  connect(inbox,&QPushButton::clicked,this,[this]{showFolder(8);});
  connect(sharedDesktop,&QPushButton::clicked,this,[this]{
    auto share=query(18);
    if(!share.isEmpty()&&!QDesktopServices::openUrl(QUrl::fromLocalFile(share)))message->setText(bridge::uiText("无法打开对方共享桌面。"));
  });
  connect(tasks,&QPushButton::clicked,this,[this]{details((flags&8)?1:0);});
  pause=new QAction(bridge::uiText("跨屏拖放"),this);pause->setCheckable(true);pause->setChecked(drag->isChecked());
  clipAction=new QAction(bridge::uiText("文件复制粘贴"),this);clipAction->setCheckable(true);clipAction->setChecked(fileClipboard->isChecked());
  connect(pause,&QAction::toggled,drag,&QCheckBox::setChecked);
  connect(clipAction,&QAction::toggled,fileClipboard,&QCheckBox::setChecked);
  connect(drag,&QCheckBox::toggled,this,[this](bool on){pause->setChecked(on);prefs.setValue("drag",on);call(4,on?"on":"off");});
  connect(fileClipboard,&QCheckBox::toggled,this,[this](bool on){clipAction->setChecked(on);prefs.setValue("clipboard",on);call(20,on?"on":"off");});
  connect(tray,&QSystemTrayIcon::messageClicked,this,[this]{showFolder(9);});
  connect(&poll,&QTimer::timeout,this,&Panel::refresh);
}
static int dragStyle(const QSettings &settings){
  return qBound(0,settings.value("dragStyle",0).toInt(),2);
}

void Panel::personalize(){
  QDialog dialog(window());
  dialog.setWindowTitle(bridge::uiText("DeskTwirl · 个性化"));
  dialog.setWindowIcon(appIcon());
  dialog.setMinimumWidth(472);
  auto box=new QVBoxLayout(&dialog);
  box->setContentsMargins(22,20,22,18);box->setSpacing(13);
  auto header=new QHBoxLayout;
  header->addWidget(plain(&dialog,"Heading",bridge::uiText("跨屏拖放")));
  header->addStretch();
  auto brand=new QLabel(&dialog);
  brand->setAccessibleName("DeskTwirl");
  brand->setPixmap(logo(27,dialog.devicePixelRatioF()));
  header->addWidget(brand);
  box->addLayout(header);
  box->addWidget(plain(&dialog,"Muted",bridge::uiText("选择从本机拖出文件时，对方屏幕上显示的提示样式。")));
  auto mode=new QButtonGroup(&dialog);
  auto choices=new QHBoxLayout;
  choices->setSpacing(8);
  const QStringList styles={bridge::uiText("Windows 风格"),bridge::uiText("紧凑提示"),bridge::uiText("经典深色")};
  for(int i=0;i<styles.size();++i){
    auto choice=new QPushButton(styles[i],&dialog);
    choice->setObjectName("DragChoice");
    choice->setCheckable(true);
    choice->setAutoDefault(false);
    choice->setCursor(Qt::PointingHandCursor);
    mode->addButton(choice,i);
    choices->addWidget(choice,1);
  }
  mode->button(dragStyle(prefs))->setChecked(true);
  box->addLayout(choices);
  auto frame=new QFrame(&dialog);frame->setObjectName("DragSample");frame->setFixedHeight(130);
  auto sampleBox=new QVBoxLayout(frame);
  auto sample=new QLabel(frame);sample->setAlignment(Qt::AlignCenter);
  sample->setAccessibleName(bridge::uiText("拖放提示预览"));
  sampleBox->addWidget(sample);
  box->addWidget(frame);
  auto speedRow=new QHBoxLayout;
  auto icon=new QLabel(&dialog);
  icon->setPixmap(symbol("signal",accent()).pixmap(18,18));
  speedRow->addWidget(icon);
  speedRow->addWidget(plain(&dialog,"Muted",bridge::uiText("拖动速度跟随 Windows 鼠标指针。")));
  speedRow->addStretch();
  box->addLayout(speedRow);
  auto buttons=new QDialogButtonBox(&dialog);
  auto reset=buttons->addButton(bridge::uiText("恢复默认"),QDialogButtonBox::ResetRole);
  buttons->addButton(bridge::uiText("取消"),QDialogButtonBox::RejectRole);
  buttons->addButton(bridge::uiText("保存"),QDialogButtonBox::AcceptRole)->setDefault(true);
  box->addSpacing(4);box->addWidget(buttons);
  auto updateSample=[=]{
    QPixmap pixmap;
    if(api){
      QByteArray png(128*1024,0);
      const auto args=QString::number(mode->checkedId()).toStdWString();
      const int bytes=api(25,args.c_str(),reinterpret_cast<wchar_t*>(png.data()),int(png.size()));
      if(bytes>0 && bytes<=png.size())pixmap.loadFromData(png.left(bytes),"PNG");
    }
    if(pixmap.isNull())sample->setText(bridge::uiText("项目资料 等 3 项   →   复制到桌面"));
    else{pixmap.setDevicePixelRatio(2);sample->setPixmap(pixmap);}
  };
  updateSample();
  connect(mode,&QButtonGroup::idClicked,&dialog,updateSample);
  connect(reset,&QPushButton::clicked,&dialog,[=]{mode->button(0)->click();});
  connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  if(preview()){
    dialog.setAttribute(Qt::WA_DontShowOnScreen);dialog.show();
    for(int i=0;i<styles.size();++i){
      mode->button(i)->click();dialog.adjustSize();
      dialog.grab().save(QCoreApplication::applicationDirPath()+QString("/drag-style-%1.png").arg(i));
    }
    return;
  }
  if(dialog.exec()!=QDialog::Accepted)return;
  prefs.setValue("dragStyle",mode->checkedId());
  call(24,QString::number(dragStyle(prefs)));
}
void Panel::start(){
  if(!preview())call(24,QString::number(dragStyle(prefs)));
  if(!preview())call(1,QString(drag->isChecked()?"on":"off")+(fileClipboard->isChecked()?"+clip":""));
  refresh();poll.start(550);
}
void Panel::refresh(){
  flags=call(2);
  metrics=query(21).split('|');
  bool up=flags&1,keys=flags&4,active=flags&2,left=flags&16;
  int here=left?0:1;
  devices->localLeft=left;devices->connected=up;devices->keys=keys;
  if(preview()){
    devices->names[here]=bridge::uiText("笔记本电脑");
    devices->names[1-here]=bridge::uiText("台式电脑");
  }else{
    devices->names[here]=query(16);devices->names[1-here]=query(11);
  }
  devices->ips[here]=keys?metrics.value(0):bridge::uiText("等待网络");devices->ips[1-here]=keys?metrics.value(1):bridge::uiText("未连接");
  auto dims=[this](int i){
    return metrics.value(i).toInt()>0?metrics.value(i)+" × "+metrics.value(i+1):QString();
  };
  devices->shapes[here]=dims(2);devices->shapes[1-here]=up?dims(4):QString();
  auto rtt=metrics.value(7).toInt();
  devices->latency=QString(bridge::uiText("局域网"))+QString(rtt<0?"":QString(" · %1 ms").arg(rtt));
  if(up&&rtt>=0&&lastPingStamp!=metrics.value(8).toLongLong()){
    lastPingStamp=metrics.value(8).toLongLong();pings.append(rtt);if(pings.size()>60)pings.removeFirst();
  }
  if(!up){lastPingStamp=-1;pings.clear();}
  devices->update();
  bool enabled=up&&!active;
  for(auto b:{selectFiles,selectFolder,paste})b->setEnabled(enabled);
  tasks->setText((flags&8)?QString(bridge::uiText("待重试 (%1)")).arg(metrics.value(9)):bridge::uiText("传输记录"));
  sharedDesktop->setVisible(!query(18).isEmpty()&&keys);
  chip(state,up,up?bridge::uiText("已连接"):keys?bridge::uiText("等待对端"):bridge::uiText("未连接"));
  auto msg=query(3);
  if(!active&&up&&msg.startsWith(bridge::uiText("就绪"))){
    if(fileClipboard->isChecked()&&metrics.value(10)=="0")
      msg=bridge::uiText("对端未启用文件剪贴板，仍可手动发送");
    else if(drag->isChecked())msg=left?bridge::uiText("向右拖到屏幕边缘即可跨屏复制"):bridge::uiText("向左拖到屏幕边缘即可跨屏复制");
    else msg=bridge::uiText("文件通道已就绪");
  }
  if(!keys&&!up&&!query(11).isEmpty())msg=bridge::uiText("等待键鼠连接，文件通道将在连通后自动重试");
  if(preview())msg=bridge::uiText("界面预览 · 未启动文件传输");
  message->setToolTip(msg);
  const int room=isVisible()?qMax(140,message->width()):qMax(420,width()-48);
  message->setText(message->fontMetrics().elidedText(msg,Qt::ElideRight,room));
  trackProgress(metrics.value(12).toInt()!=0);
  collectEvents();
  if(detail&&detail->isVisible())updateDetails();
  auto note=query(6);
  if(!note.isEmpty())tray->showMessage(note.section('\n',0,0),note.section('\n',1),QSystemTrayIcon::Information,4500);
  auto tip=QString(bridge::uiText("%1\n键鼠%2 · 文件%3")).arg(QApplication::applicationDisplayName(),keys?bridge::uiText("已连接"):bridge::uiText("未连接"),state->text());
  if(tray->toolTip()!=tip)tray->setToolTip(tip);
  poll.setInterval(active?260:(!window()->isVisible()&&(!detail||!detail->isVisible())?1100:550));
}
void showUpdates(QWidget *parent){
  QDialog dialog(parent);
  dialog.setWindowTitle(uiText("软件更新"));
  dialog.setWindowIcon(appIcon());
  dialog.setMinimumWidth(470);
  auto body=new QVBoxLayout(&dialog);
  body->setContentsMargins(24,22,24,18);
  body->setSpacing(13);
  auto title=new QLabel("DeskTwirl");
  title->setFont(typeface(23,650));
  body->addWidget(title);
  body->addWidget(new QLabel(uiText("当前版本 %1").arg(QApplication::applicationVersion())));
  auto status=new QLabel;
  status->setTextFormat(Qt::PlainText);
  status->setWordWrap(true);
  status->setMinimumHeight(44);
  body->addWidget(status);
  auto bar=new QProgressBar;
  body->addWidget(bar);
  auto buttons=new QDialogButtonBox;
  auto notes=buttons->addButton(uiText("查看发布说明"),QDialogButtonBox::HelpRole);
  auto action=buttons->addButton(uiText("检查更新"),QDialogButtonBox::ActionRole);
  action->setObjectName("Primary");
  auto close=buttons->addButton(uiText("关闭"),QDialogButtonBox::RejectRole);
  body->addWidget(buttons);
  QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::reject);
  QObject::connect(notes,&QPushButton::clicked,&dialog,[]{
    QDesktopServices::openUrl(QUrl("https://github.com/501hahaha/DeskTwirl/releases/latest"));
  });
  auto refresh=[=]{
    const auto fields=query(31).split('|');
    auto state=fields.value(0);
    bool working=state=="check" || state=="download" || state=="verify";
    status->setText(fields.value(2));
    bar->setVisible(working);
    bar->setRange(0,state=="download"?100:0);
    bar->setValue(fields.value(1).toInt());
    action->setEnabled(!working && !preview());
    action->setText(state=="available"?uiText("下载更新"):state=="ready"?uiText("安装并重启"):uiText("检查更新"));
  };
  QObject::connect(action,&QPushButton::clicked,&dialog,[&]{
    const auto state=query(31).section('|',0,0);
    if(state=="ready"){
      if(call(2)&2){QMessageBox::information(&dialog,uiText("软件更新"),uiText("请先完成文件传输。"));return;}
      if(QMessageBox::question(&dialog,uiText("软件更新"),uiText("安装更新会重启程序，键鼠共享可能短暂中断。继续吗？"),
          QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){
        if(call(34)==1){dialog.accept();QTimer::singleShot(0,qApp,&QApplication::quit);}
        else QMessageBox::warning(&dialog,uiText("软件更新"),uiText("无法启动更新程序。"));
      }
    }else call(state=="available"?33:32);
    refresh();
  });
  if(preview()){
    dialog.setAttribute(Qt::WA_DontShowOnScreen,true);
    refresh();status->setText(uiText("当前已是最新版本。"));
    dialog.show();dialog.grab().save(QCoreApplication::applicationDirPath()+"/updates.png");
    return;
  }
  if(query(31).startsWith("idle|") || query(31).startsWith("done|"))call(32);
  QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,&dialog,refresh);
  timer.start(180);refresh();dialog.exec();
}

void Panel::showFolder(int which){
  const auto path=query(which);
  if(!QDir().mkpath(path)||!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))message->setText(bridge::uiText("无法打开目标位置，请检查磁盘。"));
}
void Panel::installMenu(QMenu *menu,QAction *before){
  auto item=[this,menu,before](const QString &name,const QString &glyph,auto fn){
    auto a=new QAction(symbol(glyph),name,this);connect(a,&QAction::triggered,this,fn);menu->insertAction(before,a);
  };
  item(bridge::uiText("发送文件…"),"up",[this]{pick(false);});item(bridge::uiText("发送文件夹…"),"folder",[this]{pick(true);});
  item(bridge::uiText("打开收件箱"),"inbox",[this]{showFolder(8);});
  item(bridge::uiText("传输记录"),"history",[this]{details(0);});item(bridge::uiText("连接诊断"),"signal",[this]{details(2);});
  menu->insertSeparator(before);menu->insertAction(before,clipAction);
  menu->insertAction(before,pause);menu->insertSeparator(before);
}
void Panel::setHighlight(bool on){
  zone->setProperty("armed",on);zone->style()->unpolish(zone);zone->style()->polish(zone);zone->update();
}
void Panel::dragLeaveEvent(QDragLeaveEvent *e){setHighlight(false);e->accept();}
void Panel::pick(bool folder){
  QStringList list;
  if(folder){auto path=QFileDialog::getExistingDirectory(window(),bridge::uiText("选择要复制的文件夹"));if(!path.isEmpty())list<<path;}
  else list=QFileDialog::getOpenFileNames(window(),bridge::uiText("选择要复制的文件"));
  if(!list.isEmpty())submit(list);
}
QStringList Panel::files(const QMimeData *mime)const{
  QStringList list;
  if(mime)for(auto url:mime->urls()){if(!url.isLocalFile())return {};list<<url.toLocalFile();}
  return list;
}
void Panel::dragEnterEvent(QDragEnterEvent *event){
  if(!files(event->mimeData()).isEmpty()&&(event->possibleActions()&Qt::CopyAction)){
    setHighlight(true);event->setDropAction(Qt::CopyAction);event->accept();
  }
}
void Panel::dropEvent(QDropEvent *event){
  setHighlight(false);
  auto list=files(event->mimeData());
  if(list.isEmpty()||!(event->possibleActions()&Qt::CopyAction))return;
  if((call(2)&3)!=1){message->setText(bridge::uiText("请等待两机就绪再拖入。"));event->ignore();return;}
  event->setDropAction(Qt::CopyAction);event->accept();submit(list);
}
void Panel::submit(const QStringList &paths,bool confirm){
  if(paths.isEmpty()){QMessageBox::information(window(),bridge::uiText("文件互传"),bridge::uiText("请先在资源管理器复制文件或文件夹。"));return;}
  if(confirm){
    QMessageBox prompt(QMessageBox::Question,bridge::uiText("发送到另一台电脑"),
      QString(bridge::uiText("复制 %1 项到 %2 的收件箱？\n%3")).arg(paths.size()).arg(query(11),paths.first()),QMessageBox::Yes|QMessageBox::Cancel,window());
    prompt.setTextFormat(Qt::PlainText);prompt.setDefaultButton(QMessageBox::Cancel);prompt.setDetailedText(paths.join('\n'));
    if(prompt.exec()!=QMessageBox::Yes)return;
  }
  QStringList native;for(const auto &p:paths)native<<QDir::toNativeSeparators(p);
  call(5,native.join('\n'));
}
} // namespace bridge
