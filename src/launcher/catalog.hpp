#pragma once
#include <QDir>
#include <QObject>
#include <QSqlDatabase>
#include <QVariantList>
namespace library { struct Entry; }

class Catalog final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList games READ games NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    explicit Catalog(const QString& root);
    ~Catalog() override;
    QVariantList games() const { return results; }
    QString status() const { return message; }
    Q_INVOKABLE void filter(QString text, QString platform, int section);
    Q_INVOKABLE bool rebuild();
    bool addImported(const library::Entry& entry);
    void removeGame(const QString& id);
    Q_INVOKABLE void favourite(const QString& id);
    QString path(const QString& id) const { return paths.value(id); }
    QString contentHash(const QString& id) const { return hashes.value(id); }
    QString duplicate(const QString& title, const QString& hash, const QString& ignore = {}) const;
signals:
    void changed();
private:
    QDir root;
    QHash<QString,QString> paths, hashes, icons;
    QSqlDatabase db;
    QString queryText, system, message;
    int section = 0;
    QVariantList results;
    void refresh();
    bool scan();
};
