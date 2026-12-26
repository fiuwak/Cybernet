#include <QApplication>
#include <QPushButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QAbstractSpinBox>
#include <QPlainTextEdit>
#include "../ui/skin.h"
#include "../ui/window_effects.h"
#include "../ui/page_fade.h"
#include "../ui/brand.h"
#include <QFile>
#include <QImageReader>
#include <cassert>
struct PaintCounter : QObject {
    int frames=0;
    bool eventFilter(QObject*,QEvent *event)override{
        if(event->type()==QEvent::Paint)++frames;
        return false;
    }
};
static void settle(int ms){
    QEventLoop loop;
    QTimer::singleShot(ms,&loop,&QEventLoop::quit);
    loop.exec();
}
static void testPages(){
    QWidget host;
    host.resize(360,250);
    QWidget body(&host);body.resize(host.size());
    QLabel patch(" ",&body);
    patch.setStyleSheet("background:#ff0000");patch.setGeometry(120,80,40,40);
    PageFade transition(&host);
    host.show();settle(30);
    auto color=[&](){return host.grab().toImage().pixelColor(130,90);};
    transition.capture(&body,QRect(105,60,220,170));
    patch.setStyleSheet("background:#0000ff");
    assert(transition.isVisible()&&host.childAt(QPoint(130,90))==&patch);
    assert(color().red()>240);
    settle(90);
    auto midway=color();
    assert(midway.red()>0&&midway.blue()>0);
    settle(180);
    assert(!transition.isVisible()&&color().blue()>240);
    skin::opt.reduced=true;
    transition.capture(&body,body.rect());assert(!transition.isVisible());
    skin::opt.reduced=false;
    transition.capture(&body,body.rect());transition.cancel();assert(!transition.isVisible());
}
static void testIcon(){
    if(!QImageReader::supportedImageFormats().contains("svg"))return;
    QFile source("assets/cybernet.svg");assert(source.open(QIODevice::ReadOnly));
    const auto svg=source.readAll();
    for(auto base:{"#000000","#391d25","#ffffff","#b9c1c9"}){
        skin::opt.base=base;skin::c.refresh();
        auto image=skin::railIcon(svg.constData(),1.5).toImage();
        assert(!image.isNull()&&image.width()==69);
        assert(image.pixelColor(8,33).name()==skin::c.rail.name());
    }
    skin::opt={};skin::c.refresh();
}
int main(int argc,char **argv){
    QApplication app(argc,argv);
    skin::c.refresh();
    testPages();testIcon();
    QWidget host;
    host.setStyleSheet("background:#000");
    host.resize(640,480);
    MagneticButton control("Button",&host);
    control.setGeometry(300,220,130,48);
    QLabel caption("Appearance",&host);caption.setBuddy(&control);
    caption.setGeometry(270,270,190,20);
    control.setObjectName("nav");
    WindowEffects layer(&host);
    host.show();
    settle(80);
    assert(host.childAt(QPoint(320,230))==&control);
    auto before=host.grab().toImage();
    const QPointF pos(540,422);
    QHoverEvent ev(QEvent::HoverMove,pos,pos,QPointF(0,0));
    QApplication::sendEvent(&host,&ev);
    settle(40);
    auto lit=host.grab().toImage();
    assert(lit.pixelColor(540,422)!=before.pixelColor(540,422));
    assert(lit.pixelColor(10,10)==before.pixelColor(10,10));
    auto move=[&](QPointF pt){
        QHoverEvent e(QEvent::HoverMove,pt,pt,QPointF());
        QApplication::sendEvent(&host,&e);
    };
    const auto box=control.geometry();
    move({422,260});settle(95);
    assert(control.pull.x()>.25&&control.pull.y()>.2);
    assert(control.geometry()==box&&host.childAt(QPoint(302,222))==&control);
    move({304,224});settle(130);
    assert(control.pull.x()<-.25&&control.pull.y()<-.2);
    move({274,278});settle(150);
    assert(control.pull.x()>=-1.&&control.pull.y()>.5&&control.pull.y()<=1.);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(&host,&leave);settle(450);
    assert(control.pull.isNull());
    move({410,245});settle(80);
    host.hide();assert(control.pull.isNull());host.show();settle(50);
    skin::opt.reduced=true;layer.configure();move({410,245});settle(100);
    assert(control.pull.isNull());skin::opt.reduced=false;
    skin::opt.snow=true;skin::opt.follow=false;layer.configure();settle(125);
    auto a=host.grab().toImage();settle(200);
    auto b=host.grab().toImage();
    assert(a!=b);
    assert(a.copy(control.geometry())==b.copy(control.geometry()));
    PaintCounter counter;layer.installEventFilter(&counter);
    QElapsedTimer watch;watch.start();
    settle(1100);
    printf("Snow: %d layer paints over %lld ms\n",counter.frames,(long long)watch.elapsed());
    assert(counter.frames>20&&counter.frames<45);
    host.showMinimized();settle(80);counter.frames=0;settle(140);
    assert(counter.frames==0);
    host.showNormal();settle(240);assert(counter.frames>1);
    skin::opt.snow=false;layer.configure();
    settle(80);
    auto tail=host.grab().toImage();
    settle(380);
    auto clear=host.grab().toImage();
    assert(tail!=clear);
    counter.frames=0;settle(160);
    assert(counter.frames==0&&host.grab().toImage()==clear);
    skin::opt.snow=true;layer.configure();settle(100);
    auto start=host.grab().toImage();
    settle(380);
    assert(start!=clear&&host.grab().toImage()!=start);
    skin::opt.reduced=true;layer.configure();settle(100);
    a=host.grab().toImage();settle(150);
    assert(a==host.grab().toImage());
    host.resize(860,630);settle(20);
    assert(layer.geometry()==host.rect());
    puts("Window effects OK");
}
