#pragma once
#include <QDir>
#include <QJsonObject>
#include <QStringList>

namespace library {
struct Rom {
    QByteArray data;
    QString file, sha, platform;
    int capacity;
};
struct Entry {
    QDir dir;
    QJsonObject meta;
    QString revision() const { return meta["revision"].toString(); }
    QDir version() const;
    QString romPath() const;
    QString dataPath() const;
};
Rom inspect(const QString& path, const QString& patch = {});
Entry load(const QDir& dir);
QString moveRemoved(const QDir& root, const QString& id, const QString& file, const QString& hash);
Entry importRom(const QDir& root, const Rom& rom, const QString& title,
                const QString& cover, bool copyProgress);
Entry update(const Entry& game, const Rom& rom);
Entry rollback(const Entry& game, const QString& backup);
void edit(const Entry& game, const QString& title, const QString& cover);
QString digest(QByteArrayView data);
}
