    auto advanced=new Toggle(prefs["advanced"].toBool());
    add(trn("Расширенный режим","Advanced mode"),trn("Открывает редактор правил, DNS и параметры TUN. Скрытые правила продолжают действовать.","Shows routing, DNS and TUN controls. Hidden policies stay active."),advanced);
    connect(advanced,&QAbstractButton::toggled,advanced,[=](bool on){(*draft)["advanced"]=on;});
    auto firstExtra=rows->count();
    section(trn("Раздельное туннелирование","Split tunneling"));
    toggle("direct_default",trn("По умолчанию напрямую","Direct by default"),trn("Только правила VPN направят трафик в туннель. Остальное пойдёт напрямую.","Only VPN rules use the tunnel. Other traffic goes direct."));
    auto edit=button(trn("Правила","Rules"),[this,draft]{
      QDialog box(this);box.setWindowTitle(trn("Редактор маршрутов","Route editor"));box.resize(720,500);
      auto layout=new QVBoxLayout(&box);
      layout->addWidget(label(trn("Первое совпадение. Группа → минимальный замер или первый сервер.","First match wins · drag to reorder")));
      auto list=new QListWidget;
      list->setDragDropMode(QAbstractItemView::InternalMove);
      auto reminder=label(trn("URLTest проверяет серверы группы через www.gstatic.com каждые 5 мин при использовании. Без WireGuard. Процессы требуют TUN. Неопознанный трафик идёт по общим правилам.","URLTest probes group via www.gstatic.com every 5 min when used. No WireGuard. Process rules require TUN. Unknown traffic follows defaults."),"color:#aaa;font-size:12px");reminder->setWordWrap(true);layout->addWidget(reminder);
      auto find=new QLineEdit;find->setPlaceholderText(trn("Поиск правил","Search rules"));layout->addWidget(find);
      connect(find,&QLineEdit::textChanged,list,[=](S s){for(int i=0;i<list->count();i++)list->item(i)->setHidden(!list->item(i)->text().contains(s,Qt::CaseInsensitive));list->setDragEnabled(s.isEmpty());});
      layout->addWidget(list,1);
      auto row=new QHBoxLayout;layout->addLayout(row);
      auto kind=new Choice;kind->addItems({"domain_suffix","domain","ip_cidr","port","network","process_name","process_path","process_path_regex","domain_regex","and","or"});
      auto value=new QLineEdit;value->setPlaceholderText("example.org");
      auto logic=label(trn("AND / OR · условия через точку с запятой, ! означает НЕ. Пример: domain_suffix=example.org; !port=80","AND / OR · separate conditions with semicolons, ! means NOT. Example: domain_suffix=example.org; !port=80"));logic->setWordWrap(true);logic->hide();layout->addWidget(logic);connect(kind,&QComboBox::currentTextChanged,logic,[=](S k){logic->setVisible(k=="and"||k=="or");});
      auto target=new Choice;target->setFixedWidth(182);
      for(S k:QStringList{"vpn","direct","reject"})target->addItem(k,k);
      auto cards=data["cards"].toObject();
      for(auto it=cards.begin();it!=cards.end();++it)if(it.key().startsWith("sub-"))target->addItem("▤ "+it.value().toObject()["name"].toString(),"group:"+it.key());
      for(auto it=cards.begin();it!=cards.end();++it)if(it.key().startsWith("sub-"))target->addItem("URLTest · "+it.value().toObject()["name"].toString(),"auto:"+it.key());
      for(auto v:data["entries"].toArray()){auto e=v.toObject();if(e["notice"].toString().isEmpty()){auto id=S::number(e["id"].toInt());target->addItem("#"+id+" "+e["name"].toString(),"server:"+id);}}
      auto exe=button("EXE",[&,kind,value]{auto path=QFileDialog::getOpenFileName(&box,"EXE",{},"*.exe");if(!path.isEmpty()){kind->setCurrentText("process_path");value->setText(QDir::toNativeSeparators(path));}});
      row->addWidget(exe);row->addWidget(kind);row->addWidget(value,1);row->addWidget(target);
      auto set=[target](QListWidgetItem *item,J rule){
        item->setData(Qt::UserRole,rule);
        item->setCheckState(rule["enabled"].toBool()?Qt::Checked:Qt::Unchecked);
        auto destination=target->findData(rule["action"].toString());
        item->setText(rule["kind"].toString()+"    "+rule["value"].toString()+"    →    "+(destination<0?"⚠ "+rule["action"].toString():target->itemText(destination)));
      };
      for(auto v:(*draft)["routes"].toArray())set(new QListWidgetItem(list),v.toObject());
      connect(list,&QListWidget::currentItemChanged,&box,[=](QListWidgetItem *item){
        if(!item)return;
        auto rule=item->data(Qt::UserRole).toJsonObject();
        kind->setCurrentText(rule["kind"].toString());value->setText(rule["value"].toString());target->setCurrentIndex(target->findData(rule["action"].toString()));
      });
      auto actions=new QHBoxLayout;layout->addLayout(actions);
      auto write=[=](bool append){
        if(target->currentIndex()<0||value->text().trimmed().isEmpty()){value->setFocus();return;}
        auto item=append?new QListWidgetItem(list):list->currentItem();
        if(item)set(item,{{"kind",kind->currentText()},{"value",value->text().trimmed()},{"enabled",append||item->checkState()==Qt::Checked},{"action",target->currentData().toString()}});
      };
      actions->addWidget(button(trn("Добавить","Add"),[=]{write(true);}));
      actions->addWidget(button(trn("Заменить","Replace"),[=]{write(false);}));
      actions->addWidget(button(trn("Удалить","Delete"),[=]{delete list->takeItem(list->currentRow());}));
      actions->addWidget(button(trn("Копия","Copy"),[=]{if(auto item=list->currentItem()){auto copy=item->clone();copy->setCheckState(Qt::Unchecked);list->addItem(copy);list->setCurrentItem(copy);}}));
      actions->addStretch();
      actions->addWidget(button("OK",[&]{QJsonArray a;for(int i=0;i<list->count();i++){auto item=list->item(i);J r=item->data(Qt::UserRole).toJsonObject();r["enabled"]=item->checkState()==Qt::Checked;a.append(r);}(*draft)["routes"]=a;box.accept();},"primary"));
      box.exec();
    });
    add(trn("Редактор маршрутов","Route editor"),trn("VPN, direct или reject. Для network введите tcp или udp. Процессы требуют TUN. После OK сохраните настройки.","Use tcp or udp for network. Processes require TUN. Save settings after OK."),edit);
    auto stack=new Choice;stack->addItems({"system","gvisor","mixed"});stack->setCurrentText(prefs["stack"].toString());
    connect(stack,&QComboBox::currentTextChanged,stack,[=](S s){(*draft)["stack"]=s;});
    add(trn("Стек TUN","TUN stack"),trn("system использует сетевой стек ОС","system uses the OS network stack"),stack);
    toggle("strict","Strict Route",trn("Строгая маршрутизация TUN. Отключение повышает риск утечек.","Strict TUN routing. Disabling may cause leaks."));
    text("records",trn("Локальные записи DNS","Local DNS records"),trn("Через пробел, например lab.test=192.168.1.5 lab.test=fd00::5. Только для запросов через ядро.","Space separated, e.g. lab.test=192.168.1.5 lab.test=fd00::5. Only for queries handled by the core."));
    text("split_dns",trn("Bootstrap DNS для доменов","Bootstrap DNS for domains"),trn("Суффиксы через пробел. Эти запросы идут напрямую.","Space-separated suffixes. Queries go directly."));
    auto lastExtra=rows->count();
    for(int i=firstExtra;i<lastExtra;i++){
      auto w=rows->itemAt(i)->widget();
      auto expand=[w,search](bool on){w->setProperty("collapsed",!on);w->setVisible(on && w->property("match").toString().contains(search->text(),Qt::CaseInsensitive));};
      expand(advanced->isChecked());
      connect(advanced,&QAbstractButton::toggled,w,expand);
    }
