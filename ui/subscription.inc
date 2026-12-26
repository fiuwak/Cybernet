      add(trn("Детали","Details"),[this,id]{
        const auto card=data["cards"].toObject()[id].toObject();
        const auto usage=card["usage"].toObject();
        QDialog dlg(this);dlg.setWindowTitle(trn("Подписка","Subscription"));dlg.resize(550,530);
        auto form=new QVBoxLayout(&dlg);form->setSpacing(10);
        auto title=label(card["name"].toString(),"font-weight:600;font-size:18px;");
        title->setTextFormat(Qt::PlainText);title->setWordWrap(true);form->addWidget(title);
        auto line=[&](S name,S value){
          auto row=new QHBoxLayout;form->addLayout(row);
          row->addWidget(label(name,"color:#aaa;"));row->addStretch();
          auto val=label(value);val->setTextFormat(Qt::PlainText);row->addWidget(val);
        };
        auto date=[](qint64 t){return t>0?QDateTime::fromSecsSinceEpoch(t).toString("dd.MM.yyyy  HH:mm"):S("—");};
        auto traffic=[=](S k){return usage[k].isDouble()?bytes(usage[k].toDouble()):S("—");};
        line(trn("Загрузка / отдача","Download / upload"),traffic("download")+"  /  "+traffic("upload"));
        line(trn("Использовано / лимит","Used / limit"),usageText(usage,false)+"  /  "+traffic("total"));
        line(trn("Осталось","Remaining"),usageText(usage,true));
        line(trn("Срок действия","Expires"),date(usage["expire"].toInteger()));
        auto history=card["history"].toArray();
        auto last=card["updated"].toInteger();
        line(trn("Обновлено","Updated"),date(last));
        if(!history.isEmpty())last=qMax(last,history.at(0).toObject()["at"].toInteger());
        auto hours=new QSpinBox;hours->setRange(0,720);hours->setValue(card["hours"].toInt());
        auto row=new QHBoxLayout;form->addLayout(row);
        row->addWidget(label(trn("Интервал, ч · 0 — общий","Hours · 0 inherits global")));row->addStretch();row->addWidget(hours);
        if(usage["suggested"].isDouble()){
          int hint=usage["suggested"].toInt();
          row->addWidget(button(trn("От провайдера · ","Provider · ")+S::number(hint),[=]{hours->setValue(hint);}));
        }
        auto next=label("","color:#aaa;");form->addWidget(next);
        auto refreshDate=[=,this](int n){int h=n?n:prefs["refresh"].toInt();next->setText(trn("Следующее обновление ≈ ","Next refresh ≈ ")+(h?date(last+qint64(h)*3600):trn("вручную","manual")));};
        connect(hours,&QSpinBox::valueChanged,next,refreshDate);refreshDate(hours->value());
        auto tags=new QLineEdit(card["tags"].toString());tags->setPlaceholderText(trn("Метки для поиска · работа, дом","Search tags · work, home"));tags->setMaxLength(120);form->addWidget(tags);
        auto agent=new QLineEdit(card["agent"].toString());agent->setMaxLength(128);agent->setPlaceholderText("User-Agent");form->addWidget(agent);
        form->addWidget(label(trn("История обновлений","Refresh history"),"font-weight:600;"));
        auto log=new QListWidget;form->addWidget(log,1);
        for(auto event:history){
          auto e=event.toObject();
          auto status=e["count"].isDouble()?serverCount(e["count"].toInt())+S("   +%1   −%2").arg(e["added"].toInt()).arg(e["removed"].toInt()):trn("Ошибка · список сохранён","Failed · list retained");
          if(e["skipped"].toInt())status+=trn("   Пропущено ","   Skipped ")+S::number(e["skipped"].toInt());
          log->addItem(date(e["at"].toInteger())+"    "+status);
        }
        if(history.isEmpty())log->addItem(trn("История появится после обновления","History starts with the next refresh"));
        auto footer=new QHBoxLayout;form->addLayout(footer);
        footer->addWidget(label(trn("—  нет данных от провайдера","—  not reported by provider"),"color:#999;"));footer->addStretch();
        footer->addWidget(button(trn("Сохранить","Save"),[&]{send("schedule",{{"group",id},{"tags",tags->text()},{"text",agent->text()},{"hours",hours->value()}});dlg.accept();},"primary"));
        dlg.exec();
      })->setToolTip(trn("Трафик, срок, метки и обновление","Traffic, expiry, tags and refresh"));
