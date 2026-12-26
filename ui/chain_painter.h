#pragma once
#include <QPainter>
#include <QStyledItemDelegate>
#include <QListWidget>
class ChainPainter final : public QStyledItemDelegate {
    QListWidget *list;
public:
    explicit ChainPainter(QListWidget *parent):QStyledItemDelegate(parent),list(parent){
        connect(list,&QListWidget::currentRowChanged,this,[this]{list->viewport()->update();});
    }
    QSize sizeHint(const QStyleOptionViewItem&,const QModelIndex&)const override{return QSize(1,38);}
    void paint(QPainter *p,const QStyleOptionViewItem &opt,const QModelIndex &ix)const override{
        using namespace skin;
        int n=ix.row(),current=list->currentRow();
        auto r=opt.rect;
        int mid=r.center().y();
        int x=r.left()+16;
        p->save();p->setRenderHint(QPainter::Antialiasing);
        auto link=[&](int other,int edge){
            p->setPen(QPen(current==n||current==other?c.focus:c.border,2));
            p->drawLine(x,mid,x,edge);
        };
        if(n>0)link(n-1,r.top());
        if(n+1<list->count())link(n+1,r.bottom()+1);
        p->setBrush(current==n?c.accent:c.panel);
        p->setPen(QPen(current>=0&&qAbs(n-current)<=1?c.focus:c.border,1.5));
        p->drawEllipse(QPoint(x,mid),10,10);
        p->setPen(current==n?c.ink:c.text);
        p->drawText(QRect(x-10,mid-10,20,20),Qt::AlignCenter,QString::number(n+1));
        auto box=r.adjusted(36,2,-3,-2);
        p->setBrush(current==n?c.selected:(opt.state&QStyle::State_MouseOver?c.hover:c.field));
        p->setPen(current==n?QPen(c.focus):QPen(Qt::NoPen));
        p->drawRoundedRect(box,9,9);
        p->setPen(c.text);
        p->drawText(box.adjusted(10,0,-10,0),Qt::AlignVCenter|Qt::AlignLeft,p->fontMetrics().elidedText(ix.data().toString(),Qt::ElideRight,box.width()-20));
        p->restore();
    }
};
