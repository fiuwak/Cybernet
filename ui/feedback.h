#pragma once
#include <QPropertyAnimation>
#include <QAbstractButton>
#include <QDialog>
#include <QEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QPainter>

class PressFlash final:public QWidget{
    QVariantAnimation fade;
    int opacity=60;
public:
    explicit PressFlash(QWidget *button):QWidget(button){
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);setGeometry(button->rect());
        fade.setStartValue(66);fade.setEndValue(0);fade.setDuration(145);
        connect(&fade,&QVariantAnimation::valueChanged,this,[this](QVariant v){opacity=v.toInt();update();});
        connect(&fade,&QVariantAnimation::finished,this,&QObject::deleteLater);
        show();fade.start();
    }
    void hideEvent(QHideEvent*)override{fade.stop();deleteLater();}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);p.setBrush(skin::alpha(skin::c.focus,opacity));
        p.drawRoundedRect(rect(),13,13);
    }
};
class Feedback final:public QObject{
    QWidget *mainWindow;
public:
    QHash<QDialog*,QPointer<WindowEffects>> layers;
    std::function<void()> resume;
    explicit Feedback(QWidget *w):QObject(w),mainWindow(w){qApp->installEventFilter(this);}
    bool eventFilter(QObject* obj,QEvent* ev)override{
        const auto type=ev->type();
        if(type==QEvent::Show||type==QEvent::Hide||type==QEvent::WindowStateChange){
            if(auto d=qobject_cast<QDialog*>(obj)){
                if(type==QEvent::Hide||d->isMinimized()){
                    if(auto a=d->findChild<QPropertyAnimation*>("appear")){a->stop();a->deleteLater();d->setWindowOpacity(1);}
                    QTimer::singleShot(0,this,[this]{if(resume)resume();for(auto layer:layers)if(layer)layer->resume();});
                }else if(type==QEvent::Show&&skin::opt.motion()&&d->isWindow()&&!mainWindow->isMinimized()){
                    if(!layers.contains(d)){
                        layers.insert(d,new WindowEffects(d));
                        connect(d,&QObject::destroyed,this,[this,d]{layers.remove(d);});
                    }
                    auto a=new QPropertyAnimation(d,"windowOpacity",d);a->setObjectName("appear");
                    a->setDuration(135);a->setStartValue(.45);a->setEndValue(1.);a->setEasingCurve(QEasingCurve::OutCubic);
                    a->start(QAbstractAnimation::DeleteWhenStopped);
                }
            }
        }
        if(type==QEvent::Enter||type==QEvent::KeyPress||type==QEvent::MouseButtonPress){
            auto b=qobject_cast<QAbstractButton*>(obj);
            if(!b||!b->isEnabled()||!b->isVisible()||mainWindow->isMinimized())return false;
            if(type==QEvent::Enter){if(skin::opt.hover)cues::play(cues::Hover);return false;}
            if(type==QEvent::KeyPress){
                auto key=static_cast<QKeyEvent*>(ev);
                if(key->isAutoRepeat()||key->key()!=Qt::Key_Space)return false;
            }else if(static_cast<QMouseEvent*>(ev)->button()!=Qt::LeftButton)return false;
            if(!b->property("sample").toBool())cues::play(cues::Click);
            if(skin::opt.motion()&&qobject_cast<QPushButton*>(b))new PressFlash(b);
        }
        return false;
    }
};
