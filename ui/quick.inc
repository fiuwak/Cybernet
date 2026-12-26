  qint64 filterUntil=0;
  QPointer<QPushButton> filterPauseButton;
  S filterText() const {
    return filterUntil?trn("Пауза до ","Paused until ")+QDateTime::fromSecsSinceEpoch(filterUntil).toString("HH:mm"):trn("Пауза фильтра","Pause filter");
  }
  void filterMenu(QMenu *menu){
    if(filterUntil)menu->addAction(trn("Возобновить","Resume"),this,[this]{send("pause_filter",{{"seconds",0}});});
    for(int minutes:{5,15,60})menu->addAction(S::number(minutes)+trn(" мин"," min"),this,[this,minutes]{send("pause_filter",{{"seconds",60*minutes}});});
  }
  Traffic traffic;
  std::function<void()> redrawTraffic;
  qint64 deadlineAt=0;
  bool resumeLater=false;
  S timerText() const {
    if(!deadlineAt)return trn("Таймер","Timer");
    return (resumeLater?trn("Пауза до ","Paused until "):trn("Откл. в ","Stop at "))+QDateTime::fromSecsSinceEpoch(deadlineAt).toString("HH:mm");
  }
  void openTraffic(){
    if(!prefs["stats"].toBool()){note(trn("Включите статистику в настройках.","Enable statistics in Settings."));return;}
    if(redrawTraffic)return;
    QDialog dlg(this);dlg.resize(620,420);dlg.setWindowTitle(trn("Трафик","Traffic"));
    auto col=new QVBoxLayout(&dlg);col->setSpacing(13);
    auto header=label("","font-weight:600;font-size:17px;");col->addWidget(header);
    auto graph=new SpeedGraph(traffic);col->addWidget(graph,1);
    auto live=label("");col->addWidget(live);
    auto range=new Choice;
    range->addItems({trn("Сегодня","Today"),trn("7 дней","7 days"),trn("30 дней","30 days")});
    auto row=new QHBoxLayout;col->addLayout(row);row->addWidget(range);range->setVisible(traffic.persist);
    auto totals=label("");row->addWidget(totals,1);
    if(traffic.persist)row->addWidget(button("CSV",[this]{
      S csv="date,download_bytes,upload_bytes\r\n";
      for(auto i=traffic.days.cbegin();i!=traffic.days.cend();++i)
        csv+=i.key().toString(Qt::ISODate)+","+S::number(i->first)+","+S::number(i->second)+"\r\n";
      save(csv,"traffic.csv","CSV (*.csv)");
    }));
    row->addWidget(button("JSON",[this]{
      QJsonArray rows;
      for(auto i=traffic.days.cbegin();i!=traffic.days.cend();++i)
        rows.append(J{{"date",i.key().toString(Qt::ISODate)},{"download",i->first},{"upload",i->second}});
      save(S::fromUtf8(QJsonDocument(J{{"days",rows},{"session",stats}}).toJson()));
    }));
    row->addWidget(button(trn("Очистить","Clear"),[this]{
      if(ask(trn("Удалить график и историю трафика?","Clear graph and traffic history?"))){traffic.clear();if(redrawTraffic)redrawTraffic();}
    }));
    redrawTraffic=[&]{
      graph->update();
      header->setText(trn("Скорость  ·  ","Speed  ·  ")+S::number(traffic.samples.size())+trn(" замеров"," samples"));
      live->setText(stats.isEmpty()?trn("Нет активных измерений","No live samples"):
          trn("━  Загрузка  ","━  Download  ")+bytes(stats["rx"].toDouble())+"/s      "+trn("┄  Отдача  ","┄  Upload  ")+bytes(stats["tx"].toDouble())+"/s");
      qint64 a=0,b=0;int n=QList<int>{1,7,30}.at(range->currentIndex());
      for(auto i=traffic.days.cbegin();i!=traffic.days.cend();++i)if(i.key().daysTo(QDate::currentDate())<n){a+=i->first;b+=i->second;}
      totals->setText(traffic.persist?"↓ "+bytes(a)+"    ↑ "+bytes(b):trn("История выключена","History off"));
    };
    connect(range,&QComboBox::currentIndexChanged,&dlg,[this]{if(redrawTraffic)redrawTraffic();});
    redrawTraffic();dlg.exec();redrawTraffic={};
  }
  void timerItems(QMenu *menu){
    if(deadlineAt){
      menu->addAction(timerText())->setEnabled(false);
      if(resumeLater)menu->addAction(trn("Возобновить сейчас","Resume now"),this,[this]{send("toggle");});
      menu->addAction(trn("Отменить таймер","Cancel timer"),this,[this]{send("timer_cancel");});
    }
    if(prefs["guard"].toBool()||dnsLocal){menu->addAction(trn("Недоступно с WFP или локальным DNS","Unavailable with WFP or local DNS"))->setEnabled(false);return;}
    auto set=[this](bool pause,int minutes){
      if(!minutes){bool ok=false;minutes=QInputDialog::getInt(this,"CyberNet",trn("Минуты","Minutes"),30,1,1440,1,&ok);if(!ok)return;}
      if(!ask(pause?trn("На время паузы трафик может идти напрямую. Продолжить?","Traffic can go direct during the pause. Continue?"):trn("После отключения VPN трафик может идти напрямую. Продолжить?","Traffic can go direct after disconnect. Continue?")))return;
      send(pause?"vpn_pause":"vpn_timer",{{"seconds",minutes*60}});
    };
    auto stop=menu->addMenu(active()?trn("Отключить через","Disconnect in"):trn("Подключить на","Connect for"));
    stop->setEnabled(selected()!=0);
    for(int n:{15,30,60,120,0})stop->addAction(n?S::number(n)+trn(" мин"," min"):trn("Своё время…","Custom…"),this,[=]{set(false,n);});
    if(state=="Connected"){
      auto pause=menu->addMenu(trn("Пауза VPN","Pause VPN"));
      for(int n:{5,15,30,60,0})pause->addAction(n?S::number(n)+trn(" мин"," min"):trn("Своё время…","Custom…"),this,[=]{set(true,n);});
    }
  }
  void quickMenu(){
    trayMenu.clear();
    auto open=[this](int n){showNormal();raise();activateWindow();page=n;render();};
    trayMenu.addAction(trn("Открыть CyberNet","Open CyberNet"),this,[=]{open(0);});
    trayMenu.addAction(active()?trn("Отключить","Disconnect"):trn("Подключить","Connect"),this,[this]{send("toggle");})->setEnabled(active()||selected()!=0);
    timerItems(&trayMenu);
    if(state=="Connected" && prefs["filtering"].toBool())filterMenu(trayMenu.addMenu(filterText()));
    if(prefs["block_journal"].toBool())trayMenu.addAction(trn("Журнал блокировок","Block journal"),this,[this,open]{open(0);receive(J{{"event","open_blocks"}});});
    trayMenu.addSeparator();
    auto servers=trayMenu.addMenu(trn("Сменить сервер","Switch server"));
    auto fav=servers->addMenu(trn("Избранное","Favorites"));
    auto cards=data["cards"].toObject();QHash<S,QMenu*> groups;
    for(auto v:data["entries"].toArray()){
      auto e=v.toObject();if(!e["notice"].toString().isEmpty())continue;
      auto g=e["group"].toString();int id=e["id"].toInt();
      if(!groups.contains(g))groups[g]=servers->addMenu(g.isEmpty()?trn("Вручную","Manual"):cards.value(g).toObject()["name"].toString().replace("&","&&"));
      auto addServer=[&](QMenu *m){
        auto a=m->addAction(e["name"].toString().replace("&","&&"),this,[this,id]{send("select",{{"id",id}});});
        a->setCheckable(true);a->setChecked(id==selected());
      };
      addServer(groups[g]);if(e["favorite"].toBool())addServer(fav);
    }
    fav->setEnabled(!fav->isEmpty());
    servers->addAction(trn("По минимальному пингу","Lowest measured latency"),this,[this]{send("best");});
    servers->addAction(trn("Задержка и стабильность","Latency and stability"),this,[this]{send("quality");});
    auto profiles=trayMenu.addMenu(trn("Профили","Profiles"));
    for(auto v:data["presets"].toArray()){auto name=v.toString();profiles->addAction(name,this,[this,name]{send("preset_use",{{"text",name}});});}
    profiles->setEnabled(!active()&&!profiles->isEmpty());
    trayMenu.addAction(trn("Обновить подписки","Refresh subscriptions"),this,[this]{send("refresh");})->setEnabled(!cards.isEmpty()&&!data["refreshing"].toBool());
    trayMenu.addAction(trn("Проверить IP и DNS","Check IP and DNS"),this,[this,open]{open(0);send("ip");})->setEnabled(state=="Connected"&&!ipPending);
    trayMenu.addAction(trn("График трафика","Traffic graph"),this,[this,open]{open(0);openTraffic();})->setEnabled(prefs["stats"].toBool());
    trayMenu.addAction(trn("Монитор соединений","Connections"),this,[this,open]{open(0);receive(J{{"event","monitor_open"}});})->setEnabled(state=="Connected"&&!monitorRows);
    trayMenu.addAction(trn("Настройки","Settings"),this,[=]{open(2);});
    trayMenu.addSeparator();trayMenu.addAction(trn("Выйти","Quit"),qApp,&QApplication::quit);
  }
