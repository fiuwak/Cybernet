#pragma once
#include <QDate>
#include <QSettings>
#include <QElapsedTimer>

struct Traffic {
  QVector<QPointF> samples;
  qint64 down=0,up=0;
  bool persist=false;
  QMap<QDate,QPair<qint64,qint64>> days;
  QElapsedTimer written;
  bool dirty=false;
  void flush(){
    if(!dirty)return;
    QSettings store("CyberNet","Traffic");
    store.beginGroup("days");
    store.remove("");
    for(auto i=days.cbegin();i!=days.cend();++i)
      store.setValue(i.key().toString(Qt::ISODate),QStringList{S::number(i->first),S::number(i->second)});
    store.sync();dirty=store.status()!=QSettings::NoError;written.start();
  }
  ~Traffic(){flush();}
  void history(bool on){
    if(persist==on)return;
    flush();persist=on;days.clear();
    if(!on)return;
    QSettings store("CyberNet","Traffic");store.beginGroup("days");
    for(auto key:store.childKeys()){
      auto d=QDate::fromString(key,Qt::ISODate);
      auto pair=store.value(key).toStringList();
      if(d.isValid() && d.daysTo(QDate::currentDate())>=0 && d.daysTo(QDate::currentDate())<31 && pair.size()==2)
        days[d]={pair[0].toLongLong(),pair[1].toLongLong()};
      else dirty=true;
    }
    flush();
  }
  void reset(){flush();samples.clear();down=up=0;}
  void clear(){days.clear();samples.clear();dirty=true;flush();}
  void push(const J &m){
    if(!m.contains("rx"))return;
    if(samples.size()>=120)samples.removeFirst();
    samples.append(QPointF(m["rx"].toDouble(),m["tx"].toDouble()));
    auto a=m["down"].toInteger(),b=m["up"].toInteger();
    if(persist && (a>down||b>up)){
      auto today=QDate::currentDate();
      while(!days.isEmpty()&&days.firstKey()<today.addDays(-30))days.erase(days.begin());
      auto &d=days[today];d.first+=qMax<qint64>(0,a-down);d.second+=qMax<qint64>(0,b-up);dirty=true;
      if(!written.isValid()||written.elapsed()>=60000)flush();
    }
    down=a;up=b;
  }
};
class SpeedGraph final:public QWidget{
 public:
  Traffic &traffic;
  explicit SpeedGraph(Traffic &t):traffic(t){setMinimumHeight(216);}
  void paintEvent(QPaintEvent*) override{
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(skin::tone(QColor("#191919")));p.setPen(Qt::NoPen);p.drawRoundedRect(rect(),17,17);
    auto &samples=traffic.samples;
    if(samples.size()<2){p.setPen(skin::tone(QColor("#aaa")));p.drawText(rect(),Qt::AlignCenter,trn("Нужны два замера активного подключения","Waiting for two live samples"));return;}
    double top=1;for(auto v:samples)top=qMax(top,qMax(v.x(),v.y()));
    QRectF plot(18,42,width()-36,height()-64);
    p.setPen(skin::tone(QColor("#bbb")));p.drawText(18,25,bytes(top)+"/s");
    for(int i=0;i<5;i++){p.setPen(skin::tone(QColor("#303030")));double y=plot.top()+i*plot.height()/4;p.drawLine(QPointF(plot.left(),y),QPointF(plot.right(),y));}
    for(int line=0;line<2;line++){
      QPainterPath path;
      for(int i=0;i<samples.size();i++){
        QPointF point(plot.left()+plot.width()*i/(samples.size()-1),plot.bottom()-plot.height()*(line?samples[i].y():samples[i].x())/top);
        if(!i)path.moveTo(point);else path.lineTo(point);
      }
      p.setPen(QPen(skin::tone(QColor(line?"#9da9b7":"#efefef")),2,line?Qt::DashLine:Qt::SolidLine));
      p.setBrush(Qt::NoBrush);p.drawPath(path);
    }
  }
};
