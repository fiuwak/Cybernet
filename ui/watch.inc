// Called synchronously on the engine thread. Unknown snapshots must not stop VPN.
extern "C" int cybernet_watch(const char *paths,size_t len) {
  const auto files=QString::fromUtf8(paths,qsizetype(len)).split('\n',Qt::SkipEmptyParts);
  QSet<QString> names;
  for(const auto &file:files)names.insert(file.section('/',-1).toLower());
  DWORD own;
  if(!ProcessIdToSessionId(GetCurrentProcessId(),&own))return -1;
  HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
  if(snapshot==INVALID_HANDLE_VALUE)return -1;
  PROCESSENTRY32W e{};e.dwSize=sizeof(e);
  bool uncertain=false;
  int result=-1;
  if(Process32FirstW(snapshot,&e)){
    do{
      if(!names.contains(QString::fromWCharArray(e.szExeFile).toLower()))continue;
      DWORD session;
      if(!ProcessIdToSessionId(e.th32ProcessID,&session)){uncertain=true;continue;}
      if(session!=own)continue;
      auto h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID);
      if(!h){uncertain=true;continue;}
      wchar_t path[4096];DWORD n=4096;
      bool read=QueryFullProcessImageNameW(h,0,path,&n);
      CloseHandle(h);
      if(!read){uncertain=true;continue;}
      if(files.contains(QString::fromWCharArray(path,int(n)).replace('\\','/'),Qt::CaseInsensitive)){
        result=1;break;
      }
    }while(Process32NextW(snapshot,&e));
    if(result!=1 && !uncertain && GetLastError()==ERROR_NO_MORE_FILES)result=0;
  }
  CloseHandle(snapshot);
  return result;
}
