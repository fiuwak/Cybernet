#include "../ui/skin.h"
#include "../ui/chain_painter.h"
#include "../ui/server_picker.h"
// Qt 6 offscreen interaction test for the production Multi-Hop editor.
#include <QApplication>
#include <QDialog>
#include <QSpinBox>
#include <QLineEdit>
#include <QClipboard>
#include <QComboBox>
using Choice=QComboBox;
#include <QLabel>
#include <QBoxLayout>
#include <QListWidget>
#include <QJsonObject>
#include <QJsonArray>
#include <QPushButton>
#include <QTimer>
#include <QSet>
#include <memory>
#include <cassert>
using S=QString;
using J=QJsonObject;
struct Harness:QWidget{
  J chosen{{"name","Exit"},{"kind","vless"},{"id",1}},data;
  int selected()const{return 1;}
  static S trn(const char*,const char* en){return en;}
  static QLabel *label(S s){return new QLabel(s);}
  template<class F> QPushButton *button(S name,F callback,S={}){
    auto b=new QPushButton(name,this);connect(b,&QPushButton::clicked,b,callback);return b;
  }
  void section(S){}
  void toggle(S,S,S){}
  void text(S,S,S){}
  void add(S,S,QWidget*){}
  void run(bool multiple){
    auto draft=std::make_shared<J>();
    QJsonArray rows{chosen,J{{"id",2},{"kind","wireguard"}}};
    if(multiple)for(int id:{3,4})rows.append(J{{"id",id},{"name",S::number(id)},{"kind","trojan"}});
    rows.append(J{{"id",5},{"endpoint",1},{"name","Alias"},{"kind","vless"}});
    if(multiple) {
      rows.append(J{{"id",6},{"endpoint",3},{"name","Alias of 3"},{"kind","trojan"}});
      rows.append(J{{"id",7},{"endpoint",4},{"name","West"},{"favorite",true},{"group","g"},{"kind","vless"}});
      data["cards"]=J{{"g",J{{"name","Ocean"}}}};
    }
    data["entries"]=rows;
#include "../ui/chain.inc"
    QTimer::singleShot(0,this,[=]{
      auto box=qobject_cast<QDialog*>(QApplication::activeModalWidget());assert(box);
      auto find=[&](S name)->QPushButton*{for(auto b:box->findChildren<QPushButton*>())if(b->text()==name)return b;abort();};
      auto plus=find("Add to chain"),minus=find("Remove"),clear=find("Clear");
      assert(!minus->isEnabled()&&!clear->isEnabled());
      assert(plus->isEnabled()==multiple);
      if(multiple){
        auto filter=box->findChild<QLineEdit*>("serverSearch");
        auto source=box->findChild<QComboBox*>("chainSource");
        auto saved=box->findChild<QListWidget*>("savedServers");
        assert(source->count()==4);
        for(int mode:{1,3}){
          source->setCurrentIndex(mode);
          assert(saved->currentItem()->data(Qt::UserRole).toInt()==7);
        }
        source->setCurrentIndex(2);assert(saved->currentItem()->data(Qt::UserRole).toInt()==3);
        source->setCurrentIndex(0);
        filter->setText("none-found");assert(!plus->isEnabled());
        filter->setText("OCEAN");assert(plus->isEnabled());
        plus->click();assert(!plus->isEnabled());
        clear->click();filter->clear();box->findChildren<QListWidget*>().first()->setCurrentRow(2);
        plus->click();assert(minus->isEnabled());plus->click();assert(!plus->isEnabled());
        auto chain=box->findChildren<QListWidget*>().last();
        find("↑")->click();assert(chain->item(0)->data(Qt::UserRole).toInt()==4);
        find("↓")->click();assert(chain->item(0)->data(Qt::UserRole).toInt()==3);
        minus->click();assert(plus->isEnabled());clear->click();assert(!clear->isEnabled());
        auto exitBox=box->findChild<QComboBox*>("chainExit");
        exitBox->setCurrentIndex(exitBox->findData(7));
        filter->setText("Exit");plus->click();
        assert(chain->item(0)->data(Qt::UserRole).toInt()==1);
        exitBox->setCurrentIndex(exitBox->findData(5));assert(!find("OK")->isEnabled());
        exitBox->setCurrentIndex(exitBox->findData(7));assert(find("OK")->isEnabled());
      }
      if(multiple)find("OK")->click();
      else {
        assert(!plus->isVisible());
        auto saved=box->findChild<QListWidget*>("savedServers");
        assert(saved->count()==3);
        assert(saved->item(1)->text().startsWith("Incompatible"));
        assert(saved->item(2)->text().startsWith("Same as exit"));
        box->reject();
      }
    });
    chainButton->click();
    assert((*draft)["hops"].toArray().size()==int(multiple));assert(*chainExit==(multiple?7:0));
    if(multiple){
      (*draft)["standby"]=true;
      QTimer::singleShot(0,this,[=]{
        auto box=qobject_cast<QDialog*>(QApplication::activeModalWidget());assert(box);
        for(auto b:box->findChildren<QPushButton*>())if(b->text()=="OK")assert(!b->isEnabled());
        box->reject();
      });
      chainButton->click();(*draft)["standby"]=false;
    }
#include "../ui/listeners.inc"
    QTimer::singleShot(0,this,[=]{
      auto box=qobject_cast<QDialog*>(QApplication::activeModalWidget());assert(box);
      auto find=[&](S name)->QPushButton*{for(auto b:box->findChildren<QPushButton*>())if(b->text()==name)return b;abort();};
      auto port=box->findChild<QSpinBox*>();assert(port);
      find("⌃")->click();assert(port->value()==2082);
      find("⌄")->click();assert(port->value()==2081);
      port->setValue(1024);assert(!find("⌄")->isEnabled());
      port->setValue(65535);assert(!find("⌃")->isEnabled());
      auto list=box->findChild<QListWidget*>();
      auto filter=box->findChild<QLineEdit*>("serverSearch");
      auto dest=box->findChild<QComboBox*>("destination");
      filter->setText("zzz");find("Add")->click();assert(list->count()==0);
      filter->setText(multiple?"ocean":"exit");assert(dest->currentData().toInt()==(multiple?7:1));
      port->setValue(2080);find("Add")->click();assert(list->count()==0);
      port->setValue(65535);find("Add")->click();assert(list->count()==1);
      find("Add")->click();assert(list->count()==1);
      port->setValue(3333);find("OK")->click();assert(box->isVisible());
      find("Replace")->click();assert(list->item(0)->data(Qt::UserRole).toJsonObject()["port"].toInt()==3333);
      port->setValue(65535);find("Replace")->click();
      find("New")->click();assert(port->value()==2081&&!find("Replace")->isEnabled());
      find("Add")->click();assert(list->count()==2);
      find("New")->click();assert(port->value()==2082);
      list->setCurrentRow(1);find("Remove")->click();assert(list->count()==1);
      if(multiple){
        find("OK")->click();assert(box->isVisible());
        list->item(0)->setCheckState(Qt::Unchecked);
      }
      find("OK")->click();
    });
    localManager->click();
    assert((*draft)["listeners"].toArray().first().toObject()["port"].toInt()==65535);
    auto stored=(*draft)["listeners"].toArray().first().toObject();
    assert(stored["enabled"].toBool()!=multiple);
    assert(stored["server"].toInt()==(multiple?7:1));
    if(!multiple)return;
    (*draft)["hops"]=QJsonArray{};
    for(int id=8;id<=2000;id++){
      rows.append(J{{"id",id},{"name","Node "+S::number(id)},{"kind","trojan"}});
    }
    data["entries"]=rows;
    QTimer::singleShot(0,this,[=]{
      auto box=qobject_cast<QDialog*>(QApplication::activeModalWidget());assert(box);
      auto find=[&](S name)->QPushButton*{for(auto b:box->findChildren<QPushButton*>())if(b->text()==name)return b;abort();};
      auto filter=box->findChild<QLineEdit*>("serverSearch");
      filter->setText("node 2000");find("Add to chain")->click();
      auto chain=box->findChildren<QListWidget*>().last();
      assert(chain->count()==1&&chain->item(0)->data(Qt::UserRole).toInt()==2000);
      filter->clear();
      for(int i=1;i<7;i++)find("Add to chain")->click();
      assert(chain->count()==7&&!find("Add to chain")->isEnabled());
      find("Remove")->click();assert(find("Add to chain")->isEnabled());
      box->reject();
    });
    chainButton->click();
    assert((*draft)["hops"].toArray().isEmpty());
  }
};
int main(int argc,char **argv){QApplication app(argc,argv);Harness w;w.run(false);w.run(true);puts("Multi-Hop UI OK");}
