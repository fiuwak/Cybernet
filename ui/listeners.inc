    auto localCount=[this,draft]{
      int enabled=0;
      for(auto value:(*draft)["listeners"].toArray())if(value.toObject()["enabled"].toBool())++enabled;
      return enabled?trn("Включено · ","Enabled · ")+S::number(enabled):trn("Управление","Manage");
    };
    auto localManager=button(localCount(),[this,draft]{
      QDialog box(this);box.resize(780,540);box.setWindowTitle(trn("Локальные прокси","Local proxies"));
      auto layout=new QVBoxLayout(&box);
      layout->setContentsMargins(20,18,20,18);layout->setSpacing(12);
      auto title=label(trn("Локальные прокси","Local proxies"));
      title->setStyleSheet("font-size:20px;font-weight:600");layout->addWidget(title);
      auto hint=label(trn("Только 127.0.0.1. Галочка включает порт. Без пароля прокси доступен всем приложениям на компьютере. После OK примените настройки.","Loopback only. Check to enable. Without a password any local app can connect. Apply settings after OK."));
      hint->setWordWrap(true);layout->addWidget(hint);
      auto list=new QListWidget;layout->addWidget(list,1);
      auto empty=label(trn("Выберите сервер и нажмите «Добавить», чтобы создать первый прокси.","Select a server and click Add to create your first proxy."));
      empty->setStyleSheet(skin::css("background:#222;border-radius:12px;padding:14px;color:#ddd"));empty->setWordWrap(true);layout->addWidget(empty);
      auto filter=picker::search(trn("Поиск по серверу, протоколу или подписке","Search server, protocol or subscription"));
      layout->addWidget(filter);
      auto row=new QHBoxLayout;layout->addLayout(row);
      auto kind=new Choice;kind->addItem("Mixed","mixed");kind->addItem("HTTP","http");kind->addItem("SOCKS5","socks");
      auto port=new QSpinBox;port->setRange(1024,65535);
      const int primary=(*draft)["port"].toInt(2080);
      auto dest=new Choice;dest->setObjectName("destination");
      dest->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
      dest->setMinimumContentsLength(12);
      auto servers=new QStandardItemModel(dest);
      auto filtered=new QSortFilterProxyModel(dest);filtered->setSourceModel(servers);
      filtered->setFilterCaseSensitivity(Qt::CaseInsensitive);
      dest->setModel(filtered);
      auto cards=data["cards"].toObject();
      QHash<int,int> indices;
      for(auto value:data["entries"].toArray()){
        auto e=value.toObject();int id=e["id"].toInt();
        if(!e["notice"].toString().isEmpty()||e["kind"].toString().toLower()=="wireguard")continue;
        indices.insert(id,servers->rowCount());
        auto option=new QStandardItem(picker::title(e,cards));
        option->setData(id,Qt::UserRole);servers->appendRow(option);
      }
      dest->setCurrentIndex(dest->findData(selected()));
      row->addWidget(kind);
      row->addWidget(label(trn("Порт","Port")));
      port->setButtonSymbols(QAbstractSpinBox::NoButtons);
      port->setAlignment(Qt::AlignCenter);port->setFixedWidth(94);
      row->addWidget(port);
      auto arrows=new QVBoxLayout;arrows->setSpacing(2);row->addLayout(arrows);
      for(int step:{1,-1}){
        auto arrow=button(step>0?"⌃":"⌄",[=]{if(step>0)port->stepUp();else port->stepDown();});
        arrow->setAccessibleName(step>0?trn("Увеличить порт","Increase port"):trn("Уменьшить порт","Decrease port"));
        arrow->setAutoRepeat(true);arrow->setAutoDefault(false);
        arrow->setStyleSheet(skin::css("QPushButton{padding:0;min-height:18px;border-radius:6px;font-size:16px;background:#383838} QPushButton:hover{background:#505050} QPushButton:pressed{background:#666}"));
        arrow->setFixedSize(38,21);arrows->addWidget(arrow);
        auto limit=[=](int n){arrow->setEnabled(step>0?n<port->maximum():n>port->minimum());};
        connect(port,&QSpinBox::valueChanged,arrow,limit);limit(port->value());
      }
      row->addWidget(dest,1);
      auto auth=new QHBoxLayout;layout->addLayout(auth);
      auto user=new QLineEdit;user->setPlaceholderText(trn("Логин (необязательно)","Username (optional)"));
      auto pass=new QLineEdit;pass->setEchoMode(QLineEdit::Password);pass->setPlaceholderText(trn("Пароль прокси","Proxy password"));
      auth->addWidget(user);auth->addWidget(pass);
      auto set=[=,this](QListWidgetItem *item,J r){
        auto index=indices.value(r["server"].toInt(),-1);
        auto name=index<0?trn("Сервер недоступен","Missing server"):servers->item(index)->text();
        item->setData(Qt::UserRole,r);
        item->setText(kind->itemText(kind->findData(r["kind"].toString()))+"   127.0.0.1:"+S::number(r["port"].toInt())+"   →   "+name+(r["user"].toString().isEmpty()?"":"   · Auth"));
        item->setCheckState(r["enabled"].toBool()?Qt::Checked:Qt::Unchecked);
      };
      for(auto value:(*draft)["listeners"].toArray())set(new QListWidgetItem(list),value.toObject());
      auto status=label("");status->setWordWrap(true);layout->addWidget(status);
      auto suggest=[=,this]{
        QSet<int> used{primary};
        for(int i=0;i<list->count();i++)used.insert(list->item(i)->data(Qt::UserRole).toJsonObject()["port"].toInt());
        for(int offset=0;offset<64512;offset++){
          int n=1024+(primary-1024+1+offset)%64512;
          if(!used.contains(n)){port->setValue(n);return;}
        }
        status->setText(trn("Все порты указаны в настройках.","All ports are configured."));
      };
      suggest();
      auto fresh=button(trn("Новый","New"),[=,this]{
        list->setCurrentRow(-1);user->clear();pass->clear();filter->clear();
        dest->setCurrentIndex(dest->findData(selected()));status->clear();suggest();
      });
      row->addWidget(fresh);
      connect(filter,&QLineEdit::textChanged,&box,[=,this](S query){
        auto previous=dest->currentData();
        filtered->setFilterFixedString(query.trimmed());
        int index=dest->findData(previous);
        dest->setCurrentIndex(index>=0?index:dest->count()?0:-1);
        status->setText(dest->count()?S():trn("Нет подходящих серверов.","No matching servers."));
      });
      connect(list,&QListWidget::currentItemChanged,list,[=](QListWidgetItem *item){
        status->clear();filter->clear();
        if(!item){pass->clear();user->clear();suggest();return;}
        auto r=item->data(Qt::UserRole).toJsonObject();
        kind->setCurrentIndex(kind->findData(r["kind"].toString()));port->setValue(r["port"].toInt());dest->setCurrentIndex(dest->findData(r["server"].toInt()));
        user->setText(r["user"].toString());pass->setText(r["password"].toString());
      });
      auto write=[=,this](bool append){
        auto old=list->currentItem();
        if(!append&&!old)return;
        if(dest->currentIndex()<0){status->setText(trn("Выберите сервер.","Select a server."));return;}
        if(port->value()==primary){status->setText(trn("Этот порт занят основным прокси CyberNet.","This port is assigned to the main CyberNet proxy."));return;}
        if(user->text().isEmpty()!=pass->text().isEmpty()){status->setText(trn("Заполните оба поля авторизации или оставьте их пустыми.","Fill both credentials or leave both blank."));return;}
        auto invalid=[](const S &s){
          if(s.toUtf8().size()>255)return true;
          for(auto c:s)if(c.category()==QChar::Other_Control)return true;
          return false;
        };
        if(invalid(user->text())||invalid(pass->text())||user->text().contains(':')){
          status->setText(trn("До 255 байт на поле. Уберите управляющие символы и двоеточие из логина.","255 bytes per field. Remove control characters and any colon in the username."));return;
        }
        for(int i=0;i<list->count();i++){
          auto item=list->item(i);
          if((append||item!=old)&&item->data(Qt::UserRole).toJsonObject()["port"].toInt()==port->value()){status->setText(trn("Порт уже в списке. Нажмите «Новый» или измените порт.","Port already listed. Click New or change the port."));return;}
        }
        auto item=append?new QListWidgetItem(list):old;
        set(item,{{"enabled",append||old->checkState()==Qt::Checked},{"port",port->value()},{"kind",kind->currentData().toString()},{"server",dest->currentData().toInt()},{"user",user->text()},{"password",pass->text()}});
        list->setCurrentItem(item);status->clear();
      };
      auto actions=new QHBoxLayout;layout->addLayout(actions);
      auto plus=button(trn("Добавить","Add"),[=]{write(true);});
      auto replace=button(trn("Заменить","Replace"),[=]{write(false);});
      auto remove=button(trn("Удалить","Remove"),[=]{delete list->takeItem(list->currentRow());});
      auto copy=button(trn("Копировать адрес","Copy address"),[=,this]{if(auto item=list->currentItem()){qApp->clipboard()->setText("127.0.0.1:"+S::number(item->data(Qt::UserRole).toJsonObject()["port"].toInt()));status->setText(trn("Адрес скопирован","Address copied"));}});
      for(auto b:{plus,replace,remove,copy})actions->addWidget(b);
      actions->addStretch();
      auto ok=button("OK",[&]{
        // Never silently drop a password or destination edit when closing with OK.
        if(auto item=list->currentItem()){
          auto r=item->data(Qt::UserRole).toJsonObject();
          if(r["port"].toInt()!=port->value()||r["kind"].toString()!=kind->currentData().toString()
              ||(indices.contains(r["server"].toInt())&&r["server"].toInt()!=dest->currentData().toInt())
              ||r["user"].toString()!=user->text()||r["password"].toString()!=pass->text()){
            status->setText(trn("Нажмите «Заменить» для сохранения правок или «Новый» для сброса полей.","Click Replace to save edits or New to reset fields."));return;
          }
        }else if(!user->text().isEmpty()||!pass->text().isEmpty()){
          status->setText(trn("Сначала добавьте прокси или очистите поля авторизации.","Add the proxy or clear the credentials first."));return;
        }
        QJsonArray a;QSet<int> ports{primary};
        for(int i=0;i<list->count();i++){
          auto item=list->item(i);auto r=item->data(Qt::UserRole).toJsonObject();r["enabled"]=item->checkState()==Qt::Checked;
          if(r["enabled"].toBool()){
            if(!(*draft)["hops"].toArray().isEmpty()||(*draft)["guard"].toBool()){
              status->setText(trn("Снимите галочки с прокси при использовании Multi-Hop или Kill Switch.","Uncheck proxies while using Multi-Hop or Kill Switch."));return;
            }
            int n=r["port"].toInt();
            if(ports.contains(n)||!indices.contains(r["server"].toInt())){
              list->setCurrentItem(item);
              status->setText(ports.contains(n)?trn("Порт занят в настройках.","Port already assigned."):trn("Замените недоступный сервер.","Replace the missing server."));return;
            }
            ports.insert(n);
          }
          a.append(r);
        }
        (*draft)["listeners"]=a;box.accept();
      },"primary");
      actions->addWidget(ok);
      auto refresh=[=]{
        empty->setVisible(list->count()==0);list->setVisible(list->count()>0);
        for(auto b:{replace,remove,copy})b->setEnabled(list->currentItem()!=nullptr);
      };
      for(auto b:{remove,plus,replace})connect(b,&QPushButton::clicked,&box,refresh);
      for(auto b:box.findChildren<QPushButton*>())b->setAutoDefault(false);
      connect(list,&QListWidget::currentRowChanged,&box,refresh);
      refresh();
      box.exec();
    });
    connect(localManager,&QPushButton::clicked,localManager,[=]{localManager->setText(localCount());});
    add(trn("Дополнительные локальные прокси","Additional local proxies"),trn("HTTP, SOCKS5 и Mixed с отдельными серверами и паролями. Работают во время подключения. Без Multi-Hop и WFP.","HTTP, SOCKS5 and Mixed with separate servers and passwords. Active while connected. No Multi-Hop or WFP."),localManager);
