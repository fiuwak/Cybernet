#pragma once
#include <QJsonObject>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>

// Use display metadata only. Subscription URLs and credentials never enter the index.
namespace picker {
inline QString title(const QJsonObject &entry, const QJsonObject &cards) {
    auto group=cards.value(entry["group"].toString()).toObject()["name"].toString();
    if(group.isEmpty())group=entry["manual"].toString();
    QString name="#"+QString::number(entry["id"].toInt())+" · "+entry["name"].toString()
        +"  /  "+entry["kind"].toString().toUpper();
    if(!group.isEmpty())name+="  ·  "+group;
    return name;
}
inline QLineEdit *search(const QString &hint) {
    auto field=new QLineEdit;field->setObjectName("serverSearch");
    field->setPlaceholderText(hint);
    field->setAccessibleName(hint);
    field->setClearButtonEnabled(true);
    field->setMaxLength(180);
    return field;
}
}
