#include "catalog.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSqlQuery>
#include <QSqlError>
#include <QUrl>
#include <QUuid>

namespace {
QString platform(const QFileInfo& file) {
    auto ext = file.suffix().toUpper();
    return ext == "GB" || ext == "GBC" || ext == "GBA" ? ext : QString{};
}

QJsonDocument read(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024*1024) return {};
    return QJsonDocument::fromJson(file.readAll());
}

QString localFile(const QDir& dir, QString name) {
    if (name.isEmpty() || name.contains('/') || name.contains('\\') || name.contains(':')) return {};
    QFileInfo file(dir, name);
    if (!file.isFile() || file.isSymLink() || file.canonicalPath() != dir.canonicalPath()) return {};
    return file.absoluteFilePath();
}

QString folded(const QString& text) {
    return text.normalized(QString::NormalizationForm_C).toCaseFolded();
}
}

Catalog::Catalog(const QString& path) : root(path),
    db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString())) {
    root.mkpath("Library");
    root.mkpath("Data");
    root.mkpath("Config");
    db.setDatabaseName(root.filePath("Data/library.db"));
    rebuild();
}

Catalog::~Catalog() {
    auto name = db.connectionName();
    db = {};
    QSqlDatabase::removeDatabase(name);
}

bool Catalog::scan() {
    QLockFile lock(db.databaseName() + ".lock");
    if (!lock.tryLock() || !db.open()) return false;
    QSqlQuery q(db);
    // Only this derived cache can be discarded. Never edit game manifests.
    if (!q.exec("PRAGMA quick_check") || !q.next() || q.value(0) != "ok") {
        // Never move a locked, read-only or transiently unavailable database.
        auto error = q.lastError().nativeErrorCode().toInt();
        if (error && error != 11 && error != 26) return false;
        q.finish();
        db.close();
        QFile file(db.databaseName());
        if (!file.rename(file.fileName() + "." + QUuid::createUuid().toString() + ".bad") || !db.open())
            return false;
    }
    q.finish();
    if (!db.transaction() || !q.exec("DROP TABLE IF EXISTS games") ||
        !q.exec("CREATE TABLE games(id TEXT PRIMARY KEY,title TEXT,search TEXT,platform TEXT,"
                "cover TEXT,played INTEGER,favourite INTEGER,source TEXT,available INTEGER)")) return false;

    QSet<QString> stars, ids;
    auto prefs = read(root.filePath("Config/favourites.json"));
    for (auto id : prefs.array()) stars.insert(id.toString());
    int skipped = 0;
    if (!q.prepare("INSERT INTO games VALUES(?,?,?,?,?,?,?,?,?)")) return false;
    auto add = [&](QString id, QString title, QString type, QString art, qint64 played,
                   QString source, bool available) {
        if (id.isEmpty() || ids.contains(id) || title.isEmpty() || type.isEmpty()) {
            ++skipped;
            return true;
        }
        ids.insert(id);
        q.bindValue(0,id);
        q.bindValue(1,title);
        q.bindValue(2,folded(title));
        q.bindValue(3,type);
        q.bindValue(4,art);
        q.bindValue(5,played);
        q.bindValue(6,int(stars.contains(id)));
        q.bindValue(7,source);
        q.bindValue(8,int(available));
        return q.exec();
    };
    QDir library(root.filePath("Library"));
    QList<QPair<QDir,QJsonObject>> manifests;
    QHash<QString,int> occurrences;
    for (const auto& folder : library.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name)) {
        QDir dir(folder.absoluteFilePath());
        auto path = localFile(dir, "game.json");
        if (path.isEmpty()) { ++skipped; continue; }
        auto game = read(path).object();
        ++occurrences[game["id"].toString().trimmed()];
        manifests.append({dir,game});
    }
    for (const auto& [dir,game] : manifests) {
        auto id = game["id"].toString().trimmed();
        if (id.isEmpty() || occurrences.value(id) != 1) {
            ++skipped;
            continue;
        }
        auto rom = game["rom"].toString();
        auto cover = game["cover"].toString();
        auto ext = QFileInfo(cover).suffix().toLower();
        QString art;
        if (ext == "png" || ext == "jpg" || ext == "jpeg") art = localFile(dir,cover);
        auto stamp = QDateTime::fromString(game["lastPlayed"].toString(), Qt::ISODate);
        if (!add("game:" + id, game["title"].toString().trimmed(),
                 platform(QFileInfo(rom)), art.isEmpty() ? QString{} : root.relativeFilePath(art),
                 stamp.isValid() ? stamp.toMSecsSinceEpoch() : 0, "Library", !localFile(dir, rom).isEmpty()))
            return false;
    }
    // Direct Player files are discovered in place. Content keys match the Player's save folders.
    for (const auto& file : root.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name)) {
        auto type = platform(file);
        if (type.isEmpty()) continue;
        QFile rom(file.absoluteFilePath());
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (file.size() > 32*1024*1024 || !rom.open(QIODevice::ReadOnly) || !hash.addData(&rom)) {
            ++skipped;
            continue;
        }
        auto key = QString::fromLatin1(hash.result().toHex());
        auto active = QFileInfo(root.filePath("Data/" + key + "/active.json"));
        QString art;
        for (auto suffix : {".png", ".jpg", ".jpeg"}) {
            auto path = localFile(root, file.completeBaseName() + suffix);
            if (!path.isEmpty()) {
                art = root.relativeFilePath(path);
                break;
            }
        }
        if (!add("file:" + file.fileName(), file.completeBaseName(), type, art,
                 active.exists() ? active.lastModified().toMSecsSinceEpoch() : 0, "Local file", true))
            return false;
    }
    if (!db.commit()) return false;
    message = QString("%1 indexed").arg(ids.size());
    if (skipped) message += QString("   /   %1 skipped").arg(skipped);
    if (!prefs.isArray() && root.exists("Config/favourites.json")) message += "   /   Invalid favourites file";
    return true;
}

void Catalog::rebuild() {
    if (!scan()) {
        db.rollback();
        message = "Index unavailable. Check storage and SQLite.";
    }
    refresh();
}

void Catalog::filter(QString text, QString platform, int tab) {
    queryText = folded(text.trimmed());
    system = platform;
    section = tab;
    refresh();
}

void Catalog::refresh() {
    results.clear();
    QSqlQuery q(db);
    q.prepare("SELECT id,title,platform,cover,played,favourite,source,available FROM games "
              "WHERE instr(search,?) AND (?='' OR platform=?) AND (?!=1 OR favourite) AND (?!=2 OR played>0) "
              "ORDER BY CASE WHEN ?=2 THEN played END DESC, search,id");
    q.addBindValue(queryText.isEmpty() ? QStringLiteral("") : queryText);
    auto type = system.isEmpty() ? QStringLiteral("") : system;
    q.addBindValue(type);
    q.addBindValue(type);
    for (int i=0; i<3; ++i) q.addBindValue(section);
    if (q.exec()) while (q.next()) {
        auto art = q.value(3).toString();
        auto played = q.value(4).toLongLong();
        results.append(QVariantMap{{"id",q.value(0)}, {"title",q.value(1)}, {"platform",q.value(2)},
            {"cover",art.isEmpty() ? QUrl{} : QUrl::fromLocalFile(root.filePath(art))},
            {"played",played ? QDateTime::fromMSecsSinceEpoch(played).toString("d MMM yyyy") : QString{}},
            {"starred",q.value(5).toBool()}, {"source",q.value(6)}, {"available",q.value(7).toBool()}});
    }
    emit changed();
}

void Catalog::favourite(const QString& id) {
    auto path = root.filePath("Config/favourites.json");
    QLockFile lock(path + ".lock");
    bool enabled = false;
    auto save = [&] {
        if (!lock.tryLock()) return false;
        auto doc = read(path);
        if (QFile::exists(path) && !doc.isArray()) return false;
        auto list = doc.array();
        enabled = !list.contains(id);
        if (enabled) list.append(id);
        else while (list.contains(id)) list.removeAt(list.toVariantList().indexOf(id));
        QSaveFile file(path);
        auto data = QJsonDocument(list).toJson();
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
    };
    if (!save()) {
        message = "Cannot update favourites. Check Config.";
        emit changed();
        return;
    }
    QSqlQuery q(db);
    q.prepare("UPDATE games SET favourite=? WHERE id=?");
    q.addBindValue(int(enabled));
    q.addBindValue(id);
    if (q.exec()) refresh();
    else rebuild();
}
