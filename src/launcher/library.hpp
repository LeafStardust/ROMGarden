#pragma once
#include <QDir>
#include <QJsonObject>
#include <QMap>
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
struct Removed {
    QString slot, name, title, gameId, hash;
    qint64 bytes = 0;
    bool readOnly = false;
    QMap<QString, QPair<quint64,qint64>> files;
    bool operator==(const Removed&) const = default;
};
QList<Removed> scanRemoved(const QDir& root, int& skipped);
void restoreRemoved(const QDir& root, const Removed& item);
void purgeRemoved(const QDir& root, const QList<Removed>& items);
Entry importRom(const QDir& root, const Rom& rom, const QString& title,
                const QString& cover, bool copyProgress, const QString& icon = {});
Entry update(const Entry& game, const Rom& rom);
Entry rollback(const Entry& game, const QString& backup);
void renameGame(const Entry& game, const QString& title);
void changeArt(const Entry& game, const QString& key, const QString& source);
QString digest(QByteArrayView data);
}
