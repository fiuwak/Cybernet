#include <QIODevice>
#include "../ui/skin.h"
#include "../ui/cues.h"
#include <QTemporaryDir>
#include <cassert>
#include <QSet>
int main(){
    using namespace skin;
    QTemporaryDir tmp;
    QSettings settings(tmp.filePath("window.ini"),QSettings::IniFormat);
    settings.setValue("hotkeys",true);settings.setValue("background",2);settings.setValue("fast",true);
    Options defaults;defaults.read(settings,true);
    assert(defaults.motion()&&defaults.sound&&!defaults.hover&&defaults.base=="#000000"&&!defaults.snow);
    settings.setValue("skin",2);settings.setValue("sound",false);
    settings.setValue("surfaceColor","invalid");
    defaults.read(settings,true);
    assert(!defaults.sound&&defaults.base=="#000000");
    opt.base="#351418";opt.snow=true;opt.volume=68;opt.sound=true;opt.speed=56;opt.custom="#2266ff";
    opt.write(settings);
    Options restored;restored.read(settings,true);
    assert(restored.base==opt.base&&restored.snow&&!settings.contains("fast")&&!settings.contains("skin")&&!settings.contains("background")&&restored.speed==56&&restored.custom==opt.custom);
    restored.resetLook();restored.write(settings);
    assert(settings.value("hotkeys").toBool()&&restored.base=="#000000"&&restored.volume==68&&restored.sound&&!restored.snow);
    assert(!hex("black")&&!hex("#abzz99")&&hex("#1FFCFF"));
    for(auto base:{"#000000","#351418","#ffffff","#091420","#787878","#00ff00","#ff0000"})for(auto value:{"#ffffff","#000000","#7e7e7e","#071728","#96daff"}){
        opt.base=base;opt.custom=value;c.refresh();
        assert(c.bg==QColor(base));
        const double bg=luminance(c.bg),fg=luminance(c.text);
        assert((qMax(bg,fg)+.05)/(qMin(bg,fg)+.05)>=4.5);
        double a=luminance(c.accent),b=luminance(c.ink);
        assert((qMax(a,b)+.05)/(qMin(a,b)+.05)>4.4);
    }
    cues::Gate g;
    assert(!g.confirm(false,true)&&!g.confirm(true,false));
    assert(g.confirm(true,true)&&!g.confirm(true,true));
    assert(g.permit(cues::Up,0)&&!g.permit(cues::Up,250));
    assert(opt.motion()&&g.permit(cues::Click,1000)&&g.permit(cues::Error,1000));
    opt.reduced=true;
    assert(!opt.motion()&&!g.permit(cues::Hover,1000));
    opt.sound=false;assert(!g.permit(cues::Down,10000));
    QSet<QByteArray> tones;
    for(int i=0;i<5;i++){
        auto wav=cues::wave(cues::Tone(i),100);
        assert(wav.startsWith("RIFF")&&wav.size()<17000&&wav.mid(8,4)=="WAVE");
        // Each soft impact has one positive lobe with silent edges and no ringing.
        const auto pcm=wav.mid(44);
        QDataStream samples(pcm);samples.setByteOrder(QDataStream::LittleEndian);
        int peaks=0,last=0;
        while(!samples.atEnd()){
            qint16 value;samples>>value;
            if(value>0&&last<=0)++peaks;
            assert(std::abs(int(value))<=17400);
            last=value;
        }
        assert(peaks==(i<2?1:i==4?3:2));
        assert(pcm.left(48)==QByteArray(48,0)&&pcm.right(48)==QByteArray(48,0));
        assert(cues::wave(cues::Tone(i),0).mid(44)==QByteArray(pcm.size(),0));
        tones.insert(wav);
    }
    assert(tones.size()==5);
    puts("Visual preferences, contrast, sound gates and PCM OK");
}
