#include "library.hpp"
#include "patch.hpp"
#include "../shared/game_lock.hpp"
#include "../shared/save_size.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>
#include <filesystem>

namespace library {
namespace fs = std::filesystem;
QString digest(QByteArrayView bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}

namespace {
void check(bool value, const char* error = "Storage verification failed. Check permissions and free space.") {
    if (!value) throw std::runtime_error(error);
}

QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
bool validId(const QString& id) {
    return !QUuid(id).isNull() && QUuid(id).toString(QUuid::WithoutBraces) == id;
}
bool simple(const QString& name) {
    return !name.isEmpty() && name != "." && name != ".." &&
        !name.contains('/') && !name.contains('\\') && !name.contains(':');
}

void plain(const QString& path) {
    DWORD flags = GetFileAttributesW(storagePath(path.toStdWString()).c_str());
    check(flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT),
          "Missing file or unsupported link in managed storage.");
}

QByteArray read(const QString& path, qint64 limit = 1024*1024) {
    plain(path);
    QFile f(path);
    check(f.open(QIODevice::ReadOnly) && f.size() <= limit, "Cannot read file or file too large.");
    auto bytes = f.read(limit+1);
    check(bytes.size() == f.size() && bytes.size() <= limit && f.error() == QFile::NoError);
    return bytes;
}

QJsonObject json(const QString& path) {
    auto doc = QJsonDocument::fromJson(read(path, 8*1024*1024));
    check(doc.isObject(), "Invalid game or backup metadata.");
    return doc.object();
}

void write(const QString& path, const QByteArray& data) {
    QSaveFile f(path);
    check(f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit());
}
void verified(const QString& path, const QByteArray& bytes) {
    check(!QFile::exists(path), "Destination already exists.");
    write(path,bytes);
    check(read(path,bytes.size()) == bytes);
}

QString fileHash(const QString& path) {
    plain(path);
    QFile f(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    check(f.open(QIODevice::ReadOnly) && hash.addData(&f) && f.error() == QFile::NoError);
    return QString::fromLatin1(hash.result().toHex());
}

// Filesystem iteration throws on inaccessible directories. A partial walk must
// never be mistaken for a complete backup, even when both walks would skip it.
QJsonObject inventory(const QDir& dir, const QDir* copy = nullptr) {
    plain(dir.absolutePath());
    QJsonObject hashes;
    auto base = storagePath(dir.filesystemAbsolutePath());
    for (const auto& item : fs::recursive_directory_iterator(base)) {
        auto relative = QString::fromStdWString(item.path().lexically_relative(base).generic_wstring());
        auto file = dir.filePath(relative);
        plain(file);
        check(!relative.startsWith("../") && !QDir::isAbsolutePath(relative));
        if (relative == "game.lock") continue;
        if (item.is_directory()) {
            if (copy) check(copy->mkpath(relative));
            continue;
        }
        check(item.is_regular_file() && item.path().filename() != L"profile.lock",
              "Close all profiles before copying progress.");
        hashes.insert(relative,fileHash(file));
        if (copy) check(QFile::copy(file,copy->filePath(relative)));
    }
    return hashes;
}

void copyTree(const QDir& from, const QDir& to) {
    check(!to.exists() && QDir().mkpath(to.absolutePath()));
    auto hashes = inventory(from,&to);
    check(hashes == inventory(to) && hashes == inventory(from), "Backup verification failed.");
}

QDir subdir(const QDir& dir, const QString& name) {
    check(simple(name));
    auto path = dir.filePath(name);
    check(dir.mkpath(name));
    plain(path);
    return QDir(path);
}

void setCover(Entry& game, const QString& source) {
    if (source.isEmpty()) return;
    auto bytes = read(source,16*1024*1024);
    auto ext = QFileInfo(source).suffix().toLower();
    check((ext == "png" || ext == "jpg" || ext == "jpeg") &&
          !QImage::fromData(bytes, ext == "png" ? "PNG" : "JPEG").isNull(), "Choose a valid PNG or JPEG.");
    QString name = "cover-" + uuid() + "." + ext;
    verified(game.dir.filePath(name), bytes);
    game.meta["cover"] = name;
}

void publish(const Entry& game) {
    auto data = QJsonDocument(game.meta).toJson();
    check(data.size() <= 1024*1024, "Version history too large.");
    write(game.dir.filePath("game.json"),data);
}

void current(const Entry& game) {
    plain(game.dir.absolutePath());
    check(load(game.dir).meta == game.meta, "Library entry changed. Refresh and try again.");
}

void migrate(const Entry& from, const Entry& to, const QDir& stage, int capacity) {
    QDir old(from.dataPath());
    if (!old.exists()) return;
    plain(old.absolutePath());
    QDir target(stage.filePath("Data/"+to.meta["sha256"].toString()));
    check(QDir().mkpath(target.absolutePath()));
    if (old.exists("active.json")) verified(target.filePath("active.json"), read(old.filePath("active.json")));
    if (!old.exists("Profiles")) return;
    QDir profiles(old.filePath("Profiles"));
    plain(profiles.absolutePath());
    for (auto name : profiles.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        check(simple(name));
        QDir profile(profiles.filePath(name));
        plain(profile.absolutePath());
        auto dest = subdir(subdir(target,"Profiles"),name);
        if (profile.exists("profile.json")) {
            auto meta = json(profile.filePath("profile.json"));
            meta["rom"] = to.meta["sha256"];
            verified(dest.filePath("profile.json"), QJsonDocument(meta).toJson());
        }
        if (profile.exists("Saves/game.sav")) {
            auto save = read(profile.filePath("Saves/game.sav"),131072);
            check(compatibleSave(save.size(),capacity), "Incompatible in-game save size. Update cancelled.");
            verified(subdir(dest,"Saves").filePath("game.sav"),save);
        }
    }
}

QString snapshot(const Entry& game) {
    check(fileHash(game.romPath()) == game.meta["sha256"].toString(), "Current ROM changed outside the library.");
    auto backups = subdir(game.dir,"Backups");
    QString id = uuid();
    QTemporaryDir stage(backups.filePath(".stage-XXXXXX"));
    check(stage.isValid());
    QDir folder(stage.path());
    copyTree(game.version(), QDir(folder.filePath("version")));
    verified(folder.filePath("game.json"), read(game.dir.filePath("game.json")));
    auto sums = QJsonDocument(inventory(folder)).toJson(QJsonDocument::Compact);
    check(sums.size() <= 8*1024*1024, "Backup file list too large for verified recovery.");
    verified(folder.filePath("checksums.json"),sums);
    check(backups.rename(stage.path(),id));
    stage.setAutoRemove(false);
    return id;
}

Entry switchTo(const Entry& old, Entry next, QTemporaryDir& stage) {
    QString backup = snapshot(old);
    auto history = old.meta["history"].toArray();
    history.prepend(QJsonObject{{"backup",backup},{"sha256",old.meta["sha256"]},
        {"checksum",fileHash(old.dir.filePath("Backups/"+backup+"/checksums.json"))},
        {"time",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}});
    next.meta["history"] = history;
    check(QDir().rename(stage.path(),next.version().absolutePath()));
    stage.setAutoRemove(false);
    // The manifest is the sole commit point. Until it succeeds the old version
    // stays playable, even if the process exits after the directory rename.
    publish(next);
    return next;
}
}

QDir Entry::version() const {
    check(validId(revision()), "Invalid game revision.");
    return QDir(dir.filePath("Game/"+revision()));
}
QString Entry::romPath() const {
    auto name = meta["rom"].toString();
    check(simple(name), "Invalid managed filename.");
    return version().filePath(name);
}
QString Entry::dataPath() const {
    auto sha = meta["sha256"].toString();
    check(QRegularExpression("^[0-9a-f]{64}$").match(sha).hasMatch());
    return version().filePath("Data/"+sha);
}

Entry load(const QDir& dir) {
    plain(dir.absolutePath());
    Entry game{dir,json(dir.filePath("game.json"))};
    check(validId(game.meta["id"].toString()) && game.meta["format"].toInt() == 1 &&
          game.meta["history"].isArray(), "This entry is not managed. Import it first.");
    plain(dir.filePath("Game"));
    plain(game.version().absolutePath());
    plain(game.romPath());
    if (game.version().exists("Data")) plain(game.version().filePath("Data"));
    if (QFileInfo::exists(game.dataPath())) plain(game.dataPath());
    return game;
}

QString moveRemoved(const QDir& root, const QString& id, const QString& file, const QString& hash) {
    const QFileInfo rom(file);
    const bool loose = id.startsWith("file:");
    check(rom.isFile() && !hash.isEmpty() && digest(read(file,32*1024*1024)) == hash,
          "ROM changed or missing. Refresh the library first.");
    QString source = file;
    if (loose) {
        check(rom.absolutePath() == root.absolutePath() && id == "file:" + rom.fileName());
        const auto data = root.filePath("Data/" + hash);
        if (QFileInfo::exists(data)) {
            plain(root.filePath("Data"));
            plain(data);
            GameLock lock(data.toStdWString(),true);
        }
    } else {
        auto dir = rom.dir();
        plain(root.filePath("Library"));
        check(dir.cdUp() && dir.cdUp() && QFileInfo(dir.absolutePath()).absolutePath() ==
              QDir(root.filePath("Library")).absolutePath());
        plain(dir.absolutePath());
        GameLock lock(dir.filesystemAbsolutePath(),true);
        const auto game = load(dir);
        check(id == "game:" + game.meta["id"].toString() && file == game.romPath() &&
              hash == game.meta["sha256"].toString(), "Game changed. Refresh the library first.");
        source = dir.absolutePath();
    }
    // Windows requires the game.lock handle to be closed before renaming its parent.
    // MoveFileW never replaces an existing destination or falls back to copy/delete.
    check(root.mkpath("Removed"));
    plain(root.filePath("Removed"));
    QDir removed(root.filePath("Removed"));
    const auto slot = uuid();
    check(removed.mkdir(slot));
    const auto target = removed.filePath(slot + "/" + QFileInfo(source).fileName());
    if (!MoveFileW(storagePath(source.toStdWString()).c_str(),storagePath(target.toStdWString()).c_str())) {
        removed.rmdir(slot);
        throw std::runtime_error("Cannot move game to Removed. Close open files and try again.");
    }
    return target;
}

Rom inspect(const QString& path, const QString& patchPath) {
    QFileInfo info(path);
    auto type = info.suffix().toUpper();
    check(type == "GB" || type == "GBC" || type == "GBA", "Choose a GB, GBC or GBA ROM.");
    auto bytes = read(path,patch::limit);
    if (!patchPath.isEmpty()) bytes = patch::apply(bytes,read(patchPath,2*patch::limit));
    check(bytes.size() >= 0x150, "ROM too small.");
    // mGBA can autodetect a game despite an incorrect extension.
    bool gba = static_cast<unsigned char>(bytes[0xb2]) == 0x96;
    bool gb = bytes.mid(0x104,4) == QByteArray::fromHex("ceed6666");
    check(type == "GBA" ? gba && !gb : gb, "ROM header does not match the selected platform.");
    QTemporaryDir temp;
    check(temp.isValid());
    auto file = temp.filePath("check."+type.toLower());
    verified(file,bytes);
    QProcess probe;
    probe.start(QCoreApplication::applicationDirPath()+"/ROMGarden.Player.exe",{file,"--inspect"});
    check(probe.waitForFinished(15000) && probe.exitStatus() == QProcess::NormalExit && !probe.exitCode(),
          "The Player could not validate this ROM. Check the file and installed core.");
    bool ok = false;
    int capacity = probe.readAllStandardOutput().trimmed().toInt(&ok);
    check(ok && capacity >= 0, "Cannot determine save capacity.");
    return {bytes, info.fileName(), digest(bytes), type, capacity};
}

Entry importRom(const QDir& root, const Rom& rom, const QString& title,
                const QString& cover, bool copyProgress) {
    check(!title.trimmed().isEmpty() && simple(rom.file) && digest(rom.data) == rom.sha);
    auto library = subdir(root,"Library");
    auto id = uuid();
    auto label = title.trimmed().left(42).replace(QRegularExpression("[^a-zA-Z0-9 _-]"),"_");
    QString name = label + " - " + id.left(8);
    QTemporaryDir temp(library.filePath(".import-XXXXXX"));
    check(temp.isValid());
    Entry game{QDir(temp.path()),{{"format",1},{"id",id},{"revision",uuid()},
        {"title",title.trimmed()},{"rom",rom.file},{"sha256",rom.sha},{"history",QJsonArray{}}}};
    check(game.dir.mkpath("Game/"+game.revision()));
    verified(game.romPath(),rom.data);
    setCover(game,cover);
    if (copyProgress) {
        auto original = root.filePath("Data/"+rom.sha);
        plain(original);
        GameLock lock(fs::path(original.toStdWString()),true);
        copyTree(QDir(original),QDir(game.dataPath()));
    }
    publish(game);
    check(library.rename(temp.path(),name), "Could not create an independent library folder.");
    temp.setAutoRemove(false);
    game.dir = QDir(library.filePath(name));
    return game;
}

Entry update(const Entry& game, const Rom& rom) {
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    check(QFileInfo(game.romPath()).suffix().toUpper() == rom.platform, "Choose the same platform.");
    check(game.meta["sha256"].toString() != rom.sha, "This ROM is already installed.");
    check(digest(rom.data) == rom.sha);
    auto next = game;
    next.meta["revision"] = uuid();
    next.meta["sha256"] = rom.sha;
    QTemporaryDir stage(game.dir.filePath("Game/.stage-XXXXXX"));
    check(stage.isValid());
    verified(stage.filePath(game.meta["rom"].toString()),rom.data);
    migrate(game,next,QDir(stage.path()),rom.capacity);
    return switchTo(game,next,stage);
}

Entry rollback(const Entry& game, const QString& backup) {
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    check(validId(backup));
    QJsonObject record;
    for (auto value : game.meta["history"].toArray())
        if (value.toObject()["backup"].toString() == backup) record = value.toObject();
    check(!record.isEmpty(), "Unknown backup.");
    plain(game.dir.filePath("Backups"));
    QDir folder(game.dir.filePath("Backups/"+backup));
    plain(folder.absolutePath());
    auto index = folder.filePath("checksums.json");
    check(fileHash(index) == record["checksum"].toString(), "Backup inventory damaged.");
    auto actual = inventory(folder);
    actual.remove("checksums.json");
    check(actual == json(index), "Backup is incomplete or damaged.");
    auto saved = json(folder.filePath("game.json"));
    check(saved["id"] == game.meta["id"] && saved["sha256"] == record["sha256"]);
    auto next = game;
    next.meta["revision"] = uuid();
    next.meta["sha256"] = saved["sha256"];
    QTemporaryDir stage(game.dir.filePath("Game/.stage-XXXXXX"));
    check(stage.isValid());
    QDir destination(stage.path());
    auto copied = inventory(QDir(folder.filePath("version")),&destination);
    check(copied == inventory(destination) &&
          copied.value(game.meta["rom"].toString()) == saved["sha256"]);
    for (auto it = copied.begin(); it != copied.end(); ++it)
        check(actual.value("version/"+it.key()) == it.value());
    return switchTo(game,next,stage);
}

void edit(const Entry& game, const QString& title, const QString& cover) {
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    auto next = game;
    check(!title.trimmed().isEmpty(), "Enter a title.");
    next.meta["title"] = title.trimmed();
    setCover(next,cover);
    publish(next);
}
}
