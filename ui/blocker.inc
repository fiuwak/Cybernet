    section(trn("Приватность","Privacy"));
    auto master=new Toggle(prefs["filtering"].toBool());
    auto controls=new QWidget;auto line=new QHBoxLayout(controls);line->setContentsMargins(0,0,0,0);
    auto details=new QPushButton(trn("Подробнее","Details"));details->setCheckable(true);line->addWidget(details);line->addWidget(master);
    add(trn("Блокировщик рекламы","Ad blocker"),trn("Блокирует известные рекламные домены и трекеры в трафике CyberNet. Не убирает встроенную рекламу с домена самого сайта.","Blocks listed domains and trackers in CyberNet traffic. Same-site ads may remain."),controls);
    filterPauseButton=button(filterText(),[this]{
      if(state!="Connected"||!prefs["filtering"].toBool()){info("filter_unavailable");return;}
      QMenu m(this);filterMenu(&m);m.exec(QCursor::pos());
    });
    add(trn("Временная пауза","Temporary pause"),trn("Только в текущем сеансе VPN. Правила брандмауэра остаются активны. Проверяйте состояние после сна.","Current VPN session only. Firewall rules stay active. Check status after sleep."),filterPauseButton);
    auto firstDetail=rows->count();
    toggle("block_journal",trn("Журнал блокировок","Block journal"),trn("Только в памяти сеанса. Включает подробный поток событий ядра. Не все подключения удаётся связать с доменом.","Session memory only. Enables verbose core events. Some connections cannot be matched to domains."));
    add(trn("Заблокированные домены","Blocked domains"),trn("Последние 200 событий · поиск и исключения","Latest 200 events · search and exceptions"),button(trn("Открыть","Open"),[this]{receive(J{{"event","open_blocks"}});}));
#include "catalog.inc"
    QList<Toggle*> cats;
    cats.append(toggle("ads",trn("Рекламные сети","Ad networks"),"DoubleClick · Adform · Amazon Ads"));
    cats.append(toggle("trackers",trn("Трекеры","Trackers"),"Hotjar · Clarity · Mixpanel"));
    cats.append(toggle("analytics",trn("Аналитика","Analytics"),"Google Analytics · Amplitude · Яндекс Метрика"));
    cats.append(toggle("telemetry",trn("Телеметрия","Telemetry"),"Microsoft · Mozilla"));
    cats.append(toggle("mining",trn("Майнинг","Mining"),"CoinHive · CoinImp · WebMinePool"));
    auto levels=new Choice;
    levels->addItems({trn("Свой набор","Custom"),trn("Лёгкий","Light"),trn("Стандартный","Standard"),trn("Усиленный","Strict")});
    auto syncLevel=[=]{int mask=0;for(int i=0;i<cats.size();++i)if(cats[i]->isChecked())mask|=1<<i;
      levels->setCurrentIndex(mask==1?1:mask==23?2:mask==31?3:0);};
    for(auto c:cats)connect(c,&QAbstractButton::toggled,levels,syncLevel);
    connect(levels,&QComboBox::activated,levels,[=](int n){
       if(n){int mask=n==1?1:n==2?23:31;for(int i=0;i<cats.size();++i)cats[i]->setChecked(mask&(1<<i));master->setChecked(true);}
       syncLevel();
    });syncLevel();
    add(trn("Встроенные категории","Built-in categories"),trn("Лёгкий — реклама. Стандартный добавляет трекеры, аналитику и майнинг. Усиленный — ещё и телеметрию. Каталог и исключения сохраняются.","Light blocks ads. Standard adds trackers, analytics and mining. Strict adds telemetry. Lists and exceptions stay unchanged."),levels);
    for(S k:QStringList{"block","allow"}){
      auto editor=button(trn("Изменить","Edit"),[this,k,draft]{
        QDialog dlg(this);dlg.setWindowTitle(k=="allow"?trn("Исключения","Allow list"):trn("Блокировка","Block list"));
        dlg.resize(540,390);auto layout=new QVBoxLayout(&dlg);auto input=new QPlainTextEdit((*draft)[k].toString());layout->addWidget(input);
        layout->addWidget(button(trn("Загрузить из файла","Load from file"),[this,input]{
          auto path=QFileDialog::getOpenFileName(this);if(path.isEmpty())return;
          QFile file(path);if(!file.open(QFile::ReadOnly)||file.size()>524288){info("policy");return;}
          input->setPlainText(S::fromUtf8(file.readAll()));
        }));
        layout->addWidget(button("OK",[&]{(*draft)[k]=input->toPlainText();dlg.accept();},"primary"));dlg.exec();
      });
      add(k=="allow"?trn("Исключения фильтра","Filter exceptions"):trn("Чёрный список","Block list"),"hosts · example.org · ||example.org^ · 512 KiB",editor);
    }

    auto initCats=[=]{for(auto w:cats)w->setChecked(true);};
    if(!prefs["filtering"].toBool() && prefs["block"].toString().isEmpty() && std::none_of(cats.begin(),cats.end(),[](auto w){return w->isChecked();}))initCats();
    connect(master,&QAbstractButton::toggled,master,[=](bool on){
      (*draft)["filtering"]=on;
      if(on && (*draft)["block"].toString().isEmpty() && std::none_of(cats.begin(),cats.end(),[](auto w){return w->isChecked();}))initCats();
    });
    for(int i=firstDetail;i<rows->count();i++){
      auto w=rows->itemAt(i)->widget();
      auto showDetail=[w,search](bool on){w->setProperty("collapsed",!on);w->setVisible(on && w->property("match").toString().contains(search->text(),Qt::CaseInsensitive));};
      showDetail(false);connect(details,&QPushButton::toggled,w,showDetail);
    }
