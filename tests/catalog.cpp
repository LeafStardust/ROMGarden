#include "catalog.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); return 1; } } while (false)

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());
    QDir root(dir.path());
    auto write = [&](const QString& path, QByteArray content) {
        QFile file(root.filePath(path));
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    };
    for (auto folder : {"A","B","C","D"}) CHECK(root.mkpath(QString("Library/") + folder));
    CHECK(write("Library/A/game.json",R"({"id":"1","title":"Orchard","rom":"test.GBA","cover":"cover.png","lastPlayed":"2026-01-01T01:00:00Z"})"));
    CHECK(write("Library/A/test.GBA","fixture"));
    CHECK(write("Library/A/cover.png","fixture"));
    CHECK(write("Library/B/game.json",R"({"id":"2","title":"Orchard","rom":"test.gb","cover":"../../outside.png"})"));
    CHECK(write("Library/C/game.json","bad"));
    CHECK(write("Library/D/game.json",R"({"id":"1","title":"Duplicate","rom":"test.gb"})"));
    CHECK(write("outside.png","fixture"));
    CHECK(write("Wild%flower.gbc","fixture"));
    {
        Catalog library(dir.path());
        CHECK(library.games().size() == 2);
        CHECK(library.status().contains("3 skipped"));
        CHECK(root.remove("Library/D/game.json"));
        library.rebuild();
        CHECK(library.games().size() == 3);
        CHECK(library.status().contains("2 skipped"));
        library.filter("ORCHARD", "GBA", 0);
        CHECK(library.games().size() == 1);
        auto item = library.games().first().toMap();
        CHECK(item["cover"].toUrl().isLocalFile() && item["available"].toBool());
        library.favourite(item["id"].toString());
        library.filter("", "", 1);
        CHECK(library.games().size() == 1);
        library.filter("", "", 2);
        CHECK(library.games().size() == 1);
        library.filter("", "GB", 0);
        CHECK(library.games().size() == 1);
        item = library.games().first().toMap();
        CHECK(!item["available"].toBool() && item["cover"].toUrl().isEmpty());
        library.filter("%","",0);
        CHECK(library.games().size() == 1);
        CHECK(library.games().first().toMap()["cover"].toUrl().isEmpty());
        CHECK(write("Wild%flower.png","fixture"));
        library.rebuild();
        CHECK(library.games().size() == 1);
        CHECK(library.games().first().toMap()["cover"].toUrl().fileName() == "Wild%flower.png");
    }
    CHECK(root.rename("Library/A","Library/Renamed"));
    CHECK(write("Data/library.db","corrupt index"));
    Catalog restored(dir.path());
    restored.filter("", "", 1);
    CHECK(restored.games().size() == 1);
    CHECK(restored.games().first().toMap()["title"] == "Orchard");
    restored.favourite("game:1");
    CHECK(restored.games().isEmpty());
    CHECK(write("Config/favourites.json","broken"));
    restored.favourite("game:1");
    CHECK(restored.status().contains("Cannot update"));
    return 0;
}
