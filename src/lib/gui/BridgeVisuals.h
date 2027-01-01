// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#pragma once
#include "BridgeText.h"
#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QIcon>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QMenuBar>
#include <QPushButton>
#include <QToolButton>
#include <QStyle>
#include <QWidget>
#include <cmath>
#include <functional>

namespace bridge {
inline bool night(){return QApplication::palette().color(QPalette::Window).lightness()<125;}
inline QColor tone(const char *light,const char *dark){return QColor(night()?dark:light);}
inline QColor ink(){return tone("#26395a","#edf4ff");}

// Both background variants use the original two-color DeskTwirl mark.
inline QIcon appIcon(){
  return QIcon(night()?":/brand/DeskTwirl-Dark.svg":":/brand/DeskTwirl.svg");
}
inline QPixmap logo(int height,qreal pixelRatio){
  QIcon artwork(night()?":/brand/DeskTwirl-Logo-Dark.svg":":/brand/DeskTwirl-Logo.svg");
  return artwork.pixmap(QSize(qRound(height*1920.0/536),height),pixelRatio);
}
inline QColor muted(){return tone("#536780","#aabdd4");}
inline QColor accent(){return tone("#00766e","#37dbca");}
inline QColor primaryFill(){return QColor("#007b73");}
inline QColor green(){return tone("#087958","#64ddbc");}
inline QColor border(){return tone("#d5dfec","#37495f");}
inline QFont typeface(int size,int weight=400){
  QFont f=QApplication::font();f.setPixelSize(size);f.setWeight(static_cast<QFont::Weight>(weight));return f;
}
inline QIcon symbol(QString key,QColor color=muted()){
  QPixmap image(72,72);image.setDevicePixelRatio(3.0);image.fill(Qt::transparent);
  QPainter p(&image);p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(color,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
  auto line=[&](std::initializer_list<QPointF> pts){p.drawPolyline(pts.begin(),int(pts.size()));};
  auto folder=[&]{line({{2,10},{2,5},{9,5},{11,7.3},{21.5,7.3},{21.5,19},{2,19},{2,10},{21.5,10}});};
  if(key=="folder")folder();
  else if(key=="start")line({{6,3.5},{20,12},{6,20.5},{6,3.5}});
  else if(key=="stop")p.drawRoundedRect(QRectF(4.5,4.5,15,15),2,2);
  else if(key=="exit"){
    line({{10,4},{4,4},{4,20},{10,20}});line({{10,12},{21,12}});
    line({{16,7},{21,12},{16,17}});
  }else if(key=="external"){
    line({{13,4},{20,4},{20,11}});line({{20,4},{11,13}});
    line({{9,6},{4,6},{4,20},{18,20},{18,15}});
  }
  else if(key=="tune"){
    line({{3,7},{6,7}});line({{12,7},{21,7}});p.drawEllipse(QPointF(9,7),3,3);
    line({{3,17},{12,17}});line({{18,17},{21,17}});p.drawEllipse(QPointF(15,17),3,3);
  }else if(key=="help"){
    p.drawEllipse(QPointF(12,12),9.25,9.25);
    QPainterPath path;path.moveTo(9,9.5);path.cubicTo(9,5.7,15,5.7,15,9.5);
    path.cubicTo(15,12,12,11.7,12,14);p.drawPath(path);p.drawPoint(QPointF(12,17));
  }
  else if(key=="up"){line({{5,9},{12,2},{19,9}});line({{12,3},{12,16}});line({{3,15},{3,20},{21,20},{21,15}});}
  else if(key=="transfer"){
    line({{3,7},{20,7}});line({{16,3},{20,7},{16,11}});
    line({{21,17},{4,17}});line({{8,13},{4,17},{8,21}});
  }else if(key=="inbox"){
    line({{4,4},{20,4},{22,13},{22,20},{2,20},{2,13},{4,4}});
    line({{2.5,13},{8,13},{10,16},{14,16},{16,13},{21.5,13}});
    line({{12,7},{12,12}});line({{9.5,10},{12,12.5},{14.5,10}});
  }else if(key=="clip"){
    line({{8,5},{4.5,5},{4.5,21},{19.5,21},{19.5,5},{16,5}});
    p.drawRoundedRect(QRectF(8,2.5,8,5),1.8,1.8);
    line({{8.5,12},{15,12}});line({{8.5,16},{13.5,16}});
  }else if(key=="history"){
    p.drawArc(QRectF(3.2,3,18,18),180*16, -315*16);
    line({{1,7},{3.2,12},{8,9}});line({{12,7},{12,12},{15.5,14}});
  }else if(key=="link"){
    p.drawRoundedRect(QRectF(2,4,20,13),2,2);
    line({{8,21},{16,21}});line({{12,17},{12,21}});
  }else if(key=="lock"){
    p.drawRoundedRect(QRectF(4.5,10,15,11),2.5,2.5);
    p.drawArc(QRectF(7,2,10,12),0,180*16);
    line({{7,8},{7,10}});line({{17,8},{17,10}});line({{12,14},{12,17}});
  }else if(key=="signal"){
    line({{2,13},{7,13},{10,5},{14,19},{17,10},{19,13},{22,13}});
  }else if(key=="gear"){
    p.drawEllipse(QPointF(12,12),7,7);p.drawEllipse(QPointF(12,12),2.5,2.5);
    p.translate(12,12);for(int i=0;i<8;i++){p.drawLine(QPointF(0,7),QPointF(0,9.5));p.rotate(45);}
  }else if(key=="retry"){
    p.drawArc(QRectF(3,3,18,18),145*16,-300*16);line({{3,3},{4,9},{10,8}});
  }else if(key=="arrow"){
    line({{9,5},{16,12},{9,19}});
  }
  p.end();QIcon icon;icon.addPixmap(image);return icon;
}

// Leave hit testing, keyboard navigation and popup positioning to QMenuBar.
// Qt's standard item renderer replaces the caption when given a QAction icon.
class MenuBar final : public QMenuBar {
public:
  using QMenuBar::QMenuBar;
protected:
  void paintEvent(QPaintEvent *event) override {
    QMenuBar::paintEvent(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (auto *action : actions()) {
      const auto key = action->property("bridgeGlyph").toString();
      const QRect item = actionGeometry(action);
      if (key.isEmpty() || item.isEmpty() || !action->isVisible())
        continue;
      const QRect glyph(item.left() + 11, item.top() + (item.height() - 17) / 2, 17, 17);
      symbol(key, action == activeAction() ? accent() : muted()).paint(&painter, glyph);
    }
  }
};

class Switch final:public QCheckBox{
public:
  Switch(const QString &text,QWidget *parent):QCheckBox(text,parent){
    setCursor(Qt::PointingHandCursor);setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
    setAccessibleName(text);
  }
  QSize sizeHint()const override{return {fontMetrics().horizontalAdvance(text())+52,30};}
  QSize minimumSizeHint()const override{return sizeHint();}
protected:
  bool hitButton(const QPoint &p)const override{return rect().contains(p);}
  void paintEvent(QPaintEvent *)override{
    QPainter p(this);p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    if(!isEnabled())p.setOpacity(.5);
    QRectF track(4,height()/2-9,32,18);
    auto fill=isChecked()?primaryFill():tone("#adb9cb","#5d708a");
    if(underMouse())fill=fill.lighter(110);
    p.setPen(Qt::NoPen);p.setBrush(fill);p.drawRoundedRect(track,9,9);
    p.setBrush(Qt::white);p.drawEllipse(QPointF(isChecked()?27:13,height()/2),6.5,6.5);
    p.setPen(ink());p.drawText(rect().adjusted(43,0,-2,0),Qt::AlignLeft|Qt::AlignVCenter,text());
    if(hasFocus()){p.setBrush(Qt::NoBrush);p.setPen(QPen(accent(),1,Qt::DotLine));p.drawRoundedRect(rect().adjusted(0,0,-1,-1),5,5);}
  }
};

inline void drawMonitor(QPainter &p,QRectF bounds,bool teal,bool live){
  p.save();
  p.translate(bounds.topLeft());p.scale(bounds.width()/100,bounds.height()/78);
  p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);
  QRadialGradient shadow(50,72,47);shadow.setColorAt(0,QColor(25,48,78,68));shadow.setColorAt(1,QColor(25,48,78,0));
  p.setBrush(shadow);p.drawEllipse(QRectF(5,69,90,8));
  QLinearGradient metal(0,57,0,73);
  metal.setColorAt(0,"#7588a4");metal.setColorAt(.74,"#dbe4f1");metal.setColorAt(1,"#9aaec6");
  p.setBrush(metal);p.drawRoundedRect(QRectF(41,54,18,18),2,2);p.drawRoundedRect(QRectF(30,69,40,4),2,2);
  p.setBrush(tone("#243651","#93a4bd"));p.drawRoundedRect(QRectF(1,4,98,57),6,6);
  QPainterPath face;face.addRoundedRect(QRectF(4,7,92,49),3.5,3.5);
  p.save();p.setClipPath(face);
  QLinearGradient sky(16,4,81,59);
  sky.setColorAt(0,teal?"#d0fff4":"#d4edff");sky.setColorAt(.6,teal?"#50d7c7":"#62a6ff");
  sky.setColorAt(1,teal?"#00849e":"#405ce8");p.fillPath(face,sky);
  p.setBrush(QColor(255,255,255,183));p.drawEllipse(QPointF(teal?69:31,20),6,6);
  for(int i=0;i<3;i++){
    QPainterPath ridge;ridge.moveTo(-4,31+i*9);
    ridge.cubicTo(21,12+i*14,38+i*4,59-i*5,69,27+i*7);
    ridge.cubicTo(87,12+i*6,95,20+i*7,105,14+i*9);ridge.lineTo(105,63);ridge.lineTo(-4,63);ridge.closeSubpath();
    QLinearGradient land(10,40,95,34);
    land.setColorAt(0,teal?QColor(8,161-i*27,158-i*22,150+i*50):QColor(40,113-i*28,231-i*32,150+i*50));
    land.setColorAt(1,teal?QColor(38,197-i*25,204-i*15):QColor(100-i*26,134-i*24,242-i*16));
    p.fillPath(ridge,land);
  }
  if(!live)p.fillPath(face,QColor(101,118,150,125));
  p.restore();
  p.setBrush(live?QColor("#52e6c2"):QColor("#aebccd"));p.drawEllipse(QPointF(50,58.4),1.1,1.1);
  p.restore();
}

class Devices final:public QWidget{
public:
  QString names[2],ips[2],shapes[2],latency;
  bool localLeft=true,keys=false,connected=false,active=false;
  std::function<void()> inspect;
  Devices(QWidget *p):QWidget(p){setMinimumHeight(102);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);setAccessibleName(bridge::uiText("查看两台电脑的连接详情"));setToolTip(bridge::uiText("查看连接、延迟和诊断信息"));setFocusPolicy(Qt::StrongFocus);}
  QSize sizeHint()const override{return {640,106};}
protected:
  void mouseReleaseEvent(QMouseEvent *e)override{if(e->button()==Qt::LeftButton && rect().contains(e->pos())&&inspect)inspect();}
  void keyPressEvent(QKeyEvent *e)override{if((e->key()==Qt::Key_Enter||e->key()==Qt::Key_Return||e->key()==Qt::Key_Space)&&inspect)inspect();else QWidget::keyPressEvent(e);}
  void paintEvent(QPaintEvent *)override{
    QPainter p(this);p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);const int mid=width()/2;
    const int cw=qBound(92,width()/6,144);
    const int side=(width()-cw)/2, mw=width()<720?79:91;
    for(int i=0;i<2;i++){
      bool here=localLeft==(i==0);int x=i?width()-side+8:3;
      int label=x+mw+12,span=side-mw-22;
      drawMonitor(p,QRectF(x,12,mw,mw*.78),i,keys||here);
      p.setFont(typeface(12,500));p.setPen(here?accent():muted());
      p.drawText(QRect(label,10,span,18),Qt::AlignVCenter,QString(here?bridge::uiText("本机"):bridge::uiText("对端"))+(i?bridge::uiText("  ·  客户端"):bridge::uiText("  ·  主机")));
      p.setPen(ink());p.setFont(typeface(width()<720?14:15,600));
      p.drawText(QRect(label,29,span,23),Qt::AlignVCenter,p.fontMetrics().elidedText(names[i],Qt::ElideMiddle,span));
      p.setFont(typeface(12));p.setPen(muted());
      p.drawText(QRect(label,52,span,18),Qt::AlignVCenter,p.fontMetrics().elidedText(ips[i],Qt::ElideMiddle,span));
      p.drawText(QRect(label,71,span,18),Qt::AlignVCenter,shapes[i]);
    }
    QColor wire=connected?accent():(keys?QColor("#cf8615"):muted());
    auto pen=QPen(wire,1.4,connected?Qt::SolidLine:Qt::DashLine,Qt::RoundCap);
    p.setPen(pen);
    int l=mid-cw/2+6,r=mid+cw/2-6;
    p.drawLine(l,41,mid-18,41);p.drawLine(mid+18,41,r,41);
    p.setBrush(wire);p.drawEllipse(QPoint(l,41),2,2);p.drawEllipse(QPoint(r,41),2,2);
    p.setBrush(connected?tone("#ddf6f2","#143d43"):tone("#eef2f6","#24394c"));
    p.setPen(Qt::NoPen);p.drawEllipse(QPoint(mid,41),17,17);
    symbol(connected?"transfer":"signal",wire).paint(&p,mid-10,31,20,20);
    p.setPen(muted());p.setFont(typeface(12,500));p.drawText(QRect(mid-cw/2,62,cw,19),Qt::AlignCenter,
      connected?latency:(keys?bridge::uiText("仅键鼠"):bridge::uiText("等待连接")));
    if(hasFocus()){p.setBrush(Qt::NoBrush);p.setPen(QPen(accent(),1,Qt::DotLine));p.drawRoundedRect(rect().adjusted(1,1,-2,-2),5,5);}
  }
};

class FolderArt final:public QWidget{
public:
  FolderArt(QWidget *p):QWidget(p){setFixedSize(78,68);setAttribute(Qt::WA_TransparentForMouseEvents);}
protected:
  void paintEvent(QPaintEvent *)override{
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);
    p.setBrush(QColor(0,94,92,35));p.drawEllipse(QRectF(8,56,64,8));
    QPainterPath back;back.moveTo(8,18);back.quadTo(8,12,14,12);back.lineTo(31,12);back.lineTo(38,18);
    back.lineTo(64,18);back.quadTo(69,18,69,24);back.lineTo(69,55);back.lineTo(8,55);back.closeSubpath();
    p.fillPath(back,QColor("#008980"));p.save();p.translate(37,30);p.rotate(-10);
    p.setBrush(QColor("#d5f6f3"));p.drawRoundedRect(QRectF(-21,-20,40,38),4,4);p.restore();
    p.save();p.translate(43,32);p.rotate(8);p.setBrush(Qt::white);p.drawRoundedRect(QRectF(-19,-23,38,40),4,4);
    p.setBrush(QColor("#9dded8"));p.drawRoundedRect(QRectF(-13,-17,20,3),1,1);p.drawRoundedRect(QRectF(-13,-11,25,3),1,1);p.restore();
    QLinearGradient grad(10,27,34,60);grad.setColorAt(0,"#49d5c7");grad.setColorAt(1,"#00a498");
    QPainterPath flap;flap.moveTo(9,27);flap.lineTo(69,27);flap.quadTo(75,27,73,33);flap.lineTo(68,55);
    flap.quadTo(67,60,61,60);flap.lineTo(16,60);flap.quadTo(10,60,9,55);flap.lineTo(4,33);flap.quadTo(3,27,9,27);
    p.fillPath(flap,grad);
    p.setPen(QPen(Qt::white,2.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawLine(39,51,39,36);p.drawLine(32,43,39,36);p.drawLine(39,36,46,43);
  }
};
} // namespace bridge
