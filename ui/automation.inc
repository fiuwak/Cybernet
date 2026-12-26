#ifdef Q_OS_WIN
    section(trn("Автоматизация","Automation"));
    toggle("watch_enabled",trn("VPN при запуске приложений","Connect when apps run"),
      trn("Проверка полных путей, пока открыт CyberNet. Первые запросы могут пройти напрямую. Таймер, DNS без VPN и Kill Switch имеют приоритет.","Checks full paths while CyberNet runs. Initial requests may go direct. Timer, standalone DNS and Kill Switch take priority."));
    num("watch_interval",trn("Интервал проверки EXE","EXE polling interval"),1,60,trn("Время между проверками в секундах","Time between checks in seconds"));
    num("watch_grace",trn("Проверок без приложений до отключения","Absent checks before disconnect"),1,20);
    auto chooseApps=button(trn("Изменить","Edit"),[this,draft]{
      QDialog box(this);box.resize(600,380);box.setWindowTitle(trn("Приложения для автоподключения","Auto-connect applications"));
      auto layout=new QVBoxLayout(&box);auto list=new QListWidget;layout->addWidget(list,1);
      for(auto path:(*draft)["watch_apps"].toArray())list->addItem(path.toString());
      auto actions=new QHBoxLayout;layout->addLayout(actions);
      actions->addWidget(button(trn("Добавить EXE","Add EXE"),[&]{
        for(auto path:QFileDialog::getOpenFileNames(&box,"EXE",{},"*.exe")){
          path=QDir::fromNativeSeparators(path);
          if(list->findItems(path,Qt::MatchFixedString).isEmpty())list->addItem(path);
        }
      }));
      actions->addWidget(button(trn("Удалить","Remove"),[list]{delete list->takeItem(list->currentRow());}));
      actions->addStretch();
      actions->addWidget(button("OK",[&]{QJsonArray paths;for(int i=0;i<list->count();++i)paths.append(list->item(i)->text());
        (*draft)["watch_apps"]=paths;box.accept();},"primary"));
      box.exec();
    });
    add(trn("Список приложений","Watched applications"),trn("Достаточно запуска одной из выбранных программ. Используется текущий сервер.","Any listed app triggers the current server."),chooseApps);
    toggle("watch_stop",trn("Отключать после закрытия","Disconnect after exit"),trn("Только для автоматически созданного сеанса, через два замера без выбранных программ. Затем трафик может идти напрямую.","Only for an app-triggered session after two empty checks. Traffic may then go direct."));
#endif
