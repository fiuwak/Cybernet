#pragma once
#include <QDataStream>
#include <QThreadPool>
#include <QLibrary>
#include <QElapsedTimer>
#include <atomic>
#include <array>
#include <cmath>
namespace cues {
enum Tone { Click, Hover, Up, Down, Error };
inline QByteArray wave(Tone id,int volume){
    constexpr int hz=24000;
    const int count=hz*std::array<int,5>{42,38,148,174,225}[id]/1000;
    QByteArray wav;wav.reserve(44+count*2);
    QDataStream out(&wav,QIODevice::WriteOnly);out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF",4);out<<quint32(36+count*2);out.writeRawData("WAVEfmt ",8);
    out<<quint32(16)<<quint16(1)<<quint16(1)<<quint32(hz)<<quint32(hz*2)<<quint16(2)<<quint16(16);
    out.writeRawData("data",4);out<<quint32(count*2);
    for(int i=0;i<count;i++){
        const double t=double(i)/hz;
        // A single, zero-mean pressure impulse (second derivative of a
        // Gaussian). No carrier, overtones or ringing tail. Spacing and
        // strength, rather than a melody, distinguish the status cues.
        auto tap=[t](double delay,double peak){
            const double x=3.141592653589793*peak*(t-.018-delay);
            if(std::abs(x)>4.5)return 0.;
            return (1.-2.*x*x)*std::exp(-x*x);
        };
        double y=0;
        switch(id){
            case Click:y=.90*tap(0,108);break;
            case Hover:y=.43*tap(0,93);break;
            case Up:y=.64*tap(0,88)+tap(.096,113);break;
            case Down:y=.92*tap(0,105)+.60*tap(.120,84);break;
            case Error:y=.85*tap(0,96)+.74*tap(.076,96)+.68*tap(.170,89);break;
        }
        out<<qint16(qRound(y*17400*qBound(0,volume,100)/100.));
    }
    return wav;
}
struct Gate {
    bool verified=false;
    std::array<qint64,5> next{};
    bool permit(Tone t,qint64 now,bool preview=false){
        auto &o=skin::opt;
        if(!o.sound||o.volume==0)return false;
        if(t<=Hover&&(!o.clicks||(t==Hover&&!o.hover)))return false;
        if(t>=Up&&!o.vpn)return false;
        if(next[t]>now)return false;
        next[t]=now+(preview?330:t==Hover?260:t==Click?75:6500);
        return true;
    }
    bool confirm(bool connected,bool success){
        if(!connected||!success||verified)return false;
        verified=true;return true;
    }
};
inline Gate gate;
inline void play(Tone t,bool preview=false){
#ifdef Q_OS_WIN
    static QElapsedTimer clock;
    if(!clock.isValid())clock.start();
    if(!gate.permit(t,clock.elapsed(),preview))return;
    static std::atomic_bool busy{false};
    if(busy.exchange(true))return;
    auto work=[t,volume=skin::opt.volume]{
        // Synchronous playback on a worker keeps the memory buffer alive.
        using Play=BOOL(WINAPI*)(LPCWSTR,HMODULE,DWORD);
        static auto fn=reinterpret_cast<Play>(QLibrary::resolve("winmm","PlaySoundW"));
        if(fn){
            const auto wav=wave(t,volume);
            fn(reinterpret_cast<LPCWSTR>(wav.constData()),nullptr,0x0004|0x0002);
        }
        busy=false;
    };
    if(!QThreadPool::globalInstance()->tryStart(work))busy=false;
#else
    Q_UNUSED(t);Q_UNUSED(preview);
#endif
}
}
