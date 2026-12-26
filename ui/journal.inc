    if(ev=="blocks"){if(blockRows)blockRows(v);return;}
    if(ev=="open_blocks"&&!blockRows){
      QDialog box(this);box.resize(730,480);box.setWindowTitle(trn("Журнал блокировок","Block journal"));
      auto layout=new QVBoxLayout(&box);
      auto count=label("");count->setWordWrap(true);layout->addWidget(count);
      auto search=new QLineEdit;search->setPlaceholderText(trn("Найти домен","Search domains"));layout->addWidget(search);
      auto tree=new QTreeWidget;tree->setRootIsDecorated(false);tree->setUniformRowHeights(true);
      tree->setHeaderLabels({trn("Время","Time"),trn("Домен","Domain"),trn("Причина","Reason")});
      tree->setColumnWidth(0,100);tree->setColumnWidth(1,320);layout->addWidget(tree,1);
      auto actions=new QHBoxLayout;layout->addLayout(actions);
      actions->addWidget(button(trn("Обновить","Refresh"),[this]{send("blocks");}));
      actions->addWidget(button(trn("Очистить","Clear"),[this]{send("blocks",{{"clear",true}});}));
      actions->addStretch();
      auto allow=button(trn("В исключения","Allow domain"),[=,this]{
        auto row=tree->currentItem();if(!row||row->isHidden())return;
        auto host=row->text(1);
        if(ask(trn("Разрешить в фильтре домен и его поддомены со следующего подключения? ","Allow domain and subdomains in the filter next session? ")+host))
          send("quick_rule",{{"kind","domain"},{"text",host},{"target","allow"}});
      });
      actions->addWidget(allow);
      auto filterBlocks=[=]{
        for(int i=0;i<tree->topLevelItemCount();i++){
          auto r=tree->topLevelItem(i);r->setHidden(!r->text(1).contains(search->text(),Qt::CaseInsensitive));
        }
        allow->setEnabled(tree->currentItem()&&!tree->currentItem()->isHidden());
      };
      connect(search,&QLineEdit::textChanged,&box,filterBlocks);
      connect(tree,&QTreeWidget::currentItemChanged,&box,filterBlocks);
      blockRows=[=](J data){
        tree->clear();
        count->setText(data["enabled"].toBool()?trn("Зафиксировано с начала сеанса или очистки · %1. Последние 200 событий.","Observed since start or reset · %1. Latest 200 events.").arg(data["total"].toInteger()):trn("Включите журнал и блокировщик, примените настройки и запустите VPN или локальный DNS.","Enable logging and filtering, apply and start VPN or local DNS."));
        for(auto v:data["rows"].toArray()){
          auto r=v.toArray();auto item=new QTreeWidgetItem(tree);
          item->setText(0,QDateTime::fromSecsSinceEpoch(r.at(0).toInteger()).toString("HH:mm:ss"));
          item->setText(1,r.at(1).toString());item->setText(2,r.at(2).toString()=="catalog"?trn("Каталог","Filter list"):trn("Доменное правило","Domain rule"));
        }
        filterBlocks();
      };
      filterBlocks();send("blocks");box.exec();blockRows={};return;
    }
