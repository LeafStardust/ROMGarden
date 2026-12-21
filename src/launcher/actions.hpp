#pragma once
#include "catalog.hpp"
#include "library.hpp"
#include <QUrl>

class Actions : public QObject {
    Q_OBJECT
    Catalog& catalog;
    QDir root;
    bool busy = false;
    QList<library::Removed> removed;
    bool importOne(const QString& source, const QString& patch);
    bool manage(const QString& action, const QString& id);
public:
    Actions(Catalog& catalog, QString folder) : catalog(catalog), root(folder) {}
    Q_INVOKABLE bool run(QString action, QString id, QUrl dropped);
    Q_INVOKABLE QVariantMap recycleBin();
    Q_INVOKABLE QString changeBin(QString action, QString slot);
};
