#pragma once
#include <QRegularExpression>
#include <QSettings>
#include <QColor>
#include <QHash>
#include <algorithm>
#include <cmath>

namespace skin {
inline QColor blend(QColor a,QColor b,double t){
    return QColor::fromRgbF(a.redF()*(1-t)+b.redF()*t,a.greenF()*(1-t)+b.greenF()*t,a.blueF()*(1-t)+b.blueF()*t);
}
inline QColor alpha(QColor c,int a){c.setAlpha(a);return c;}
inline double luminance(QColor c){
    auto linear=[](double n){return n<=.04045?n/12.92:std::pow((n+.055)/1.055,2.4);};
    return .2126*linear(c.redF())+.7152*linear(c.greenF())+.0722*linear(c.blueF());
}
inline bool hex(const QString &s){
    static const QRegularExpression valid("^#[0-9A-Fa-f]{6}$");
    return valid.match(s).hasMatch();
}
struct Options {
    int density=45,speed=32,volume=34;
    bool snow=false,follow=true,reduced=false,sound=true,clicks=true,vpn=true,hover=false;
    QString base="#000000",custom;
    bool motion()const{return !reduced;}
    void read(QSettings &s,bool animate){
        base=s.value("surfaceColor","#000000").toString();
        if(!hex(base))base="#000000";
        custom=s.value("accent").toString();
        if(!hex(custom))custom.clear();
        snow=s.value("snow",false).toBool();follow=s.value("follow",true).toBool();
        speed=qBound(1,s.value("speed",32).toInt(),100);
        density=qBound(1,s.value("density",45).toInt(),100);
        reduced=s.value("reduced",!animate).toBool();
        sound=s.value("sound",true).toBool();volume=qBound(0,s.value("volume",34).toInt(),100);
        clicks=s.value("clicks",true).toBool();vpn=s.value("vpnCues",true).toBool();hover=s.value("hover",false).toBool();
    }
    void write(QSettings &s)const{
        s.remove("skin");s.setValue("surfaceColor",base);s.setValue("accent",custom);s.remove("background");
        s.setValue("density",density);s.setValue("speed",speed);s.setValue("snow",snow);
        s.setValue("follow",follow);s.setValue("reduced",reduced);s.remove("fast");
        s.setValue("sound",sound);s.setValue("volume",volume);s.setValue("clicks",clicks);
        s.setValue("vpnCues",vpn);s.setValue("hover",hover);
    }
    void resetLook(){
        base="#000000";custom.clear();snow=false;follow=true;reduced=false;
        density=45;speed=32;
    }
};
inline Options opt;
struct Colors {
    QColor bg,rail,panel,field,hover,border,text,muted,accent,ink,focus,selected,bad,good;
    void refresh(){
        bg=QColor(opt.base);
        const bool light=luminance(bg)>.179;
        const QColor pole=light?Qt::white:Qt::black;
        const bool deep=luminance(bg)<.042;
        // Very dark backgrounds lift their surfaces. Mid-tones deepen for contrast.
        auto surface=[&](double lift,double depth){
            return deep?blend(bg,Qt::white,lift):blend(bg,pole,depth);
        };
        rail=surface(.043,.33);
        panel=surface(.092,.42);
        field=surface(.14,.55);
        text=light?Qt::black:Qt::white;
        muted=blend(panel,text,.70);
        border=blend(panel,text,.165);
        accent=opt.custom.isEmpty()?QColor(light?"#202020":"#ededed"):QColor(opt.custom);
        ink=luminance(accent)>.179?Qt::black:Qt::white;
        auto legible=[&](QColor value){
            double l=luminance(field);
            for(int i=0;i<20;i++){
                double v=luminance(value);
                if((qMax(v,l)+.05)/(qMin(v,l)+.05)>=4.5)break;
                value=blend(value,text,.17);
            }
            return value;
        };
        focus=legible(accent);
        hover=blend(field,focus,.105);
        selected=blend(panel,focus,.155);
        bad=legible(QColor(light?"#a32a41":"#ff9da7"));
        good=legible(QColor(light?"#007665":"#77dfc7"));
    }
};
inline Colors c;
inline QColor tone(QColor old){
    if(old.saturation()>35)return old.red()>old.green()?c.bad:c.good;
    int v=old.red();
    if(v<19)return c.bg;
    if(v<24)return c.rail;
    if(v<32)return c.panel;
    if(v<45)return c.field;
    if(v<52)return c.hover;
    if(v<60)return c.border;
    if(v<90)return c.selected;
    if(v<128)return blend(c.border,c.muted,.7);
    if(v<200)return c.muted;
    return c.text;
}
// Translate inline legacy styles in the smaller settings editors at creation time.
inline QString css(QString s){
    static const QRegularExpression colors("#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{3})\\b");
    if(!s.contains('#'))return s;
    QString result;int pos=0;
    auto it=colors.globalMatch(s);
    while(it.hasNext()){
        auto m=it.next();
        result+=s.mid(pos,m.capturedStart()-pos)+tone(QColor(m.captured())).name();
        pos=m.capturedEnd();
    }
    return result+s.mid(pos);
}
}
