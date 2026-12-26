static S style(){
  using namespace skin;
  S q=R"(
 QWidget{color:@text;selection-background-color:@select;selection-color:@text;}
 QWidget#root,QDialog,QMessageBox,QMenu{background:@bg;}
 QWidget#rail{background:@rail;border-right:1px solid @edge;}
 QPushButton,QComboBox,QSpinBox,QLineEdit,QPlainTextEdit{
 background:@field;border:1px solid @edge;border-radius:12px;padding:8px 13px;min-height:20px;}
 QListWidget,QTreeWidget,QTableView{background:@panel;color:@text;border:1px solid @edge;border-radius:14px;padding:6px;outline:none;}
 QListWidget::item,QTreeWidget::item{padding:7px;border-radius:8px;border:1px solid transparent;}
 QListWidget::item:hover,QTreeWidget::item:hover{background:@hover;}
 QListWidget::item:selected,QTreeWidget::item:selected{background:@select;color:@text;border:1px solid @focus;}
 QListWidget::item:disabled{color:@muted;}
 QHeaderView::section{background:@field;color:@text;border:0;padding:6px;}
 QComboBox{combobox-popup:0;}
 QComboBox QAbstractItemView{background:@panel;color:@text;border:1px solid @edge;
 padding:5px;border-radius:12px;outline:0;selection-background-color:@select;selection-color:@text;}
 QComboBox QAbstractItemView::item{min-height:32px;padding:3px 11px;border-radius:8px;}
 QComboBox QAbstractItemView::item:hover{background:@hover;}
 QComboBox QAbstractItemView::item:selected{background:@select;color:@text;}
 QPushButton:hover,QMenu::item:selected{background:@hover;}
 QPushButton:pressed{background:@select;} QPushButton:disabled{color:@muted;background:@rail;}
 QPushButton#primary,QPushButton#segment:checked{background:@accent;color:@ink;border:1px solid @accent;font-weight:600;}
 QPushButton#primary{padding:10px 19px;border-radius:20px;}
 QPushButton#primary:hover{background:@bright;}
 QPushButton#ghost,QPushButton#nav{background:transparent;color:@muted;border:1px solid transparent;padding:4px;border-radius:13px;}
 QPushButton#nav{min-height:32px;max-height:32px;}
 QPushButton#nav:checked{background:@select;color:@focus;}
 QPushButton#ghost:hover,QPushButton#nav:!checked:hover{background:@hover;color:@text;}
 QPushButton:focus,QPushButton#ghost:focus,QPushButton#nav:focus,QLineEdit:focus,QPlainTextEdit:focus,QComboBox:focus,QSpinBox:focus,QListWidget:focus,QTreeWidget:focus{border:1px solid @focus;}
 QPushButton#primary:focus,QPushButton#segment:checked:focus{border:1px solid @ink;}
 QCheckBox:focus{color:@focus;}
 QLineEdit,QPlainTextEdit{background:@panel;}
 QMenu{padding:7px;border:1px solid @edge;border-radius:10px;}
 QMenu::item{padding:9px 18px;border-radius:6px;}
 QScrollArea{background:transparent;border:0;}QScrollArea>QWidget>QWidget{background:transparent;}
 QScrollBar:vertical{background:transparent;width:8px;}QScrollBar::handle:vertical{background:@muted;min-height:40px;border-radius:4px;}
 QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
 QCheckBox::indicator{width:18px;height:18px;border:1px solid @muted;border-radius:6px;background:@panel;}
 QCheckBox::indicator:checked{background:@focus;border:4px solid @edge;width:12px;height:12px;}
 QCheckBox::indicator:focus{border-color:@focus;}
 QToolTip{background:@panel;color:@text;padding:5px;border:1px solid @edge;}
 QSlider::groove:horizontal{background:@edge;border-radius:3px;height:6px;}
 QSlider::sub-page:horizontal{background:@focus;border-radius:3px;}
 QSlider::handle:horizontal{width:16px;margin:-5px 0;background:@focus;border-radius:8px;}
 QSlider::handle:horizontal:focus{border:2px solid @text;}
 QWidget#slab{background:@panel;border-radius:18px;border:1px solid @edge;}
 QLabel#secondary{color:@muted;font-size:12px;}
 QLabel#kicker{color:@focus;letter-spacing:1px;font-weight:600;font-size:12px;}
 QLabel#toast{color:@ink;background:@accent;padding:13px;border-radius:14px;}
 )";
  q.replace("@text",c.text.name()).replace("@bg",c.bg.name()).replace("@panel",c.panel.name())
   .replace("@rail",c.rail.name()).replace("@edge",c.border.name()).replace("@muted",c.muted.name())
   .replace("@field",c.field.name()).replace("@hover",c.hover.name()).replace("@select",c.selected.name())
   .replace("@focus",c.focus.name()).replace("@accent",c.accent.name()).replace("@ink",c.ink.name())
   .replace("@bright",blend(c.accent,c.ink,.07).name());
  return q;
}
