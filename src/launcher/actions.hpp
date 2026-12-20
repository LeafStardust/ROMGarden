#pragma once
#include "catalog.hpp"
#include <QUrl>

class Actions : public QObject {
    Q_OBJECT
    Catalog& catalog;
    QDir root;
    bool busy = false;
    bool importOne(const QString& source, const QString& patch);
    bool manage(const QString& action, const QString& id);
public:
    Actions(Catalog& catalog, QString folder) : catalog(catalog), root(folder) {}
    Q_INVOKABLE bool run(QString action, QString id, QUrl dropped);
};
