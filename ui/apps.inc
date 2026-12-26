    section(trn("Раздельное туннелирование","Split tunneling"));
    const int savedMode=prefs["app_mode"].toInt();
    auto splitApps=new Toggle(savedMode!=0);
    add(trn("Разделять трафик приложений","Split app traffic"),trn("Если выключено, список ниже не влияет на трафик. Отдельные правила маршрутизации и исключения TUN сохраняют силу.","When off, the list below is ignored. Separate routing rules and TUN exclusions still apply."),splitApps);
    auto mode=new Choice;
    mode->addItems({trn("Только выбранные","Selected only"),trn("Все, кроме выбранных","All except selected")});
    mode->setCurrentIndex((savedMode?savedMode:prefs["last_app_mode"].toInt())==2?1:0);
    add(trn("Через VPN","Via VPN"),trn("Остальные приложения идут напрямую. Для разделения нужен TUN.","Other apps go direct. Splitting requires TUN."),mode);
    auto manage=button("",[this,draft]{
      QDialog dlg(this);dlg.setWindowTitle(trn("Добавить приложения","Add applications"));dlg.resize(750,610);
      auto layout=new QVBoxLayout(&dlg);
      auto tools=new QHBoxLayout;layout->addLayout(tools);
      auto scope=new Choice;scope->addItem(trn("Запущенные","Running"));
#ifdef Q_OS_WIN
      scope->addItem(trn("Установленные · App Paths","Installed · App Paths"));
#endif
      scope->addItem(trn("Выбранные","Selected"));
      tools->addWidget(scope,1);
      auto query=new QLineEdit;query->setPlaceholderText(trn("Поиск по процессам и путям","Search processes and paths"));layout->addWidget(query);
      auto list=new QListWidget;layout->addWidget(list,1);
      list->setItemDelegate(new AppDelegate(list));
      list->setMouseTracking(true);
      list->setUniformItemSizes(true);
      list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
      list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
      list->setCursor(Qt::PointingHandCursor);
      connect(list,&QListWidget::itemClicked,list,[](QListWidgetItem* item){
        item->setCheckState(item->checkState()==Qt::Checked?Qt::Unchecked:Qt::Checked);
      });
      auto footer=new QHBoxLayout;layout->addLayout(footer);
      auto count=label("");footer->addWidget(count);
      auto update=[=]{int n=0;for(int i=0;i<list->count();i++)n+=list->item(i)->checkState()==Qt::Checked;
        count->setText(trn("Выбрано %1","Selected %1").arg(n));};
      auto insert=[=](S value,bool checked){
        if(value.isEmpty())return;
        auto found=list->findItems(value,Qt::MatchFixedString);
        auto item=found.isEmpty()?new QListWidgetItem(value,list):found.first();
        item->setToolTip(value);
        if(checked||found.isEmpty())item->setCheckState(checked?Qt::Checked:Qt::Unchecked);
      };
      for(auto a:(*draft)["apps"].toArray())insert(a.toString(),true);
      auto options=new QHBoxLayout;layout->insertLayout(2,options);
      auto clear=button(trn("Снять выделение","Clear selection"),[=]{
        QSignalBlocker block(list);for(int i=0;i<list->count();i++)list->item(i)->setCheckState(Qt::Unchecked);update();
      });
      options->addWidget(clear);options->addStretch();
#ifdef Q_OS_WIN
      QHash<S,S> paths;
      QHash<DWORD,S> processes;
      QMultiHash<DWORD,DWORD> children;
      auto collect=button(trn("Добавить дочерние","Add child processes"),[&]{
        QSet<S> selectedNames;QSet<DWORD> seen;QList<DWORD> queue;
        for(int i=0;i<list->count();i++)if(list->item(i)->checkState()==Qt::Checked)selectedNames.insert(list->item(i)->text().toLower());
        for(auto it=processes.cbegin();it!=processes.cend();++it)if(selectedNames.contains(it.value().toLower()))queue.append(it.key());
        QSet<S> names;
        while(!queue.isEmpty()){
          auto pid=queue.takeFirst();if(seen.contains(pid))continue;seen.insert(pid);
          for(auto child:children.values(pid)){queue.append(child);names.insert(processes.value(child));}
        }
        if(names.isEmpty()){QMessageBox::information(&dlg,"CyberNet",trn("Отметьте запущенный процесс с дочерними процессами.","Select a running process with children."));return;}
        query->clear();QSignalBlocker block(list);for(auto name:names)insert(name,true);update();
      });
      collect->setToolTip(trn("Добавить по имени текущие дочерние процессы отмеченных программ. Проверьте список перед сохранением.","Adds current descendants by name. Review the list before saving."));
      options->addWidget(collect);
      auto icons=new QTimer(&dlg);icons->setSingleShot(true);
      connect(icons,&QTimer::timeout,&dlg,[&]{
        QFileIconProvider provider;QSignalBlocker block(list);
        for(int i=0;i<list->count();i++){
          auto item=list->item(i);
          if(item->isHidden()||item->data(Qt::UserRole+1).toBool()||!list->visualItemRect(item).intersects(list->viewport()->rect()))continue;
          S file=paths.value(item->text(),item->text());
          if(file.size()<4||file[1]!=':'||!file.endsWith(".exe",Qt::CaseInsensitive)||GetDriveTypeW(reinterpret_cast<LPCWSTR>(file.left(3).utf16()))!=DRIVE_FIXED)continue;
          item->setData(Qt::UserRole+1,true);
          item->setIcon(provider.icon(QFileInfo(file)));
          item->setToolTip(file);
        }
      });
      connect(list->verticalScrollBar(),&QScrollBar::valueChanged,icons,[=]{icons->start(60);});
      connect(query,&QLineEdit::textChanged,icons,[=]{icons->start(60);});
      connect(list->model(),&QAbstractItemModel::rowsInserted,icons,[=]{icons->start(60);});
#endif
      auto refresh=[&]{
#ifdef Q_OS_WIN
        collect->setEnabled(scope->currentIndex()==0);icons->start(60);
#endif
        QSignalBlocker block(list);
        query->clear();
        for(int i=list->count()-1;i>=0;i--)if(list->item(i)->checkState()!=Qt::Checked)delete list->takeItem(i);
        if(scope->currentIndex()==scope->count()-1){update();return;}
        QSet<S> names;
#ifdef Q_OS_WIN
        if(scope->currentIndex()==1){
          for(S root:QStringList{"HKEY_CURRENT_USER","HKEY_LOCAL_MACHINE"}){
            for(auto view:{QSettings::Registry64Format,QSettings::Registry32Format}){
              QSettings registry(root+"\\Software\\Microsoft\\Windows\\CurrentVersion\\App Paths",view);
              for(auto key:registry.childGroups()){
                auto path=registry.value(key+"/Default").toString().remove('"');
                if(path.size()>3 && path[1]==':' && path.endsWith(".exe",Qt::CaseInsensitive) && QFileInfo(path).isFile())names.insert(QDir::toNativeSeparators(path));
              }
            }
          }
        }else{
        processes.clear();children.clear();paths.clear();
        HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(h!=INVALID_HANDLE_VALUE){
          PROCESSENTRY32W e{};e.dwSize=sizeof(e);
          if(Process32FirstW(h,&e))do{
            S name=S::fromWCharArray(e.szExeFile);
            if(!name.endsWith(".exe",Qt::CaseInsensitive))continue;
            processes.insert(e.th32ProcessID,name);
            children.insert(e.th32ParentProcessID,e.th32ProcessID);
            names.insert(name);
            if(!paths.contains(name)){
              HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID);
              if(proc){
                wchar_t buf[4096];DWORD n=4096;
                if(QueryFullProcessImageNameW(proc,0,buf,&n))paths.insert(name,S::fromWCharArray(buf,int(n)));
                CloseHandle(proc);
              }
            }
          }while(Process32NextW(h,&e));
          CloseHandle(h);
        }}
#else
        for(auto pid:QDir("/proc").entryList(QDir::Dirs)){
          if(pid.toInt()>0)names.insert(QFileInfo("/proc/"+pid+"/exe").symLinkTarget().section('/',-1));
        }
#endif
        auto sorted=names.values();std::sort(sorted.begin(),sorted.end());
        for(auto name:sorted)insert(name,false);
#ifdef Q_OS_WIN
        for(int i=0;i<list->count();i++){
          auto item=list->item(i);const auto name=item->text();
          if(paths.contains(name))item->setToolTip(paths.value(name));
        }
#endif
        list->sortItems();
        update();
      };
      refresh();
      connect(scope,&QComboBox::currentIndexChanged,&dlg,refresh);
      tools->addWidget(button(trn("Импорт","Import"),[&]{
        auto path=QFileDialog::getOpenFileName(&dlg,"JSON",{},"JSON (*.json)");if(path.isEmpty())return;
        QFile file(path);if(!file.open(QFile::ReadOnly)||file.size()>524288){info("storage");return;}
        auto arr=QJsonDocument::fromJson(file.readAll()).array();if(arr.isEmpty()||arr.size()>1024){info("format");return;}
        for(auto v:arr)if(!v.isString()||v.toString().trimmed().isEmpty()||v.toString().size()>4096){info("format");return;}
        query->clear();for(auto v:arr)insert(v.toString(),true);update();
      }));
      tools->addWidget(button(trn("Экспорт","Export"),[&]{
        QJsonArray arr;for(int i=0;i<list->count();i++)if(list->item(i)->checkState()==Qt::Checked)arr.append(list->item(i)->text());
        if(!arr.isEmpty()&&ask(trn("Сохранить имена и пути приложений в открытом виде?","Save application names and paths in plain text?")))save(S::fromUtf8(QJsonDocument(arr).toJson()));
      }));
      connect(query,&QLineEdit::textChanged,&dlg,[=](S q){for(int i=0;i<list->count();i++)list->item(i)->setHidden(!list->item(i)->toolTip().contains(q,Qt::CaseInsensitive));});
      connect(list,&QListWidget::itemChanged,&dlg,update);
      footer->addStretch();
      footer->addWidget(button(trn("Обновить","Refresh"),refresh));
      footer->addWidget(button(trn("Проводник…","Browse…"),[&]{
        auto files=QFileDialog::getOpenFileNames(&dlg,trn("Выбрать приложения","Choose apps"),{},"EXE (*.exe)");
        query->clear();for(auto p:files)insert(QDir::toNativeSeparators(p),true);list->scrollToBottom();
      }));
      footer->addWidget(button(trn("Готово","Done"),[&]{
        QJsonArray apps;for(int i=0;i<list->count();i++)if(list->item(i)->checkState()==Qt::Checked)apps.append(list->item(i)->text());
        (*draft)["apps"]=apps;dlg.accept();
      },"primary"));
      dlg.exec();
    });
    auto caption=[=]{manage->setText(trn("+ Добавить · %1","+ Add · %1").arg((*draft)["apps"].toArray().size()));};
    caption();connect(manage,&QPushButton::clicked,manage,caption);
    add(trn("Приложения","Applications"),trn("Выберите процессы по имени или EXE по пути. Чтобы удалить приложение, снимите галочку.","Select running names or browse for EXE paths. Uncheck to remove."),manage);
