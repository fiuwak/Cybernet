#pragma once
#include <QEvent>
#include <QStyledItemDelegate>
#include <QPainter>

// Reserve separate logical-pixel rectangles at every scale. The native
// indicator can be larger than its layout slot with Windows stylesheets.
class AppDelegate final : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QSize sizeHint(const QStyleOptionViewItem &o,const QModelIndex &) const override {
    return {120,qMax(42,o.fontMetrics.height()+18)};
  }
  void paint(QPainter *p,const QStyleOptionViewItem &o,const QModelIndex &index) const override {
    const bool checked=index.data(Qt::CheckStateRole).toInt()==Qt::Checked;
    const bool hover=o.state & QStyle::State_MouseOver;
    const QRect row=o.rect.adjusted(2,2,-2,-2);
    p->save();
    p->setClipRect(row);
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(o.state & QStyle::State_HasFocus ? QPen(skin::tone(QColor("#737373"))) : QPen(Qt::NoPen));
    p->setBrush(skin::tone(QColor(checked?"#333333":hover?"#292929":"#1c1c1c")));
    p->drawRoundedRect(row,10,10);
    int x=row.left()+13, y=row.center().y()-9;
    p->setBrush(skin::tone(QColor(checked?"#e8e8e8":"#151515")));
    p->setPen(QPen(skin::tone(QColor(checked?"#e8e8e8":"#909090")),1.4));
    p->drawRoundedRect(QRect(x,y,18,18),5,5);
    if(checked){
      p->setPen(QPen(skin::tone(QColor("#151515")),2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
      p->drawPolyline(QPolygon({QPoint(x+4,y+9),QPoint(x+8,y+13),QPoint(x+14,y+5)}));
    }
    x+=32;
    const auto icon=qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
    if(!icon.isNull()){icon.paint(p,QRect(x,y-1,20,20));x+=30;}
    const QRect text(x,row.top(),qMax(0,row.right()-x-12),row.height());
    p->setFont(o.font);
    p->setPen(skin::tone(QColor("#e8e8e8")));
    p->drawText(text,Qt::AlignVCenter|Qt::AlignLeft|Qt::TextSingleLine,
                o.fontMetrics.elidedText(index.data().toString(),Qt::ElideMiddle,text.width()));
    p->restore();
  }
  bool editorEvent(QEvent *e,QAbstractItemModel *m,const QStyleOptionViewItem &o,const QModelIndex &idx) override {
    // Mouse clicks are handled once by the list, including on the check mark.
    return e->type()==QEvent::KeyPress && QStyledItemDelegate::editorEvent(e,m,o,idx);
  }
};
