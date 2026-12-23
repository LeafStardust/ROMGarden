#include "actions.hpp"
#include <QApplication>
#include <QInputDialog>
#include <QMessageBox>
#include <QProgressBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEndian>
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Failed at line %d: %s\n",__LINE__,#x); return 1; } } while (false)

int main(int argc, char** argv) {
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    QTemporaryDir source, root;
    CHECK(source.isValid() && root.isValid());
    QByteArray data(16*1024*1024,0);
    data.replace(0,16,"ROMGARDEN   RGM1");
    for (auto header : {0x20,0x30}) {
        quint32 offset = header == 0x20 ? 0x200 : 0x8000;
        quint32 address = header == 0x20 ? 0x02000000 : 0x03800000;
        for (quint32 value : {offset,address,address,4u}) {
            qToLittleEndian(value,data.data()+header);
            header += 4;
        }
        qToLittleEndian<quint32>(0xeafffffe,data.data()+offset);
    }
    QFile file(source.filePath("Import.nds"));
    CHECK(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
    file.close();
    Catalog catalog(root.path());
    Actions actions(catalog,root.path());
    const auto url = QUrl::fromLocalFile(file.fileName());
    // A full scan would pick up this unrelated loose file during import.
    QFile extra(root.filePath("Later.gb"));
    CHECK(extra.open(QIODevice::WriteOnly));
    extra.close();
    bool confirmed = false, cancel = false, reentered = false;
    int checking = 0, copying = 0;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&] {
        auto modal = QApplication::activeModalWidget();
        if (!modal) return;
        if (modal->findChild<QProgressBar*>()) {
            if (confirmed) ++copying;
            else ++checking;
            reentered |= actions.run("drop",{},url);
        } else if (auto input = qobject_cast<QInputDialog*>(modal)) {
            if (cancel) input->reject();
            else input->accept();
        } else if (auto box = qobject_cast<QMessageBox*>(modal)) {
            if (box->windowTitle() == "Import game") {
                confirmed = true;
                box->done(QMessageBox::Yes);
            } else {
                qWarning("%s",qPrintable(box->text()));
                box->reject();
            }
        }
    });
    timer.start(2);
    CHECK(actions.run("drop",{},url));
    CHECK(checking && copying && !reentered && catalog.games().size() == 1);
    const auto row = catalog.games().first().toMap();
    const auto id = row["id"].toString();
    CHECK(row["platform"] == "NDS" && catalog.contentHash(id) == library::digest(data));
    CHECK(!catalog.duplicate({},catalog.contentHash(id)).isEmpty());
    cancel = true;
    CHECK(!actions.run("drop",{},url));
    CHECK(catalog.rebuild() && catalog.games().size() == 2);
    catalog.filter({},"NDS",0);
    CHECK(catalog.games().size() == 1 && catalog.games().first().toMap() == row);
    return 0;
}
