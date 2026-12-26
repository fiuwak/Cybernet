#ifdef Q_OS_WIN
    add(trn("Процессы CyberNet","CyberNet processes"),
        trn("Дочерние процессы, их PID и принадлежность к группе Windows.",
            "Child processes, their PIDs and Windows job membership."),
        button(trn("Показать","Show"),[this]{
      QDialog dialog(this);
      dialog.setWindowTitle(trn("Процессы CyberNet","CyberNet processes"));
      dialog.resize(640,345);
      auto layout=new QVBoxLayout(&dialog);
      auto tree=new QTreeWidget;
      tree->setStyleSheet("QTreeWidget { font-size:14px; }");
      tree->setHeaderLabels({trn("Процесс","Process"),"PID",trn("Назначение","Role"),trn("В группе","In job")});
      tree->setColumnWidth(0,220);tree->setColumnWidth(1,74);tree->setColumnWidth(2,175);
      tree->setIndentation(22);tree->setUniformRowHeights(true);
      tree->setRootIsDecorated(true);
      layout->addWidget(tree,1);
      auto status=label("","color:#aaa;font-size:13px");
      status->setWordWrap(true);layout->addWidget(status);
      auto refresh=[tree,status,this]{
        tree->clear();
        const auto own=GetCurrentProcessId();
        auto member=[](DWORD pid){
          const int value=cybernet_group_member(pid);
          return value<0?trn("Неизвестно","Unknown"):value?trn("Да","Yes"):trn("Нет","No");
        };
        auto root=new QTreeWidgetItem(tree,{"CyberNet VPN Client",S::number(own),trn("Интерфейс","Interface"),member(own)});
        root->setIcon(0,windowIcon());
        auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        bool complete=false;
        if(snapshot!=INVALID_HANDLE_VALUE){
          PROCESSENTRY32W e{};e.dwSize=sizeof(e);
          if(Process32FirstW(snapshot,&e)){
            do{
              if(e.th32ParentProcessID!=own)continue;
              const S name=S::fromWCharArray(e.szExeFile);
              const auto id=e.th32ProcessID;
              const auto exe=name.toLower();
              S role;
              if(exe=="sing-box.exe")role=trn("Сетевое ядро","Network core");
              else if(exe=="curl.exe")role=trn("HTTPS-запрос","HTTPS request");
              else if(exe=="cybernet.exe")role=trn("Системный прокси","System proxy");
              else continue;
              new QTreeWidgetItem(root,{name,S::number(id),role,member(id)});
            }while(Process32NextW(snapshot,&e));
            complete=GetLastError()==ERROR_NO_MORE_FILES;
          }
          CloseHandle(snapshot);
        }
        root->setExpanded(true);
        status->setText(complete?
          trn("Снимок на момент обновления. Диспетчер задач Windows может показывать эти процессы отдельно.",
              "Snapshot at refresh time. Windows Task Manager may show these processes separately."):
          trn("Windows не предоставила полный список процессов.","The Windows process list is incomplete."));
      };
      auto actions=new QHBoxLayout;layout->addLayout(actions);
      actions->addWidget(button(trn("Обновить","Refresh"),refresh));
      actions->addStretch();
      actions->addWidget(button(trn("Закрыть","Close"),[&dialog]{dialog.accept();},"primary"));
      refresh();dialog.exec();
    }));
#endif
