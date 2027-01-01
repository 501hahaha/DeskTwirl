// Modified by the Windows fork on 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2024 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Symless Ltd.
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "AboutDialog.h"
#include "ui_AboutDialog.h"

#include "common/Constants.h"
#ifdef DESKFLOW_BRIDGE
#include "gui/BridgeVisuals.h"
#endif

#include <QClipboard>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>

#ifdef DESKFLOW_BRIDGE
#include <QFrame>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {
using namespace bridge;

// Echo the two rounded screens on the edges, leaving the original wordmark clear.
class BrandHeader final : public QWidget {
public:
  explicit BrandHeader(QWidget *parent) : QWidget(parent) {
    setFixedHeight(157);
    setAccessibleName(bridge::uiText("DeskTwirl，一套键鼠，自由跨屏"));
  }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0,0,width(),height());
    sky.setColorAt(0,tone("#e5f8f7","#10323d"));
    sky.setColorAt(.54,tone("#f6fcfc","#142635"));
    sky.setColorAt(1,tone("#e7f2fb","#152d44"));
    p.fillRect(rect(),sky);
    for (int side : {-1,1}) {
      p.save();
      p.translate(side<0?0:width(),height()/2.);
      p.scale(-side,-side);
      p.setPen(QPen(tone("#aedfda","#26535b"),1.5));
      p.drawRoundedRect(QRectF(-80,-98,168,135),22,22);
      p.setPen(QPen(tone("#c0dce7","#28495e"),1.5));
      p.drawRoundedRect(QRectF(-103,-53,164,160),22,22);
      p.setPen(Qt::NoPen);
      p.setBrush(tone("#00b9aa","#37dbca"));
      p.drawEllipse(QPointF(88,-19),3.5,3.5);
      p.restore();
    }
    const auto mark=logo(74,devicePixelRatioF());
    p.drawPixmap(QPointF((width()-mark.deviceIndependentSize().width())/2,23),mark);
    p.setFont(typeface(15,500));
    p.setPen(ink());
    p.drawText(QRect(0,105,width(),24),Qt::AlignCenter,bridge::uiText("一套键鼠，自由跨屏"));
  }
};

QLabel *caption(const QString &text,int size=13,int weight=400,bool secondary=false) {
  auto label=new QLabel(text);
  label->setFont(typeface(size,weight));
  if (secondary) label->setObjectName("Muted");
  return label;
}

QLabel *reference(const QString &title,const QString &href) {
  auto label=caption(QString("<a href=\"%1\" style=\"color:%2;text-decoration:none\">%3 ↗</a>")
                          .arg(href,accent().name(),title),13,500);
  label->setOpenExternalLinks(true);
  label->setToolTip(href);
  label->setAccessibleName(title);
  return label;
}

void line(QVBoxLayout *layout) {
  auto rule=new QFrame;
  rule->setObjectName("Line");
  rule->setFixedHeight(1);
  layout->addWidget(rule);
}
} // namespace
#endif

AboutDialog::AboutDialog(QWidget *parent) : QDialog(parent), ui{std::make_unique<Ui::AboutDialog>()}
{
#ifdef DESKFLOW_BRIDGE
  using namespace bridge;
  setWindowTitle(bridge::uiText("关于 ")+QApplication::applicationDisplayName());
  setWindowIcon(appIcon());
  setObjectName("DeskTwirlAbout");
  auto root=new QVBoxLayout(this);
  root->setContentsMargins(0,0,0,0);
  root->setSpacing(0);
  auto pages=new QStackedWidget;
  pages->setObjectName("AboutPages");
  root->addWidget(pages,1);
  auto overview=new QWidget;
  pages->addWidget(overview);
  auto body=new QVBoxLayout(overview);
  body->setContentsMargins(0,0,0,0);
  body->setSpacing(0);
  body->addWidget(new BrandHeader(overview));
  auto content=new QVBoxLayout;
  content->setContentsMargins(26,18,26,18);
  content->setSpacing(14);
  body->addLayout(content,1);

  auto version=new QHBoxLayout;
  auto product=new QVBoxLayout;
  product->setSpacing(4);
  product->addWidget(caption("DeskTwirl "+QApplication::applicationVersion(),17,650));
  product->addWidget(caption(QString("Windows x64   ·   Qt %1").arg(qVersion()),12,400,true));
  version->addLayout(product);
  version->addStretch();
  auto copy=new QPushButton(symbol("clip"),bridge::uiText("复制版本信息"));
  copy->setObjectName("CopyVersion");
  copy->setCursor(Qt::PointingHandCursor);
  copy->setAutoDefault(false);
  copy->setMinimumWidth(139);
  connect(copy,&QPushButton::clicked,this,[this,copy]{
    copyVersionText();
    copy->setText(bridge::uiText("已复制"));
    QTimer::singleShot(1500,copy,[copy]{copy->setText(bridge::uiText("复制版本信息"));});
  });
  version->addWidget(copy);
  content->addLayout(version);
  line(content);
  auto sources=new QVBoxLayout;
  sources->setSpacing(7);
  sources->addWidget(caption(bridge::uiText("开源与致谢"),14,600));
  auto summary=caption(bridge::uiText("基于 Deskflow 开发，支持 Windows 跨屏拖放和文件互传。"),13,400,true);
  summary->setWordWrap(true);
  sources->addWidget(summary);
  auto links=new QHBoxLayout;
  links->setSpacing(19);
  links->addWidget(reference("Deskflow","https://github.com/deskflow/deskflow"));
  links->addWidget(reference("GNU GPL v2","https://www.gnu.org/licenses/old-licenses/gpl-2.0.html"));
  links->addWidget(reference(bridge::uiText("KDE Breeze 图标"),"https://develop.kde.org/frameworks/breeze-icons/"));
  links->addStretch();
  sources->addLayout(links);
  content->addLayout(sources);
  content->addStretch();

  auto scroll=new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  pages->addWidget(scroll);
  auto credits=new QWidget;
  scroll->setWidget(credits);
  auto creditsLayout=new QVBoxLayout(credits);
  creditsLayout->setContentsMargins(26,20,26,16);
  creditsLayout->setSpacing(10);
  creditsLayout->addWidget(caption(bridge::uiText("版权与贡献者"),20,650));
  auto copyright=caption(kCopyright,12,400,true);
  copyright->setTextInteractionFlags(Qt::TextSelectableByMouse);
  creditsLayout->addWidget(copyright);
  line(creditsLayout);
  creditsLayout->addWidget(caption(bridge::uiText("Deskflow 主要开发者"),14,600));
  auto names=caption(s_awesomeDevs.join("  ·  "),13);
  names->setWordWrap(true);
  names->setTextInteractionFlags(Qt::TextSelectableByMouse);
  creditsLayout->addWidget(names);
  creditsLayout->addWidget(reference(bridge::uiText("查看全部上游贡献者"),"https://github.com/deskflow/deskflow/graphs/contributors"));
  creditsLayout->addStretch();

  line(root);
  auto footer=new QHBoxLayout;
  footer->setContentsMargins(22,12,24,14);
  auto more=new QPushButton(symbol("help"),bridge::uiText("版权与贡献者"));
  more->setObjectName("AboutCredits");
  more->setAutoDefault(false);
  more->setCursor(Qt::PointingHandCursor);
  connect(more,&QPushButton::clicked,this,[pages,more]{
    const bool showCredits=pages->currentIndex()==0;
    pages->setCurrentIndex(showCredits?1:0);
    more->setText(showCredits?bridge::uiText("返回关于页"):bridge::uiText("版权与贡献者"));
    more->setIcon(symbol(showCredits?"retry":"help"));
  });
  auto closeButton=new QPushButton(bridge::uiText("关闭"));
  closeButton->setMinimumWidth(88);
  closeButton->setDefault(true);
  closeButton->setCursor(Qt::PointingHandCursor);
  connect(closeButton,&QPushButton::clicked,this,&QDialog::accept);
  footer->addWidget(more);
  footer->addStretch();
  footer->addWidget(closeButton);
  root->addLayout(footer);
  setMinimumSize(490,396);
  resize(534,406);
#else
  ui->setupUi(this);
  const int px = (fontMetrics().height() * 6);
  const QSize pixmapSize(px, px);
  ui->lblIcon->setFixedSize(pixmapSize);

  ui->lblIcon->setPixmap(QPixmap(QIcon::fromTheme("deskflow").pixmap(QSize().scaled(pixmapSize, Qt::KeepAspectRatio))));

  ui->lblVersion->setText(kDisplayVersion);
  ui->lblDescription->setText(kAppDescription);
  ui->btnCopyVersion->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::EditCopy));
  connect(ui->btnCopyVersion, &QPushButton::clicked, this, &AboutDialog::copyVersionText);

  ui->lblCopyright->setText(kCopyright);
  ui->lblImportantDevs->setText(QStringLiteral("%1\n").arg(s_awesomeDevs.join(", ")));

  ui->btnOk->setDefault(true);
  connect(ui->btnOk, &QPushButton::clicked, this, [this] { close(); });

  setFixedWidth(600);
  adjustSize();
  setMinimumSize(size());
#endif
}

void AboutDialog::copyVersionText()
{
  QString infoString = QStringLiteral("Deskflow: %1 (%2)\nQt: %3\nSystem: %4")
                           .arg(kVersion, kVersionGitSha, qVersion(), QSysInfo::prettyProductName());
#ifdef DESKFLOW_BRIDGE
  infoString = QStringLiteral("%1 %2\nQt %3\n%4")
                   .arg(QApplication::applicationDisplayName(), QApplication::applicationVersion(),
                        qVersion(), QSysInfo::prettyProductName());
#endif
#ifdef Q_OS_LINUX
  infoString.append(QStringLiteral("\nSession: %1 (%2)")
                        .arg(qEnvironmentVariable("XDG_CURRENT_DESKTOP"), qEnvironmentVariable("XDG_SESSION_TYPE")));
#endif
  QGuiApplication::clipboard()->setText(infoString);
}

AboutDialog::~AboutDialog() = default;
