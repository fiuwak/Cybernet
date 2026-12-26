    if(ev=="monitor"){if(monitorRows)monitorRows(v);return;}
    if(ev=="monitor_open"){
      QDialog box(this);box.resize(970,530);box.setWindowTitle(trn("Соединения","Connections"));
      auto layout=new QVBoxLayout(&box);
      auto modeBar=new QHBoxLayout;layout->addLayout(modeBar);
      auto byApp=new QCheckBox(trn("По приложениям","Group by app"));
      auto query=new QLineEdit;query->setPlaceholderText(trn("Поиск · до 2000 соединений","Search · up to 2000 connections"));modeBar->addWidget(query,1);modeBar->addWidget(byApp);
      auto tree=new QTreeWidget;tree->setRootIsDecorated(false);tree->setUniformRowHeights(true);
      tree->setHeaderLabels({trn("Процесс","Process"),trn("Домен","Host"),"↓ B/s","↑ B/s",trn("Маршрут","Route"),"IP",trn("Порт","Port"),"TCP/UDP",trn("Правило","Rule"),"↓ B","↑ B",trn("Время","Duration"),trn("Источник","Source"),trn("Вход","Inbound")});
      layout->addWidget(tree);
      auto summary=new QTreeWidget;summary->setRootIsDecorated(false);summary->setUniformRowHeights(true);
      summary->setHeaderLabels({trn("Приложение","App"),trn("Соединений","Connections"),"↓ B/s","↑ B/s","↓ B","↑ B"});
      summary->setColumnWidth(0,270);summary->setSortingEnabled(true);summary->sortItems(4,Qt::DescendingOrder);
      layout->addWidget(summary);summary->hide();
      auto tools=new QHBoxLayout;layout->addLayout(tools);
      auto total=label("…");tools->addWidget(total,1);
      auto pause=new QCheckBox(trn("Пауза","Pause"));tools->addWidget(pause);
      auto period=new Choice;period->addItems({"1 s","2 s","5 s","10 s"});period->setCurrentIndex(1);tools->addWidget(period);
      auto terminate=button(trn("Закрыть соединение","Close connection"),[=,this]{
        auto row=tree->currentItem();if(!row||row->isHidden())return;
        auto id=row->data(0,Qt::UserRole).toString();
        if(!id.isEmpty()&&ask(trn("Завершить выбранное соединение? Программа может подключиться заново.","Close this connection? The application may reconnect.")))send("close_connection",{{"text",id}});
      });
      tools->addWidget(terminate);terminate->setEnabled(false);
      auto routeFilter=new Choice;routeFilter->addItems({trn("Все маршруты","All routes"),trn("Напрямую","Direct"),trn("Через прокси","Proxied")});
      tools->addWidget(routeFilter);
      auto change=button(trn("Правило","Rule"),[=,this]{
        auto item=tree->currentItem();if(!item||item->isHidden())return;
        const S host=item->text(1),path=item->toolTip(0);
        QMenu menu(this);
        auto offer=[&](S name,S kind,S value,S target){
          auto action=menu.addAction(name,this,[=,this]{
             if(ask(name+" · "+value+"\n"+trn("Сохранить для следующего подключения? Проверьте приоритет в редакторе правил.","Save for next connection? Review precedence in the route editor.")))
                send("quick_rule",{{"kind",kind},{"text",value},{"target",target}});
          });
          action->setEnabled(!value.isEmpty()&&(kind=="domain"||prefs["tun"].toBool()));
        };
        offer(trn("Блокировать домен","Block domain"),"domain",host,"reject");
        offer(trn("Домен через VPN","Domain via VPN"),"domain",host,"vpn");
        offer(trn("Домен напрямую","Direct domain"),"domain",host,"direct");
        menu.addSeparator();
        offer(trn("Блокировать приложение","Block app"),"process_path",path,"reject");
        offer(trn("Приложение через VPN","App via VPN"),"process_path",path,"vpn");
        offer(trn("Приложение напрямую","Direct app"),"process_path",path,"direct");
        menu.exec(QCursor::pos());
      });tools->addWidget(change);
      auto filterRows=[=]{
        auto s=query->text();int visible=0;
        bool group=byApp->isChecked();summary->setVisible(group);tree->setVisible(!group);
        change->setVisible(!group);terminate->setVisible(!group);
        QHash<S,QTreeWidgetItem*> groups;
        int offset=summary->verticalScrollBar()->value();
        if(group){summary->setUpdatesEnabled(false);summary->setSortingEnabled(false);summary->clear();}
        for(int i=0;i<tree->topLevelItemCount();i++){
          auto item=tree->topLevelItem(i);bool match=s.isEmpty();
          for(int j:{0,1,4,5,6,7,8,12,13})match|=item->text(j).contains(s,Qt::CaseInsensitive);
          if(routeFilter->currentIndex())match &= item->data(4,Qt::UserRole).toInt()==routeFilter->currentIndex();
          item->setHidden(!match);visible+=match;
          if(group&&match){
            auto path=item->toolTip(0);auto key=path.toCaseFolded();auto &g=groups[key];
            if(!g){
              g=new QTreeWidgetItem(summary);g->setToolTip(0,path);
              g->setText(0,path.isEmpty()?trn("Процесс не определён","Unknown process"):item->text(0));
            }
            g->setData(1,Qt::DisplayRole,g->data(1,Qt::DisplayRole).toInt()+1);
            for(int col:{2,3,4,5}){
              bool valid=false;auto n=item->data(col<4?col:col+5,Qt::DisplayRole).toLongLong(&valid);
              if(valid)g->setData(col,Qt::DisplayRole,g->data(col,Qt::DisplayRole).toLongLong()+n);
              else if(g->text(col).isEmpty())g->setText(col,"—");
            }
          }
        }
        if(group){summary->setSortingEnabled(true);summary->verticalScrollBar()->setValue(offset);summary->setUpdatesEnabled(true);}
        total->setText(trn("В списке · ","Listed · ")+S::number(visible));
        change->setEnabled(tree->currentItem()&&!tree->currentItem()->isHidden());
        terminate->setEnabled(tree->currentItem()&&!tree->currentItem()->isHidden());
      };
      connect(byApp,&QCheckBox::toggled,&box,filterRows);
      change->setEnabled(false);connect(routeFilter,&QComboBox::currentIndexChanged,&box,filterRows);
      connect(query,&QLineEdit::textChanged,&box,filterRows);
      connect(tree,&QTreeWidget::currentItemChanged,&box,[=](QTreeWidgetItem *item){terminate->setEnabled(item&&!item->isHidden());change->setEnabled(item&&!item->isHidden());});
      QTimer poll;poll.setSingleShot(true);
      connect(&poll,&QTimer::timeout,&box,[&]{
        if(state!="Connected"){box.reject();return;}
        if(!pause->isChecked()&&box.isVisible()&&!box.isMinimized())send("monitor");else poll.start(2000);
      });
      tree->setSortingEnabled(true);tree->sortItems(9,Qt::DescendingOrder);
      for(int i=0;i<14;i++)tree->setColumnWidth(i,i==0||i==1?180:i==4||i==5||i==8?148:82);
      struct Count {qint64 down,up;};
      QHash<S,Count> previous;QElapsedTimer clock;
      auto cards=data["cards"].toObject();QHash<S,S> targets;
      for(auto e:data["entries"].toArray()){auto o=e.toObject();targets.insert(S::number(o["id"].toInt()),o["name"].toString());}
      auto routeName=[&](S key){
        if(key=="vpn"&&prefs["standby"].toBool())return S("VPN");
        if(key=="vpn")return chosen["name"].toString("VPN");
        if(key.startsWith("local:")||key.startsWith("hop:")||key.startsWith("pool:")||key.startsWith("server:")||key.startsWith("probe:"))return targets.value(key.section(':',1),key);
        if(key.startsWith("group:")||key.startsWith("auto:"))return cards[key.section(':',1)].toObject()["name"].toString(key);
        return key;
      };
      monitorRows=[&](J reply){
        poll.start(period->currentText().section(' ',0,0).toInt()*1000);
        if(pause->isChecked()||!box.isVisible()||box.isMinimized())return;
        if(reply["failed"].toBool()){total->setText(trn("Нет ответа · повтор…","No reply · retrying…"));terminate->setEnabled(false);return;}
        const auto dt=clock.isValid()?clock.elapsed():0;clock.start();
        QHash<S,Count> current;
        auto pos=tree->verticalScrollBar()->value();
        auto selected=tree->currentItem()?tree->currentItem()->data(0,Qt::UserRole).toString():S();
        tree->setUpdatesEnabled(false);tree->setSortingEnabled(false);tree->clear();
        for(auto row:reply["rows"].toArray()){
          auto r=row.toArray();auto id=r.at(10).toString();if(id.isEmpty())continue;
          auto item=new QTreeWidgetItem(tree);item->setData(0,Qt::UserRole,id);
          auto path=r.at(4).toString();item->setToolTip(0,path);
          item->setText(0,path.isEmpty()?S("—"):QDir::fromNativeSeparators(path).section('/',-1));
          item->setText(1,r.at(1).toString());
          Count n{r.at(7).toInteger(),r.at(8).toInteger()};current.insert(id,n);
          auto old=previous.constFind(id);
          if(dt>0&&old!=previous.constEnd()){
            item->setData(2,Qt::DisplayRole,qRound64(qMax<qint64>(0,n.down-old->down)*1000.0/dt));
            item->setData(3,Qt::DisplayRole,qRound64(qMax<qint64>(0,n.up-old->up)*1000.0/dt));
          }else{item->setText(2,"—");item->setText(3,"—");}
          QStringList route;for(auto val:r.at(5).toArray())route<<routeName(val.toString());
          auto chain=r.at(5).toArray();int mode=chain.isEmpty()?0:chain.contains("direct")?1:2;
          item->setData(4,Qt::UserRole,mode);
          if(mode==1)item->setForeground(4,skin::tone(QColor("#bdbdbd")));
          item->setText(4,route.join(" → "));item->setText(5,r.at(2).toString());item->setText(6,r.at(3).toString());
          item->setText(7,r.at(0).toString());item->setText(8,r.at(6).toString());
          item->setData(9,Qt::DisplayRole,n.down);item->setData(10,Qt::DisplayRole,n.up);
          auto start=QDateTime::fromString(r.at(9).toString(),Qt::ISODate);
          item->setText(11,start.isValid()?duration(qMax<qint64>(0,start.secsTo(QDateTime::currentDateTime()))):S("—"));
          auto source=r.at(11).toString();if(source.contains(":"))source="["+source+"]";item->setText(12,source.isEmpty()?S("—"):source+":"+r.at(12).toVariant().toString());item->setText(13,r.at(13).toString("—"));
          if(id==selected)tree->setCurrentItem(item);
        }
        previous.swap(current);
        tree->setSortingEnabled(true);filterRows();tree->verticalScrollBar()->setValue(pos);tree->setUpdatesEnabled(true);
      };
      connect(pause,&QCheckBox::toggled,&box,[&](bool on){if(!on){previous.clear();if(poll.isActive())poll.start(0);}});
      poll.start(0);box.exec();poll.stop();monitorRows={};return;
    }
