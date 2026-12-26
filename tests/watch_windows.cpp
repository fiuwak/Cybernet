// Build with MinGW and Qt6Core. No network or process control.
#include <QString>
#include <QStringList>
#include <QSet>
#include <windows.h>
#include <tlhelp32.h>
#include "../ui/watch.inc"
#include <cstdio>
int main(){
    wchar_t file[4096];
    auto size=GetModuleFileNameW(nullptr,file,4096);
    if(!size||size==4096)return 1;
    auto self=QString::fromWCharArray(file,int(size)).replace('\\','/');
    auto wrong="C:/nonexistent-test-dir/"+self.section('/',-1);
    auto check=[](QString s){auto b=s.toUtf8();return cybernet_watch(b.constData(),size_t(b.size()));};
    if(check(wrong)!=0)return 2;
    if(check(self)!=1)return 3;
    if(check(wrong+"\n"+self.toUpper())!=1)return 4;
    puts("PASS: same name different path, own process, multiple paths, case");
}
