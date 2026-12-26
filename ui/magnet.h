#pragma once
#include <QPushButton>
#include <QLabel>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QPointer>
#include <QVector>

// Offset is applied only by paintEvent. Layout, hit targets and labels stay fixed.
struct MagneticSurface {
    QPointF pull;
    virtual ~MagneticSurface()=default;
    virtual void repaintPull(QWidget *w){w->update();}
};

class MagneticButton final: public QPushButton, public MagneticSurface {
public:
    using QPushButton::QPushButton;
    void paintEvent(QPaintEvent *event)override{
        const bool nav=objectName()=="nav";
        if(nav){
            QStyleOptionButton opt;
            initStyleOption(&opt);
            opt.rect.adjust(7,4,-7,-4);
            QStylePainter p(this);
            p.translate(pull.x()*6,pull.y()*3.5);
            p.drawControl(QStyle::CE_PushButton,opt);
            return;
        }
        QPushButton::paintEvent(event);
        if(pull.isNull()||width()<36||height()<25)return;
        // Pull the lit edge of a text button towards the pointer, never the text.
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF box=QRectF(rect()).adjusted(1,1,-1,-1);
        auto center=box.center()+QPointF(pull.x()*box.width()*.5,pull.y()*box.height()*.5);
        QRadialGradient light(center,qMin(76.,box.width()*.65));
        const auto color=objectName()=="primary"?skin::c.ink:skin::c.focus;
        light.setColorAt(0,skin::alpha(color,int(180*qMin(1.,std::hypot(pull.x(),pull.y())))));
        light.setColorAt(1,skin::alpha(color,0));
        p.setPen(QPen(QBrush(light),1.6));
        const double r=objectName()=="primary"?19.:11.;
        p.drawRoundedRect(box,r,r);
    }
};

// One short-lived animation loop for every hovered surface in the window.
// Inactive widgets own no timer. QPointer also handles page replacement mid-flight.
class Magnet {
    struct Entry {QPointer<QWidget> widget;QPointF goal;};
    QVector<Entry> entries;
public:
    void aim(QWidget *host,QPoint cursor){
        for(auto &entry:entries)entry.goal={};
        auto hit=host->childAt(cursor);
        if(auto label=qobject_cast<QLabel*>(hit);label&&label->buddy()&&label->buddy()->objectName()=="nav")
            hit=label->buddy();
        for(auto w=hit;w&&w!=host;w=w->parentWidget()){
            if(!dynamic_cast<MagneticSurface*>(w)||!w->isEnabled())continue;
            const auto pt=w->mapFrom(host,cursor);
            auto axis=[](int x,int length){return qBound(-1.,2.*x/qMax(1,length-1)-1,1.);};
            const QPointF goal(axis(pt.x(),w->width()),axis(pt.y(),w->height()));
            auto it=std::find_if(entries.begin(),entries.end(),[w](const Entry &e){return e.widget==w;});
            if(it==entries.end())entries.append({w,goal});
            else it->goal=goal;
        }
    }
    void release(){for(auto &entry:entries)entry.goal={};}
    bool step(double fraction){
        bool running=false;
        for(int i=entries.size()-1;i>=0;--i){
            const auto &entry=entries[i];
            auto w=entry.widget.data();
            auto surface=dynamic_cast<MagneticSurface*>(w);
            if(!surface){entries.removeAt(i);continue;}
            auto &offset=surface->pull;
            const auto goal=w->isVisible()&&w->isEnabled()?entry.goal:QPointF();
            auto next=offset+(goal-offset)*fraction;
            if((goal-next).manhattanLength()<.012)next=goal;
            else running=true;
            if(next!=offset){offset=next;surface->repaintPull(w);}
            if(offset.isNull()&&goal.isNull())entries.removeAt(i);
        }
        return running;
    }
    void clear(){release();step(1.);}
};
