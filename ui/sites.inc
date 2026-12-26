    auto splitSites=toggle("split_sites",trn("Разделять трафик сайтов","Split website traffic"),
        trn("Домен и поддомены. Для сайтов из списка правило важнее выбора приложений. Остальные следуют режиму приложений, если он включён.","Includes subdomains. Listed sites override app selection. Other sites follow app selection when enabled."));
    auto siteMode=new Choice;
    siteMode->addItems({trn("Все, кроме выбранных","All except selected"),trn("Только выбранные","Selected only")});
    siteMode->setCurrentIndex(prefs["sites_only"].toBool()?1:0);
    connect(siteMode,&QComboBox::currentIndexChanged,siteMode,[=](int n){(*draft)["sites_only"]=n==1;});
    add(trn("Сайты через VPN","Sites via VPN"),trn("«Только выбранные» отправляет остальной трафик напрямую, если нет других правил.","Selected only sends unmatched traffic directly unless other rules apply."),siteMode);
    auto editSites=button("",[this,draft]{
      QDialog box(this);box.resize(540,440);box.setWindowTitle(trn("Список сайтов","Website list"));
      auto layout=new QVBoxLayout(&box);
      auto hint=label(trn("Вставьте домены или ссылки по одному в строке. Сохраняются только домены, включая их поддомены.","Enter domains or URLs, one per line. Only domain names are saved. Subdomains are included."));
      hint->setWordWrap(true);layout->addWidget(hint);
      auto input=new QPlainTextEdit((*draft)["sites"].toString());input->setPlaceholderText("example.org\nhttps://www.example.net");layout->addWidget(input,1);
      auto categories=new QHBoxLayout;layout->addLayout(categories);
      auto category=[&](S name,S hosts){
        categories->addWidget(button(name,[=]{
          QSet<S> known;
          for(auto value:input->toPlainText().split('\n'))known.insert(value.trimmed().toLower());
          QStringList added;for(auto host:hosts.split(' '))if(!known.contains(host))added.append(host);
          if(!added.isEmpty())input->appendPlainText(added.join("\n"));
        }));
      };
      category("YouTube","youtube.com youtu.be youtube-nocookie.com googlevideo.com ytimg.com youtubei.googleapis.com youtube.googleapis.com");
      category("Discord","discord.com discord.gg discordapp.com discordapp.net discord.media discordcdn.com");
      category("Telegram","telegram.org telegram.me telegram.dog t.me telegra.ph telesco.pe");
      category(trn("Игры","Games"),"steampowered.com steamcommunity.com steamstatic.com steamcontent.com steamserver.net epicgames.com riotgames.com battle.net");
      category(trn("Нейросети","AI"),"chatgpt.com openai.com oaistatic.com oaiusercontent.com claude.ai anthropic.com gemini.google.com aistudio.google.com perplexity.ai");
      auto err=label("","color:#e0a6a6");layout->addWidget(err);
      auto row=new QHBoxLayout;layout->addLayout(row);row->addStretch();
      row->addWidget(button(trn("Отмена","Cancel"),[&]{box.reject();}));
      row->addWidget(button(trn("Готово","Done"),[&]{
        QStringList names;QSet<S> seen;
        for(auto raw:input->toPlainText().split(QRegularExpression("[,;\\s]+"),Qt::SkipEmptyParts)){
          if(raw.startsWith("*."))raw.remove(0,2);
          QUrl url(raw.contains("://")?raw:"https://"+raw,QUrl::StrictMode);
          auto host=S::fromLatin1(QUrl::toAce(url.host())).toLower();
          if(host.endsWith('.'))host.chop(1);
          if(!url.isValid()||!url.userInfo().isEmpty()||(url.scheme()!="https"&&url.scheme()!="http")||!host.contains('.')||host.contains(':')||host.contains(QRegularExpression("^[0-9.]+$"))){
            err->setText(trn("Проверьте адреса. Нужны домены без логина и пароля.","Enter valid domains without credentials."));return;
          }
          if(!seen.contains(host)){names.append(host);seen.insert(host);}
        }
        (*draft)["sites"]=names.join("\n");box.accept();
      },"primary"));
      box.exec();
    });
    auto siteCaption=[=,this]{editSites->setText(trn("Список · ","List · ")+S::number((*draft)["sites"].toString().split('\n',Qt::SkipEmptyParts).size()));};
    siteCaption();connect(editSites,&QPushButton::clicked,editSites,siteCaption);
    add(trn("Список сайтов","Website list"),trn("Зашифрованный DNS браузера и скрытые имена могут мешать определению сайта.","Browser DNS and encrypted hostnames can prevent matching."),editSites);
