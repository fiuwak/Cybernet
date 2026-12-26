#include "server_picker.h"
#include <QElapsedTimer>
#include <QRegularExpression>
#include "skin.h"
#include "appdelegate.h"
#include <QSlider>
#include <QFontDatabase>
#include <QScrollBar>
#include <QPointer>
#include <QSettings>
#include <QFileIconProvider>
#include <QDateTime>
#include <QUrl>
#include "icon.h"
#include <QAbstractButton>
#include <QDir>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QListView>
#include <QStyledItemDelegate>
#include <QSet>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QIcon>
#include <QImageReader>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
extern "C" int cybernet_group_member(unsigned int pid);
#include <QSet>
#include "watch.inc"
#include <QMutex>
#include <QStandardPaths>
extern "C" void cybernet_input(const char *,size_t);
static QMutex bridgeLock;
static QList<QByteArray> pending;
static std::function<void(QByteArray)> dispatch;
extern "C" void cybernet_push(const char *data,size_t len) {
 QMutexLocker lock(&bridgeLock);
 QByteArray copy(data,qsizetype(len));
 if(dispatch) dispatch(copy);else pending.push_back(copy);
}
#else
#include <QLocalSocket>
#endif
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QInputDialog>
#include <QTreeWidget>

#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QSizeGrip>
#include <QSpinBox>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QWindow>
#include <cmath>
#include <QDesktopServices>
using J = QJsonObject;
static QSettings windowPrefs(){
#ifdef Q_OS_WIN
  return QSettings(qEnvironmentVariable("LOCALAPPDATA")+"/CyberNet/window.ini",QSettings::IniFormat);
#else
  return QSettings("CyberNet","Window");
#endif
}
using S = QString;
using Fn = std::function<void()>;
#include "cues.h"
#include "window_effects.h"
#include "brand.h"
#include "page_fade.h"
#include "feedback.h"
static bool english = false;
static S trn(const char *ru, const char *en) { return S::fromUtf8(english ? en : ru); }
static QLabel *label(S t, S style = "") {
  auto l = new QLabel(t);
  l->setTextFormat(Qt::PlainText);
  l->setStyleSheet(skin::css(style));
  return l;
}
static QFont fontPx(int px, int weight = 400, bool mono = false) {
#ifdef Q_OS_WIN
  static const auto families=QFontDatabase::families();
  QFont f(mono?(families.contains("Consolas")?"Consolas":"DejaVu Sans Mono"):
    (families.contains("Segoe UI")?"Segoe UI":families.contains("Open Sans")?"Open Sans":"Arial"));
  f.setStyle(QFont::StyleNormal);
#else
  QFont f(mono ? "DejaVu Sans Mono" : "Noto Sans");
#endif
  f.setPixelSize(px);
  f.setWeight(QFont::Weight(weight));
  return f;
}
static QIcon glyph(S name, S color = "#cecece", int size = 24) {
  QPixmap img(size * 2, size * 2);
  img.fill(Qt::transparent);
  QPainter p(&img);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 12., size / 12.);
  p.setPen(QPen(color=="#151515"?skin::c.ink:color=="active"?skin::c.focus:skin::tone(QColor(color)), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  auto line = [&](int a, int b, int c, int d) { p.drawLine(a, b, c, d); };
  if(name=="look"){
    p.drawEllipse(3,3,18,18);p.drawArc(6,6,12,12,90*16,180*16);line(12,4,12,20);
  }
  if(name=="off"||name=="fail"){
    p.drawEllipse(3,3,18,18);
    if(name=="off")line(6,18,18,6);else{line(12,7,12,13);line(12,16,12,17);}
  }
  if (name == "shield") {
    QPainterPath path;
    path.moveTo(12, 2);
    path.lineTo(21, 5.5);
    path.lineTo(20, 14);
    path.quadTo(19, 18.5, 12, 22);
    path.quadTo(5, 18.5, 4, 14);
    path.lineTo(3, 5.5);
    path.closeSubpath();
    p.drawPath(path);
    line(9, 12, 11, 14);
    line(11, 14, 15, 10);
  }
  if (name == "servers") {
    for (int y : {3, 14}) {
      p.drawRoundedRect(2, y, 20, 7, 2, 2);
      line(6, y + 3, 7, y + 3);
      line(16, y + 3, 18, y + 3);
    }
  }
  if (name == "settings") {
    p.drawEllipse(4, 4, 16, 16);
    p.drawEllipse(9, 9, 6, 6);
    p.translate(12, 12);
    for (int i = 0; i < 8; i++) {
      line(0, 8, 0, 10);
      p.rotate(45);
    }
  }
  if (name == "lock") {
    p.drawRoundedRect(4, 10, 16, 11, 3, 3);
    p.drawArc(7, 3, 10, 14, 0, 180 * 16);
    line(12, 14, 12, 17);
  }
  if (name == "plus") {
    line(5, 12, 19, 12);
    line(12, 5, 12, 19);
  }
  if (name == "globe") {
    p.drawEllipse(2, 2, 20, 20);
    p.drawEllipse(8, 2, 8, 20);
    line(2, 12, 22, 12);
  }
  if (name == "arrow") {
    line(9, 7, 14, 12);
    line(14, 12, 9, 17);
  }
  if (name == "down" || name == "up") {
    if (name == "up") {
      p.translate(24, 24);
      p.rotate(180);
    }
    line(12, 3, 12, 20);
    line(6, 14, 12, 20);
    line(18, 14, 12, 20);
  }
  if (name == "clock") {
    p.drawEllipse(2, 2, 20, 20);
    line(12, 6, 12, 12);
    line(12, 12, 16, 14);
  }
  if (name == "minus") {
    line(5, 12, 19, 12);
  }
  if (name == "close") {
    line(6, 6, 18, 18);
    line(6, 18, 18, 6);
  }
  if (name == "expand") {
    p.drawRoundedRect(5, 5, 14, 14, 2, 2);
  }
  if (name == "signal") {
    for (int i = 0; i < 4; i++) {
      line(4 + 5 * i, 19, 4 + 5 * i, 16 - i * 4);
    }
  }
  if (name == "compact") {
    line(5, 5, 5, 10);
    line(5, 10, 10, 10);
    line(19, 19, 19, 14);
    line(19, 14, 14, 14);
  }
  if (name == "more") {
    for (int i : {5, 12, 19})
      p.drawPoint(i, 12);
  }
  p.end();
  img.setDevicePixelRatio(2);
  return QIcon(img);
}
static QPushButton *button(S t, Fn fn, S type = "", S icon = "") {
  auto b = new MagneticButton(t);
  b->setCursor(Qt::PointingHandCursor);
  b->setObjectName(type);
  if (!icon.isEmpty()) {
    b->setIcon(glyph(icon, type == "primary" ? "#151515" : "#dedede"));
    b->setIconSize(QSize(19, 19));
  }
  QObject::connect(b, &QPushButton::clicked, b, fn);
  return b;
}
static S bytes(double b) {
  int i = 0;
  while (b >= 1024 && i < 4) {
    i++;
    b /= 1024;
  }
  return S::number(b, 'f', i ? 1 : 0) + " " +
         (english ? QStringList{"B", "KiB", "MiB", "GiB", "TiB"}
                  : QStringList{"Б", "КиБ", "МиБ", "ГиБ", "ТиБ"})[i];
}
static S duration(int secs) {
  return S("%1:%2:%3")
      .arg(secs / 3600, 2, 10, QChar('0'))
      .arg(secs / 60 % 60, 2, 10, QChar('0'))
      .arg(secs % 60, 2, 10, QChar('0'));
}
static S ping(J e) {
  int p = e["ping"].toInt(-2);
  if(p==-4)return "…";
  if(p==-3)return trn("Недоступно","Unavailable");
  return p == -2 ? "—" : p < 0 ? trn("Нет ответа", "No reply") : S::number(p) + trn(" мс", " ms");
}
static S title(J e) {
  return e["name"].toString() + (e["country"].toString().isEmpty() ? "" : "  ·  " + e["country"].toString());
}
static S protocol(J e) { return e["kind"].toString().toUpper(); }
#include "scene.h"
class Server : public QAbstractButton, public MagneticSurface {
public:
  J e;
  Server() {
    setFixedHeight(82);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);setAccessibleName("Server");
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(hasFocus()?skin::c.focus:underMouse()?skin::c.focus:skin::c.border);
    p.setBrush(underMouse()?skin::c.hover:skin::c.panel);
    p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 19, 19);
    p.setPen(Qt::NoPen);
    p.setBrush(skin::tone(QColor("#303030")));
    p.save();p.translate(4*pull.x(),3*pull.y());
    p.drawEllipse(19, 17, 48, 48);
    glyph("globe","active").paint(&p, 31, 29, 24, 24);
    p.restore();
    p.setPen(skin::tone(QColor("#999")));
    p.setFont(fontPx(12));
    auto meta=e.isEmpty()?trn("Сервер","Server"):protocol(e)+"   /   "+
      (e["label"].toString().isEmpty()?trn("Личные","Personal"):e["label"].toString());
    p.drawText(84,31,p.fontMetrics().elidedText(meta,Qt::ElideRight,width()-245));
    p.setPen(skin::tone(QColor("#eee")));
    p.setFont(fontPx(17, 600));
    p.drawText(84, 56,
               p.fontMetrics().elidedText(e.isEmpty() ? trn("Добавить сервер", "Add a server") : title(e),
                                          Qt::ElideRight, width() - (e.isEmpty() ? 140 : 245)));
    if (!e.isEmpty()) {
      glyph("signal").paint(&p, width() - 153, 32, 18, 18);
      p.setFont(fontPx(13, 500, true));
      p.drawText(QRect(width() - 132, 20, 83, 42), Qt::AlignCenter, ping(e));
    }
    glyph("arrow").paint(&p, width() - 44, 29, 24, 24);
  }
};
class Metrics : public QWidget {
public:
  J m;
  Metrics() { setFixedHeight(102); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(skin::tone(QColor("#151515")));
    p.setPen(skin::tone(QColor("#292929")));
    p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 19, 19);
    int col = width() / 3;
    for (int i = 0; i < 3; i++) {
      int x = i * col + qMin(28, col / 8);
      if (i) {
        p.setPen(skin::tone(QColor("#333")));
        p.drawLine(i * col, 22, i * col, 80);
      }
      glyph(QStringList{"down", "up", "clock"}[i], "#aaa").paint(&p, x, 14, 17, 17);
      p.setFont(fontPx(13));
      p.setPen(skin::tone(QColor("#aaa")));
      p.drawText(
          x + 24, 28,
          QStringList{trn("Загрузка", "Download"), trn("Отдача", "Upload"), trn("Сеанс", "Session")}[i]);
      p.setFont(fontPx(col > 200 ? 21 : 17, 500, true));
      p.setPen(skin::tone(QColor("#e8e8e8")));
      S value = i == 2 ? duration(m.value("seconds").toInt())
                       : bytes(m.value(i ? "tx" : "rx").toDouble()) + trn("/с", "/s");
      p.drawText(x, 59, m.isEmpty() ? "—" : value);
      p.setFont(fontPx(12));
      p.setPen(skin::tone(QColor("#999")));
      p.drawText(x, 83,
                 i == 2 ? trn("Время подключения", "Elapsed time")
                        : trn("Всего  ", "Total  ") +
                              (m.isEmpty() ? "—" : bytes(m.value(i ? "up" : "down").toDouble())));
    }
  }
};
#include "theme.qss.inc"
// Let Qt handle keyboard navigation, the model and accessibility.
class Choice final : public QComboBox {
  bool down = false;
public:
  Choice() {
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    auto menu = new QListView;
    menu->setMouseTracking(true);
    menu->setUniformItemSizes(true);
    menu->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setView(menu);
    menu->installEventFilter(this);
    auto popup=menu->window();
    if (popup!=window()) {
      popup->setObjectName("choicePopup");
      popup->setStyleSheet(skin::css("#choicePopup{background:#202020;border:none;padding:0;}"));
      auto colors=popup->palette();
      colors.setColor(QPalette::Window,skin::tone(QColor("#202020")));
      colors.setColor(QPalette::Base,skin::tone(QColor("#202020")));
      popup->setPalette(colors);
    }
    setItemDelegate(new QStyledItemDelegate(menu));
    setMaxVisibleItems(8);
    setMinimumHeight(42);
  }
  QSize sizeHint() const override {
    auto base=QComboBox::sizeHint();
    return {base.width()+18, qMax(42,base.height())};
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (event->type()==QEvent::Hide || event->type()==QEvent::Show) {
      down=false;
      update();
    }
    return QComboBox::eventFilter(obj,event);
  }
  void showPopup() override {
    QComboBox::showPopup();
    auto popup=view()->window();
    if (popup!=window() && popup->isVisible()) {
      QPainterPath outline;
      outline.addRoundedRect(QRectF(popup->rect()),12,12);
      popup->setMask(QRegion(outline.toFillPolygon().toPolygon()));
    }
    update();
  }
  void mousePressEvent(QMouseEvent *e) override {
    down=e->button()==Qt::LeftButton;
    update();
    QComboBox::mousePressEvent(e);
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    down=false;
    update();
    QComboBox::mouseReleaseEvent(e);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled()) p.setOpacity(.48);
    const bool expanded=view()->isVisible();
    bool focus=expanded || hasFocus();
    p.setPen(QPen(focus?skin::c.focus:underMouse()?skin::c.muted:skin::c.border,focus?1.5:1));
    p.setBrush(expanded?skin::c.selected:underMouse()?skin::c.hover:skin::c.field);
    p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),14,14);
    const int space=qMax(0,width()-60);
    p.setPen(skin::tone(QColor("#e8e8e8")));
    p.drawText(QRect(14,0,space,height()),Qt::AlignVCenter|Qt::AlignLeft,
               fontMetrics().elidedText(currentText(),Qt::ElideRight,space));
    p.translate(width()-22,height()/2.);
    p.setPen(Qt::NoPen);
    p.setBrush(down||expanded?skin::c.hover:skin::c.border);
    p.drawRoundedRect(QRectF(-15,-14,30,28),10,10);
    if(expanded) p.rotate(180);
    p.setPen(QPen(skin::tone(QColor("#ededed")),1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    QPainterPath chevron;
    chevron.moveTo(-5,-2.5);
    chevron.lineTo(0,2.5);
    chevron.lineTo(5,-2.5);
    p.setBrush(Qt::NoBrush);
    p.drawPath(chevron);
  }
};

class Toggle : public QAbstractButton, public MagneticSurface {
public:
  Toggle(bool value) {
    setCheckable(true);
    setChecked(value);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(48, 30);
    setFocusPolicy(Qt::StrongFocus);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if(!isEnabled())p.setOpacity(.48);
    bool v = isChecked();
    p.setPen(QPen(hasFocus()?skin::c.text:v?skin::c.accent:skin::c.muted, 1.5));
    p.setBrush(v?skin::c.accent:skin::c.field);
    p.drawRoundedRect(1, 2, 46, 26, 13, 13);
    p.setPen(Qt::NoPen);
    p.setBrush(v?skin::c.ink:skin::c.muted);
    p.translate(1.6*pull.x(),1.1*pull.y());
    p.drawEllipse(v ? 24 : 7, v ? 5 : 7, v ? 20 : 16, v ? 20 : 16);
  }
};
#include "cards.h"
#include "chain_painter.h"
#include "traffic.h"
class Window : public QWidget {
#ifndef Q_OS_WIN
  QLocalSocket io;
#endif
  QSystemTrayIcon tray;
  QMenu trayMenu;
#include "quick.inc"
#include "keys.inc"
  std::function<void(J)> monitorRows,blockRows;
  bool dnsLocal=false; QPointer<QPushButton> dnsButton;
  J data, prefs, chosen, stats;
  S state = "Disconnected", ip, filter, group;
  bool first = true, small = false, onlyFav = false, sortPing = false;
  QWidget *body = nullptr;
  QLabel *toast = nullptr;
  QTimer timer;
  QTimer expiry;
  QHash<S,qint64> warned;
  void checkExpiry(){
    expiry.stop();
    const auto now=QDateTime::currentSecsSinceEpoch();
    const auto cards=data["cards"].toObject();
    qint64 delay=0;int soon=0,ended=0;
    for(auto i=cards.begin();i!=cards.end();++i){
      auto end=i.value().toObject()["usage"].toObject()["expire"].toInteger();
      if(!end)continue;
      auto left=end-now;
      if(left<=3*86400){
        auto key=left<=0?-end:end;
        if(warned.value(i.key())!=key){warned[i.key()]=key;if(left<=0)ended++;else soon++;}
      }
      if(left>0){auto sec=left>3*86400?left-3*86400:left;delay=delay?qMin(delay,sec):sec;}
    }
    if(delay)expiry.start(int(qMin<qint64>(delay,86400)*1000));
    if(soon||ended){
      S msg=trn("Подписки · истекли %1 · истекают за 3 дня %2","Subscriptions · expired %1 · expiring within 3 days %2").arg(ended).arg(soon);
      if(tray.isVisible()&&!isVisible())tray.showMessage("CyberNet",msg);else note(msg);
    }
  }
  S failedImport;
  int page = 0, editId = 0;
  QSize normalSize = {1020, 760};
  Landscape *hero = nullptr;
  Server *server = nullptr;
  Metrics *metrics = nullptr;
  bool ipPending=false;
  QPushButton *ipbtn = nullptr;
  CardView *list=nullptr;
  QPushButton *batchTest=nullptr, *singleTest=nullptr;
  bool expanded=false;
  S batchCaption() const {
    return data["testing"].toBool()?trn("Стоп · %1/%2","Stop · %1/%2").arg(data["done"].toInt()).arg(data["total"].toInt()):trn("Пинг · все серверы","Ping · all servers");
  }
  QWidget *toolsBox=nullptr;
  QSet<S> full;
  QLabel *rowCount = nullptr;
  int selected() const { return data["selected"].toInt(); }
  bool locked() const { return data["vault"].toString() != "saved"; }
  bool active() const { return state != "Disconnected" && state != "Error"; }
  void send(S action, J args = {}) {
    args["action"] = action;
#ifdef Q_OS_WIN
    auto bytes=QJsonDocument(args).toJson(QJsonDocument::Compact);
    cybernet_input(bytes.constData(),size_t(bytes.size()));
#else
    io.write(QJsonDocument(args).toJson(QJsonDocument::Compact) + "\n");
    io.flush();
#endif
  }
  void note(S msg) {
    toast->setText(msg);
    toast->setFixedWidth(
        qMin(width() - 36, qMin(640, qMax(180, toast->fontMetrics().horizontalAdvance(msg) + 50))));
    toast->setFixedHeight(toast->heightForWidth(toast->width()) > 0 ? toast->heightForWidth(toast->width()) : toast->sizeHint().height());
    toast->move((width() - toast->width()) / 2, height() - toast->height() - 25);
    toast->raise();
    toast->show();
    timer.start(3500);
  }
  bool confirmDevice(const S &host) {
    if (host.isEmpty()) return false;
    return ask(trn("Передавать ID устройства при каждом обновлении подписки на ",
                   "Send a device ID on every subscription request to ") + host +
               trn("?\n\nПровайдер получит постоянный ID для этого сайта, название ОС и тип устройства. "
                   "Серийный номер не передаётся. Это может занять место в лимите устройств.",
                   "?\n\nThe provider receives a stable ID for this site, OS name and device type. "
                   "No hardware serial is shared. This may use a device slot."));
  }
  void deviceFeed(S group, bool enable) {
    if (!enable || confirmDevice(data["hosts"].toObject().value(group).toString()))
      send("device_feed", {{"group", group}, {"enabled", enable}});
  }
  S messageFor(S k) const {
    const QMap<S, S> m = {
        {"dns_stop",trn("Сначала остановите DNS без VPN в настройках.","Stop standalone DNS first.")},
        {"dns_local",trn("Проверьте порт 5354, блокировщик, DoH/DoT/DoQ и отключите WFP.","Check port 5354, ad blocker, DoH/DoT/DoQ and disable WFP.")},
        {"target",trn("Сервер или группа недоступны. Проверьте правила.","Route target unavailable. Check rules.")},
        {"filter_missing",trn("База не готова. Дождитесь загрузки или отключите списки.","Database unavailable. Wait for download or disable lists.")},
        {"filter_start",trn("Загрузка фильтров…","Downloading filters…")},
        {"filter_fail",trn("Не все списки обновлены. Проверьте даты в каталоге.","Some lists failed. Check catalog dates.")},
        {"filter_none",trn("Включите фильтры и сохраните выбор.","Enable lists and apply settings.")},
        {"filter_ok",trn("База обновлена. Применится при подключении.","Filters updated. Applies at next connection.")},
        {"dns_config",trn("FakeIP требует TUN и подсети 198.18.0.0/15. Защищённый DNS требует HTTPS, TLS или QUIC.","FakeIP requires TUN and a subnet of 198.18.0.0/15. Secure DNS requires HTTPS, TLS or QUIC.")},
        {"device_required", trn("Провайдер не выдал серверы. Попробуйте «ID устройства» при импорте или в меню подписки.",
                                "No servers returned. Try Device ID during import or in the subscription menu.")},
        {"device_limit", trn("Достигнут лимит устройств. Проверьте устройства в кабинете провайдера.",
                              "Device limit reached. Manage your devices with your provider.")},
        {"device_refused", trn("Провайдер отклонил CyberNet даже с ID. Запросите у него доступ для CyberNet или ссылку VLESS.",
                                "Provider rejected CyberNet even with an ID. Ask for CyberNet access or a VLESS link.")},
        {"snapshot_fail",trn("Изменения сохранены, но не удалось обновить архив копий.","Changes saved, but backup rotation failed.")},
        {"portable",trn("Проверьте пароль и целостность файла HNP.","Check the HNP file and password.")},
        {"new_file",trn("Выберите новое имя файла в доступной папке.","Choose a new file name in a writable folder.")},
        {"pass_length",trn("Пароль копии должен содержать минимум 12 символов.","Use at least 12 characters for the backup password.")},
        {"transfer_busy",trn("Остановите VPN, таймеры, локальный DNS и дождитесь завершения проверок и загрузок.","Stop VPN, timers and local DNS. Wait for checks and downloads.")},
        {"backup",trn("Нет доступной копии для этого хранилища.","No valid backup for this vault.")},
        {"sites",trn("Проверьте список сайтов и отключите Kill Switch для разделения.","Check site list and disable Kill Switch for split routing.")},
        {"app_mode",trn("Добавьте приложение и включите TUN без Kill Switch.","Select apps and enable TUN without Kill Switch.")},
        {"guard_legacy",trn("VPN не запущен. Прежний Kill Switch недоступен. Проверьте настройки.","VPN not started. Legacy Kill Switch unavailable. Check settings.")},
        {"guard",trn("WFP недоступна. Защита не включена.","WFP failed. Protection not enabled.")},
        {"watch_config",trn("Выберите локальный EXE для автоматизации или выключите её.","Choose a local EXE for automation or disable it.")},
        {"watch_on",trn("VPN запущен по правилу приложения.","App rule started VPN.")},
        {"watch_off",trn("Приложения закрыты. VPN отключён.","Watched apps closed. VPN disconnected.")},
        {"filter_unavailable",trn("Нужен VPN с активными фильтрами. Проверьте состояние ядра.","Requires VPN with active filters. Check core status.")},
        {"filter_retry",trn("Возобновление фильтра не подтверждено. Повтор через 30 с.","Filter resume unconfirmed. Retrying in 30 s.")},
        {"rule_saved",trn("Сохранено. Перезапустите VPN или локальный DNS для применения.","Saved. Restart VPN or local DNS to apply.")},
        {"blocked_ports",trn("Укажите номера портов от 1 до 65535.","Enter port numbers from 1 to 65535.")},
        {"dns_records",trn("Используйте формат домен=IP, записи разделите пробелами.","Use domain=IP pairs separated by spaces.")},
        {"listener",trn("Проверьте сервер, порт и авторизацию локального прокси.","Check local proxy server, port and credentials.")},
        {"listener_conflict",trn("Дополнительные прокси несовместимы с Multi-Hop и Kill Switch.","Extra proxies cannot run with Multi-Hop or Kill Switch.")},
        {"chain",trn("Проверьте узлы и выход Multi-Hop. Повторы, WireGuard, TUIC и Hysteria2 недоступны.","Check Multi-Hop nodes and exit. No duplicates, WireGuard, TUIC or Hysteria2.")},
        {"chain_conflict",trn("Для Multi-Hop отключите автопереключение, WFP, разделение и обход VPN.","Disable automatic switching, WFP, splitting and bypass for Multi-Hop.")},
        {"no_standby",trn("Нет подходящих избранных резервов в этой группе.","No eligible favorites in this group.")},
        {"resume_cancel",trn("Автовозобновление отменено.","Auto-resume cancelled.")},
        {"timer_stop",trn("VPN отключён по таймеру.","VPN disconnected by timer.")},
        {"timer_conflict",trn("Таймер недоступен с WFP, локальным DNS или при переподключении.","Timer unavailable with WFP, local DNS or while reconnecting.")},
        {"guard_ip",trn("Для WFP нужен числовой IP сервера.","WFP requires a numeric server address.")},
        {"guard_settings",trn("WFP требует Windows, TUN, Strict Route и удалённый DNS без прямых маршрутов.","WFP needs Windows, strict TUN, remote DNS and no bypass.")},
        {"policy",trn("Проверьте домены, формат списка и условия маршрутов.","Check filter domains, list syntax and route conditions.")},
        {"conflict",trn("Повтор условия или правило процесса без TUN.","Duplicate condition or process rule without TUN.")},
        {"busy",trn("Дождитесь окончания проверки.", "Wait for the current operation to finish.")},
        {"format", trn("Проверьте формат, адрес, порт и обязательные поля.",
                       "Check the format, host, port and required fields.")},
        {"unsupported", trn("Неподдерживаемый протокол, транспорт или небезопасный параметр.",
                            "Unsupported protocol, transport or insecure option.")},
        {"unlock",trn("Старый пароль не подошёл или файл повреждён. Исходный файл сохранён.","Incorrect old password or damaged file. Original preserved.")},
        {"duplicate_url",trn("Этот URL уже используется другой подпиской.","This URL belongs to another subscription.")},
        {"storage", trn("Не удалось сохранить. Проверьте связку ключей и права доступа.",
                        "Save failed. Check the keyring and permissions.")},
        {"port", trn("Локальный порт занят. Выберите другой в настройках.",
                     "Local port is in use. Change it in settings.")},
        {"missing", trn("Не найден sing-box в PATH. Установите версию 1.14.9.",
                        "Missing sing-box in PATH. Install 1.14.9.")},
        {"tun", trn("TUN не запущен. Проверьте права, драйвер и конфликты адаптеров. Режим не изменён.",
                    "TUN failed. Check network adapter privileges.")},
        {"invalid", trn("Ядро отклонило конфигурацию. Проверьте поля и версию sing-box.",
                        "Core rejected configuration. Check fields and sing-box version.")},
        {"active", trn("Сначала отключитесь и дождитесь завершения обновления.",
                       "Disconnect first and wait for any refresh to finish.")},
        {"duplicate", trn("Нет новых серверов или найден дубликат.", "No new servers or duplicate profile.")},
        {"cancelled", trn("Проверка остановлена", "Test stopped")},
        {"done", trn("Готово", "Done")},
        {"measure", trn("Сначала измерьте задержку.", "Measure latency first.")},
        {"ip_curl",trn("Не удалось запустить системный curl.","Could not start system curl.")},
        {"ip_timeout",trn("Сервис проверки IP не ответил вовремя.","IP check timed out.")},
        {"ip_proxy",trn("Не удалось подключиться через VPN. Проверьте сервер.","VPN proxy connection failed. Check the server.")},
        {"ip_handshake",trn("Сбой рукопожатия TLS (35). Попробуйте другой VPN-сервер.","TLS handshake failed (35). Try another VPN server.")},
        {"ip_revocation",trn("Windows не смогла проверить отзыв сертификата.","Windows could not check certificate revocation.")},
        {"ip_revoked",trn("Сертификат отозван. Соединение отклонено.","Certificate revoked. Connection rejected.")},
        {"ip_date",trn("Сертификат вне срока действия. Проверьте часы Windows.","Certificate outside validity period. Check system time.")},
        {"ip_name",trn("Имя в сертификате не совпадает с адресом сервиса.","Certificate hostname mismatch.")},
        {"ip_trust",trn("Система не доверяет издателю сертификата.","Untrusted certificate issuer.")},
        {"ip_cert",trn("Проверка сертификата не пройдена.","Certificate validation failed.")},
        {"ip_ca",trn("Не удалось прочитать корневые сертификаты.","Could not read CA certificates.")},
        {"ip_ocsp",trn("Не удалось подтвердить статус сертификата.","Certificate status check failed.")},
        {"ip_http",trn("Сервис проверки IP отклонил запрос.","IP service rejected the request.")},
        {"ip_invalid",trn("В ответе сервиса нет корректного IP.","IP service returned an invalid address.")},
        {"ip_network",trn("Сервисы проверки IP недоступны через этот сервер.","IP services unavailable via this server.")},
        {"fetch",
         trn("Ошибка HTTPS. Проверьте адрес и соединение.", "HTTPS failed. Check the URL and connection.")},
        {"group",trn("Укажите уникальное имя до 80 символов.", "Choose a unique name up to 80 characters.")},
        {"url", trn("Нужна прямая HTTPS-ссылка на подписку.", "Enter a direct HTTPS subscription URL.")},
        {"proxy",
         trn("Не удалось включить прокси ОС. Отключите текущий системный прокси и его авторизацию.",
             "OS proxy failed. Turn off the existing system proxy and authentication.")},
        {"settings", trn("Проверьте DNS, правила, User-Agent и диапазоны значений.",
                         "Check DNS, rules, User-Agent and values.")},
        {"tcp", trn("Нет доступных серверов для проверки.", "No servers available for testing.")},
        {"size", trn("Проверьте размер данных. Лимит загрузки 2 МиБ.", "Check input size. Download limit is 2 MiB.")},
        {"tun_permission",trn("Для TUN нужны права на создание адаптера. Проверьте разрешения Windows. Режим не изменён.",
                             "TUN requires adapter privileges. Check Windows permissions. Mode unchanged.")},
        {"stopped", trn("Ядро остановлено. Проверьте сеть и подключитесь заново.",
                        "Core exited. Check network and reconnect.")},
        {"loop", trn("Адрес сервера совпадает с локальным прокси.", "Server points to the local proxy.")}};
    return m.value(k, trn("Не удалось выполнить действие. Проверьте настройки ядра.",
                                "Operation failed. Check core settings."));
  }
  void info(S k) {
    S message=messageFor(k);
    if (!failedImport.isEmpty()) {
      message = failedImport + "\n" + message;
      failedImport.clear();
    }
    if (k.startsWith("device_") || k.startsWith("tun")) {
      auto dlg = new QMessageBox(QMessageBox::Information, "CyberNet", "", QMessageBox::Ok, this);
      dlg->setTextFormat(Qt::PlainText);
      dlg->setText(message);
      dlg->setAttribute(Qt::WA_DeleteOnClose);
      dlg->open();
      return;
    }
    note(message);
  }
  void updateHome() {
    if (!hero)
      return;
    auto on = state == "Connected";
    hero->power->state = state;
    hero->power->update();
    S msg = trn("Отключено", "Disconnected");
    if (on)
      msg =
          prefs["tun"].toBool() ? trn("TUN запущен", "TUN running") : trn("Прокси запущен", "Proxy running");
    else if (state == "Connecting")
      msg = trn("Подключение…", "Connecting…");
    else if (state == "Disconnecting")
      msg = trn("Отключение…", "Disconnecting…");
    else if (state == "Reconnecting")
      msg = trn("Переподключение…", "Reconnecting…");
    else if(state=="Protected")msg=trn("WFP активен · нажмите для снятия","WFP active · click to release");
    else if (state == "Error")
      msg = trn("Ошибка подключения", "Connection error");
    if(resumeLater&&!on)msg=timerText();
    hero->state->setText(msg);
    hero->state->setStyleSheet("color:"+(state=="Error"?skin::c.bad:skin::c.text).name());
    auto symbol=state=="Error"?"fail":on&&!ip.isEmpty()?"shield":state=="Disconnected"?"off":"clock";
    hero->icon->setPixmap(glyph(symbol,"active").pixmap(23,23));
    hero->hint->setText(
        on ? (ip.isEmpty() ? trn("Выход в интернет не проверен", "Internet access unverified")
                           : trn("HTTPS через VPN проверен", "VPN HTTPS verified"))
        : active()         ? trn("Нажмите для отмены", "Press to cancel")
        : !selected() ? trn("Добавьте сервер для подключения", "Add a server to connect")
                           : trn("Нажмите для подключения", "Press to connect"));
    if (!active() && !chosen["notice"].toString().isEmpty()) {
      hero->icon->setPixmap(glyph("fail","#dc9999").pixmap(23,23));
      hero->state->setText(trn("Подписка недоступна", "Subscription unavailable"));
      hero->state->setStyleSheet("color:"+skin::c.bad.name());
      hero->hint->setText(data["refreshing"].toBool() ? trn("Обновление…","Refreshing…") :
          trn("Нажмите, чтобы проверить подписку", "Press to check subscription"));
    }
    if(!prefs["hops"].toArray().isEmpty())hero->hint->setText(hero->hint->text()+" · Multi-Hop ×"+S::number(1+prefs["hops"].toArray().size()));
    if(deadlineAt)hero->hint->setText(resumeLater?trn("Нажмите для возобновления","Press to resume"):timerText());
    if(on && stats["pool_id"].toInt()>0){
      for(auto e:data["entries"].toArray())if(e.toObject()["id"]==stats["pool_id"]){
        auto name=e.toObject()["name"].toString();
        hero->hint->setText((deadlineAt?timerText()+"  ·  ":S())+trn("Авто · ","Auto · ")+QFontMetrics(font()).elidedText(name,Qt::ElideRight,260));break;
      }
    }
    metrics->m = stats;
    metrics->update();
    ipbtn->setEnabled(on && !ipPending);
    ipbtn->setText(ipPending?trn("Проверка…","Checking…"):ip.isEmpty() ? (on ? trn("Проверить IP и DNS", "Check IP & DNS") : "IP  —") : ip);
  }
  S chooseSection(bool reset){
    QStringList names{reset?trn("Все настройки","All settings"):trn("Всё, включая подписки","Everything including subscriptions"),"DNS",trn("Блокировщик","Ad blocker"),trn("Разделение трафика приложений и сайтов","Application and site splitting"),trn("Оформление","Appearance"),trn("Автоматизация по приложениям","App automation")};
    bool ok=false;
    const auto name=QInputDialog::getItem(this,"CyberNet",reset?trn("Что сбросить?","Reset which section?"):trn("Что восстановить?","Restore which section?"),names,0,false,&ok);
    if(!ok||!names.contains(name))return {};
    return QStringList{"all","dns","filter","split","appearance","automation"}.at(names.indexOf(name));
  }
  qint64 qrId=0;
  std::function<void(S)> qrResult;
  void receive(J v) {
    if(v["event"]=="qr"){
      if(qrResult&&v["request"].toInteger()==qrId)qrResult(v["text"].toString());
      return;
    }
    S ev = v["event"].toString();
    if(ev=="schedule_vpn"){deadlineAt=v["when"].toInteger();resumeLater=v["resume"].toBool();updateHome();return;}
    if(ev=="local_dns"){dnsLocal=v["on"].toBool();if(dnsButton)dnsButton->setText(dnsLocal?trn("Остановить","Stop"):trn("Запустить","Start"));note(dnsLocal?"DNS · 127.0.0.1:5354":trn("DNS остановлен","DNS stopped"));return;}
    if(ev=="filters"){data["filters"]=v["filters"];return;}
    if(ev=="filter_pause"){
      filterUntil=v["until"].toInteger();
      if(filterPauseButton)filterPauseButton->setText(filterText());
      note(filterUntil?filterText():trn("Фильтрация возобновлена","Filtering resumed"));return;
    }
    if(ev=="snapshots"){
      QStringList dates;auto days=v["days"].toArray();
      for(auto day:days)dates<<QDate(1970,1,1).addDays(day.toInteger()).toString(Qt::ISODate);
      if(dates.isEmpty()){note(trn("Ежедневных копий пока нет","No daily snapshots yet"));return;}
      bool ok=false;
      auto date=QInputDialog::getItem(this,"CyberNet",trn("Дата копии по UTC","Backup date UTC"),dates,0,false,&ok);
      if(ok&&dates.contains(date)&&ask(trn("Заменить текущие настройки и подписки копией за ","Replace settings and subscriptions with backup from ")+date+"?"))
        send("restore_day",{{"id",days.at(dates.indexOf(date))}});
      return;
    }
    if(ev=="preview"){
      const auto section=chooseSection(false);
      if(section.isEmpty()){send("portable_decide",{{"apply",false}});return;}
      auto question=trn("Серверов: %1 · Подписок: %2 · Профилей: %3","Servers: %1 · Subscriptions: %2 · Profiles: %3").arg(v["servers"].toInt()).arg(v["subscriptions"].toInt()).arg(v["profiles"].toInt());
      if(v["auto"].toBool())question+=trn("\nВключено автоподключение.","\nAutomatic connection enabled.");
      if(v["direct"].toBool())question+=trn("\nОсновной маршрут прямой.","\nDefault route is direct.");
      if(section=="all")question+=trn("\nБудут заменены текущие серверы, правила и настройки. Подписки и фильтры могут обращаться к сети. Восстановить доверенную копию?","\nReplace servers, rules and settings? Subscriptions and filters can access the network. Only restore trusted backups.");
      else question+=trn("\nЗаменить только выбранный раздел? Текущие серверы и подписки сохранятся. Используйте только доверенную копию.","\nReplace only the selected section? Existing servers and subscriptions will be kept. Use only a trusted backup.");
      send("portable_decide",{{"apply",ask(question)},{"section",section}});return;
    }
#include "journal.inc"
#include "monitor.inc"
    if(ev=="pong"){
      data["done"]=v["done"];
      if(batchTest)batchTest->setText(batchCaption());
      int i=v["index"].toInt(-1);
      auto entries=data["entries"].toArray();
      if(i<0 || i>=entries.size())return;
      auto e=entries.at(i).toObject();
      if(e["id"]!=v["id"])return;
      e["ping"]=v["ping"];
      entries.replace(i,e);
      data["entries"]=entries;
      if(list){
        list->cards->entries=entries;
        list->viewport()->update();
      }
      if(selected()==v["id"].toInt()){
        chosen["ping"]=v["ping"];
        if(server){server->e=chosen;server->update();}
      }
      return;
    }
    if (ev=="fold" || ev=="full"){
      S id=v["group"].toString();
      bool showAll=ev=="full";
      if(showAll){if(v["value"].toBool())full.insert(id);else full.remove(id);}
      if(id.isEmpty())data[showAll?"manualFull":"manualCollapsed"]=v["value"];
      else {
        auto cards=data["cards"].toObject();
        auto card=cards.value(id).toObject();
        card[showAll?"full":"collapsed"]=v["value"];
        cards[id]=card;data["cards"]=cards;
      }
      if(list)fill();
      return;
    }
    if (ev == "imported") {
      S msg=trn("Добавлено %1   ·   Обновлено %2   ·   Дубликатов %3   ·   Ошибок %4",
                "Added %1   ·   Updated %2   ·   Duplicates %3   ·   Errors %4")
            .arg(v["added"].toInt()).arg(v["updated"].toInt()).arg(v["duplicates"].toInt()).arg(v["errors"].toInt());
      if(!v["group"].toString().isEmpty()) msg=v["group"].toString()+"  —  "+msg;
      // An entirely rejected batch is immediately followed by its error reason.
      if (v["added"].toInt() == 0 && v["updated"].toInt() == 0 &&
          v["duplicates"].toInt() == 0 && v["errors"].toInt() > 0) {
        failedImport = msg;
        return;
      }
      note(msg);
      timer.start(6500);
      return;
    }
    if (ev == "applied") {
      page = 0;
      render();
      return;
    }
    if (ev == "data") {
      int oldScroll=list?list->verticalScrollBar()->value():0;
      // Probe snapshots change latency only. Keep the viewport, selection and focus alive.
      bool probeUpdate=list && page==1 && data["testing"]!=v["testing"] &&
                       data["entries"].toArray().size()==v["entries"].toArray().size();
      bool presetsChanged=data["presets"]!=v["presets"];
      J old = prefs;
      data = v;
      prefs = data["prefs"].toObject();
      state = data["state"].toString();
      english = prefs["en"].toBool();
      chosen = {};
      for (auto item : data["entries"].toArray()) {
        J e = item.toObject();
        if (e["id"].toInt() == selected())
          chosen = e;
      }
      chosen["label"]=data["cards"].toObject().value(chosen["group"].toString()).toObject().value("name").toString(chosen["manual"].toString());
      full.clear();
      if(data["manualFull"].toBool())full.insert("");
      for(auto key:data["feeds"].toArray()){
        if(data["cards"].toObject().value(key.toString()).toObject()["full"].toBool())full.insert(key.toString());
      }
      if (first || old["compact"] != prefs["compact"])
        small = prefs["compact"].toBool();
      if (first || old != prefs || presetsChanged) {
        if(first){
          auto local=windowPrefs();
          skin::opt.read(local,prefs["animations"].toBool(true));skin::c.refresh();
          qApp->setStyleSheet(::style());
        }
        traffic.history(prefs["stats"].toBool()&&prefs["history_enabled"].toBool());
        tray.setVisible(prefs["tray"].toBool() && QSystemTrayIcon::isSystemTrayAvailable());
      }
      checkExpiry();
      if (probeUpdate && old==prefs) {
        bool running=data["testing"].toBool();
        batchTest->setText(batchCaption());
        batchTest->setEnabled(running || !data["entries"].toArray().isEmpty());
        if(sortPing && !running) fill();
        else {
          list->cards->entries=data["entries"].toArray();
          list->viewport()->update();
        }
        singleTest->setEnabled(!running && rowId()!=0 && list->selectionModel()->selectedIndexes().size()==1);
        return;
      }
      if ((page != 2 && page!=3) || first || old != prefs || body == nullptr)
        render();
      if(list && oldScroll){list->doItemsLayout();list->verticalScrollBar()->setValue(oldScroll);}
      if (first) {
        const auto key=width()<820?"compactGeometry":"normalGeometry";
        const auto saved=windowPrefs().value(key).toByteArray();
        if(!saved.isEmpty()&&restoreGeometry(saved)&&width()>=820&&!isMaximized())normalSize=size();
        first = false;
        if (prefs["minimized"].toBool() && tray.isVisible())
          hide();
        else
          show();
      }
    } else if (ev == "info")
      info(v["text"].toString());
    else if (ev == "stats") {
      stats = v["value"].toObject();
      traffic.push(stats);if(redrawTraffic)redrawTraffic();
      if(stats["pool_id"].toInt()>0)updateHome();
      if (metrics && metrics->isVisible()) {
        metrics->m = stats;
        metrics->update();
      }
    } else if (ev == "state") {
      auto previous=state;
      state = v["state"].toString();
      if(previous!=state){
        if(state=="Disconnected"&&(previous=="Disconnecting"||cues::gate.verified))cues::play(cues::Down);
        if(state=="Error")cues::play(cues::Error);
        if(state!="Connected")cues::gate.verified=false;
      }
      if(state!="Connected"){filterUntil=0;if(filterPauseButton)filterPauseButton->setText(filterText());}
      if(list){list->cards->connected=state=="Connected";list->viewport()->update();}
      stats = {};traffic.reset();if(redrawTraffic)redrawTraffic();
      ipPending=false;ip.clear();
      updateHome();
    } else if (ev=="ip_pending"){
      ipPending=true;ip.clear();updateHome();
    } else if (ev == "ip") {
      ipPending=false;
      ip = v["address"].toString();
      if(cues::gate.confirm(state=="Connected",!ip.isEmpty()&&v["failures"].toArray().isEmpty()))cues::play(cues::Up);
      if(ip.isEmpty()&&state=="Connected")cues::play(cues::Error);
      updateHome();
      auto failures=v["failures"].toArray();
      const bool dnsOk=v["dns_ok"].toBool();
      S result=trn("DNS ядра · ","Core DNS · ")+(dnsOk?trn("есть ответ","answered"):trn("нет ответа","no answer"));
      if(failures.isEmpty()){
        note(result+(dnsOk?trn("  ·  HTTPS через VPN работает","  ·  VPN HTTPS works"):trn(". Попробуйте «Восстановление доступа в TUN».",". Try TUN compatibility mode.")));timer.start(8000);
      }
      if(!failures.isEmpty()){
        S msg=result+"\nipify — "+messageFor(failures[0].toString());
        if(failures.size()>1 && failures[1].isString())msg+="\nAmazon — "+messageFor(failures[1].toString());
        note(msg);timer.start(10000);
      }
    } else if (ev == "export") {
      auto t = v["text"].toString();
      if (editId) {
        int id = editId;
        editId = 0;
        importDialog(t, id);
      } else
        save(t);
    }
  }
  void save(S text, S fileName="profile.json",S fileType="JSON (*.json)") {
    auto path = QFileDialog::getSaveFileName(this, trn("Экспорт", "Export"), fileName,fileType);
    if (path.isEmpty())
      return;
    QSaveFile file(path);
    auto buf = text.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(buf) != buf.size() || !file.commit())
      info("storage");
    else
      info("done");
  }
  void importDialog(S text = {}, int id = 0) {
    if (locked()) return;
    QDialog d(this);
    d.resize(550, 515);
    d.setWindowTitle("CyberNet");
    auto l = new QVBoxLayout(&d);
    l->setContentsMargins(24, 22, 24, 22);
    l->setSpacing(14);
    l->addWidget(label(id ? trn("Изменить профиль", "Edit profile") : trn("Добавить сервер", "Add a server"),
                       "font-size:22px;font-weight:600"));
    auto mode = new Choice;
    mode->addItems({trn("Ссылка или конфигурация", "Link or configuration"),
                    trn("Подписка по HTTPS", "HTTPS subscription"), trn("Вручную · JSON", "Manual · JSON")});
    auto input = new QPlainTextEdit;
    input->setPlainText(text);
    input->setFont(fontPx(13, 400, true));
    input->setPlaceholderText(trn("Вставьте URI, Base64, JSON, YAML или WireGuard…",
                                  "Paste URI, Base64, JSON, YAML or WireGuard…"));
    auto g = new QLineEdit;
    g->setPlaceholderText(trn("Группа (необязательно)", "Group (optional)"));
    if (!id) {
      l->addWidget(mode);
      l->addWidget(g);
    } else {
      mode->setParent(&d);
      g->setParent(&d);
      mode->hide();
      g->hide();
    }
    auto device = new QCheckBox(trn("ID устройства для подписки (HWID)", "Device ID for this subscription (HWID)"), &d);
    device->hide();
    l->addWidget(device);
    l->addWidget(input, 1);
    auto row = new QHBoxLayout;
    l->addLayout(row);
    row->addWidget(button(trn("Вставить", "Paste"), [&] { input->setPlainText(qApp->clipboard()->text()); }));
    row->addWidget(button(trn("Файл", "File"), [&] {
      auto name = QFileDialog::getOpenFileName(&d);
      if (name.isEmpty())
        return;
      QFile f(name);
      if (!f.open(QIODevice::ReadOnly) || f.size() > 2097152) {
        QMessageBox::warning(&d, "CyberNet",
                             trn("Файл недоступен или больше 2 МиБ", "File unreadable or larger than 2 MiB"));
        return;
      }
      input->setPlainText(S::fromUtf8(f.read(2097153)));
    }));
    auto scan=button("QR",[&]{
      auto path=QFileDialog::getOpenFileName(&d,"QR",{},"Images (*.png *.jpg *.jpeg *.bmp)");
      if(path.isEmpty())return;
      QImageReader reader(path);reader.setAutoTransform(true);
      auto size=reader.size();
      if(!size.isValid()||size.width()>4096||size.height()>4096||QFileInfo(path).size()>8388608||
         !QList<QByteArray>{"png","jpeg","bmp"}.contains(reader.format())){
        QMessageBox::warning(&d,"QR",trn("PNG, JPEG или BMP до 4096 × 4096 и 8 МиБ.","PNG, JPEG or BMP up to 4096 × 4096 and 8 MiB."));return;
      }
      if(size.width()>1536||size.height()>1536)reader.setScaledSize(size.scaled(1536,1536,Qt::KeepAspectRatio));
      auto img=reader.read().convertToFormat(QImage::Format_Grayscale8);
      if(img.isNull()){QMessageBox::warning(&d,"QR",trn("Не удалось открыть изображение","Cannot read image"));return;}
      QByteArray bytes;bytes.reserve(img.width()*img.height());
      for(int y=0;y<img.height();++y)bytes.append(reinterpret_cast<const char*>(img.constScanLine(y)),img.width());
      input->setReadOnly(true);
      send("qr",{{"pixels",S::fromLatin1(bytes.toBase64())},{"request",++qrId},{"width",img.width()},{"height",img.height()}});
    });
    connect(input,&QPlainTextEdit::textChanged,&d,[=]{scan->setEnabled(!input->isReadOnly());});
    connect(scan,&QPushButton::clicked,&d,[=]{scan->setEnabled(!input->isReadOnly());});
    row->addWidget(scan);
    qrResult=[&](S value){
      scan->setEnabled(true);input->setReadOnly(false);
      if(value.isEmpty()){QMessageBox::warning(&d,"QR",trn("Нужен один читаемый QR-код","Select one readable QR code"));return;}
      if(!id)mode->setCurrentIndex(0);
      input->setPlainText(value);
    };
    row->addStretch();
    row->addWidget(button(
        trn("Сохранить", "Save"),
        [&] {
          auto s = input->toPlainText().trimmed();
          bool sub = mode->currentIndex() == 1;
          if (s.toUtf8().size() > 2097152) {
            QMessageBox::warning(&d, "CyberNet", "Max 2 MiB");
            return;
          }
          if (s.isEmpty()) {
            input->setStyleSheet(skin::css("border:1px solid #c88;"));
            return;
          }
          bool useDevice = sub && device->isChecked();
          if (useDevice && !confirmDevice(QUrl(s).host())) return;
          send(sub ? "subscribe" : "import", {{"device",useDevice},{"text", s}, {"group", g->text().trimmed()}, {"id", id}});
          d.accept();
        },
        "primary"));
    connect(mode, &QComboBox::currentIndexChanged, &d, [&](int i) {
      device->setVisible(i==1);
      g->setPlaceholderText(i == 1 ? trn("Название из подписки или своё имя", "Provider title or custom name")
                                   : trn("Группа (необязательно)", "Group (optional)"));
      input->setPlaceholderText(i == 1 ? "https://…" : "URI / JSON / YAML");
      if (i == 2 && input->toPlainText().isEmpty())
        input->setPlainText("{\n  \"name\": \"\",\n  \"type\": \"socks5\",\n  \"server\": \"\",\n  \"port\": "
                            "1080,\n  \"username\": \"\",\n  \"password\": \"\"\n}");
    });
    if (!id)
      connect(input, &QPlainTextEdit::textChanged, &d, [=] {
        auto v = input->toPlainText().trimmed();
        if (!v.contains('\n') && v.startsWith("https://",Qt::CaseInsensitive) && mode->currentIndex() == 0) {
          QUrl u(v);
          if (u.isValid() && u.userInfo().isEmpty()) {
            mode->setCurrentIndex(1);
            g->setPlaceholderText(u.host()+trn(" · имя автоматически"," · automatic title"));
          }
        }
      });
    input->setFocus();
    d.exec();qrResult={};
  }
  void fill() {
    int prior=rowId(),scroll=list->verticalScrollBar()->value();
    list->cards->connected=state=="Connected";
    int focus=list->cards->rebuild(data,filter,group,onlyFav,sortPing,expanded,full,prior?prior:selected());
    rowCount->setText(S("%1 / %2").arg(list->cards->matched).arg(list->cards->entries.size()));
    if(focus>=0)list->setCurrentIndex(list->cards->index(focus));
    list->doItemsLayout();
    list->verticalScrollBar()->setValue(scroll);
  }
  int rowId() const { return list?list->cards->entry(list->currentIndex().row())["id"].toInt():0; }
  void panel(S id={},S mode="menu"){
    if (!toolsBox)return;
    if(auto old=toolsBox->layout()){
      while(auto item=old->takeAt(0)){
        if(auto w=item->widget()){w->hide();w->deleteLater();}
        delete item;
      }
      delete old;
    }
    toolsBox->setVisible(!id.isEmpty());
    if(id.isEmpty())return;
    auto bar=new QHBoxLayout(toolsBox);
    bar->setContentsMargins(8,4,8,4);
    bar->setSpacing(5);
    auto name=data["cards"].toObject().value(id).toObject()["name"].toString();
    auto add=[&](S t,Fn f){auto b=button(t,f,"ghost");bar->addWidget(b);return b;};
    if(mode=="menu"){
      auto tag=label(QFontMetrics(fontPx(13)).elidedText(name,Qt::ElideRight,125));
      tag->setMinimumWidth(0);bar->addWidget(tag,1);
#include "subscription.inc"
      add(trn("Переименовать","Rename"),[this,id]{panel(id,"rename");});
      add(trn("Изменить URL","Edit URL"),[this,id]{panel(id,"change_url");});
      add(trn("Обновить","Refresh"),[this,id]{panel();send("refresh",{{"group",id}});});
      bool device=data["deviceFeeds"].toArray().contains(id);
      add(device?"✓ HWID":"HWID",[this,id,device]{panel();deviceFeed(id,!device);})->setToolTip(trn("ID устройства","Device ID"));
      add(trn("Удалить","Delete"),[this,id]{panel(id,"unsubscribe");})->setStyleSheet(skin::css("color:#dc9999"));
    }else if(mode=="unsubscribe"){
      bar->addWidget(label(trn("Удалить подписку со всеми её серверами?","Delete subscription and all its servers?")),1);
      add(trn("Удалить","Delete"),[this,id]{panel();send("unsubscribe",{{"group",id}});})->setStyleSheet(skin::css("color:#dc9999"));
    }else{
      auto field=new QLineEdit;
      bool url=mode=="change_url";
      bar->addWidget(label(url?trn("Новый URL","New URL"):trn("Имя","Name")));
      field->setMaxLength(url?8192:80);
      if(url){
        field->setPlaceholderText("https://"+data["hosts"].toObject().value(id).toString()+"/…");
        field->setToolTip(trn("Замена после проверки. Передача HWID отключится.","Replaced after validation. HWID sharing will be disabled."));
      }else field->setText(name);
      bar->addWidget(field,1);
      auto submit=[this,id,field,mode]{
        auto value=field->text().trimmed();
        if(value.isEmpty()){field->setFocus();return;}
        panel();
        send(mode,{{"group",id},{"text",value}});
      };
      add(url?trn("Проверить и заменить","Verify and replace"):trn("Сохранить","Save"),submit);
      connect(field,&QLineEdit::returnPressed,field,submit);
      field->setFocus();field->selectAll();
    }
    auto close=button("",[this]{panel();},"ghost","close");
    close->setAccessibleName(trn("Закрыть","Close"));
    bar->addWidget(close);
  }
  void removeServers(bool manual){
    QJsonArray ids;
    bool subscribed=false;
    if(manual){
      for(auto item:data["entries"].toArray()){
        J e=item.toObject();
        if(e["group"].toString().isEmpty())ids.append(e["id"]);
      }
    }else{
      for(auto ix:list->selectionModel()->selectedIndexes()){
        J e=list->cards->entry(ix.row());
        if(e.isEmpty())continue;
        ids.append(e["id"]);
        subscribed |= !e["group"].toString().isEmpty();
      }
    }
    if(ids.isEmpty())return;
    S question=(manual?trn("Удалить все ручные конфигурации (%1), включая скрытые фильтром?","Delete all manual profiles (%1), including filtered items?"):
                       trn("Удалить выделенные серверы (%1)?","Delete selected servers (%1)?")).arg(ids.size());
    if(subscribed)question+=trn("\nСерверы подписок могут вернуться при обновлении.","\nSubscription servers may return on refresh.");
    if(ask(question))send("remove_many",{{"ids",ids},{"manual",manual}});
  }
  void cardAction(S id,int n){
    if(id.isEmpty() && n==1){
      QMenu menu(this);
      auto clear=menu.addAction(trn("Удалить все ручные конфигурации","Delete all manual profiles"));
      clear->setEnabled(!list->cards->groups.isEmpty() && list->cards->groups.last().total>0);
      if(menu.exec(QCursor::pos())==clear)removeServers(true);
      return;
    }
    if(n==3){send("full",{{"group",id},{"value",!full.contains(id)}});return;}
    if(n==0){
      bool closed=id.isEmpty()?data["manualCollapsed"].toBool():data["cards"].toObject().value(id).toObject()["collapsed"].toBool();
      if(expanded||!filter.isEmpty()||onlyFav){note(trn("Отключите фильтры и «Раскрыть все»","Clear filters and disable Expand all"));return;}
      send("fold",{{"group",id},{"value",!closed}});
      return;
    }
    if(id.isEmpty())return;
    if(n==1)panel(id);
    if(n==2 && !data["pending"].toArray().contains(id))send("refresh",{{"group",id}});
  }
  void servers(QVBoxLayout *l) {
    auto r = new QHBoxLayout;
    l->addLayout(r);
    auto search = new QLineEdit(filter);
    search->setPlaceholderText(trn("Название, протокол или метка", "Name, protocol or tag"));
    r->addWidget(search, 1);
    auto groups = new Choice;
    groups->addItem(trn("Все группы", "All groups"));
    auto cards=data["cards"].toObject();
    for(auto g:data["feeds"].toArray()){
      auto id=g.toString();
      groups->addItem(cards.value(id).toObject()["name"].toString(),id);
    }
    groups->addItem(trn("Ручные","Manual"),"@manual");
    groups->setMaximumWidth(185);
    groups->setCurrentIndex(qMax(0,groups->findData(group)));
    if(!groups->currentIndex())group.clear();
    r->addWidget(groups);
    auto sort = new Choice;
    sort->addItems({trn("Название", "Name"), trn("Задержка", "Latency")});
    sort->setCurrentIndex(sortPing);
    r->addWidget(sort);
    auto fav = new QCheckBox("★");
    fav->setChecked(onlyFav);
    fav->setToolTip(trn("Избранное", "Favorites"));
    r->addWidget(fav);
    connect(search, &QLineEdit::textChanged, body, [this](S s) {
      filter = s;
      fill();
    });
    connect(groups, &QComboBox::currentIndexChanged, body, [this, groups](int i) {
      group = i ? groups->currentData().toString() : "";
      fill();
    });
    connect(sort, &QComboBox::currentIndexChanged, body, [this](int i) {
      sortPing = i;
      fill();
    });
    connect(fav, &QCheckBox::toggled, body, [this](bool b) {
      onlyFav = b;
      fill();
    });
    auto actions = new QHBoxLayout;
    l->addLayout(actions);
    auto test = batchTest = button(batchCaption(), [this] { send(data["testing"].toBool()?"cancel_test":"test"); }, "", "signal");
    test->setEnabled(data["testing"].toBool() || !data["entries"].toArray().isEmpty());
    actions->addWidget(test);
    auto best=button(trn("Автовыбор ▾","Auto select ▾"),[this]{
      QMenu m(this);
      m.addAction(trn("Минимальная задержка","Lowest latency"),this,[this]{send("best");});
      m.addAction(trn("Задержка и стабильность","Latency and stability"),this,[this]{send("quality");});
      m.addSeparator();m.addAction(trn("До 8 последних проверок за запуск","Up to 8 probes this session"))->setEnabled(false);
      m.exec(QCursor::pos());
    });actions->addWidget(best);
    auto expandAll=new QCheckBox(trn("Раскрыть все","Expand all"));
    expandAll->setChecked(expanded);
    connect(expandAll,&QCheckBox::toggled,body,[this](bool on){expanded=on;fill();});
    actions->addWidget(expandAll);
    actions->addStretch();
    if(!data["feeds"].toArray().isEmpty()||data["refreshing"].toBool()){
      auto refresh=button(data["refreshing"].toBool()?trn("Обновление…","Refreshing…"):trn("Обновить все","Refresh all"),[this]{send("refresh");});
      refresh->setEnabled(!data["refreshing"].toBool());
      actions->addWidget(refresh);
    }
    toolsBox=new QWidget;
    toolsBox->setObjectName("toolsBox");
    toolsBox->setStyleSheet(skin::css("QWidget#toolsBox{background:#202020;border-radius:14px;}"));
    l->addWidget(toolsBox);toolsBox->hide();
    list=new CardView;
    list->probe=[this](int id){if(id && !data["testing"].toBool())send("test",{{"id",id}});};
    list->action=[this](S id,int n){cardAction(id,n);};
    l->addWidget(list, 1);
    auto bar = new QHBoxLayout;
    l->addLayout(bar);
    auto select = [this] {
      int id = rowId();
      if (id) {
        page = 0;
        send("select", {{"id", id}});
      }
    };
    auto choice = button(trn("Выбрать", "Select"), select, "primary");
    bar->addWidget(choice);
    auto star = button("★", [this] { send("favorite", {{"id", rowId()}}); });
    bar->addWidget(star);
    auto one = singleTest = button(trn("Проверить пинг", "Check ping"), [this] { send("test", {{"id", rowId()}}); });
    bar->addWidget(one);
    list->removeSelected=[this]{removeServers(false);};
    auto del=button(trn("Удалить","Delete"),list->removeSelected);
    del->setToolTip(trn("Выделите строки мышью и нажмите Delete","Drag over rows and press Delete"));
    bar->addWidget(del);
    rowCount=label("", "color:#bbb;padding:0 6px;");
    rowCount->setFont(fontPx(13,500,true));
    bar->addWidget(rowCount);
    bar->addStretch();
    auto more = button(
        trn("Действия", "Actions"),
        [this] {
          int id = rowId();
          QMenu m(this);
          for(auto v:data["entries"].toArray()){
            auto e=v.toObject();if(e["id"].toInt()!=id)continue;
            m.addAction(e["excluded"].toBool()?trn("Вернуть в автовыбор","Include in auto selection"):trn("Исключить из автовыбора","Exclude from auto selection"),[this,id]{send("exclude",{{"id",id}});note(trn("Для активных групп потребуется переподключение. Ручной выбор доступен.","Reconnect to update active groups. Manual selection remains available."));});
            break;
          }
          m.addAction(trn("Изменить JSON", "Edit JSON"), [this, id] {
            editId = id;
            send("export", {{"id", id}});
          });
          m.addAction(trn("Экспорт", "Export"), [this, id] {
            if (ask(trn("В файле будут незашифрованные ключи и пароли. Продолжить?",
                        "File will contain plaintext credentials. Continue?")))
              send("export", {{"id", id}});
          });
          m.addSeparator();
          m.addAction(trn("Удалить", "Delete"),this,[this]{removeServers(false);});
          m.exec(QCursor::pos());
        },
        "", "more");
    bar->addWidget(more);
    connect(list,&QListView::activated,body,[select](const QModelIndex &){select();});
    auto enable=[=,this]{
      int count=list->selectionModel()->selectedIndexes().size();
      del->setText(count>1?trn("Удалить · %1","Delete · %1").arg(count):trn("Удалить","Delete"));
      del->setEnabled(count>0);
      one->setEnabled(count==1 && rowId()!=0 && !data["testing"].toBool());
      for(auto b:{choice,star,more})b->setEnabled(count==1 && rowId()!=0);
    };
    connect(list->selectionModel(),&QItemSelectionModel::selectionChanged,body,enable);
    connect(list->selectionModel(),&QItemSelectionModel::currentChanged,body,enable);
    connect(list->cards,&QAbstractListModel::modelReset,body,enable);
    fill();enable();
  }
  bool ask(S msg) {
    return QMessageBox::question(this, "CyberNet", msg, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) ==
           QMessageBox::Yes;
  }
#include "personal.inc"
  void settings(QVBoxLayout *l) {
    auto search = new QLineEdit;
    search->setPlaceholderText(trn("Поиск по настройкам", "Search settings"));
    l->addWidget(search);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    l->addWidget(scroll, 1);
    auto container = new QWidget;
    scroll->setWidget(container);
    auto rows = new QVBoxLayout(container);
    rows->setContentsMargins(0, 0, 9, 0);
    rows->setSpacing(6);
    auto draft = std::make_shared<J>(prefs);
    auto add = [&](S name, S desc, QWidget *w) {
      auto card = new QWidget;
      card->setObjectName("setting");
      card->setStyleSheet(skin::css("QWidget#setting{background:#191919;border-radius:16px;}"));
      auto line = new QHBoxLayout(card);
      line->setContentsMargins(18, 12, 16, 12);
      auto col = new QVBoxLayout;
      line->addLayout(col, 1);
      col->addWidget(label(name, "font-weight:500;"));
      if (!desc.isEmpty()) {
        auto hint = label(desc, "font-size:12px;color:#a0a0a0;");
        hint->setWordWrap(true);
        col->addWidget(hint);
      }
      line->addWidget(w);
      w->setAccessibleName(name);w->setToolTip(desc);
      rows->addWidget(card);
      S match=name+" "+desc;
      if(auto b=qobject_cast<QPushButton*>(w))match+=" "+b->text();
      for(auto b:w->findChildren<QPushButton*>())match+=" "+b->text();
      card->setProperty("match",match);
      connect(search, &QLineEdit::textChanged, card,
              [=](S s) { card->setVisible((s.trimmed().size()>=2||!card->property("collapsed").toBool()) && match.contains(s.trimmed(), Qt::CaseInsensitive)); });
    };
    auto section = [&](S t) {
      rows->addWidget(label(t, "font-size:16px;font-weight:600;color:#c5c5c5;padding:12px 0 6px 6px;"));
    };
    auto toggle = [&](S k, S name, S desc = "") {
      auto w = new Toggle(prefs[k].toBool());
      connect(w, &QAbstractButton::toggled, w, [=](bool v) { (*draft)[k] = v; });
      add(name, desc, w);return w;
    };
    auto num = [&](S k, S name, int a, int b, S desc = "") {
      auto w = new QSpinBox;
      w->setButtonSymbols(QAbstractSpinBox::NoButtons);
      w->setRange(a, b);
      w->setValue(prefs[k].toInt());
      w->setMinimumWidth(124);
      connect(w, &QSpinBox::valueChanged, w, [=](int n) { (*draft)[k] = n; });
      add(name, desc, w);
    };
    auto text = [&](S k, S name, S desc = "") {
      auto w = new QLineEdit(prefs[k].toString());
      w->setFixedWidth(245);
      connect(w, &QLineEdit::textChanged, w, [=](S s) { (*draft)[k] = s; });
      add(name, desc, w);
    };
    section(trn("Основные", "General"));
    toggle("en", "English", "Русский / English");
    toggle("auto", trn("Автоподключение", "Auto-connect"),
           trn("К последнему серверу при запуске", "Last selected server on startup"));
    toggle("reconnect", trn("Перезапуск ядра", "Restart core"),
           trn("До пяти попыток при аварийной остановке", "Up to five attempts after unexpected exit"));
    [[maybe_unused]] auto standby=toggle("standby",trn("Автопереключение серверов","Automatic server switching"),trn("Основной сервер и избранные из той же подписки. Для ручных — своя группа. URLTest через www.gstatic.com. Без WireGuard и WFP. Быстрый резерв может быть выбран сразу.","Primary plus favorites in the same group. URLTest via www.gstatic.com. No WireGuard or WFP. A faster backup can be selected immediately."));
    num("standby_seconds",trn("Интервал проверки (секунды)","Probe interval (seconds)"),30,900);
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
      toggle("tray", trn("Закрывать в трей", "Close to tray"));
      toggle("minimized", trn("Запускать в трее", "Start in tray"),
             trn("Если включён трей", "Requires tray"));
    }
#include "automation.inc"
    section(trn("О приложении","About"));
    const QUrl repository(S::fromUtf8(projectUrl));
    add(S("CyberNet VPN Client · %1").arg(appVersion),{},button("GitHub",[repository]{
        QDesktopServices::openUrl(repository);
    }));
    add(trn("Выпуски на GitHub","GitHub Releases"),repository.path().mid(1),
        button(trn("Скачать","Download"),[repository]{
            QDesktopServices::openUrl(QUrl(repository.toString()+"/releases/latest"));
        }));
#include "processes.inc"
#include "chain.inc"
#include "listeners.inc"
#include "apps.inc"
#include "sites.inc"
#ifdef Q_OS_WIN
    auto guard=new Toggle(prefs["guard"].toBool());guard->setParent(container);guard->hide();
    if(guard->isChecked()){
      auto disable=button(trn("Отключить","Disable"),[guard]{guard->setChecked(false);guard->setEnabled(false);});
      connect(disable,&QAbstractButton::clicked,disable,[draft,disable]{(*draft)["guard"]=false;disable->setEnabled(false);});
      add(trn("Прежний Kill Switch","Legacy Kill Switch"),trn("Подключение остановлено. Для работы без Kill Switch отключите его и примените настройки.","Connection blocked. Disable and apply only if you accept operation without Kill Switch."),disable);
    }
    connect(standby,&QAbstractButton::toggled,standby,[=,this](bool on){if(on&&guard->isChecked()){standby->setChecked(false);note(trn("Сначала отключите Kill Switch.","Turn off Kill Switch first."));}});
    connect(guard,&QAbstractButton::toggled,guard,[=,this](bool on){if(on && (standby->isChecked()||splitApps->isChecked()||splitSites->isChecked())){guard->setChecked(false);note(trn("Отключите разделение и автопереключение для WFP.","Disable splitting and automatic switching for WFP."));}});
#endif
#include "blocker.inc"
    section(trn("Диагностика","Diagnostics"));
    add(trn("Активные соединения","Active connections"),trn("Обновление только при открытом мониторе. История не сохраняется.","Live while open. No history is stored."),button(trn("Монитор","Monitor"),[this]{if(state=="Connected")receive(J{{"event","monitor_open"}});else note(trn("Сначала подключитесь","Connect first"));}));
    add(trn("Локальный прокси","Local proxy"),"127.0.0.1 · HTTP + SOCKS5",button(trn("Копировать","Copy"),[this]{qApp->clipboard()->setText("127.0.0.1:"+S::number(prefs["port"].toInt()));info("done");}));
    section(trn("Сеть и маршрутизация", "Network & routing"));
    toggle("tun_recovery",trn("Восстановление доступа в TUN","TUN compatibility mode"),
        trn("Если сайты не открываются. Стек mixed, MTU 1280, без FakeIP. DNS Google по HTTPS через VPN, для имени сервера — напрямую по HTTPS. Отключите для возврата к своим настройкам.","For unreachable sites. Mixed stack, MTU 1280, no FakeIP. Google DoH via VPN, direct DoH for bootstrap. Turn off to restore your settings."));
    auto tun=toggle("tun", "TUN",
           trn("Нужны права на создание сетевого адаптера. При сбое трафик может идти напрямую.",
               "Requires network adapter privileges. Traffic may go direct after failure."));
#ifndef Q_OS_WIN
    Toggle *systemProxy=nullptr;
    if (QFile::exists("/usr/bin/gsettings"))
#else
    Toggle *systemProxy=nullptr;
#endif
      systemProxy=toggle(
          "system_proxy", trn("Системный прокси ОС", "System proxy"),
          trn("Только при выключенном TUN и отсутствии другого прокси. Действует в совместимых приложениях.",
              "Requires TUN off and no other proxy. Only applies to compatible apps."));
    auto syncApps=[=,this]{
      const bool enabled=splitApps->isChecked();
      const int i=enabled?mode->currentIndex()+1:0;
#ifdef Q_OS_WIN
      if((i||splitSites->isChecked()) && guard->isChecked()){splitApps->setChecked(false);splitSites->setChecked(false);note(trn("Сначала отключите Kill Switch.","Turn off Kill Switch first."));return;}
#endif
      mode->setEnabled(enabled);
      manage->setEnabled(enabled);
      (*draft)["last_app_mode"]=mode->currentIndex()+1;
      (*draft)["app_mode"]=i;
      const bool sitesOn=splitSites->isChecked();
      siteMode->setEnabled(sitesOn);editSites->setEnabled(sitesOn);
      const bool locked=i||sitesOn;
      if(locked){tun->setChecked(true);if(systemProxy)systemProxy->setChecked(false);}
      tun->setEnabled(!locked);if(systemProxy)systemProxy->setEnabled(!locked);
    };
    connect(mode,&QComboBox::currentIndexChanged,mode,syncApps);
    connect(splitApps,&QAbstractButton::toggled,splitApps,syncApps);
    connect(splitSites,&QAbstractButton::toggled,splitSites,syncApps);
    syncApps();
    num("port", trn("Локальный порт", "Local port"), 1024, 65535, "HTTP + SOCKS5 · 127.0.0.1");
    num("mtu", "MTU", 1280, 9000, "TUN");
    toggle("lan", trn("Локальные сети напрямую", "Bypass private networks"));
    toggle("udp", "UDP");
    toggle("ipv6", "IPv6", trn("Разрешать IPv6-адреса назначения", "Allow IPv6 destination addresses"));
    text("rules", trn("Напрямую", "Direct routes"),
         trn("Суффиксы доменов и CIDR через пробел", "Domain suffixes and CIDRs separated by spaces"));
    text("bypass_apps", trn("Исключения TUN", "TUN exclusions"),
         trn("TUN · имена процессов через пробел. Их трафик обходит туннель.",
             "TUN · process names separated by spaces. Their traffic bypasses the tunnel."));
#include "policy.inc"
    section("DNS");
    dnsButton=button(dnsLocal?trn("Остановить","Stop"):trn("Запустить","Start"),[this]{send("local_dns");});
    add(trn("DNS без VPN","DNS without VPN"),trn("127.0.0.1:5354 · только для приложений с выбором DNS и порта. Сначала сохраните фильтры и DoH, DoT или DoQ. DNS идёт напрямую.","127.0.0.1:5354 · configure client manually. Apply filters and DoH, DoT or DoQ first. DNS goes direct."),dnsButton);
    auto dns = new Choice;
    dns->setFixedWidth(222);
    dns->addItems({"https", "tls", "quic", "udp", "local"});
    dns->setCurrentText(prefs["dns"].toString());
    connect(dns, &QComboBox::currentTextChanged, dns, [=](S s) { (*draft)["dns"] = s; });
    add(trn("DNS в TUN", "TUN DNS"),
        trn("local — системный DNS. Системный bootstrap используется по умолчанию.",
            "local uses OS DNS. Bootstrap uses OS DNS by default."),
        dns);
    auto preset=new Choice; preset->setEditable(true);
    preset->addItems({"1.1.1.1","9.9.9.9","94.140.14.14","8.8.8.8"});
    preset->setCurrentText(prefs["resolver"].toString());
    connect(preset,&QComboBox::currentTextChanged,preset,[=](S v){(*draft)["resolver"]=v;});
    add(trn("IP резолвера","Resolver IP"),"Cloudflare · Quad9 · AdGuard · Google",preset);

    toggle("secure_boot",trn("Защищённый Bootstrap DNS","Secure bootstrap DNS"),trn("DoH, DoT или DoQ напрямую к выбранному IP. DNS браузера может обходить фильтры.","DoH, DoT or DoQ directly to the resolver IP. Browser DNS can bypass filters."));
    toggle("fakeip","FakeIP · IPv4",trn("Только TUN. Подмена A-записей может нарушить работу некоторых приложений.","TUN only. Synthetic A records may break some apps."));
    text("fake_range",trn("Диапазон FakeIP","FakeIP range"),"198.18.0.0/15 · /15 … /24");
    text("fake_except",trn("Исключения FakeIP","FakeIP exclusions"),"example.org example.net");
    num("ttl","DNS TTL · s",0,86400,trn("0 — без изменений","0 keeps original TTL"));
    toggle("cache", trn("Кеш DNS", "DNS cache"));
    section(trn("Подписки", "Subscriptions"));
    num("refresh", trn("Интервал, ч", "Interval, hours"), 0, 720,
        trn("0 отключает обновления", "0 turns off scheduled refreshes"));
    toggle("startup_refresh", trn("Обновлять при запуске", "Refresh at startup"));
    text("agent", "User-Agent");
    section(trn("Внешний вид", "Appearance"));
    add(trn("Цвет и эффекты","Colors and effects"),trn("Цвет интерфейса, акцент, снег и притяжение к курсору","Interface color, accent, snow and cursor attraction"),button(trn("Оформление","Appearance"),[this]{audioTab=false;page=3;render();}));
#ifdef Q_OS_WIN
    add(trn("Звук","Sound"),trn("Громкость, нажатия и статус VPN","Volume, clicks and VPN status"),button(trn("Настроить","Configure"),[this]{audioTab=true;page=3;render();}));
#endif
#ifdef Q_OS_WIN
    auto keys=new Toggle(keysRegistered);
    add(trn("Глобальные клавиши","Global shortcuts"),trn("Ctrl+Alt+H — показать CyberNet. Ctrl+Alt+M — монитор. Сразу на этом ПК.","Ctrl+Alt+H shows CyberNet. Ctrl+Alt+M opens connections. Immediate on this PC."),keys);
    connect(keys,&QAbstractButton::toggled,keys,[this,keys](bool on){
      if(!globalKeys(on)){QSignalBlocker b(keys);keys->setChecked(false);note(trn("Сочетание занято","Shortcut unavailable"));return;}
      windowPrefs().setValue("hotkeys",on);
    });
#endif
    toggle("compact", trn("Компактный режим", "Compact mode"));
    toggle("stats", trn("Статистика", "Statistics"));
    num("backup_days",trn("Ежедневные копии","Daily backups"),0,30,trn("Количество зашифрованных копий на этом ПК. Первая запись изменений за день UTC. 0 отключает создание. Старые копии удаляются при следующей ротации.","Local encrypted snapshots to retain. First settings or server change per UTC day. 0 disables creation. Older snapshots expire on next rotation."));
    toggle("history_enabled",trn("История трафика","Traffic history"),trn("Сохранять локально только суммы по дням за 31 день. Нужна статистика. Без адресов и названий сайтов.","Keep only local daily totals for 31 days. Requires statistics. No addresses or site names."));

    section(trn("Производительность", "Performance"));
    auto eco = new Choice;
    eco->setFixedWidth(222);
    eco->addItems({"Performance · 1 s", "Balanced · 2 s", "Eco · 5 s", "Eco · 10 s"});
    auto intervals = QList<int>{1, 2, 5, 10};
    eco->setCurrentIndex(intervals.indexOf(prefs["interval"].toInt()));
    connect(eco, &QComboBox::currentIndexChanged, eco, [=](int i) { (*draft)["interval"] = intervals[i]; });
    add(trn("Частота статистики", "Stats interval"),
        trn("В трее без истории замеры приостановлены. С историей — раз в минуту.", "In tray, paused unless history is on. History samples once a minute."), eco);
    num("threads", trn("Параллельные HTTPS-тесты", "Concurrent HTTPS tests"), 1, 8);
    connect(search,&QLineEdit::textChanged,container,[rows,scroll](S){
      QWidget *heading=nullptr;
      for(int i=0;i<rows->count();++i){
        auto item=rows->itemAt(i)->widget();if(!item)continue;
        if(item->objectName()!="setting"){heading=item;heading->hide();}
        else if(heading&&!item->isHidden())heading->show();
      }
      scroll->verticalScrollBar()->setValue(0);
    });
    rows->addStretch();
    auto row = new QHBoxLayout;
    l->addLayout(row);
    row->addWidget(button(trn("Сбросить", "Reset"), [this] {
      const auto section=chooseSection(true);
      if(section.isEmpty()||!ask(trn("Вернуть выбранные настройки к исходным значениям? Профили сохранятся.","Reset the chosen settings? Profiles are kept.")))return;
      if(section=="all")send("settings", {{"prefs", J{}}});
      else send("reset_section",{{"text",section}});
    }));
    row->addWidget(button(trn("Резервная копия", "Backup"), [this] {
      QMenu m(this);
      m.addAction(trn("Восстановить по дате","Restore by date"),[this]{send("snapshots");});
      auto transfer=[this](bool save){
        auto path=save?QFileDialog::getSaveFileName(this,"CyberNet","CyberNet.hnp","CyberNet (*.hnp)"):QFileDialog::getOpenFileName(this,"CyberNet",{},"CyberNet (*.hnp)");
        if(path.isEmpty())return;
        if(save&&QFileInfo::exists(path)){info("new_file");return;}
        bool ok=false;
        auto pass=QInputDialog::getText(this,"CyberNet",trn("Пароль переносимой копии · минимум 12 символов","Portable backup password · 12 characters minimum"),QLineEdit::Password,{},&ok);
        if(!ok)return;
        if(save){
          auto again=QInputDialog::getText(this,"CyberNet",trn("Повторите пароль. Без него восстановление невозможно.","Repeat password. Recovery requires this password."),QLineEdit::Password,{},&ok);
          if(!ok)return;
          if(again!=pass){note(trn("Пароли не совпадают","Passwords do not match"));return;}
          again.fill(QChar(0));
        }
        send("portable",{{"path",path},{"pass",pass},{"export",save}});
        pass.fill(QChar(0));
      };
      m.addAction(trn("Переносимая копия с паролем","Password-protected portable backup"),[transfer]{transfer(true);});
      m.addAction(trn("Просмотр и восстановление HNP","Preview and restore HNP"),[transfer]{transfer(false);});
      m.addSeparator();
      m.addAction(trn("Создать локальную зашифрованную копию","Create local encrypted backup"),[this]{
        if(ask(trn("Сохранить всё хранилище, заменив предыдущую копию на этом ПК?","Replace the local backup with the entire current vault?")))send("checkpoint");
      });
      m.addAction(trn("Восстановить локальную копию","Restore local backup"),[this]{
        if(ask(trn("Заменить настройки, серверы и подписки данными из локальной копии?","Replace settings, servers and subscriptions with the local backup?")))send("restore");
      });
      m.addAction(trn("Экспорт настроек", "Export settings"), [this] {
        if (ask(trn("Локальные прокси исключены. Файл содержит открытые правила и User-Agent. Экспортировать?",
                    "Local proxies excluded. File includes plaintext rules and User-Agent. Export?")))
          {J clean=prefs;clean.remove("listeners");save(S::fromUtf8(QJsonDocument(clean).toJson()));}
      });
      m.addAction(trn("Импорт настроек", "Import settings"), [this] {
        auto path = QFileDialog::getOpenFileName(this, "JSON", {}, "JSON (*.json)");
        if (path.isEmpty())
          return;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly) || f.size() > 4194304) {
          info("settings");
          return;
        }
        auto doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject() || doc.object().isEmpty()) {
          info("settings");
          return;
        }
        if (ask(trn("Заменить настройки, включая маршруты и автоподключение?",
                    "Replace settings including routing and auto-connect?")))
          {auto obj=doc.object();obj["listeners"]=prefs["listeners"];send("settings",{{"prefs",obj}});}
      });
      if (data["vault"].toString() == "saved")
        m.addAction(trn("Копия зашифрованного хранилища", "Copy encrypted vault"), [this] {
          auto path = QFileDialog::getSaveFileName(this, "CyberNet", "cybernet.vault");
          if (!path.isEmpty()) {
#ifdef Q_OS_WIN
            auto base=qEnvironmentVariable("LOCALAPPDATA");
#else
            auto base = qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + "/.config");
#endif
            if (!QFile::copy(base + "/cybernet/vault", path))
              info("storage");
            else
              info("done");
          }
        });
      m.exec(QCursor::pos());
    }));
    row->addStretch();
    row->addWidget(button(
        trn("Применить", "Apply"),
        [this, draft, chainExit] {
          if((*draft)["split_sites"].toBool() && (*draft)["sites"].toString().isEmpty()){note(trn("Добавьте домен в список сайтов.","Add a domain to the website list."));return;}
          if((*draft)["app_mode"].toInt() && (*draft)["apps"].toArray().isEmpty()){note(trn("Нажмите «Добавить» и выберите приложение.","Click Add and choose an app."));return;}
          if ((*draft)["system_proxy"].toBool() && (*draft)["tun"].toBool()) {
            note(trn("Выберите либо TUN, либо прокси ОС.", "Choose TUN or OS proxy."));
            return;
          }
          J payload{{"prefs",*draft}};
          if(*chainExit && !(*draft)["hops"].toArray().isEmpty())payload["chain_exit"]=*chainExit;
          send("settings",payload);
        },
        "primary"));
  }
  PageFade *transition=new PageFade(this);
  QVBoxLayout *pageLayout=nullptr;
  int shownPage=-1;
  void render() {
    // Navigation only. Updates to latency, settings and other data never restart a fade.
    const int nextPage=locked()?-1:(page==3&&audioTab?4:page);
    if(nextPage<0||!skin::opt.motion())transition->cancel();
    else if(body&&pageLayout&&shownPage>=0&&shownPage!=nextPage)
      transition->capture(body,pageLayout->geometry());
    shownPage=nextPage;
    sample=nullptr;
    if(hero)hero->stop();
    hero = nullptr;
    server = nullptr;
    metrics = nullptr;
    ipbtn = nullptr;
    batchTest=nullptr;
    list = nullptr;
    if(page!=1)expanded=false;
    toolsBox = nullptr;
    if (body) {
      layout()->removeWidget(body);
      body->hide();
      body->deleteLater();
    }
    bool mini = small && page == 0 && !locked();
    body = new QWidget;body->setMouseTracking(true);
    layout()->addWidget(body);
    auto root = new QHBoxLayout(body);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    if (!mini) {
      auto rail = new QWidget;
      rail->setObjectName("rail");
      rail->setFixedWidth(96);
      root->addWidget(rail);
      auto nav = new QVBoxLayout(rail);
      nav->setContentsMargins(3, 19, 3, 22);
      nav->setSpacing(4);
      auto icon = label("");
      icon->setPixmap(skin::railIcon(logo,devicePixelRatioF()));
      icon->setAlignment(Qt::AlignCenter);
      nav->addWidget(icon);
      nav->addSpacing(58);
      for (int i = 0; i < 4; i++) {
        S t = QStringList{trn("Главная", "Home"), trn("Серверы", "Servers"), trn("Настройки", "Settings"),trn("Внешний вид","Appearance")}[i];
        auto b = button(
            "",
            [this, i] {
              if(locked()) return;
              page = i;
              render();
            },
            "nav");
        b->setAccessibleName(t);
        b->setIcon(glyph(QStringList{"shield", "servers", "settings","look"}[i], page == i ? "active" : "#aaa"));
        b->setIconSize(QSize(24, 24));
        b->setCheckable(true);
        b->setChecked(page == i);
        b->setFixedSize(74, 42);
        nav->addWidget(b, 0, Qt::AlignCenter);
        auto caption = label(t, page == i ? "font-size:12px;font-weight:600;" : "font-size:12px;color:#999;");
        caption->setAlignment(Qt::AlignCenter);caption->setWordWrap(true);
        caption->setBuddy(b);
        nav->addWidget(caption);
        nav->addSpacing(17);
      }
      nav->addStretch();
      auto ln = button(
          english ? "EN" : "RU",
          [this] {
            if (locked()) {
              english = !english;
              render();
            } else {
              auto j = prefs;
              j["en"] = !english;
              send("settings", {{"prefs", j}});
            }
          },
          "ghost");
      ln->setToolTip("English / Русский");
      nav->addWidget(ln, 0, Qt::AlignCenter);
    }
    auto main = new QVBoxLayout;
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(0);
    root->addLayout(main, 1);
    auto bar = new QHBoxLayout;
    bar->setContentsMargins(mini ? 20 : 38, 9, 10, 5);
    bar->setSpacing(4);
    auto brand = label("CYBERNET", "font-size:15px;letter-spacing:3px;font-weight:800;");
    bar->addWidget(brand);
    bar->addStretch();
    auto tb = [&](S icon, S tooltip, Fn fn) {
      auto b = button("", fn, "ghost", icon);
      b->setToolTip(tooltip);
      b->setAccessibleName(tooltip);
      b->setFixedSize(35, 32);
      bar->addWidget(b);
    };
    if (page == 0 && !locked())
      tb("compact", trn("Компактный режим", "Compact mode"), [this] {
        small = !small;
        render();
      });
    tb("minus", trn("Свернуть", "Minimize"), [this] { showMinimized(); });
    if (!mini)
      tb("expand", trn("Развернуть", "Maximize"), [this] { isMaximized() ? showNormal() : showMaximized(); });
    tb("close", trn("Закрыть", "Close"), [this] { close(); });
    main->addLayout(bar);
    auto center = new QVBoxLayout;
    pageLayout=center;
    center->setContentsMargins(mini ? 15 : 38, mini ? 0 : 12, mini ? 15 : 38, 0);
    center->setSpacing(page==1?9:14);
    main->addLayout(center, 1);
    if (locked()) {
      center->addStretch();
      if(data["vault"].toString()=="migration"){
        auto title=label(trn("Перенос сохранённых профилей","Migrate saved profiles"));
        title->setFont(fontPx(23,600));center->addWidget(title);
        auto detail=label(trn("Введите старый пароль один раз. После переноса профили будут открываться автоматически.",
                              "Enter your old password once. Profiles will open automatically after migration."),"color:#bbb");
        detail->setWordWrap(true);center->addWidget(detail);
        auto pass=new QLineEdit;
        pass->setEchoMode(QLineEdit::Password);
        pass->setPlaceholderText(trn("Старый пароль","Old password"));
        center->addWidget(pass);
        auto submit=[this,pass]{
          if(pass->text().isEmpty())return;
          send("migrate",{{"text",pass->text()}});pass->clear();
        };
        connect(pass,&QLineEdit::returnPressed,pass,submit);
        center->addWidget(button(trn("Перенести","Migrate"),submit,"primary"),0,Qt::AlignLeft);
      }else{
        auto warning=label(trn("Нет доступа к хранилищу. Проверьте системную связку ключей и права на папку CyberNet. Данные не перезаписаны.",
                                "Storage unavailable. Check your system keyring and CyberNet folder permissions. Data has not been overwritten."));
        warning->setWordWrap(true);center->addWidget(warning);
        center->addWidget(button(trn("Повторить","Retry"),[this]{send("retry_storage");},"primary"),0,Qt::AlignLeft);
      }
      center->addStretch();
    } else {
      if (!mini) {
        auto header = new QHBoxLayout;
        S h = page == 0   ? R"code(print("Hello, World!"))code"
              : page == 1 ? trn("Серверы", "Servers")
                          : page==3 ? (audioTab?trn("Звук","Sound"):trn("Внешний вид","Appearance")) : trn("Настройки", "Settings");
        auto heading=label(h);
        const bool greeting=page==0;
        heading->setFont(fontPx(greeting?25:28,600,greeting));
        header->addWidget(heading);
        header->addStretch();
        if(page==0)header->addWidget(button(trn("Профили","Profiles"),[this]{
          QMenu menu(this);
          menu.addAction(trn("Сохранить текущие настройки и сервер","Save settings and server"),this,[this]{
            bool ok=false;auto title=QInputDialog::getText(this,"CyberNet",trn("Имя профиля","Profile name"),QLineEdit::Normal,"",&ok);
            if(ok && !title.trimmed().isEmpty())send("preset_save",{{"text",title.trimmed()}});
          });
          for(auto preset:data["presets"].toArray()){
            auto title=preset.toString();auto sub=menu.addMenu(title);
            sub->addAction(trn("Применить после отключения","Apply while disconnected"),this,[this,title]{send("preset_use",{{"text",title}});});
            sub->addAction(trn("Удалить","Delete"),this,[this,title]{if(ask(trn("Удалить профиль настроек?","Delete settings profile?")))send("preset_delete",{{"text",title}});});
          }
          menu.exec(QCursor::pos());
        }));
        if(page==3){
#ifdef Q_OS_WIN
          for(int i:{0,1}){
            auto tab=button(i?trn("Звук","Sound"):trn("Оформление","Appearance"),[this,i]{audioTab=i;render();},"segment");
            tab->setCheckable(true);tab->setChecked(audioTab==bool(i));header->addWidget(tab);
          }
#endif
        }
        if (page < 2)
          header->addWidget(button(trn(" Импорт", " Import"), [this] { importDialog(); }, "primary", "plus"));
        center->addLayout(header);
      }
      if (page == 0) {
        hero = new Landscape;
        hero->power->animate=skin::opt.motion();
        hero->setMinimumHeight(mini ? 195 : 196);
        connect(hero->power, &QAbstractButton::clicked, body, [this] {
          if (!selected())
            importDialog();
          else if (!active() && !chosen["notice"].toString().isEmpty()) {
            S group = chosen["group"].toString();
            if (data["refreshing"].toBool()) return;
            if (!data["feeds"].toArray().contains(group)) importDialog();
            else if (!data["deviceFeeds"].toArray().contains(group)) deviceFeed(group, true);
            else send("refresh", {{"group", group}});
          } else
            send("toggle");
        });
        center->addWidget(hero, 1);
        server = new Server;
        if(selected()){server->e = chosen;server->setToolTip(title(chosen));}
        connect(server, &QAbstractButton::clicked, body, [this] {
          if (!selected())
            importDialog();
          else {
            page = 1;
            render();
          }
        });
        center->addWidget(server);
        if(!data["entries"].toArray().isEmpty()){
          auto probes=new QHBoxLayout;
          auto current=button(mini?trn("Пинг","Ping"):trn("Пинг выбранного","Ping selected"),
                              [this]{send("test",{{"id",selected()}});},"","signal");
          current->setToolTip(trn("HTTPS через сервер до www.gstatic.com · включая рукопожатие","HTTPS via server to www.gstatic.com · includes handshake"));
          current->setEnabled(selected()!=0 && chosen["notice"].toString().isEmpty() && !data["testing"].toBool());
          probes->addWidget(current);
          auto all=batchTest=button(batchCaption(),[this]{
            if(data["testing"].toBool()){send("cancel_test");return;}
            filter.clear();group.clear();onlyFav=false;expanded=true;
            page=1;render();send("test");
          });

          probes->addWidget(all);
          center->addLayout(probes);
        }
        metrics = new Metrics;metrics->setProperty("snowMask",true);
        center->addWidget(metrics);
        metrics->setVisible(!mini && prefs["stats"].toBool());
        auto foot = new QHBoxLayout;
        foot->setContentsMargins(0, 0, 0, 10);
        S mode = prefs["tun"].toBool()            ? "TUN"
                 : prefs["system_proxy"].toBool() ? "System"
                                                  : trn("Локальный прокси", "Local proxy");
        foot->addWidget(
            label(mode + "  ·  127.0.0.1:" + S::number(prefs["port"].toInt()), "color:#999;font-size:12px;"));
        ipbtn = button("", [this] { send("ip"); }, "ghost");
        ipbtn->setToolTip(trn("IP через VPN · ipify / Amazon. DNS ядра · www.microsoft.com","VPN · ipify / Amazon. Core DNS · www.microsoft.com on failure"));
        ipbtn->setStyleSheet("font-size:12px;");
        foot->addStretch();
        foot->addWidget(ipbtn);
        if(!mini){
          if(prefs["stats"].toBool())foot->addWidget(button(trn("График","Graph"),[this]{openTraffic();},"ghost"));
          foot->addWidget(button(trn("Таймер","Timer"),[this]{QMenu menu(this);timerItems(&menu);menu.exec(QCursor::pos());},"ghost"));
        }
        if (!mini) {
          foot->addStretch();
        }
        center->addLayout(foot);
        updateHome();
      } else {
        if (page == 1)
          servers(center);
        else if(page==3) personal(center);
        else settings(center);
        center->addSpacing(10);
      }
    }
    if(!transition->isHidden())transition->raise();
    weather->configure();grip->raise();
    if (mini) {
      if (width() > 620)
        normalSize = size();
      if (isMaximized())
        showNormal();
      setMinimumSize(415, 450);
      resize(455, 495);
    } else {
      setMinimumSize(820, 630);
      if (width() < 820 || first)
        resize(normalSize);
    }
  }
  void closeEvent(QCloseEvent *e) override {
    if (tray.isVisible()) {
      hide();
      e->ignore();
      return;
    }
    e->accept();
  }
  void changeEvent(QEvent *e)override{
    QWidget::changeEvent(e);
    if(e->type()==QEvent::WindowStateChange&&feedback){
      if(isMinimized()){transition->cancel();if(hero)hero->stop();if(sample)sample->stop();}
      else feedback->resume();
    }
  }
  void hideEvent(QHideEvent *) override { transition->cancel();send("visible", {{"visible", false}}); }
  void showEvent(QShowEvent *) override { send("visible", {{"visible", true}}); }
  void mousePressEvent(QMouseEvent *e) override {
    if (e->button() == Qt::LeftButton && e->position().y() < 48)
      windowHandle()->startSystemMove();
  }
  void resizeEvent(QResizeEvent *) override {
    transition->cancel();
    grip->move(width()-18,height()-18);
    grip->raise();
  }
  QSizeGrip *grip = new QSizeGrip(this);
  WindowEffects *weather=nullptr;

public:
  Window(int fd) {
    skin::c.refresh();
    feedback=new Feedback(this);
    grip->setFixedSize(18,18);
    weather=new WindowEffects(this);
    feedback->resume=[this]{weather->resume();};
    writeLook.setSingleShot(true);
    connect(&writeLook,&QTimer::timeout,this,[this]{persistLook();});
    setObjectName("root");
    setWindowTitle("CyberNet VPN Client");
    connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{
      if(writeLook.isActive())persistLook();
      if(!first&&!isMinimized())windowPrefs().setValue(width()<820?"compactGeometry":"normalGeometry",saveGeometry());
    });
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_StyledBackground);
    setMouseTracking(true);
    resize(normalSize);
    QIcon icon;
    for (int n : {16, 32, 46, 64, 128}) {
      QPixmap pix;
      pix.loadFromData(QByteArray(n == 16 ? smallIcon : logo), "SVG");
      icon.addPixmap(pix.scaled(n, n, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    setWindowIcon(icon);
    tray.setIcon(icon);
    tray.setContextMenu(&trayMenu);
    connect(&trayMenu,&QMenu::aboutToShow,this,[this]{quickMenu();});
    connect(&tray, &QSystemTrayIcon::activated, this, [this](auto reason) {
      if (reason == QSystemTrayIcon::Trigger) {
        showNormal();
        raise();
        activateWindow();
      }
    });
    auto r = new QVBoxLayout(this);
    r->setContentsMargins(0, 0, 0, 0);
    toast = label("");toast->setObjectName("toast");
    toast->setParent(this);
    toast->setAttribute(Qt::WA_TransparentForMouseEvents);
    toast->setWordWrap(true);
    toast->setAlignment(Qt::AlignCenter);
    toast->hide();
    timer.setSingleShot(true);
    expiry.setSingleShot(true);connect(&expiry,&QTimer::timeout,this,[this]{checkExpiry();});
    connect(&timer, &QTimer::timeout, toast, &QWidget::hide);
#ifdef Q_OS_WIN
    if(windowPrefs().value("hotkeys",false).toBool()&&!globalKeys(true))
      QTimer::singleShot(1200,this,[this]{note(trn("Глобальные клавиши заняты","Global shortcuts unavailable"));});
    connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{globalKeys(false);});
    QMutexLocker lock(&bridgeLock);
    dispatch=[this](QByteArray data){QMetaObject::invokeMethod(this,[this,data]{
      receive(QJsonDocument::fromJson(data).object());
    }, Qt::QueuedConnection);};
    for(auto &data:pending)dispatch(data);
    pending.clear();
#else
    connect(&io, &QLocalSocket::readyRead, this, [this] {
      while (io.canReadLine())
        receive(QJsonDocument::fromJson(io.readLine()).object());
    });
    connect(&io, &QLocalSocket::disconnected, qApp, &QApplication::quit);
    io.setSocketDescriptor(fd);
#endif
  }
};
extern "C" int desktop(int fd) {
  int argc = 1;
  char name[] = "cybernet";
  char *argv[] = {name, nullptr};
  QApplication a(argc, argv);
  a.setStyle("Fusion");
  a.setFont(fontPx(14));
  a.setApplicationName("CyberNet VPN Client");
#ifdef Q_OS_WIN
  auto current=windowPrefs();
  if(!current.contains("migrated")){
    QSettings old("HackNet","Window");
    for(auto key:{"hotkeys","normalGeometry","compactGeometry"})if(old.contains(key)&&!current.contains(key))current.setValue(key,old.value(key));
    current.setValue("migrated",true);current.sync();
  }
#endif
  Window w(fd);
  int result=a.exec();
#ifdef Q_OS_WIN
  QMutexLocker lock(&bridgeLock);
  dispatch={};
#endif
  return result;
}
