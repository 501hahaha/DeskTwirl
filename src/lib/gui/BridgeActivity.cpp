// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#include "BridgePanel.h"
#include "BridgeVisuals.h"
#include <QHeaderView>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QClipboard>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <QTimer>
#include <numeric>
#include <algorithm>

namespace bridge {
static QString amount(qint64 n){
  if(n<1024)return QString::number(n)+" B";
  double d=double(n)/1024;
  for(const char *unit:{"KiB","MiB","GiB","TiB"}){
    if(d<1024||unit[0]=='T')return QString::number(d,'f',d<10?2:1)+" "+unit;
    d/=1024;
  }
  return {};
}
static QString duration(qint64 sec){
  if(sec<60)return QString(bridge::uiText("%1 秒")).arg(sec);
  if(sec<3600)return QString(bridge::uiText("%1 分 %2 秒")).arg(sec/60).arg(sec%60);
  return QString(bridge::uiText("%1 小时 %2 分")).arg(sec/3600).arg((sec%3600)/60);
}
class LatencyPlot final:public QWidget {
public:
  QVector<int> points;
  LatencyPlot(QWidget *parent):QWidget(parent){setMinimumHeight(110);setAccessibleName(bridge::uiText("文件通道往返延迟曲线"));}
protected:
  void paintEvent(QPaintEvent*)override{
    QPainter p(this);p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    QRectF plot(51,11,width()-66,height()-36);
    int peak=points.isEmpty()?0:*std::max_element(points.begin(),points.end());
    int limit=std::max(10,((peak+11)/10)*10);
    p.setFont(typeface(11));
    for(int i=0;i<3;i++){
      auto y=plot.top()+i*plot.height()/2;
      p.setPen(QPen(border(),1,Qt::DashLine));p.drawLine(QPointF(plot.left(),y),QPointF(plot.right(),y));
      p.setPen(muted());p.drawText(QRectF(0,y-9,44,18),Qt::AlignRight|Qt::AlignVCenter,QString::number(limit-i*limit/2)+" ms");
    }
    if(points.isEmpty()){
      p.setPen(muted());p.drawText(plot.translated(0,-18),Qt::AlignCenter,bridge::uiText("等待两端返回延迟样本"));return;
    }
    p.setPen(muted());
    p.drawText(QRectF(plot.left(),plot.bottom()+5,170,18),Qt::AlignLeft,bridge::uiText("最早样本"));
    p.drawText(QRectF(plot.right()-100,plot.bottom()+5,100,18),Qt::AlignRight,bridge::uiText("现在"));
    QPainterPath graph;
    for(int i=0;i<points.size();i++){
      auto x=plot.right()-plot.width()*(points.size()-i-1)/qreal(std::max<int>(1,points.size()-1));
      auto y=plot.bottom()-plot.height()*points[i]/limit;
      if(!i)graph.moveTo(x,y);else graph.lineTo(x,y);
    }
    auto area=graph;
    area.lineTo(plot.right(),plot.bottom());area.lineTo(graph.pointAtPercent(0).x(),plot.bottom());area.closeSubpath();
    QLinearGradient gradient(plot.topLeft(),plot.bottomLeft());
    gradient.setColorAt(0,QColor(0,185,170,80));gradient.setColorAt(1,QColor(0,185,170,8));
    p.fillPath(area,gradient);p.setPen(QPen(accent(),2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawPath(graph);p.setBrush(accent());
    if(points.size()<=14)for(int i=0;i<points.size();++i){
      auto x=plot.right()-plot.width()*(points.size()-i-1)/qreal(std::max<int>(1,points.size()-1));
      p.drawEllipse(QPointF(x,plot.bottom()-plot.height()*points[i]/limit),2,2);
    }
    p.drawEllipse(graph.currentPosition(),3,3);
  }
};

void Panel::trackProgress(bool active){
  if(!active){
    opId.clear();bar->hide();phase->hide();readout->hide();timing->hide();return;
  }
  auto id=metrics.value(18);
  const auto elapsed=metrics.value(17).toLongLong(), bytes=metrics.value(16).toLongLong();
  auto done=metrics.value(14).toLongLong(),total=metrics.value(15).toLongLong();
  if(opId!=id){opId=id;lastByte=0;lastSample=0;speed=0;}
  if(elapsed-lastSample>=300){
    const double delta=1000.0*std::max<qint64>(0,bytes-lastByte)/(elapsed-lastSample);
    speed=speed>.01?.65*speed+.35*delta:delta;
    lastSample=elapsed;lastByte=bytes;
  }
  phase->setText(metrics.value(12)=="1"?bridge::uiText("正在发送"):bridge::uiText("正在接收"));phase->show();
  const int pct=total?qBound(0,int(done*100.0/total),100):0;
  bar->setRange(0,total>0?100:0);bar->setValue(pct);bar->show();
  readout->setText(total?QString("%1%   ·   %2 / %3").arg(pct).arg(amount(done),amount(total)):bridge::uiText("正在清点"));
  if(total>0)message->setText(metrics.value(19).toInt()?QString(bridge::uiText("第 %1 次重试")).arg(metrics.value(19)):metrics.value(13)+bridge::uiText(" 项"));
  readout->show();
  QString rate;
  if(speed>0 && elapsed>300 && done<total){
    rate="  "+amount(qint64(speed))+"/s";
    if(speed>1024 && elapsed>1500)rate+=bridge::uiText("   ·   剩余约 ")+duration(qMax<qint64>(1,qCeil((total-done)/speed)));
  } else if(done>=total && total>0)rate=bridge::uiText("  正在校验");
  timing->setText(rate);timing->setVisible(!rate.isEmpty());
}
void Panel::collectEvents(){
  const auto items=query(22).split('\n',Qt::SkipEmptyParts);
  if(items.isEmpty())return;
  for(const auto &row:items)if(row.count('|')==7)history.prepend(row);
  history=history.mid(0,100);
  prefs.setValue("activity",history);
  if(detail)renderHistory();
}
static QTableWidget *listTable(const QStringList &headers,QWidget *parent){
  auto view=new QTableWidget(0,headers.size(),parent);
  view->setHorizontalHeaderLabels(headers);
  view->verticalHeader()->hide();view->verticalHeader()->setDefaultSectionSize(37);
  view->setShowGrid(false);view->setAlternatingRowColors(true);view->setWordWrap(false);
  view->setSelectionBehavior(QAbstractItemView::SelectRows);view->setSelectionMode(QAbstractItemView::SingleSelection);
  view->setEditTriggers(QAbstractItemView::NoEditTriggers);
  view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  view->horizontalHeader()->setMinimumSectionSize(64);view->setMinimumHeight(150);
  return view;
}
static QTableWidgetItem *cell(const QString &s){
  auto v=new QTableWidgetItem(s);v->setTextAlignment(Qt::AlignCenter);v->setToolTip(s);return v;
}
static QLabel *label(QString text,QWidget *parent,bool heading=false){
  auto l=new QLabel(text,parent);l->setTextFormat(Qt::PlainText);l->setWordWrap(true);
  l->setObjectName(heading?"Heading":"Muted");return l;
}
static QVBoxLayout *pageLayout(QWidget *page){
  auto l=new QVBoxLayout(page);l->setContentsMargins(17,17,17,17);l->setSpacing(13);return l;
}
static void emptyRow(QTableWidget *t,const QString &s){
  t->insertRow(0);t->setSpan(0,0,1,t->columnCount());t->setRowHeight(0,112);
  auto item=cell(s);item->setFlags(Qt::NoItemFlags);item->setForeground(muted());t->setItem(0,0,item);
}
void Panel::renderHistory(){
  table->setUpdatesEnabled(false);table->clearSpans();table->setRowCount(0);
  qint64 total=0;int finished=0;
  for(const auto &item:history){
    auto fields=item.split('|');if(fields.size()!=8)continue;
    bool sent=fields[1]=="out",failed=fields[6]=="failed";
    const int index=filter->currentIndex();
    if((index==1&&!sent)||(index==2&&sent)||(index==3&&!failed))continue;
    if(!failed){finished++;total+=fields[4].toLongLong();}
    int row=table->rowCount();table->insertRow(row);
    table->setRowHeight(row,37);
    auto dt=QDateTime::fromSecsSinceEpoch(fields[0].toLongLong()).toLocalTime();
    table->setItem(row,0,cell(dt.toString("MM-dd  HH:mm:ss")));
    auto dir=cell(sent?bridge::uiText("发送"):bridge::uiText("接收"));dir->setForeground(sent?tone("#1560c5","#86baff"):green());table->setItem(row,1,dir);
    table->setItem(row,2,cell(fields[2]=="clip"?bridge::uiText("剪贴板"):fields[2]=="drag"?bridge::uiText("拖放"):bridge::uiText("手动传输")));
    table->setItem(row,3,cell(fields[3]+bridge::uiText(" 项")));
    table->setItem(row,4,cell(amount(fields[4].toLongLong())));
    auto ms=fields[5].toLongLong();
    table->setItem(row,5,cell(ms<60000?QString::number(ms/1000.0,'f',1)+bridge::uiText(" 秒"):duration(ms/1000)));
    auto result=cell(failed?bridge::uiText("未完成"):fields[6]=="inbox"?bridge::uiText("已暂存"):bridge::uiText("已完成"));
    result->setForeground(failed?QColor("#d25252"):green());
    if(fields[7].toInt())result->setToolTip(bridge::uiText("重试次数 ")+fields[7]);table->setItem(row,6,result);
  }
  if(!table->rowCount())emptyRow(table,history.isEmpty()?bridge::uiText("暂无传输记录。完成一次文件互传后，记录会显示在这里。"):bridge::uiText("没有符合筛选条件的记录。"));
  summary->setText(QString(bridge::uiText("已完成 %1 批   ·   %2")).arg(finished).arg(amount(total)));
  clearBtn->setEnabled(!history.isEmpty());
  table->setUpdatesEnabled(true);
}
void Panel::createDetails(){
  detail=new QDialog(window());detail->setWindowTitle(QApplication::applicationDisplayName()+bridge::uiText(" · 传输与诊断"));
  detail->setMinimumSize(680,414);detail->resize(765,468);
  auto layout=pageLayout(detail);
  tabs=new QTabWidget(detail);layout->addWidget(tabs);
  auto recent=new QWidget(tabs);tabs->addTab(recent,symbol("history"),bridge::uiText("传输记录"));
  auto records=pageLayout(recent);auto row=new QHBoxLayout;
  summary=label("",recent,true);row->addWidget(summary);row->addStretch();
  filter=new QComboBox(recent);filter->addItems({bridge::uiText("全部记录"),bridge::uiText("仅发送"),bridge::uiText("仅接收"),bridge::uiText("未完成")});filter->setMinimumWidth(110);
  row->addWidget(filter);records->addLayout(row);
  table=listTable({bridge::uiText("时间"),bridge::uiText("方向"),bridge::uiText("方式"),bridge::uiText("数量"),bridge::uiText("大小"),bridge::uiText("耗时"),bridge::uiText("结果")},recent);
  table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Fixed);table->setColumnWidth(0,132);
  records->addWidget(table,1);row=new QHBoxLayout;
  row->addWidget(label(bridge::uiText("只保留最近 100 批统计，不保存文件名或路径。"),recent),1);
  clearBtn=new QPushButton(bridge::uiText("清空记录"),recent);row->addWidget(clearBtn);records->addLayout(row);
  connect(filter,&QComboBox::currentIndexChanged,this,[this]{renderHistory();});
  connect(clearBtn,&QPushButton::clicked,this,[this]{
    if(QMessageBox::question(detail,bridge::uiText("清空记录"),bridge::uiText("清空本机的传输统计？已接收的文件和待重试任务都会保留。"),
       QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    history.clear();prefs.remove("activity");renderHistory();
  });
  auto pending=new QWidget(tabs);tabs->addTab(pending,symbol("retry"),bridge::uiText("待重试"));
  auto jobs=pageLayout(pending);
  jobs->addWidget(label(bridge::uiText("选择一批重新发送"),pending,true));
  jobs->addWidget(label(bridge::uiText("列表显示每批的第一项。重试会重新读取源文件，并将结果发送到对方收件箱。"),pending));
  waiting=listTable({bridge::uiText("源文件或文件夹"),bridge::uiText("状态")},pending);
  waiting->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Fixed);waiting->setColumnWidth(1,130);jobs->addWidget(waiting,1);
  row=new QHBoxLayout;row->addStretch();
  removeBtn=new QPushButton(bridge::uiText("移除任务"),pending);retryBtn=new QPushButton(bridge::uiText("重试选中任务"),pending);retryBtn->setObjectName("Primary");
  row->addWidget(removeBtn);row->addWidget(retryBtn);jobs->addLayout(row);
  connect(retryBtn,&QPushButton::clicked,this,[this]{queueAction(true);});
  connect(removeBtn,&QPushButton::clicked,this,[this]{queueAction(false);});
  connect(waiting,&QTableWidget::itemSelectionChanged,this,[this]{
    bool valid=waiting->currentRow()>=0 && !waiting->selectedItems().isEmpty();
    retryBtn->setEnabled(valid && (flags&3)==1);removeBtn->setEnabled(valid && !(flags&2));
  });
  auto diag=new QWidget(tabs);tabs->addTab(diag,symbol("signal"),bridge::uiText("连接诊断"));
  auto checks=pageLayout(diag);
  health=label("",diag,true);checks->addWidget(health);
  samples=label("",diag);checks->addWidget(samples);
  chart=new LatencyPlot(diag);checks->addWidget(chart,1);
  lastDetailState=label("",diag);lastDetailState->setMinimumHeight(48);checks->addWidget(lastDetailState);
  row=new QHBoxLayout;row->addStretch();
  auto copy=new QPushButton(symbol("clip"),bridge::uiText("复制诊断信息"),diag);row->addWidget(copy);
  connect(copy,&QPushButton::clicked,this,[this,copy]{
    auto text=QApplication::applicationDisplayName()+" "+QApplication::applicationVersion()+"\n"+query(16)+" ↔ "+query(11)+"\n"+health->text()+"\n"+samples->text()+"\n"+lastDetailState->text();
    QApplication::clipboard()->setText(text);copy->setText(bridge::uiText("已复制"));
    QTimer::singleShot(1500,copy,[copy]{copy->setText(bridge::uiText("复制诊断信息"));});
  });
  resetBtn=new QPushButton(symbol("retry"),bridge::uiText("重连文件通道"),diag);row->addWidget(resetBtn);checks->addLayout(row);
  connect(resetBtn,&QPushButton::clicked,this,[this]{if(!busy())call(23);});
  connect(tabs,&QTabWidget::currentChanged,this,[this](int t){if(t==0)renderHistory();updateDetails(true);});
  row=new QHBoxLayout;auto inbox=new QPushButton(symbol("inbox"),bridge::uiText("打开收件箱"),detail);
  row->addWidget(inbox);row->addStretch();auto close=new QPushButton(bridge::uiText("关闭"),detail);row->addWidget(close);layout->addLayout(row);
  connect(inbox,&QPushButton::clicked,this,[this]{showFolder(8);});
  connect(close,&QPushButton::clicked,detail,&QDialog::hide);
}
void Panel::updateDetails(bool immediate){
  if(!detail)return;
  auto now=QDateTime::currentMSecsSinceEpoch();
  if(!immediate && now-lastDetail<900)return;
  lastDetail=now;
  if(tabs->currentIndex()==1){
    auto content=preview()?QString():query(12);
    if(latestQueue!=content||!waiting->rowCount()){
      latestQueue=content;waiting->clearSpans();waiting->setRowCount(0);
      for(const auto &line:content.split('\n',Qt::SkipEmptyParts)){
        auto id=line.section('\t',0,0);auto path=line.section('\t',1);
        if(path.isEmpty())continue;
        int r=waiting->rowCount();waiting->insertRow(r);waiting->setRowHeight(r,40);
        auto item=cell(path);item->setTextAlignment(Qt::AlignVCenter|Qt::AlignLeft);item->setData(Qt::UserRole,id);
        waiting->setItem(r,0,item);waiting->setItem(r,1,cell((flags&2)?bridge::uiText("传输中或等待"):bridge::uiText("可重试")));
      }
      if(!waiting->rowCount())emptyRow(waiting,bridge::uiText("暂无待重试的文件。"));else waiting->selectRow(0);
    }
    bool valid=!waiting->selectedItems().isEmpty();
    retryBtn->setEnabled(valid && (flags&3)==1);removeBtn->setEnabled(valid && !(flags&2));
  }
  if(tabs->currentIndex()!=2)return;
  const bool up=flags&1;
  QString summaryText=QString(bridge::uiText("键鼠%1     ·     文件%2")).arg((flags&4)?bridge::uiText("已连接"):bridge::uiText("未连接"),up?bridge::uiText("已连接"):bridge::uiText("未连接"));
  if(up)summaryText+="     ·     "+duration(metrics.value(6).toLongLong());
  health->setText(summaryText);
  const auto label=bridge::uiText("局域网 · TLS 双向认证");
  QString line=bridge::uiText("文件通道往返延迟   ");
  if(!pings.isEmpty()){
    line+=QString(bridge::uiText("最近 %1 ms     平均 %2 ms     最高 %3 ms     ·     最近 %4 次采样"))
      .arg(pings.last()).arg(qRound(std::accumulate(pings.begin(),pings.end(),0.0)/pings.size()))
      .arg(*std::max_element(pings.begin(),pings.end())).arg(pings.size());
  }else line+=bridge::uiText("每 3 秒采样一次");
  samples->setText(line);
  chart->points=pings;chart->update();
  QString desc=(flags&4)?metrics.value(0)+"   ↔   "+metrics.value(1):bridge::uiText("请检查两端的键鼠服务与网络连接。");
  if(up)desc+="     ·     "+label;
  if(up)desc+=QString(bridge::uiText("\n文件剪贴板  ·  本机%1，对端%2")).arg(fileClipboard->isChecked()?bridge::uiText("已启用"):bridge::uiText("已关闭"),metrics.value(10)=="1"?bridge::uiText("已启用"):bridge::uiText("未启用"));
  else if(flags&4)desc+="\n"+query(3);
  lastDetailState->setText(desc);
  resetBtn->setEnabled(up && !busy());
  resetBtn->setToolTip(bridge::uiText("仅重新建立文件连接，保留键鼠会话。断线时程序会自动重试。"));
}
void Panel::queueAction(bool retry){
  auto index=waiting->currentRow();
  if(index<0||busy()||!waiting->item(index,0))return;
  auto id=waiting->item(index,0)->data(Qt::UserRole).toString();
  if(id.isEmpty() || (retry && !(flags&1)))return;
  if(!retry && QMessageBox::question(detail,bridge::uiText("移除任务"),bridge::uiText("仅移除任务记录，保留原文件和已接收的数据。是否继续？"),
      QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
  call(retry?13:14,id);latestQueue.clear();QTimer::singleShot(400,this,[this]{updateDetails(true);});
}
void Panel::details(int tab){
  if(!detail)createDetails();
  if(tab==0)renderHistory();
  tabs->setCurrentIndex(tab);updateDetails(true);
  detail->show();detail->raise();detail->activateWindow();
}
void Panel::showPreviewPages(){
  if(detail)return;
  createDetails();
  detail->setAttribute(Qt::WA_DontShowOnScreen,true);renderHistory();detail->show();
  for(int i=0;i<3;i++){
    tabs->setCurrentIndex(i);updateDetails(true);
    detail->grab().save(QCoreApplication::applicationDirPath()+QString("/page-%1.png").arg(i));
  }
  detail->hide();delete detail.data();latestQueue.clear();
}
} // namespace bridge
