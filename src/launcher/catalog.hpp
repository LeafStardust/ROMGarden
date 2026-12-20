#pragma once
#include <QDir>
#include <QObject>
#include <QSqlDatabase>
#include <QVariantList>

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
    Q_INVOKABLE void rebuild();
    Q_INVOKABLE void favourite(const QString& id);
signals:
    void changed();
private:
    QDir root;
    QSqlDatabase db;
    QString queryText, system, message;
    int section = 0;
    QVariantList results;
    void refresh();
    bool scan();
};
