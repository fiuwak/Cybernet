    section("Multi-Hop");
    // Pending exit is committed together with the route, never while editing.
    auto chainExit=std::make_shared<int>(0);
    auto chainCount=[this,draft]{
      int count=(*draft)["hops"].toArray().size();
      return count?trn("Узлов до выхода · ","Hops before exit · ")+S::number(count):trn("Настроить","Configure");
    };
    auto chainButton=button(chainCount(),[this,draft,chainExit]{
      QDialog box(this);box.resize(760,620);box.setWindowTitle("Multi-Hop");
      auto layout=new QVBoxLayout(&box);
      layout->setContentsMargins(22,20,22,18);layout->setSpacing(9);
      auto title=label(trn("Маршрут Multi-Hop","Multi-Hop route"));
      title->setStyleSheet("font-size:20px;font-weight:600");layout->addWidget(title);
      auto top=new QHBoxLayout;layout->addLayout(top);
      top->addWidget(label(trn("Выход","Exit")));
      auto exitBox=new Choice;
      exitBox->setObjectName("chainExit");
      exitBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
      exitBox->setMinimumContentsLength(12);
      exitBox->addItem(trn("Выберите выход из сохранённых","Choose a saved exit"),0);
      top->addWidget(exitBox,1);
      auto hint=label(trn("Сохранённые серверы","Saved servers"));
      hint->setStyleSheet("font-weight:600;padding-top:4px");layout->addWidget(hint);
      auto searchRow=new QHBoxLayout;layout->addLayout(searchRow);
      auto source=new Choice;source->setObjectName("chainSource");
      source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
      source->setMinimumContentsLength(13);
      source->addItem(trn("Все серверы","All servers"));
      source->addItem(trn("Избранное","Favorites"));
      source->addItem(trn("Ручные","Manual"));
      auto filter=picker::search(trn("Сервер, протокол или подписка","Server, protocol or subscription"));
      searchRow->addWidget(source,2);searchRow->addWidget(filter,3);
      auto available=new QListWidget;layout->addWidget(available,2);
      available->setObjectName("savedServers");
      available->setUniformItemSizes(true);
      available->setMinimumHeight(90);
      auto cards=data["cards"].toObject();
      QHash<int,S> names;
      QHash<int,int> endpoints;
      QSet<S> groups;
      QSet<int> favorites;
      for(auto value:data["entries"].toArray()){
        auto e=value.toObject();int id=e["id"].toInt();
        auto group=e["group"].toString();
        if(!group.isEmpty()&&!groups.contains(group)){
          groups.insert(group);
          auto name=cards[group].toObject()["name"].toString();
          source->addItem(name.isEmpty()?trn("Подписка ","Subscription ")+S::number(groups.size()):name,group);
        }
        auto name=picker::title(e,cards);
        if(e["favorite"].toBool()){favorites.insert(id);name="★  "+name;}
        names.insert(id,name);
        auto item=new QListWidgetItem(name,available);
        item->setData(Qt::UserRole,id);
        item->setData(Qt::UserRole+1,group);
        if(!e["notice"].toString().isEmpty()||QStringList{"wireguard","tuic","hysteria2"}.contains(e["kind"].toString().toLower()))continue;
        endpoints.insert(id,e["endpoint"].toInt(id));
        exitBox->addItem(name,id);
      }
      exitBox->setCurrentIndex(qMax(0,exitBox->findData(*chainExit?*chainExit:selected())));
      auto status=label("");status->setWordWrap(true);layout->addWidget(status);
      auto list=new QListWidget;
      list->setItemDelegate(new ChainPainter(list));list->setMouseTracking(true);list->setMinimumHeight(98);
      list->setDragDropMode(QAbstractItemView::InternalMove);
      auto route=label("");route->setTextFormat(Qt::PlainText);
      route->setStyleSheet(skin::css("font-weight:600;color:#ddd"));
      route->setWordWrap(true);
      QStringList conflicts;
      if((*draft)["standby"].toBool())conflicts<<trn("автопереключение","automatic switching");
      if((*draft)["guard"].toBool())conflicts<<"Kill Switch";
      if((*draft)["app_mode"].toInt())conflicts<<trn("разделение приложений","app splitting");
      if((*draft)["split_sites"].toBool())conflicts<<trn("разделение сайтов","site splitting");
      if((*draft)["lan"].toBool())conflicts<<trn("локальные сети напрямую","private network bypass");
      if((*draft)["direct_default"].toBool())conflicts<<trn("прямой маршрут по умолчанию","direct default route");
      if(!(*draft)["bypass_apps"].toString().trimmed().isEmpty())conflicts<<trn("исключения TUN","TUN exclusions");
      bool routing=!(*draft)["rules"].toString().trimmed().isEmpty();
      for(auto value:(*draft)["routes"].toArray()){
        auto rule=value.toObject();
        if(rule["enabled"].toBool()&&!QStringList{"vpn","reject"}.contains(rule["action"].toString()))routing=true;
      }
      if(routing)conflicts<<trn("правила маршрутизации","routing rules");
      for(auto value:(*draft)["listeners"].toArray()){
        if(value.toObject()["enabled"].toBool()){conflicts<<trn("локальные прокси","local proxies");break;}
      }
      auto append=[=,this](int id){
        auto item=new QListWidgetItem(names.value(id,trn("Недоступен · #","Unavailable · #")+S::number(id)),list);
        item->setData(Qt::UserRole,id);list->setCurrentItem(item);
      };
      for(auto id:(*draft)["hops"].toArray())append(id.toInt());
      auto addNode=button(trn("Добавить в цепочку","Add to chain"),[=]{
        auto item=available->currentItem();
        if(item&&!item->isHidden()&&(item->flags()&Qt::ItemIsEnabled))append(item->data(Qt::UserRole).toInt());
      },"primary");
      layout->addWidget(addNode);
      layout->addWidget(route);
      layout->addWidget(list,1);
      auto warning=label(trn("Несовместимо с Multi-Hop · ","Incompatible with Multi-Hop · ")+conflicts.join(", "));
      warning->setWordWrap(true);warning->setStyleSheet(skin::css("color:#e9a29e"));layout->addWidget(warning);
      warning->setVisible(!conflicts.isEmpty());
      status->setStyleSheet(skin::css("background:#222;border-radius:12px;padding:14px;color:#ddd"));
      
      auto actions=new QHBoxLayout;layout->addLayout(actions);
      auto remove=button(trn("Убрать","Remove"),[=]{delete list->takeItem(list->currentRow());});
      auto clear=button(trn("Очистить","Clear"),[=]{list->clear();});
      auto moveNode=[=](int step){
        int from=list->currentRow(),to=from+step;
        if(from<0||to<0||to>=list->count())return;
        list->insertItem(to,list->takeItem(from));list->setCurrentRow(to);
      };
      auto up=button("↑",[=]{moveNode(-1);});
      auto down=button("↓",[=]{moveNode(1);});
      actions->addWidget(up);actions->addWidget(down);
      auto updateMoves=[=]{
        up->setEnabled(list->currentRow()>0);
        down->setEnabled(list->currentRow()>=0&&list->currentRow()+1<list->count());
      };
      connect(list,&QListWidget::currentRowChanged,&box,updateMoves);
      actions->addWidget(remove);actions->addWidget(clear);actions->addStretch();
      auto ok=button("OK",[&]{QJsonArray ids;for(int i=0;i<list->count();i++)ids.append(list->item(i)->data(Qt::UserRole).toInt());(*draft)["hops"]=ids;*chainExit=ids.isEmpty()?0:exitBox->currentData().toInt();box.accept();},"primary");
      actions->addWidget(ok);
      auto refresh=[=,this]{
        int exitId=exitBox->currentData().toInt();
        int exitEndpoint=endpoints.value(exitId);
        QSet<int> used;QStringList path;
        bool valid=true;
        for(int i=0;i<list->count();i++){
          int id=list->item(i)->data(Qt::UserRole).toInt();
          path<<"#"+S::number(id);
          int key=endpoints.value(id);
          valid&=key&&key!=exitEndpoint&&!used.contains(key);
          used.insert(key);
        }
        path<<(exitId?"#"+S::number(exitId):"?");
        route->setText(trn("Порядок · ","Order · ")+path.join("  →  "));
        route->setVisible(list->count()>0);
        int first=-1,matches=0,shown=0;
        auto query=filter->text().trimmed();
        int mode=source->currentIndex();
        auto sourceId=source->currentData().toString();
        for(int i=0;i<available->count();i++){
          auto item=available->item(i);
          int id=item->data(Qt::UserRole).toInt();
          auto group=item->data(Qt::UserRole+1).toString();
          auto name=names.value(id);
          bool show=(mode==0||(mode==1&&favorites.contains(id))||(mode==2&&group.isEmpty())||
                     (mode>2&&group==sourceId))&&name.contains(query,Qt::CaseInsensitive);
          if(item->isHidden()==show)item->setHidden(!show);
          if(!show)continue;
          ++shown;
          int key=endpoints.value(id);
          S reason;
          if(!key)reason=trn("Несовместим","Incompatible");
          else if(id==exitId)reason=trn("Выход","Exit");
          else if(key==exitEndpoint)reason=trn("Совпадает с выходом","Same as exit");
          else if(used.contains(key))reason=trn("Уже в цепочке","Already in chain");
          bool enabled=reason.isEmpty();
          if(enabled){++matches;if(first<0)first=i;}
          auto flags=enabled?Qt::ItemFlags(Qt::ItemIsSelectable|Qt::ItemIsEnabled):Qt::ItemFlags();
          if(item->flags()!=flags)item->setFlags(flags);
          S line=enabled?name:reason+"   ·   "+name;
          if(item->text()!=line)item->setText(line);
        }
        auto current=available->currentItem();
        if(!current||current->isHidden()||!(current->flags()&Qt::ItemIsEnabled))available->setCurrentRow(first);
        bool canAdd=exitId&&valid&&first>=0&&list->count()<7;
        list->setVisible(list->count()>0);
        available->setVisible(shown>0);
        addNode->setVisible(canAdd);
        source->setEnabled(!names.isEmpty());filter->setEnabled(!names.isEmpty());
        for(auto b:{remove,clear})b->setVisible(list->count()>0);
        for(auto b:{up,down})b->setVisible(list->count()>1);
        updateMoves();
        addNode->setEnabled(canAdd);remove->setEnabled(list->count()>0);clear->setEnabled(list->count()>0);
        if(list->count()&&list->currentRow()<0)list->setCurrentRow(0);
        ok->setEnabled(!list->count()||(exitId&&valid&&conflicts.isEmpty()));
        status->setText(names.isEmpty()?trn("Список пуст. Сначала добавьте серверы на странице «Серверы».","Add servers on the Servers page first."):
          endpoints.isEmpty()?trn("Нет совместимых серверов. WireGuard, TUIC и Hysteria2 недоступны для цепочки.","No compatible servers. WireGuard, TUIC and Hysteria2 cannot be chained."):
          !exitId?trn("Выберите выход вверху. Он станет основным после применения цепочки.","Choose an exit above. Applying the chain will select it as the primary server."):
          !valid?trn("Уберите повторяющийся или недоступный узел либо выберите другой выход.","Remove duplicate or missing hops, or choose another exit."):
          list->count()>=7?trn("Достигнут предел в 7 узлов.","Limit of 7 hops reached."):
          !shown?trn("Измените поиск или выберите «Все серверы».","Change the search or choose All servers."):
          first<0?trn("Нет доступных узлов в этой выборке. Адрес и порт не должны повторяться.","No eligible hops in this selection. Each address and port pair must be unique."):
          trn("Доступно · %1     В цепочке · %2 / 7","Available · %1     In chain · %2 / 7").arg(matches).arg(list->count()));
      };
      for(auto b:{addNode,remove,clear})connect(b,&QAbstractButton::clicked,&box,refresh);
      connect(available,&QListWidget::itemDoubleClicked,&box,[=](QListWidgetItem *item){
        if(item==available->currentItem()&&(item->flags()&Qt::ItemIsEnabled))addNode->click();
      });
      connect(source,&QComboBox::currentIndexChanged,&box,refresh);
      connect(exitBox,&QComboBox::currentIndexChanged,&box,refresh);
      for(auto b:box.findChildren<QPushButton*>())b->setAutoDefault(false);
      connect(filter,&QLineEdit::textChanged,&box,refresh);
      connect(filter,&QLineEdit::returnPressed,addNode,&QPushButton::click);
      connect(list->model(),&QAbstractItemModel::rowsMoved,&box,refresh);
      for(auto b:{up,down})connect(b,&QAbstractButton::clicked,&box,refresh);
      refresh();
      box.exec();
    });
    connect(chainButton,&QAbstractButton::clicked,chainButton,[=]{chainButton->setText(chainCount());});
    add(trn("Цепочка прокси · Multi-Hop","Proxy chain · Multi-Hop"),trn("Выберите узлы и выход из сохранённых серверов. Выход станет основным. Без разделения, прямых маршрутов, автопереключения и WFP. После OK сохраните настройки.","Choose saved hops and an exit. The exit becomes the primary server. No splitting, bypass, automatic switching or WFP. Save settings after OK."),chainButton);
    section(trn("Сетевые ограничения","Network restrictions"));
    toggle("block_quic",trn("Блокировать UDP 443","Block UDP 443"),trn("Ограничивает HTTP/3. Затрагивает любой UDP на этом порту.","Limits HTTP/3. Affects all UDP on this port."));
    text("blocked_ports",trn("Закрытые порты назначения","Blocked destination ports"),trn("TCP и UDP внутри ядра. Через пробел, например 25 110. Перехват DNS имеет приоритет.","TCP and UDP handled by the core. Space separated, e.g. 25 110. DNS interception takes precedence."));
