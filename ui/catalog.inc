    auto catalog=button(trn("Каталог","Catalog"),[this,draft,master]{
      QDialog box(this);box.resize(720,520);box.setWindowTitle(trn("Фильтры DNS","DNS filters"));
      auto outer=new QVBoxLayout(&box);
      auto stats=data["filters"].toObject();
      outer->addWidget(label(trn("Доменов в сохранённой базе · ","Cached domains · ")+S::number(stats["count"].toInt())));
      auto guide=label(trn("Усиленная фильтрация может нарушить работу сайтов. Интервал в часах · 0 — только первая загрузка. Даты по местному времени. Списки скачиваются после применения. Поддерживаются домены, hosts и простые правила ||domain^ без исключений и модификаторов.","Strong filters may break sites. Hours · 0 downloads once. Local time. Lists download after Apply. Supports domains, hosts and simple ||domain^ rules without exceptions or modifiers."));
      guide->setWordWrap(true);outer->addWidget(guide);
      auto strip=new QHBoxLayout;outer->addLayout(strip);
      auto scroll=new QScrollArea;scroll->setWidgetResizable(true);outer->addWidget(scroll,1);
      auto body=new QWidget;scroll->setWidget(body);auto col=new QVBoxLayout(body);col->setAlignment(Qt::AlignTop);
      struct Source{S url; QCheckBox *on;QSpinBox *hours;};
      QList<Source> sources;
      auto append=[&](S url,S title){
        for(auto item:sources)if(item.url==url)return;
        auto row=new QHBoxLayout;col->addLayout(row);
        auto left=new QVBoxLayout;row->addLayout(left,1);
        auto on=new QCheckBox(title.isEmpty()?QUrl(url).host():title);on->setToolTip(url);left->addWidget(on);
        auto date=label("","color:#999;font-size:12px");left->addWidget(date);
        auto h=new QSpinBox;h->setRange(0,720);h->setValue(24);h->setMinimumWidth(94);row->addWidget(h);
        for(auto val:(*draft)["lists"].toArray()){auto obj=val.toObject();if(obj["url"]==url){on->setChecked(obj["enabled"].toBool());h->setValue(obj["hours"].toInt());}}
        qint64 last=0;int i=0;
        for(auto v:prefs["lists"].toArray()){if(v.toObject()["url"]==url)last=stats["dates"].toArray().at(i).toInteger();++i;}
        auto stamp=[=](int n){auto t=QDateTime::fromSecsSinceEpoch(last);date->setText(last?t.toString("dd.MM.yyyy HH:mm")+"  →  "+(n&&on->isChecked()?t.addSecs(n*3600).toString("dd.MM.yyyy HH:mm"):S("—")):trn("Нет загрузок","Never downloaded"));};
        stamp(h->value());connect(h,&QSpinBox::valueChanged,date,stamp);connect(on,&QCheckBox::toggled,date,[=]{stamp(h->value());});
        sources.append({url,on,h});
      };
      append("https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/multi.txt",trn("HaGeZi Multi · реклама и трекеры","HaGeZi Multi · ads and trackers"));
      append("https://big.oisd.nl/domainswild",trn("OISD Big · расширенная защита","OISD Big · extended protection"));
      append("https://adguardteam.github.io/AdGuardSDNSFilter/Filters/filter.txt",trn("AdGuard DNS · сайты и приложения","AdGuard DNS · sites and apps"));
      append("https://cdn.jsdelivr.net/gh/hagezi/dns-blocklists@latest/adblock/gambling.txt",trn("HaGeZi · азартные игры","HaGeZi · gambling"));
      append("https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/pro.txt",trn("HaGeZi Pro · реклама и аналитика","HaGeZi Pro · ads and analytics"));
      append("https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/pro.plus.txt",trn("HaGeZi Pro++ · усиленная фильтрация","HaGeZi Pro++ · aggressive protection"));
      append("https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts",trn("StevenBlack · реклама и вредоносные домены","StevenBlack · ads and malware"));
      append("https://raw.githubusercontent.com/AdAway/adaway.github.io/master/hosts.txt",trn("AdAway · мобильная реклама","AdAway · mobile ads"));
      append("https://raw.githubusercontent.com/hoshsadiq/adblock-nocoin-list/master/hosts.txt",trn("NoCoin · скрытый майнинг","NoCoin · cryptomining"));
      append("https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/native.winoffice.txt",trn("HaGeZi Windows · телеметрия Microsoft","HaGeZi Windows · Microsoft telemetry"));
      append("https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/native.xiaomi.txt",trn("HaGeZi Xiaomi · трекеры устройств","HaGeZi Xiaomi · device trackers"));
      append("https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/light.txt",trn("HaGeZi Light · мягкая фильтрация","HaGeZi Light · low impact"));
      append("https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/ultimate.txt",trn("HaGeZi Ultimate · возможны сбои сайтов","HaGeZi Ultimate · may break sites"));
      for(auto val:(*draft)["lists"].toArray())append(val.toObject()["url"].toString(),{});
      for(int n=1;n<=3;n++)strip->addWidget(button(QStringList{"",trn("Лёгкий","Light"),trn("Стандартный","Standard"),trn("Усиленный","Strong")}[n],[&,n]{for(int j:{0,1,2,4,5,6,7,11,12})sources[j].on->setChecked(n==1?j==11:n==2?(j==0||j==2||j==7):(j==1||j==2||j==5||j==6||j==7));}));
      auto url=new QLineEdit;url->setPlaceholderText(trn("HTTPS · только публичные списки без токенов","HTTPS · public lists only, no tokens"));
      auto footer=new QHBoxLayout;outer->addLayout(footer);footer->addWidget(url,1);
      footer->addWidget(button("+ URL",[&]{auto s=url->text().trimmed();QUrl u(s);if(u.scheme()!="https"||u.host().isEmpty()||!u.userInfo().isEmpty()||u.hasQuery()){url->setFocus();return;}append(s,{});for(auto item:sources)if(item.url==s)item.on->setChecked(true);url->clear();}));
      footer->addWidget(button("OK",[&]{QJsonArray arr;bool any=false;for(auto item:sources){any|=item.on->isChecked();arr.append(J{{"url",item.url},{"hours",item.hours->value()},{"enabled",item.on->isChecked()}});}(*draft)["lists"]=arr;if(any)master->setChecked(true);box.accept();},"primary"));
      box.exec();
    });
    add(trn("Списки фильтрации","Filter lists"),"HaGeZi · OISD · AdGuard DNS · AdAway · StevenBlack · NoCoin",catalog);
    add(trn("Обновить базу","Refresh database"),trn("Обновляет сохранённый выбор. Подключитесь заново для применения.","Uses saved lists. Reconnect to apply."),button(trn("Обновить","Refresh"),[this]{send("filter_update");}));
