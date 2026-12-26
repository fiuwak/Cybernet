// One scrolling viewport. Rows contain only indices into the shared Qt snapshot.
#include <QAbstractListModel>
#include <QDateTime>
#include <QKeyEvent>
#include <QScrollBar>
#include <QToolTip>

static S usageText(const J &u,bool remaining){
  if(!u["upload"].isDouble()||!u["download"].isDouble()||(remaining&&!u["total"].isDouble()))return "—";
  auto used=u["upload"].toDouble()+u["download"].toDouble();
  return bytes(remaining?qMax(0.,u["total"].toDouble()-used):used);
}
static S serverCount(int n) {
  if (english) return S::number(n)+(n==1?" server":" servers");
  int t=n%100;
  return S::number(n)+(t>=11 && t<=14?" серверов":n%10==1?" сервер":n%10>=2 && n%10<=4?" сервера":" серверов");
}

class Cards final : public QAbstractListModel {
public:
  struct Group {
    S id, name, subtitle;
    bool closed=false, busy=false, current=false;
    int total=0, matched=0;
  };
  enum Kind { Header, ServerRow, More };
  struct Row { Kind kind; int card, entry; bool end; };
  QVector<Group> groups;
  QVector<Row> rows;
  QJsonArray entries;
  bool connected=false;
  int selected=0, matched=0;
  using QAbstractListModel::QAbstractListModel;
  Qt::ItemFlags flags(const QModelIndex &ix) const override {
    if(!ix.isValid())return Qt::NoItemFlags;
    return rows[ix.row()].kind==ServerRow?Qt::ItemIsEnabled|Qt::ItemIsSelectable:Qt::ItemIsEnabled;
  }
  int rowCount(const QModelIndex &parent={}) const override { return parent.isValid()?0:rows.size(); }
  J entry(int row) const {
    if (row<0 || row>=rows.size() || rows[row].kind!=ServerRow) return {};
    return entries.at(rows[row].entry).toObject();
  }
  QVariant data(const QModelIndex &ix,int role) const override {
    if (!ix.isValid() || (role!=Qt::DisplayRole && role!=Qt::AccessibleTextRole)) return {};
    auto r=rows[ix.row()];
    if (r.kind==Header) return groups[r.card].name+"  "+groups[r.card].subtitle;
    if (r.kind==More) return r.entry?trn("Показать все","Show all"):trn("Показать первые три","Show first three");
    return title(entry(ix.row()));
  }
  int rebuild(const J &snapshot, const S &filter, const S &scope, bool favorites, bool latency, bool expanded,
              const QSet<S> &all, int prior) {
    beginResetModel();
    rows.clear();groups.clear();matched=0;
    entries=snapshot["entries"].toArray();
    selected=snapshot["selected"].toInt();
    QHash<S,int> slotsById;
    auto cards=snapshot["cards"].toObject();
    QSet<S> pending;
    for(auto id:snapshot["pending"].toArray()) pending.insert(id.toString());
    for (auto v:snapshot["feeds"].toArray()) {
      S id=v.toString();
      J c=cards.value(id).toObject();
      auto secs=c["updated"].toInteger();
      S date=secs ? QDateTime::fromSecsSinceEpoch(secs).toLocalTime().toString("dd.MM.yyyy  HH:mm")
                  : trn("Дата неизвестна","Date unknown");
      const auto usage=c["usage"].toObject();
      const auto quota=usageText(usage,true);
      if(quota!="—")date+=trn("   ·   Осталось ","   ·   Left ")+quota;
      const auto expires=usage["expire"].toInteger();
      if(expires>0)date+=expires<=QDateTime::currentSecsSinceEpoch()?trn("   ·   Истекла","   ·   Expired"):trn("   ·   До ","   ·   Until ")+QDateTime::fromSecsSinceEpoch(expires).toString("dd.MM.yyyy");
      slotsById.insert(id,groups.size());
      groups.append(Group{id,c["name"].toString(),date,c["collapsed"].toBool(),pending.contains(id)});
    }
    slotsById.insert("",groups.size());
    groups.append(Group{"",trn("Ручные конфигурации","Manual profiles"),"",snapshot["manualCollapsed"].toBool()});
    QVector<QVector<int>> buckets(groups.size());
    bool searching=expanded || !filter.isEmpty() || favorites;
    for(int i=0;i<entries.size();i++){
      J e=entries.at(i).toObject();
      int gi=slotsById.value(e["group"].toString(),groups.size()-1);
      Group &g=groups[gi];
      g.total++;
      if(e["id"].toInt()==selected)g.current=true;
      if(!scope.isEmpty() && scope!=(g.id.isEmpty()?"@manual":g.id))continue;
      if(favorites && !e["favorite"].toBool())continue;
      if(!filter.isEmpty() && !(g.name+" "+cards.value(g.id).toObject()["tags"].toString()+" "+title(e)+" "+protocol(e)+" "+e["manual"].toString()).contains(filter,Qt::CaseInsensitive))continue;
      g.matched++;matched++;
      if(!g.closed || searching)buckets[gi].append(i);
    }
    int focus=-1;
    auto delay=[](J e){int p=e["ping"].toInt(-1);return p<0?INT_MAX:p;};
    for(int gi=0;gi<groups.size();gi++){
      Group &g=groups[gi];
      if(!scope.isEmpty() && scope!=(g.id.isEmpty()?"@manual":g.id))continue;
      if(searching && !g.matched)continue;
      auto &b=buckets[gi];
      if(searching)g.closed=false;
      S counts=serverCount(g.total);
      if(searching)counts=S::number(g.matched)+" / "+counts;
      g.subtitle=counts+(g.id.isEmpty()?S():"   ·   "+(g.busy?trn("Обновление…","Refreshing…"):g.subtitle));
      rows.append(Row{Header,gi,-1,b.isEmpty()});
      if(b.isEmpty())continue;
      auto less=[&](int a,int c){
        J x=entries.at(a).toObject(), y=entries.at(c).toObject();
        if(latency && delay(x)!=delay(y))return delay(x)<delay(y);
        int cmp=title(x).localeAwareCompare(title(y));
        return cmp?cmp<0:a<c;
      };
      int n=(searching || all.contains(g.id))?int(b.size()):qMin(3,int(b.size()));
      std::partial_sort(b.begin(),b.begin()+n,b.end(),less);
      if(!searching && n<b.size() && g.current) {
        auto it=std::find_if(b.begin(),b.end(),[&](int i){return entries.at(i).toObject()["id"].toInt()==selected;});
        if(it!=b.end() && it>=b.begin()+n)std::iter_swap(b.begin()+n-1,it);
      }
      bool footer=!searching && b.size()>3;
      for(int j=0;j<n;j++){
        int id=entries.at(b[j]).toObject()["id"].toInt();
        if(id==prior || (focus<0 && id==selected))focus=rows.size();
        rows.append(Row{ServerRow,gi,b[j],j==b.size()-1 && !footer});
      }
      if(footer)rows.append(Row{More,gi,int(b.size())-n,true});
    }
    endResetModel();
    return focus;
  }
};

class CardPainter final : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &ix) const override {
    auto &r=static_cast<const Cards*>(ix.model())->rows[ix.row()];
    return QSize(1,(r.kind==Cards::Header?76:r.kind==Cards::More?34:66)+(r.end?12:0));
  }
  void paint(QPainter *p,const QStyleOptionViewItem &opt,const QModelIndex &ix) const override {
    auto model=static_cast<const Cards*>(ix.model());
    const auto &r=model->rows[ix.row()];
    const auto &g=model->groups[r.card];
    bool top=r.kind==Cards::Header,hover=opt.state&QStyle::State_MouseOver;
    bool online=g.current && model->connected;
    p->save();p->setRenderHint(QPainter::Antialiasing);
    p->setClipRect(opt.rect);p->translate(opt.rect.topLeft());
    int w=opt.rect.width()-5,h=opt.rect.height()-(r.end?12:0);
    p->setPen(skin::tone(QColor("#303030")));p->setBrush(skin::tone(QColor("#1c1c1c")));
    p->drawRoundedRect(QRectF(.5,top?.5:-20,w-1,h+(top?0:20)+(r.end?-1:20)),17,17);
    auto text=[&](QRect rect,const S &t,int px,int weight,QColor color,Qt::Alignment a=Qt::AlignLeft){
      p->setPen(skin::tone(color));p->setFont(fontPx(px,weight));
      p->drawText(rect,a|Qt::AlignVCenter,p->fontMetrics().elidedText(t,Qt::ElideRight,rect.width()));
    };
    if(top){
      p->setPen(Qt::NoPen);p->setBrush(skin::tone(QColor("#303030")));p->drawRoundedRect(14,15,46,46,14,14);
      p->setPen(QPen(skin::tone(QColor("#e4e4e4")),1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
      if(g.id.isEmpty())glyph("servers").paint(p,25,26,24,24);
      else {
        p->drawPolygon(QPolygon({{26,36},{37,30},{48,36},{37,41}}));
        for(int y:{40,44})p->drawPolyline(QPolygon({{27,y},{37,y+5},{47,y}}));
      }
      int right=w-(g.id.isEmpty()?95:135);
      text({74,11,right-74-(online?120:0),26},g.name,16,600,"#ededed");
      text({74,37,right-74,24},g.subtitle,12,400,"#ababab");
      if(online)text({right-118,12,116,24},trn("●  Подключено","●  Connected"),12,500,"#8ac69b",Qt::AlignRight);
      int mx=opt.widget?opt.widget->mapFromGlobal(QCursor::pos()).x()-opt.rect.x():-1;
      for(int i=0;i<(g.id.isEmpty()?2:3);i++){
        const int x=w-30-i*40;
        if(hover && qAbs(mx-x)<=20){p->setPen(Qt::NoPen);p->setBrush(skin::tone(QColor("#383838")));p->drawRoundedRect(x-17,21,34,34,12,12);}
        p->setBrush(Qt::NoBrush);p->setPen(QPen(skin::tone(QColor(g.busy && i==2?"#666":"#d3d3d3")),1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        if(i==0){int a=g.closed?-2:2;p->drawPolyline(QPolygon({{x-5,38+a},{x,38-a},{x+5,38+a}}));}
        if(i==1){for(int y:{33,38,43})p->drawEllipse(QPointF(x,y),.6,.6);}
        if(i==2){p->drawArc(x-7,31,14,14,35*16,285*16);p->drawPolyline(QPolygon({{x+6,30},{x+6,35},{x+1,35}}));}
      }
      if(!r.end){p->setPen(skin::tone(QColor("#353535")));p->drawLine(14,72,w-14,72);}
    }else if(r.kind==Cards::More){
      text({16,0,w-32,32},r.entry ? (english ? S("Show %1 more servers").arg(r.entry) : S("Ещё ")+serverCount(r.entry)) : trn("Показать первые три","Show first three"),13,500,hover?"#ffffff":"#bdbdbd",Qt::AlignCenter);
    }else{
      auto e=model->entry(ix.row());
      bool chosen=e["id"].toInt()==model->selected, focus=opt.state&QStyle::State_Selected;
      p->setPen(QPen(focus||chosen||hover?skin::c.focus:skin::c.border,focus?1.8:1));p->setBrush(hover?skin::c.hover:focus||chosen?skin::c.selected:skin::c.field);
      p->drawRoundedRect(12,4,w-24,60,12,12);
      glyph("globe",chosen?"#eeeeee":"#bdbdbd",20).paint(p,28,24,20,20);
      text({61,10,w-220,24},(e["excluded"].toBool()?S("⊘  "):S())+(e["favorite"].toBool()?"★  ":"")+title(e),15,500,"#eeeeee");
      S detail=protocol(e);
      for(S f:{"security","transport","manual"})if(!e[f].toString().isEmpty())detail+="   ·   "+e[f].toString();
      text({61,33,w-220,20},detail,12,400,"#aeaeae");
      if(e["notice"].toString().isEmpty()){
        const bool over=hover && opt.widget && opt.widget->mapFromGlobal(QCursor::pos()).x()>w-152;
        p->setPen(Qt::NoPen);p->setBrush(skin::tone(QColor(over?"#505050":"#3a3a3a")));
        p->drawRoundedRect(w-152,18,96,32,14,14);
        S value=ping(e);if(value=="—")value=trn("Пинг","Ping");
        if(value.size()<8)glyph("signal","#bdbdbd",16).paint(p,w-143,26,16,16);
        text({w-152+(value.size()<8?18:0),18,value.size()<8?76:96,32},value,12,500,"#ededed",Qt::AlignCenter);
      }
      QColor color=chosen?(online?skin::c.good:skin::c.focus):skin::c.muted;
      p->setBrush(Qt::NoBrush);p->setPen(QPen(color,1.6));p->drawEllipse(QPoint(w-38,34),7,7);
      if(chosen)p->drawPolyline(QPolygon({{w-41,34},{w-39,36},{w-35,32}}));
    }
    p->restore();
  }
};

class CardView final : public QListView {
public:
  Cards *cards=new Cards(this);
  std::function<void(S,int)> action;
  std::function<void(int)> probe;
  std::function<void()> removeSelected;
  bool pingHit(QModelIndex ix,QPoint pos)const{return ix.isValid() && cards->rows[ix.row()].kind==Cards::ServerRow && QRect(viewport()->width()-157,visualRect(ix).top()+18,96,32).contains(pos) && cards->entry(ix.row())["notice"].toString().isEmpty();}
  CardView(){
    setModel(cards);setItemDelegate(new CardPainter(this));setMouseTracking(true);
    setStyleSheet("QListView{background:transparent;border:0;outline:0;}");
    setVerticalScrollMode(ScrollPerPixel);setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setResizeMode(Adjust);setSelectionMode(ExtendedSelection);setDragEnabled(false);setAutoScroll(true);
    setEditTriggers(NoEditTriggers);
  }
  // 0 fold, 1 menu, 2 refresh, 3 show all.
  int hit(QPoint point,const Cards::Row &r) const {
    if(r.kind==Cards::More)return 3;
    int d=viewport()->width()-5-point.x();
    if(cards->groups[r.card].id.isEmpty())return d>=50 && d<90 ? 1 : 0;
    return d>=50 && d<90 ? 1 : d>=90 && d<130 ? 2 : 0;
  }
  void mousePressEvent(QMouseEvent *e) override {
    auto ix=indexAt(e->pos());
    if(e->button()==Qt::LeftButton && pingHit(ix,e->pos())){probe(cards->entry(ix.row())["id"].toInt());e->accept();return;}
    if(ix.isValid() && e->button()==Qt::LeftButton){
      auto r=cards->rows[ix.row()];
      if(r.kind!=Cards::ServerRow){
        if(!r.end || e->pos().y()<visualRect(ix).bottom()-11)action(cards->groups[r.card].id,hit(e->pos(),r));
        e->accept();return;
      }
    }
    QListView::mousePressEvent(e);
  }
  bool viewportEvent(QEvent *event) override {
    if(event->type()==QEvent::ToolTip){
      auto point=viewport()->mapFromGlobal(QCursor::pos());
      auto ix=indexAt(point);
      if(pingHit(ix,point)){
        QToolTip::showText(QCursor::pos(),trn("HTTPS через сервер до www.gstatic.com · включая рукопожатие","HTTPS via server to www.gstatic.com · includes handshake"),this);return true;}
      if(ix.isValid() && cards->rows[ix.row()].kind!=Cards::ServerRow){
        int n=hit(point,cards->rows[ix.row()]);
        if(n==1 && cards->groups[cards->rows[ix.row()].card].id.isEmpty()){
          QToolTip::showText(QCursor::pos(),trn("Ручные конфигурации","Manual profiles"),this);return true;}
        QToolTip::showText(QCursor::pos(),n==3?ix.data().toString():QStringList{trn("Раскрыть или свернуть","Expand or collapse"),trn("Управление подпиской","Manage subscription"),trn("Обновить","Refresh"),trn("Все серверы","All servers")}[n],this);
        return true;
      }
    }
    return QListView::viewportEvent(event);
  }
  void keyPressEvent(QKeyEvent *e) override{
    if(e->key()==Qt::Key_Delete && !e->isAutoRepeat()){removeSelected();e->accept();return;}
    if(currentIndex().isValid()){
      auto r=cards->rows[currentIndex().row()];
      if(r.kind!=Cards::ServerRow && (e->key()==Qt::Key_Space || e->key()==Qt::Key_Return || e->key()==Qt::Key_Menu || e->key()==Qt::Key_F5)){
        int n=e->key()==Qt::Key_Menu?1:e->key()==Qt::Key_F5?2:r.kind==Cards::More?3:0;
        action(cards->groups[r.card].id,n);return;
      }
    }
    QListView::keyPressEvent(e);
  }
};
