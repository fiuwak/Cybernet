#pragma once
#include <QHoverEvent>
#include <QPainter>
#include <QTimer>
#include <QElapsedTimer>
#include <array>
#include "magnet.h"

// One transparent layer per top-level window. Partial updates preserve input,
// scrolling and keyboard focus on the controls below.
class WindowEffects final:public QWidget {
    struct Flake {
        double x=0,y=0;
        double visibility=0;
        int alpha=0;
        QRectF painted;
    };
    std::array<Flake,40> flakes{};
    QPixmap spot;
    QTimer snow,frame;
    QElapsedTimer clock,animation;
    Magnet magnet;
    QPoint light{-500,-500},target=light;
    double phase=0;
    bool seeded=false;
    static double randomUnit(unsigned n){
        n*=2654435761u;n=(n^(n>>15))*2246822519u;return (n>>8)/16777216.;
    }
    bool awake()const{
        auto modal=QApplication::activeModalWidget();
        return skin::opt.motion()&&isVisible()&&!window()->isMinimized()&&
               (!modal||modal==window());
    }
    QRect glow(QPoint center)const{return QRect(center-QPoint(105,105),QSize(210,210));}
    void requestFrame(){
        if(!frame.isActive()){animation.start();frame.start();}
    }
    void moveGlow(){
        if(!awake()||!skin::opt.follow){clearGlow();return;}
        const double dt=qBound(.001,animation.restart()*.001,.1);
        if(!magnet.step(1.-std::exp(-dt/.055)))frame.stop();
        if(light==target)return;
        auto dirty=QRegion(glow(light))+glow(target);
        light=target;
        update(dirty);
    }
    void clearGlow(){
        frame.stop();magnet.clear();
        if(light.x()>=0)update(glow(light));
        light=target=QPoint(-500,-500);
    }
    QWidget *obstacle(QPoint pos)const{
        if(!rect().contains(pos))return nullptr;
        for(auto w=parentWidget()->childAt(pos);w&&w!=parentWidget();w=w->parentWidget()){
            if(qobject_cast<QAbstractButton*>(w)||qobject_cast<QAbstractItemView*>(w)||
               qobject_cast<QAbstractSlider*>(w)||qobject_cast<QLineEdit*>(w)||
               qobject_cast<QComboBox*>(w)||qobject_cast<QLabel*>(w)||
               qobject_cast<QAbstractSpinBox*>(w)||qobject_cast<QPlainTextEdit*>(w)||
               w->property("snowMask").toBool())return w;
        }
        return nullptr;
    }
    static double smooth(double t){
        t=qBound(0.,t,1.);
        return t*t*(3.-2.*t);
    }
    void fall(){
        if(!awake()){snow.stop();return;}
        const double dt=qMin(.15,clock.restart()*.001);
        phase+=dt;
        QRegion dirty;
        const int count=skin::opt.snow?5+skin::opt.density*35/100:0;
        bool fading=false;
        for(int i=0;i<int(flakes.size());++i){
            auto &f=flakes[i];
            const auto old=f.painted;
            const int oldAlpha=f.alpha;
            f.painted={};f.alpha=0;
            const bool wanted=i<count;
            if(!seeded){
                // Prepare dormant particles too, so increasing density does not
                // spawn a column of flakes at the left edge.
                f.x=randomUnit(i+9)*width();f.y=randomUnit(i+31)*height();
                f.visibility=0;
            }
            if(wanted||f.visibility>0){
                const bool foreground=i%3==0;
                const int size=foreground?4:2;
                const double speed=(foreground?26.:14.)*(.45+skin::opt.speed*.024);
                if(f.y>height()+size){
                    f.y=-size;
                    f.visibility=0;
                }
                // Obstacles change opacity only. A flake never stops or bounces.
                f.y+=dt*speed;
                const double fx=f.x+7*std::sin(phase*.55+i);
                const QRectF particle(fx,f.y,size,size);
                const auto bounds=particle.toAlignedRect();
                const bool covered=obstacle(bounds.topLeft())||obstacle(bounds.bottomRight())||
                                   obstacle(bounds.topRight())||obstacle(bounds.bottomLeft());
                if(covered)f.visibility=0;
                else if(wanted)f.visibility=qMin(1.,f.visibility+dt/(.28+.035*(i%5)));
                else f.visibility=qMax(0.,f.visibility-dt/.32);
                if(f.visibility>0){
                    fading=true;
                    const double range=qBound(9.,speed*.42,30.);
                    double distance=qMin(f.y+size,height()-f.y);
                    // Fade ahead of controls and back in once clear of their bounds.
                    const int x=qRound(fx+size*.5);
                    if(auto w=obstacle({x,qCeil(f.y+size+range)})){
                        const int top=w->mapTo(parentWidget(),QPoint()).y();
                        distance=qMin(distance,top-f.y-size);
                    }
                    f.alpha=qRound((foreground?194:133)*smooth(f.visibility)*smooth(distance/range));
                    if(f.alpha>0)f.painted=particle;
                }
            }
            if(old!=f.painted||oldAlpha!=f.alpha)
                dirty+=old.toAlignedRect().united(f.painted.toAlignedRect());
        }
        seeded=true;
        if(!dirty.isEmpty())update(dirty);
        if(!count&&!fading){snow.stop();seeded=false;}
    }
    void pause(){snow.stop();clearGlow();}
    void hideEvent(QHideEvent*)override{pause();}
    void showEvent(QShowEvent*)override{resume();}
    void resizeEvent(QResizeEvent*)override{seeded=false;}
    bool eventFilter(QObject* obj,QEvent *event)override{
        if(obj!=parentWidget())return false;
        switch(event->type()){
        case QEvent::Resize:setGeometry(parentWidget()->rect());break;
        case QEvent::WindowStateChange:if(window()->isMinimized())pause();else resume();break;
        case QEvent::WindowDeactivate:clearGlow();break;
        case QEvent::Leave:
            if(awake()&&skin::opt.follow){
                magnet.release();target={-500,-500};requestFrame();
            }else clearGlow();
            break;
        case QEvent::HoverMove:
            if(skin::opt.follow&&awake()){
                target=static_cast<QHoverEvent*>(event)->position().toPoint();
                magnet.aim(parentWidget(),target);requestFrame();
            }
            break;
        default:break;
        }
        return false;
    }
    void paintEvent(QPaintEvent*)override{
        if(!skin::opt.motion())return;
        QPainter p(this);
        if(skin::opt.follow&&light.x()>=0)p.drawPixmap(glow(light),spot);
        if(!seeded)return;
        p.setPen(Qt::NoPen);p.setRenderHint(QPainter::Antialiasing);
        for(auto &f:flakes)if(!f.painted.isEmpty()){
            p.setBrush(skin::alpha(skin::c.text,f.alpha));
            p.drawEllipse(f.painted);
        }
    }
public:
    explicit WindowEffects(QWidget *host):QWidget(host){
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        host->setAttribute(Qt::WA_Hover);
        host->installEventFilter(this);
        setGeometry(host->rect());
        snow.setTimerType(Qt::PreciseTimer);
        frame.setTimerType(Qt::PreciseTimer);frame.setInterval(16);
        connect(&frame,&QTimer::timeout,this,[this]{moveGlow();});
        connect(&snow,&QTimer::timeout,this,[this]{fall();});
        configure();
    }
    void resume(){
        if(awake()&&(skin::opt.snow||seeded)&&!snow.isActive()){clock.start();snow.start(1000/30);fall();}
    }
    void configure(){
        clearGlow();
        if(!skin::opt.motion()){
            snow.stop();seeded=false;flakes={};
        }
        if(skin::opt.motion()&&skin::opt.follow){
            spot=QPixmap(210,210);spot.fill(Qt::transparent);
            QPainter p(&spot);QRadialGradient g(105,105,104);
            g.setColorAt(0,skin::alpha(skin::c.focus,42));
            g.setColorAt(1,skin::alpha(skin::c.focus,0));p.fillRect(spot.rect(),g);
        }else spot={};
        raise();show();resume();update();
    }
};
