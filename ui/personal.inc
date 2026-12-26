  Feedback *feedback=nullptr;
  QPointer<Landscape> sample;
  bool audioTab=false;
  QTimer writeLook;
  void persistLook(){
    auto settings=windowPrefs();
    skin::opt.write(settings);
  }
  void setLook(bool rebuild=false){
    writeLook.start(180);
    if(rebuild){
      skin::c.refresh();
      QTimer::singleShot(0,this,[this]{qApp->setStyleSheet(::style());render();});
    }else {weather->configure();}
  }
  void personal(QVBoxLayout *center){
    using namespace skin;
    auto columns=new QHBoxLayout;columns->setSpacing(18);center->addLayout(columns,1);
    auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto controls=new QWidget;scroll->setWidget(controls);
    auto left=new QVBoxLayout(controls);left->setContentsMargins(0,0,9,0);left->setSpacing(10);
    columns->addWidget(scroll,6);
    auto right=new QVBoxLayout;right->setSpacing(10);columns->addLayout(right,4);
    auto slab=[](QVBoxLayout *parent){
      auto w=new QWidget;w->setObjectName("slab");parent->addWidget(w);
      auto inner=new QVBoxLayout(w);inner->setSpacing(10);inner->setContentsMargins(16,14,16,14);return inner;
    };
    auto caption=[](S s){auto l=label(s);l->setObjectName("kicker");return l;};
    auto detail=[](S s){auto l=label(s);l->setWordWrap(true);l->setObjectName("secondary");return l;};
    auto toggleRow=[this](QVBoxLayout *l,S text,bool &value,bool rebuild=false){
      auto row=new QHBoxLayout;l->addLayout(row);
      auto name=label(text);name->setWordWrap(true);row->addWidget(name,1);
      auto sw=new Toggle(value);sw->setAccessibleName(text);row->addWidget(sw);
      connect(sw,&QAbstractButton::toggled,sw,[this,&value,rebuild](bool v){value=v;setLook(rebuild);});
      return sw;
    };
    auto slider=[this](QVBoxLayout *l,S text,int &value,int floor){
      auto row=new QHBoxLayout;l->addLayout(row);
      auto name=label(text,"font-size:13px");name->setFixedWidth(116);row->addWidget(name);
      auto bar=new QSlider(Qt::Horizontal);bar->setRange(floor,100);bar->setValue(value);bar->setMinimumHeight(24);bar->setAccessibleName(text);
      row->addWidget(bar,1);
      auto read=label(S::number(value)+"%");read->setAlignment(Qt::AlignRight|Qt::AlignVCenter);read->setFixedWidth(46);row->addWidget(read);
      connect(bar,&QSlider::valueChanged,bar,[this,read,&value](int n){value=n;read->setText(S::number(n)+"%");writeLook.start(180);});
      return bar;
    };
    if(audioTab){
#ifdef Q_OS_WIN
      auto group=slab(left);
      group->addWidget(caption(trn("ЗВУКИ CYBERNET","CYBERNET SOUNDS")));
      toggleRow(group,trn("Включить звуки","Enable sounds"),opt.sound,true);
      slider(group,trn("Громкость","Volume"),opt.volume,0)->setEnabled(opt.sound);
      auto events=slab(left);
      auto ui=toggleRow(events,trn("Кнопки и переключатели","Buttons and switches"),opt.clicks,true);
      ui->setEnabled(opt.sound);
      toggleRow(events,trn("Наведение курсора","Pointer hover"),opt.hover,true)->setEnabled(ui->isEnabled()&&opt.clicks);
      toggleRow(events,trn("Статус VPN","VPN status"),opt.vpn,true)->setEnabled(opt.sound);
      events->addWidget(detail(trn("Сигнал подключения звучит один раз после успешной проверки IP через VPN. Запустите её на главной странице.","The connection tone plays once after a successful IP check through the VPN. Start it on Home.")));
      auto examples=slab(right);examples->addWidget(caption(trn("ПРОСЛУШАТЬ","PREVIEW")));
      int i=0;
      for(S name:{trn("Щелчок","Click"),trn("Наведение","Hover"),trn("Подключение","Connected"),trn("Отключение","Disconnected"),trn("Ошибка","Error")}){
        auto t=cues::Tone(i++);
        auto b=button(name,[t]{cues::play(t,true);});b->setProperty("sample",true);
        b->setEnabled(opt.sound&&(t>=cues::Up?opt.vpn:opt.clicks&&(t!=cues::Hover||opt.hover)));
        examples->addWidget(b);
      }
#else
      left->addWidget(detail(trn("Звуки доступны в версии Windows.","Sound is available in the Windows build.")));
#endif
      left->addStretch();right->addStretch();return;
    }
    auto top=slab(left);
    auto colorLine=[&](bool surface,S title,QStringList colors){
      top->addWidget(caption(title));
      auto row=new QHBoxLayout;top->addLayout(row);row->setSpacing(5);
      const auto current=surface?c.bg:c.accent;
      auto change=[this,surface](const S &value){
        if(!skin::hex(value)){note(trn("Введите цвет в формате #808080","Use the format #808080"));return;}
        (surface?opt.base:opt.custom)=value;setLook(true);
      };
      for(const S &value:colors){
        auto swatch=button("",[change,value]{change(value);});
        swatch->setToolTip(value);swatch->setAccessibleName(title+" "+value);
        swatch->setFixedSize(24,24);
        swatch->setStyleSheet(S("QPushButton{padding:0;min-height:0;border-radius:12px;background:%1;border:2px solid %2;}QPushButton:focus{border:3px solid %3;}").arg(value,current==QColor(value)?c.text.name():c.border.name(),c.focus.name()));
        row->addWidget(swatch);
      }
      row->addStretch();
      auto input=new QLineEdit(current.name().toUpper());
      input->setMaxLength(7);input->setAccessibleName(title+" HEX");
      input->setFixedWidth(98);input->setStyleSheet("padding:5px 7px;font-size:13px");
      auto apply=[change,input]{
        S value=input->text().trimmed();if(!value.startsWith("#"))value.prepend("#");
        change(value);
      };
      connect(input,&QLineEdit::returnPressed,input,apply);
      row->addWidget(input);
      auto ok=button("✓",apply,"ghost");ok->setFixedWidth(28);
      ok->setAccessibleName(trn("Применить ","Apply ")+title);row->addWidget(ok);
    };
    colorLine(true,trn("ЦВЕТ ИНТЕРФЕЙСА","INTERFACE COLOR"),
              {"#000000","#1a1a1a","#152339","#242035","#102c25","#391d25"});
    colorLine(false,trn("АКЦЕНТ","ACCENT"),
              {"#ededed","#8bdeff","#c2a4ff","#76e0bc","#ffb483","#fb90ac"});
    auto effects=slab(left);
    effects->addWidget(caption(trn("ЭФФЕКТЫ","EFFECTS")));
    toggleRow(effects,trn("Снег","Snow"),opt.snow,true)->setEnabled(opt.motion());
    slider(effects,trn("Интенсивность","Intensity"),opt.density,1)->setEnabled(opt.motion()&&opt.snow);
    slider(effects,trn("Скорость","Speed"),opt.speed,1)->setEnabled(opt.motion()&&opt.snow);
    toggleRow(effects,trn("Притяжение к курсору","Cursor attraction"),opt.follow)->setEnabled(opt.motion());
    toggleRow(effects,trn("Меньше анимаций","Reduce motion"),opt.reduced,true);
    left->addStretch();
    auto frame=new QVBoxLayout;right->addLayout(frame);
    frame->addWidget(caption(trn("ПРЕДПРОСМОТР","LIVE PREVIEW")));
    auto preview=new Landscape;sample=preview;preview->setMaximumHeight(270);
    // Keep the sample within the snow collision map, without activation.
    preview->power->setEnabled(false);preview->power->setCursor(Qt::ArrowCursor);preview->power->setFocusPolicy(Qt::NoFocus);
    preview->state->setText(trn("Кнопка VPN","VPN button"));preview->state->setFont(fontPx(16,600));
    preview->hint->setText(trn("Предпросмотр без подключения","Preview only"));
    frame->addWidget(preview,1);
    preview->setMinimumHeight(230);
    frame->addSpacing(6);
    right->addWidget(button(trn("Сбросить оформление","Reset appearance"),[this]{opt.resetLook();setLook(true);}));
    right->addWidget(detail(trn("Изменения сохраняются автоматически на этом устройстве.","Changes are saved automatically on this device.")));
    right->addStretch();
  }
