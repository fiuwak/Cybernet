#ifdef Q_OS_WIN
  bool keysRegistered=false;
  bool globalKeys(bool enable){
    if(enable==keysRegistered)return true;
    const auto hwnd=reinterpret_cast<HWND>(winId());
    if(!enable){
      UnregisterHotKey(hwnd,0x4811);
      UnregisterHotKey(hwnd,0x4812);
      keysRegistered=false;
      return true;
    }
    const UINT modifiers=MOD_CONTROL|MOD_ALT|MOD_NOREPEAT;
    if(!RegisterHotKey(hwnd,0x4811,modifiers,'H'))return false;
    if(!RegisterHotKey(hwnd,0x4812,modifiers,'M')){
      UnregisterHotKey(hwnd,0x4811);return false;
    }
    keysRegistered=true;
    return true;
  }
  bool nativeEvent(const QByteArray &type,void *message,qintptr *result)override{
    auto msg=static_cast<MSG*>(message);
    if(keysRegistered&&msg->message==WM_HOTKEY&&(msg->wParam==0x4811||msg->wParam==0x4812)){
      bool monitor=msg->wParam==0x4812;
      QTimer::singleShot(0,this,[this,monitor]{
        if(auto dialog=QApplication::activeModalWidget()){dialog->raise();dialog->activateWindow();return;}
        if(!isVisible()||isMinimized())showNormal();
        raise();activateWindow();
        if(monitor){
          if(state=="Connected"&&!monitorRows)receive(J{{"event","monitor_open"}});
          else note(trn("Сначала подключитесь","Connect first"));
        }
      });
      *result=0;return true;
    }
    return QWidget::nativeEvent(type,message,result);
  }
#endif
