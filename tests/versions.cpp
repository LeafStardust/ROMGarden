#include "catalog.hpp"
#include "ds_fixture.hpp"
#include "library.hpp"
#include "patch.hpp"
#include "../src/shared/game_lock.hpp"
#include <QCoreApplication>
#include <QProcess>
#include <QImage>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QtEndian>
#include <iostream>

#define CHECK(x) do { if (!(x)) throw std::runtime_error("Failed " #x); } while(false)

template<class F> void fails(F f) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Expected rejection");
}

void put(QString file, QByteArray data) {
    CHECK(QDir().mkpath(QFileInfo(file).absolutePath()));
    QFile out(file);
    CHECK(out.open(QIODevice::WriteOnly) && out.write(data) == data.size());
}

QByteArray get(QString file) {
    QFile in(file);
    CHECK(in.open(QIODevice::ReadOnly));
    return in.readAll();
}

QByteArray checksums(QByteArray patch, QByteArray source, QByteArray target) {
    auto append = [&](quint32 n) {
        n = qToLittleEndian(n);
        patch.append(reinterpret_cast<const char*>(&n),4);
    };
    append(patch::crc(source));
    append(patch::crc(target));
    append(patch::crc(patch));
    return patch;
}

void patches() {
    CHECK(patch::crc("123456789") == 0xcbf43926);
    auto ips = QByteArray("PATCH") + QByteArray::fromHex("0000010000000258") + "EOF";
    CHECK(patch::apply("abcd",ips) == "aXXd");
    CHECK(patch::apply("abcd",ips+QByteArray::fromHex("000003")) == "aXX");
    // Source read, literal, relative source copy and overlapping target copy.
    auto bps = checksums("BPS1"+QByteArray::fromHex("83888080")+
                         QByteArray::fromHex("815886828f80"),"abc","aXbcaXbc");
    CHECK(patch::apply("abc",bps) == "aXbcaXbc");
    auto ups = checksums("UPS1"+QByteArray::fromHex("8383812000"),"abc","aBc");
    CHECK(patch::apply("abc",ups) == "aBc");
    CHECK(patch::apply("aBc",ups) == "abc");
    for (const auto& p : {bps,ups}) {
        fails([&]{ patch::apply("bad",p); });
        fails([&]{ patch::apply("abc",p+"!"); });
    }
    fails([&]{ patch::apply("abc","PATCH"); });
}

void versions() {
    using namespace library;
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    // Force nested profile and backup paths beyond the legacy Windows limit.
    QDir root(tmp.filePath("portable-library-with-long-paths-" + QString(40,'x')));
    CHECK(QDir().mkpath(root.absolutePath()));
    QByteArray gb(32768,0);
    gb.replace(256,8,QByteArray::fromHex("c3500100ceed6666"));
    gb[0x147] = 3;
    gb[0x149] = 2;
    gb.replace(336,10,QByteArray::fromHex("3e0aea00002100a03418"));
    gb[346] = char(0xfe);
    QString file = root.filePath("Test.gb");
    put(file,gb);
    auto rom = inspect(file);
    CHECK(rom.capacity == 8192);
    QString ips = root.filePath("update.ips");
    put(ips,"PATCH"+QByteArray::fromHex("000200000101")+"EOF");
    auto changed = inspect(file,ips);
    CHECK(changed.sha != rom.sha && get(file) == gb);
    auto sourceData = root.filePath("Data/"+rom.sha);
    auto originalSave = sourceData+"/Profiles/default/Saves/game.sav";
    put(originalSave,QByteArray(8192,'o'));
    {
        GameLock playing(std::filesystem::path(sourceData.toStdWString()),false);
        fails([&]{ importRom(root,rom,"Busy",{},true); });
    }
    auto game = importRom(root,rom,"Test",{},true);
    CHECK(get(game.dataPath()+"/Profiles/default/Saves/game.sav") == get(originalSave));
    auto copy = importRom(root,rom,"Test",{},false);
    CHECK(game.dir != copy.dir && game.meta["id"] != copy.meta["id"]);
    QImage art(32,32,QImage::Format_RGB32);
    art.fill(Qt::green);
    auto icon = root.filePath("Test.icon.png");
    CHECK(art.save(icon));
    changeArt(game,"icon",icon);
    game = load(game.dir);
    CHECK(get(game.dir.filePath(game.meta["icon"].toString())) == get(icon));
    fails([&]{ changeArt(game,"cover",file); });
    const auto originalId = game.meta["id"].toString();
    changeArt(game,"icon",{});
    game = load(game.dir);
    CHECK(!game.meta.contains("icon") && game.meta["id"] == originalId);
    CHECK(get(game.dataPath()+"/Profiles/default/Saves/game.sav") == get(originalSave));
    Catalog catalog(root.path());
    CHECK(catalog.games().size() == 3 && catalog.duplicate("test",rom.sha).contains("Identical"));
    QProcess player;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("SDL_VIDEO_DRIVER","dummy");
    environment.insert("SDL_AUDIO_DRIVER","dummy");
    environment.insert("SDL_RENDER_DRIVER","software");
    player.setProcessEnvironment(environment);
    auto launch = [&](const Entry& entry, bool active) {
        player.start(QCoreApplication::applicationDirPath()+"/ROMGarden.Player.exe",{entry.romPath(),"--smoke"});
        CHECK(player.waitForFinished(15000));
        auto error = player.readAllStandardError();
        if (player.exitStatus() != QProcess::NormalExit || (player.exitCode() == 0) != active) {
            std::cerr << "Player exit " << player.exitCode() << " after "
                      << entry.meta["history"].toArray().size() << " changes: " << error.constData() << '\n';
            throw std::runtime_error("Managed launch failed");
        }
        if (!active) CHECK(error.contains("inactive"));
    };
    launch(game,true);
    QString save = "/Profiles/default/Saves/game.sav";
    QString state = "/Profiles/default/States/quick.state";
    CHECK(get(game.dataPath()+save).size() == 8192);
    CHECK(!QFile::exists(copy.dataPath()+save));
    put(game.dataPath()+state,"old state");
    put(game.dataPath()+save,QByteArray(8192,'a'));
    put(game.dataPath()+"/Profiles/2/Saves/game.sav",QByteArray(8192,'b'));
    auto unchanged = [&] { CHECK(load(game.dir).meta == game.meta && get(game.romPath()) == gb); };
    {
        GameLock playing(game.dir.filesystemAbsolutePath(),false);
        fails([&]{ update(game,changed); });
    }
    fails([&]{ update(game,rom); });
    auto incompatible = changed;
    incompatible.capacity = 512;
    fails([&]{ update(game,incompatible); });
    incompatible = changed;
    incompatible.platform = "GBA";
    fails([&]{ update(game,incompatible); });
    unchanged();
    put(game.dir.filePath("Backups"),"blocked");
    fails([&]{ update(game,changed); });
    unchanged();
    CHECK(QFile::remove(game.dir.filePath("Backups")));
    auto next = update(game,changed);
    CHECK(next.meta["id"] == game.meta["id"] && get(next.romPath()) == changed.data);
    CHECK(get(next.dataPath()+save) == QByteArray(8192,'a'));
    CHECK(get(next.dataPath()+"/Profiles/2/Saves/game.sav") == QByteArray(8192,'b'));
    CHECK(!QFile::exists(next.dataPath()+state));
    put(next.dataPath()+save,QByteArray(8192,'z'));
    auto previous = [](const Entry& e) {
        return e.meta["history"].toArray().first().toObject()["backup"].toString();
    };
    auto restored = rollback(next,previous(next));
    CHECK(get(restored.romPath()) == gb && get(restored.dataPath()+state) == "old state");
    CHECK(get(restored.dataPath()+save) == QByteArray(8192,'a'));
    auto redo = rollback(restored,previous(restored));
    CHECK(get(redo.dataPath()+save) == QByteArray(8192,'z'));
    put(redo.dir.filePath("Backups/"+previous(redo)+"/version/Test.gb"),"damaged");
    fails([&]{ rollback(redo,previous(redo)); });
    CHECK(load(redo.dir).meta == redo.meta && get(redo.dataPath()+save) == QByteArray(8192,'z'));
    CHECK(get(file) == gb && get(originalSave) == QByteArray(8192,'o'));
    launch(game,false);
    launch(redo,true);
    const auto beforeMove = get(redo.dataPath()+save);
    CHECK(beforeMove.size() == 8192);
    auto id = "game:" + redo.meta["id"].toString();
    auto hash = redo.meta["sha256"].toString();
    {
        GameLock busy(redo.dir.filesystemAbsolutePath(),false);
        fails([&]{ moveRemoved(root,id,redo.romPath(),hash); });
    }
    fails([&]{ moveRemoved(root,"game:wrong",redo.romPath(),hash); });
    auto moved = moveRemoved(root,id,redo.romPath(),hash);
    CHECK(!redo.dir.exists() && get(file) == gb);
    auto archived = load(QDir(moved));
    CHECK(archived.meta == redo.meta);
    CHECK(get(archived.dataPath()+save) == beforeMove);
    int skipped = 0;
    auto bin = scanRemoved(root,skipped);
    CHECK(bin.size() == 1 && bin.first().bytes >= beforeMove.size() && !skipped);
    {
        GameLock busy(archived.dir.filesystemAbsolutePath(),false);
        fails([&]{ purgeRemoved(root,bin); });
    }
    restoreRemoved(root,bin.first());
    CHECK(load(redo.dir).meta == redo.meta);
    {
        GameLock busy(sourceData.toStdWString(),false);
        fails([&]{ moveRemoved(root,"file:Test.gb",file,rom.sha); });
    }
    fails([&]{ moveRemoved(root,"file:Test.gb",file,"wrong"); });
    auto loose = moveRemoved(root,"file:Test.gb",file,rom.sha);
    CHECK(!QFileInfo::exists(file) && get(loose) == gb && get(originalSave) == QByteArray(8192,'o'));
    bin = scanRemoved(root,skipped);
    CHECK(bin.size() == 1 && bin.first().bytes == gb.size());
    put(file,"different");
    fails([&]{ restoreRemoved(root,bin.first()); });
    CHECK(get(file) == "different" && get(loose) == gb);
    put(root.filePath("Removed/keep.txt"),"untouched");
    moveRemoved(root,id,redo.romPath(),hash);
    auto all = scanRemoved(root,skipped);
    CHECK(all.size() == 2 && skipped == 1);
    auto loosePath = storagePath(loose.toStdWString());
    CHECK(SetFileAttributesW(loosePath.c_str(),FILE_ATTRIBUTE_READONLY));
    fails([&]{ purgeRemoved(root,scanRemoved(root,skipped)); });
    CHECK(SetFileAttributesW(loosePath.c_str(),FILE_ATTRIBUTE_NORMAL));
    CHECK(scanRemoved(root,skipped).size() == 2);
    put(loose,"changed");
    fails([&]{ purgeRemoved(root,all); });
    CHECK(scanRemoved(root,skipped).size() == 2);
    purgeRemoved(root,scanRemoved(root,skipped));
    CHECK(scanRemoved(root,skipped).isEmpty() && skipped == 1);
    CHECK(get(file) == "different" && get(originalSave) == QByteArray(8192,'o'));
    CHECK(get(root.filePath("Removed/keep.txt")) == "untouched");
}

void dsLibrary() {
    using namespace library;
    QTemporaryDir dir;
    CHECK(dir.isValid());
    QDir root(dir.path());
    auto source = dir.filePath("Fixture.NDS");
    auto fixture = dsFixture();
    QByteArray bytes(fixture.data(),fixture.size());
    put(source,bytes.left(1024));
    fails([&]{ inspect(source); });
    put(source,bytes);
    auto rom = inspect(source);
    CHECK(rom.platform == "NDS" && rom.capacity == 0); // Homebrew has no save chip.
    auto ips = dir.filePath("test.ips");
    put(ips,"PATCH"+QByteArray::fromHex("000000000154")+"EOF");
    auto patched = inspect(source,ips);
    CHECK(patched.data[0] == 'T' && patched.sha != rom.sha && get(source) == bytes);
    QByteArray large(patch::limit + 1,0);
    fails([&]{ patch::apply(large,get(ips)); });
    CHECK(patch::apply(large,get(ips),true).size() == large.size());
    auto entry = importRom(root,rom,"Test DS",{},false);
    CHECK(get(entry.romPath()) == bytes);
    const QByteArray save(1024*1024,'d');
    put(entry.dataPath()+"/screens.json","{}");
    put(entry.dataPath()+"/Profiles/default/Saves/game.sav",save);
    bytes[0] = 'T';
    put(source,bytes);
    auto next = inspect(source);
    fails([&]{ update(entry,next); });
    CHECK(get(entry.dataPath()+"/Profiles/default/Saves/game.sav") == save);
    next.capacity = save.size(); // Model a compatible cartridge for the migration test.
    auto updated = update(entry,next);
    CHECK(get(updated.dataPath()+"/screens.json") == "{}");
    CHECK(get(updated.dataPath()+"/Profiles/default/Saves/game.sav") == save);
}

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try { patches(); versions(); dsLibrary(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
