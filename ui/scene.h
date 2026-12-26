#pragma once
#include <QHideEvent>
#include <QShowEvent>
#include <QPaintEvent>
#include <QRadialGradient>
#include <QPixmap>
#include <QPropertyAnimation>

class Power : public QAbstractButton, public MagneticSurface {
public:
  S state="Disconnected";
  bool animate=true;
  double hover=0;
  QVariantAnimation anim;
  Power(){
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(trn("Подключить или отключить VPN","Connect or disconnect VPN"));
    anim.setDuration(145);anim.setEasingCurve(QEasingCurve::OutCubic);
    connect(&anim,&QVariantAnimation::valueChanged,this,[this](QVariant v){hover=v.toDouble();update();});
    connect(this,&QAbstractButton::pressed,this,[this]{fade(-1.5);});
    connect(this,&QAbstractButton::released,this,[this]{fade(underMouse()?1:0);});
  }
  void fade(double v){
    anim.stop();
    if(animate&&skin::opt.motion()&&isVisible()&&!window()->isMinimized()){
      anim.setStartValue(hover);anim.setEndValue(v);anim.start();
    }else{hover=0;update();}
  }
  void enterEvent(QEnterEvent*) override{fade(1);}
  void leaveEvent(QEvent*) override{fade(0);}
  void hideEvent(QHideEvent*) override{anim.stop();hover=0;}
  bool hitButton(const QPoint &pos)const override{return QLineF(pos,rect().center()).length()<width()*.46;}
  void paintEvent(QPaintEvent*)override{
    using namespace skin;
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    p.translate(width()/2.,height()/2.);p.scale(width()/216.,height()/216.);
    bool on=state=="Connected";
    auto accent=state=="Error"?c.bad:c.accent;
    p.setPen(QPen(hasFocus()?c.focus:alpha(c.focus,80),hasFocus()?2.:1.));
    p.drawEllipse(QPointF(),104,104);
    for(int i=0;i<72;i++){
      p.setPen(QPen(alpha(c.focus,i%6?85:205),i%6?1:1.75,Qt::SolidLine,Qt::RoundCap));
      p.drawLine(0,93,0,i%6?95:98);p.rotate(5);
    }
    p.setBrush(blend(c.bg,c.focus,.09));p.setPen(QPen(alpha(c.focus,116),1));
    p.drawEllipse(QPointF(),87,87);
    p.translate(pull*5.);
    double r=76+hover*3;
    QLinearGradient g(0,-r,0,r);
    if(on){g.setColorAt(0,c.panel);g.setColorAt(1,c.bg);}
    else {g.setColorAt(0,blend(accent,Qt::white,.22));g.setColorAt(1,accent);}
    p.setBrush(g);p.setPen(QPen(on?c.focus:blend(accent,Qt::white,.5),1.5));
    p.drawEllipse(QPointF(),r,r);
    p.setPen(QPen(on?c.focus:state=="Error"?c.bg:c.ink,5.5,Qt::SolidLine,Qt::RoundCap));p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(-23,-21,46,46),124*16,292*16);p.drawLine(0,-27,0,-1);
  }
};

class Landscape : public QWidget, public MagneticSurface {
  QPixmap backdrop;
  int bottom=0;
  void repaintPull(QWidget *)override{
    // The waves do not reach the status text or the opaque center of the dial.
    auto area=QRegion(0,0,width(),bottom);
    const int inset=power->width()/4;
    update(area-power->geometry().adjusted(inset,inset,-inset,-inset));
  }
  void cache(){
    using namespace skin;
    const int w=width(),h=height();
    if(!w||!h)return;
    const double ratio=devicePixelRatioF();
    backdrop=QPixmap(size()*ratio);backdrop.setDevicePixelRatio(ratio);backdrop.fill(c.bg);
    QPainter p(&backdrop);p.setRenderHint(QPainter::Antialiasing);
    const double cy=power->geometry().center().y();
    // Faint technical grid, crosshair marks and a pair of flanking contour fields.
    for(int side:{0,1}){
      p.save();
      if(side){p.translate(w,0);p.scale(-1,1);}
      double span=w*.48;
      for(int x=18;x<span*.8;x+=36)for(int y=16;y<bottom;y+=36){
        p.setPen(alpha(c.focus,36));p.drawPoint(x,y);
      }
      for(int j=0;j<3;j++){
        double x=span*(.16+.27*j),y=cy*(.44+(.15*((j+side)%3)));
        p.setPen(QPen(alpha(c.focus,98),.85));
        p.drawLine(QPointF(x-3,y),QPointF(x+3,y));p.drawLine(QPointF(x,y-3),QPointF(x,y+3));
      }
      for(int j=0;j<22;j++){
          QPainterPath curve;double u=j/21.;
          curve.moveTo(0,cy+(u-.5)*17);
          curve.cubicTo(span*.35,cy+bottom*(.53*u-.64),span*.53,cy+bottom*(.39+.29*u),span,cy-8);
          p.setPen(QPen(alpha(c.focus,40+int(40*u)),.82));p.drawPath(curve);
      }
      p.restore();
    }
    QLinearGradient edges(0,0,w,0);
    for(double t:{0.,.08,.32,.5,.68,.92,1.})edges.setColorAt(t,alpha(c.bg,(t==0||t==1)?255:t==.5?195:0));
    p.fillRect(rect(),edges);
    QLinearGradient ceiling(0,0,0,qMax(14,bottom/4));
    ceiling.setColorAt(0,c.bg);ceiling.setColorAt(1,alpha(c.bg,0));p.fillRect(rect(),ceiling);
    QLinearGradient floor(0,bottom*.78,0,bottom);floor.setColorAt(0,alpha(c.bg,0));floor.setColorAt(1,c.bg);p.fillRect(rect(),floor);
  }
public:
  Power *power=new Power;
  QLabel *state=label(""),*hint=label(""),*icon=label("");
  QWidget *badge=new QWidget(this);
  Landscape(){
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);power->setMouseTracking(true);power->setParent(this);
    for(auto l:{state,hint}){l->setParent(this);l->setAlignment(Qt::AlignCenter);}
    auto line=new QHBoxLayout(badge);line->setContentsMargins(0,0,0,0);line->setSpacing(9);
    line->addStretch();line->addWidget(icon);line->addWidget(state);line->addStretch();
    state->setFont(fontPx(23,600));hint->setStyleSheet(skin::css("color:#aaa;font-size:13px"));
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);

  }
  void stop(){power->anim.stop();power->hover=0;}
  void hideEvent(QHideEvent*)override{stop();}
  void resizeEvent(QResizeEvent*)override{
    int d=qBound(72,height()-72,228);
    int y=(height()-d-63)/2;
    power->setGeometry((width()-d)/2,y,d,d);
    bottom=y+d;
    badge->setGeometry(0,bottom+1,width(),33);
    hint->setGeometry(0,bottom+37,width(),23);
    backdrop=QPixmap();
  }
  void paintEvent(QPaintEvent*)override{
    if(backdrop.isNull()||backdrop.devicePixelRatio()!=devicePixelRatioF())cache();
    QPainter p(this);
    p.fillRect(rect(),skin::c.bg);
    const int mid=width()/2;
    for(int side:{0,1}){
      p.save();
      const int x=side?mid:0;
      p.setClipRect(x,0,side?width()-x:mid,bottom);
      // A cached wave on each side reacts more strongly near the pointer.
      const double weight=.68+(side?.32:-.32)*pull.x();
      const auto shift=QPointF(pull.x()*12.,pull.y()*22.)*weight;
      p.drawPixmap(shift,backdrop);
      p.restore();
    }
  }
};
