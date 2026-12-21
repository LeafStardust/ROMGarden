#pragma once
#include "catalog.hpp"
#include <QApplication>
#include <QCloseEvent>
#include <QMenu>
#include <QQuickItem>
#include <QMouseEvent>
#include <QMessageBox>
#include <QProcess>
#include <QQuickView>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUuid>
#include <qt_windows.h>
#include <list>

class LibraryView : public QQuickView {
    QPointF lastPointer = {-1,-1};
public:
    bool event(QEvent* event) override {
        if (event->type() == QEvent::MouseMove) {
            auto position = static_cast<QMouseEvent*>(event)->globalPosition();
            if (lastPointer != position && rootObject()) rootObject()->setProperty("controller",false);
            lastPointer = position;
        }
        return QQuickView::event(event);
    }
    void closeEvent(QCloseEvent* event) override {
        QQuickView::closeEvent(event);
        if (event->isAccepted()) QCoreApplication::quit();
    }
    void restore() {
        if (windowState() == Qt::WindowMinimized) showNormal();
        else show();
        raise();
        if (!SetForegroundWindow(reinterpret_cast<HWND>(winId()))) requestActivate();
    }
    bool nativeEvent(const QByteArray& type, void* data, qintptr* result) override {
        if (static_cast<MSG*>(data)->message == WM_APP + 71) {
            restore();
            *result = 0;
            return true;
        }
        return QQuickView::nativeEvent(type, data, result);
    }
};

class Sessions : public QObject {
    Q_OBJECT
    struct Game {
        HANDLE process, ready;
        ~Game() {
            if (process) CloseHandle(process);
            if (ready) CloseHandle(ready);
        }
        Game(HANDLE p, HANDLE r) : process(p), ready(r) {}
        Game(const Game&) = delete;
    };
    std::list<Game> games;
    Catalog& catalog;
    LibraryView& view;
    QSettings settings;
    QMenu menu;
    QSystemTrayIcon tray;
    QTimer timer;
    const bool testing;

    void option(QString label, QString key) {
        auto item = menu.addAction(label);
        item->setCheckable(true);
        item->setChecked(settings.value(key,true).toBool());
        connect(item,&QAction::toggled,this,[this,key](bool checked) {
            settings.setValue(key,checked);
            settings.sync();
        });
    }
    void checkGames() {
        bool crashed = false;
        for (auto it = games.begin(); it != games.end();) {
            if (WaitForSingleObject(it->process,0) == WAIT_TIMEOUT) {
                if (it->ready && WaitForSingleObject(it->ready,0) == WAIT_OBJECT_0) {
                    CloseHandle(it->ready);
                    it->ready = nullptr;
                    if ((testing || (tray.isVisible() && QSystemTrayIcon::isSystemTrayAvailable())) &&
                        settings.value("hideOnPlay",true).toBool()) view.hide();
                }
                ++it;
                continue;
            }
            DWORD code = 0;
            // Player displays its own error dialog for handled errors (exit 1).
            if (!GetExitCodeProcess(it->process,&code) || code > 1) crashed = true;
            it = games.erase(it);
        }
        if (games.empty()) {
            timer.stop();
            catalog.rebuild();
            if (!view.isVisible() && settings.value("restoreOnExit",true).toBool()) view.restore();
        }
        if (crashed) {
            view.restore();
            QMessageBox::warning(nullptr,"ROMGarden","The Player closed unexpectedly. Unsaved progress may be lost.");
        }
    }
public:
    Sessions(Catalog& c, LibraryView& v, const QDir& root, bool smoke)
        : catalog(c), view(v), settings(root.filePath("Config/library.ini"),QSettings::IniFormat), testing(smoke) {
        connect(&timer,&QTimer::timeout,this,&Sessions::checkGames);
        if (smoke || !QSystemTrayIcon::isSystemTrayAvailable()) return;
        menu.addAction("Show library",&view,&LibraryView::restore);
        menu.addSeparator();
        option("Hide library when playing","hideOnPlay");
        option("Restore after last game","restoreOnExit");
        menu.addSeparator();
        menu.addAction("Exit library",qApp,&QApplication::quit);
        tray.setContextMenu(&menu);
        tray.setToolTip("ROMGarden");
        tray.setIcon(qApp->windowIcon());
        connect(&tray,&QSystemTrayIcon::activated,this,[this](auto reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                view.restore();
        });
        tray.show();
    }
    Q_INVOKABLE void play(const QString& id) {
        const auto file = catalog.path(id);
        if (!QFileInfo(file).isFile()) {
            QMessageBox::warning(nullptr,"ROMGarden","ROM unavailable. Refresh the library and check the game files.");
            return;
        }
        const QDir root(QCoreApplication::applicationDirPath());
        auto key = "Local\\ROMGarden.Ready." + QUuid::createUuid().toString(QUuid::WithoutBraces);
        HANDLE ready = CreateEventW(nullptr,TRUE,FALSE,key.toStdWString().c_str());
        if (!ready) {
            QMessageBox::warning(nullptr,"ROMGarden","Unable to monitor Player startup.");
            return;
        }
        QProcess player;
        player.setProgram(root.filePath("ROMGarden.Player.exe"));
        player.setWorkingDirectory(root.absolutePath());
        QStringList args{QFileInfo(file).absoluteFilePath()};
        if (testing) args << "--smoke";
        player.setArguments(args);
        auto env = QProcessEnvironment::systemEnvironment();
        if (testing) {
            env.insert("SDL_AUDIODRIVER","dummy");
            env.insert("SDL_VIDEODRIVER","dummy");
        }
        env.insert("ROMGARDEN_READY",key);
        env.insert("ROMGARDEN_LIBRARY_PID",QString::number(QCoreApplication::applicationPid()));
        player.setProcessEnvironment(env);
        qint64 pid = 0;
        // Detached ownership keeps games alive when the library exits.
        if (!player.startDetached(&pid)) {
            CloseHandle(ready);
            QMessageBox::warning(nullptr,"ROMGarden","Cannot start ROMGarden.Player.exe. Check the portable installation.");
            return;
        }
        HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(pid));
        if (!process) {
            CloseHandle(ready);
            QMessageBox::warning(nullptr,"ROMGarden","Could not track the Player. Check whether the game opened.");
            return;
        }
        games.emplace_back(process,ready);
        timer.start(testing ? 10 : 200);
    }
};
