#include "actions.hpp"
#include "library.hpp"
#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QProgressBar>
#include <QThread>
#include <QVBoxLayout>
#include <QJsonArray>
#include <QMessageBox>
#include <QScopedValueRollback>
#include <QProcess>
#include <QLocale>
#include <algorithm>
#include <filesystem>
#include <future>
#include <memory>

QVariantMap Actions::recycleBin() {
    QVariantList rows;
    qint64 total = 0;
    int skipped = 0;
    removed.clear();
    try {
        removed = library::scanRemoved(root,skipped);
    } catch (const std::exception&) {
        return {{"error","Cannot read Removed. Check the folder and permissions."}};
    }
    for (const auto& item : removed) {
        total += item.bytes;
        rows.append(QVariantMap{{"slot",item.slot},{"title",item.title},{"managed",!item.gameId.isEmpty()},
                                {"size",QLocale().formattedDataSize(item.bytes)}});
    }
    return {{"rows",rows},{"size",QLocale().formattedDataSize(total)},{"skipped",skipped}};
}

QString Actions::changeBin(QString action, QString slot) {
    if (busy) return "A library operation is in progress.";
    QScopedValueRollback<bool> guard(busy,true);
    try {
        if (action == "empty") library::purgeRemoved(root,removed);
        else {
            auto item = std::find_if(removed.begin(),removed.end(),[&](const auto& r){ return r.slot == slot; });
            if (item == removed.end()) return "Reopen the Recycle Bin and select a game.";
            if (action == "restore") {
                library::restoreRemoved(root,*item);
                if (!catalog.rebuild()) return "Restored. Refresh the library to update the index.";
            } else if (action == "delete") library::purgeRemoved(root,{*item});
            else return "Unknown bin action.";
        }
        removed.clear();
        return {};
    } catch (const std::filesystem::filesystem_error&) {
        return "Files unavailable. Check the Removed folder.";
    } catch (const std::exception& error) {
        return QString::fromUtf8(error.what());
    }
}

namespace {
// Keep the import modal like the surrounding prompts. Only the worker may
// finish it, so Escape cannot abandon a partially published library entry.
class ImportProgress final : public QDialog {
public:
    void reject() override {}
};

template<class Work>
auto importStep(const QString& message, Work work) {
    ImportProgress dialog;
    dialog.setWindowTitle("ROMGarden");
    dialog.setWindowFlag(Qt::WindowCloseButtonHint, false);
    dialog.setMinimumWidth(320);
    auto layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(message, &dialog));
    auto bar = new QProgressBar(&dialog);
    bar->setRange(0, 0);
    layout->addWidget(bar);

    std::packaged_task<std::invoke_result_t<Work>()> task(std::move(work));
    auto result = task.get_future();
    std::unique_ptr<QThread> worker(QThread::create(std::move(task)));
    QObject::connect(worker.get(), &QThread::finished, &dialog, &QDialog::accept, Qt::QueuedConnection);
    worker->start();
    dialog.exec();
    worker->wait();
    return result.get();
}

const QString roms = "Game Boy and Nintendo DS ROMs (*.gb *.gbc *.gba *.nds)";
const QString patches = "Local patches (*.ips *.bps *.ups)";

bool confirm(QString title, QString message) {
    QMessageBox box(QMessageBox::Question,title,{},QMessageBox::Yes | QMessageBox::Cancel);
    box.setTextFormat(Qt::PlainText);
    box.setText(message);
    box.setDefaultButton(QMessageBox::Cancel);
    return box.exec() == QMessageBox::Yes;
}

QString titleFor(const QString& initial) {
    bool ok = false;
    auto text = QInputDialog::getText(nullptr,"ROMGarden","Game title",QLineEdit::Normal,initial,&ok);
    return ok ? text.trimmed() : QString{};
}

QString coverFor(const QString& rom) {
    QFileInfo file(rom);
    for (auto ext : {".png",".jpg",".jpeg"}) {
        auto path = file.dir().filePath(file.completeBaseName()+ext);
        if (QFileInfo(path).isFile()) return path;
    }
    return {};
}

QString summary(const library::Rom& rom) {
    return QString("%1   /   %2 bytes   /   SHA-256 %3...").arg(rom.platform)
        .arg(rom.data.size()).arg(rom.sha.left(12));
}
}

bool Actions::importOne(const QString& source, const QString& patch) {
    if (source.isEmpty()) return false;
    auto rom = importStep("Checking game...", [source,patch] {
        return library::inspect(source,patch);
    });
    auto title = titleFor(QFileInfo(patch.isEmpty() ? source : patch).completeBaseName());
    if (title.isEmpty()) return false;
    const auto artworkSource = patch.isEmpty() ? source : patch;
    auto cover = coverFor(artworkSource);
    QFileInfo base(artworkSource);
    auto icon = base.dir().filePath(base.completeBaseName()+".icon.png");
    if (!QFileInfo(icon).isFile()) icon.clear();
    auto warning = catalog.duplicate(title,rom.sha);
    auto prompt = title + "\n" + summary(rom) + "\n\n";
    if (!patch.isEmpty()) prompt += "Patch applied to a copy. IPS has no built-in checksum.\n";
    if (!cover.isEmpty()) prompt += "Copy matching artwork: " + QFileInfo(cover).fileName() + "\n";
    if (!icon.isEmpty()) prompt += "Copy game icon: " + QFileInfo(icon).fileName() + "\n";
    if (!warning.isEmpty()) prompt += warning + "\n";
    if (!confirm("Import game",prompt + "Create a separate library copy and keep the original files?")) return false;
    bool copy = false;
    if (root.exists("Data/"+rom.sha+"/Profiles")) {
        auto answer = QMessageBox::question(nullptr,"Existing progress",
            "Copy matching Player profiles, saves and states? Choose No to start fresh.",
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel) return false;
        copy = answer == QMessageBox::Yes;
    }
    auto entry = importStep(copy ? "Copying game and progress..." : "Copying game...",
        [folder = root,rom,title,cover,copy,icon] {
            return library::importRom(folder,rom,title,cover,copy,icon);
        });
    if (!catalog.addImported(entry))
        throw std::runtime_error("Game imported. Refresh the library to update the index.");
    return true;
}

bool Actions::manage(const QString& action, const QString& id) {
    auto file = catalog.path(id);
    if (file.isEmpty()) throw std::runtime_error("Game unavailable. Refresh the library.");
    if (action == "remove") {
        catalog.removeGame(id);
        return true;
    }
    if (action == "import") return importOne(file,{});
    auto screenshots = [](const QString& data) {
        const auto folder = QDir(data).filePath("Screenshots");
        if (!QDir().mkpath(folder) || !QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
            throw std::runtime_error("Cannot open the screenshots folder.");
        return false;
    };
    if (action == "screenshots" && id.startsWith("file:")) {
        auto hash = catalog.contentHash(id);
        if (hash.size() != 64) throw std::runtime_error("Refresh the library.");
        return screenshots(root.filePath("Data/"+hash));
    }
    if (action == "show") {
        QProcess explorer;
        explorer.setProgram(qEnvironmentVariable("SystemRoot")+"/explorer.exe");
        explorer.setNativeArguments("/select,\"" + QDir::toNativeSeparators(file) + "\"");
        if (!explorer.startDetached()) throw std::runtime_error("Cannot open File Explorer.");
        return false;
    }
    auto dir = QFileInfo(file).dir();
    if (!dir.cdUp() || !dir.cdUp()) throw std::runtime_error("Invalid game folder.");
    auto game = library::load(dir);
    if ("game:"+game.meta["id"].toString() != id || QDir::cleanPath(file) != QDir::cleanPath(game.romPath()))
        throw std::runtime_error("Game changed. Refresh the library.");
    if (action == "screenshots") return screenshots(game.dataPath());
    auto title = game.meta["title"].toString();
    if (action == "rollback") {
        auto history = game.meta["history"].toArray();
        if (history.isEmpty()) throw std::runtime_error("No earlier versions are available yet.");
        QStringList labels;
        for (auto value : history) {
            auto record = value.toObject();
            auto time = QDateTime::fromString(record["time"].toString(),Qt::ISODateWithMs);
            labels << QString("%1.  %2   /   %3").arg(labels.size()+1)
                .arg(time.toLocalTime().toString("yyyy-MM-dd HH:mm:ss"),record["sha256"].toString().left(12));
        }
        bool ok = false;
        auto item = QInputDialog::getItem(nullptr,"Roll back","Backup time and ROM hash",labels,0,false,&ok);
        if (!ok || !confirm("Restore version",title+"\n"+item+
            "\n\nBack up the current game and progress, then restore this ROM, its saves and states?")) return false;
        library::rollback(game,history.at(labels.indexOf(item)).toObject()["backup"].toString());
    } else if (action == "rename") {
        auto next = titleFor(title);
        if (next.isEmpty() || next == title) return false;
        auto warning = catalog.duplicate(next,{},id);
        if (!warning.isEmpty() && !confirm("Duplicate title",warning+"Continue?")) return false;
        library::renameGame(game,next);
    } else if (action == "cover" || action == "icon") {
        auto image = QFileDialog::getOpenFileName(nullptr,"Choose game "+action,{},"Images (*.png *.jpg *.jpeg)");
        if (image.isEmpty()) return false;
        library::changeArt(game,action,image);
    } else if (action == "clearIcon" || action == "clearCover") {
        library::changeArt(game,action == "clearIcon" ? "icon" : "cover",{});
    } else if (action == "update" || action == "patch") {
        bool patch = action == "patch";
        auto input = QFileDialog::getOpenFileName(nullptr,patch ? "Patch current ROM" : "Choose replacement ROM",
                                                  {},patch ? patches : roms);
        if (input.isEmpty()) return false;
        auto rom = importStep(patch ? "Checking patch..." : "Checking replacement...",
            [patch,file,input] { return patch ? library::inspect(file,input) : library::inspect(input); });
        if (rom.platform != QFileInfo(file).suffix().toUpper())
            throw std::runtime_error("Choose the same platform as the current game.");
        if (rom.sha == game.meta["sha256"].toString())
            throw std::runtime_error("This ROM is already installed.");
        auto warning = catalog.duplicate({},rom.sha,id);
        if (!confirm("Confirm ROM update",title+"\nCurrent: "+QString::number(QFileInfo(file).size())+
            " bytes   /   SHA-256 "+game.meta["sha256"].toString().left(12)+"...\nNew: "+summary(rom)+
            "\n"+QFileInfo(input).fileName()+"\n\n"+warning+
            "Only proceed if this is the same game. A matching save size cannot prove compatibility. "
            "The current ROM, profiles and states will be backed up. Native saves, profile names and screen settings carry forward.\n\nUpdate this game?"))
            return false;
        importStep("Backing up and updating game...", [game,rom] { library::update(game,rom); });
    } else return false;
    catalog.rebuild();
    return true;
}

bool Actions::run(QString action, QString id, QUrl dropped) {
    if (busy) return false;
    QScopedValueRollback<bool> guard(busy,true);
    try {
        if (!id.isEmpty()) return manage(action,id);
        QString input = dropped.toLocalFile();
        if (action == "drop" && input.isEmpty()) return false;
        if (action == "folder" || QFileInfo(input).isDir()) {
            if (input.isEmpty()) input = QFileDialog::getExistingDirectory(nullptr,"Scan ROM folder");
            if (input.isEmpty()) return false;
            auto files = QDir(input).entryInfoList({"*.gb","*.gbc","*.gba","*.nds"},QDir::Files | QDir::NoSymLinks);
            if (files.isEmpty()) throw std::runtime_error("No GB, GBC, GBA or DS files in this folder.");
            if (!confirm("Scan folder",QString("Review %1 games individually? Cancel any import to stop.").arg(files.size())))
                return false;
            bool changed = false;
            for (auto file : files) {
                if (!importOne(file.absoluteFilePath(),{})) break;
                changed = true;
            }
            return changed;
        }
        if (action == "patched" || QStringList{"ips","bps","ups"}.contains(QFileInfo(input).suffix().toLower())) {
            if (input.isEmpty()) input = QFileDialog::getOpenFileName(nullptr,"Choose patch",{},patches);
            if (input.isEmpty()) return false;
            return importOne(QFileDialog::getOpenFileName(nullptr,"Choose original base ROM",{},roms),input);
        }
        if (input.isEmpty()) input = QFileDialog::getOpenFileName(nullptr,"Import game",{},roms);
        return importOne(input,{});
    } catch (const std::exception& e) {
        QMessageBox::warning(nullptr,"ROMGarden",QString::fromUtf8(e.what()));
        return false;
    }
}
