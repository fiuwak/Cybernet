#pragma once
#include <QApplication>
#include <QPainter>
#include <QVariantAnimation>
#include <QWidget>
#include "skin.h"

// Cross-fade just the page content. The rail, frame and live snow are siblings.
// Keep only one previous frame, never two active copies of the widget tree.
class PageFade final: public QWidget {
    QPixmap previous;
    QVariantAnimation fade;
    qreal opacity=0;
public:
    explicit PageFade(QWidget *window):QWidget(window){
        hide();
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        fade.setDuration(205);
        fade.setStartValue(1.);
        fade.setEndValue(0.);
        fade.setEasingCurve(QEasingCurve::InOutSine);
        connect(&fade,&QVariantAnimation::valueChanged,this,[this](QVariant v){
            opacity=v.toReal();update();
        });
        connect(&fade,&QVariantAnimation::finished,this,[this]{cancel();});
    }
    void cancel(){
        fade.stop();
        hide();
        previous=QPixmap();
    }
    void capture(QWidget *body,QRect area){
        cancel();
        if(!skin::opt.motion()||!body->isVisible()||window()->isMinimized()||
           QApplication::activeModalWidget())return;
        area=area.intersected(body->rect());
        if(area.isEmpty())return;
        setGeometry(QRect(body->mapTo(parentWidget(),area.topLeft()),area.size()));
        const auto ratio=body->devicePixelRatioF();
        const auto pixels=area.size()*ratio;
        // Limit temporary storage to 12 MiB even on 4K displays.
        if(qint64(pixels.width())*pixels.height()<=3*1024*1024){
            previous=QPixmap(pixels);
            if(!previous.isNull()){
                previous.setDevicePixelRatio(ratio);
                previous.fill(skin::c.bg);
                body->render(&previous,QPoint(),QRegion(area),QWidget::DrawChildren);
            }
        }
        opacity=1.;
        show();raise();fade.start();
    }
    void paintEvent(QPaintEvent *)override{
        QPainter p(this);p.setOpacity(opacity);
        if(previous.isNull())p.fillRect(rect(),skin::c.bg);
        else p.drawPixmap(0,0,previous);
    }
};
