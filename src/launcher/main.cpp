#include "catalog.hpp"
#include "instance.hpp"
#include "sessions.hpp"
#include "actions.hpp"
#include "library.hpp"
#include <QApplication>
#include <QPainter>
#include <QQmlContext>
#include <QQuickView>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QTimer>
#include <QKeyEvent>
#include <SDL3/SDL.h>
#include <memory>

class Controller {
    SDL_Gamepad* pad = nullptr;
    bool held = true;
    int direction = 0;
    Uint64 repeatAt = 0;
    bool exitBlocked = true;
    Uint64 exitStart = 0;
public:
    void reset(QQuickView& view) {
        held = exitBlocked = true;
        direction = 0;
        if (exitStart) view.rootObject()->setProperty("exitProgress",0.0);
        exitStart = 0;
    }
    Controller() {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_Init(SDL_INIT_GAMEPAD);
    }
    ~Controller() { SDL_CloseGamepad(pad); SDL_Quit(); }
    void poll(QQuickView& view) {
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        SDL_UpdateGamepads();
        if (pad && !SDL_GamepadConnected(pad)) {
            SDL_CloseGamepad(pad);
            pad = nullptr;
            reset(view);
        }
        if (!pad) {
            int count = 0;
            auto ids = SDL_GetGamepads(&count);
            if (count) pad = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }
        if (!pad || !view.isActive()) { reset(view); return; }
        dispatch(view, pad);
    }
    void dispatch(QQuickView& view, SDL_Gamepad* device, Uint64 now = SDL_GetTicks()) {
        auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(device,b); };
        constexpr Uint64 duration = 2000;
        const bool touch = SDL_GamepadHasButton(device, SDL_GAMEPAD_BUTTON_TOUCHPAD);
        view.rootObject()->setProperty("hasTouchpad",touch);
        if (touch ? down(SDL_GAMEPAD_BUTTON_TOUCHPAD) :
            SDL_GetGamepadAxis(device,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > (exitStart || exitBlocked ? 8000 : 16000)) {
            held = true;
            direction = 0;
            if (exitBlocked) return;
            if (!exitStart) {
                exitStart = now;
                view.rootObject()->setProperty("controller",true);
            }
            const auto elapsed = now - exitStart;
            if (elapsed >= duration) {
                exitBlocked = true;
                view.close();
            } else {
                view.rootObject()->setProperty("exitProgress",double(elapsed)/duration);
            }
            return;
        }
        exitBlocked = false;
        if (exitStart) view.rootObject()->setProperty("exitProgress",0.0);
        exitStart = 0;
        int x = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTX);
        int y = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTY);
        int key = 0;
        if (SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > (held ? 8000 : 16000)) key = Qt::Key_I;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -20000) key = Qt::Key_Left;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > 20000) key = Qt::Key_Right;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -20000) key = Qt::Key_Up;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > 20000) key = Qt::Key_Down;
        else if (down(SDL_GAMEPAD_BUTTON_SOUTH)) key = Qt::Key_Return;
        else if (down(SDL_GAMEPAD_BUTTON_EAST)) key = Qt::Key_Escape;
        else if (down(SDL_GAMEPAD_BUTTON_WEST)) key = Qt::Key_P;
        else if (down(SDL_GAMEPAD_BUTTON_NORTH)) key = Qt::Key_V;
        else if (down(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) key = Qt::Key_Q;
        else if (down(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) key = Qt::Key_E;
        else if (down(SDL_GAMEPAD_BUTTON_BACK)) key = Qt::Key_F;
        else if (down(SDL_GAMEPAD_BUTTON_LEFT_STICK)) key = Qt::Key_B;
        else if (down(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) key = Qt::Key_S;
        else if (down(SDL_GAMEPAD_BUTTON_START)) key = Qt::Key_F5;
        const bool arrow = key == Qt::Key_Left || key == Qt::Key_Right ||
                           key == Qt::Key_Up || key == Qt::Key_Down;
        // Allow a stick to change direction without crossing its dead zone.
        // Never repeat action buttons or accept input held across focus changes.
        const bool repeat = arrow && direction == key && now >= repeatAt;
        if (key && (!held || (arrow && direction && direction != key) || repeat)) {
            direction = arrow ? key : 0;
            repeatAt = now + (repeat ? 115 : 400);
            view.rootObject()->forceActiveFocus();
            view.rootObject()->setProperty("controller", true);
            QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
            QCoreApplication::sendEvent(&view, &press);
        }
        if (!arrow) direction = 0;
        held = key != 0;
    }
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/assets/library.ico"));
    bool smoke = app.arguments().contains("--smoke");
    LibraryInstance instance;
    if (!smoke) {
        auto result = instance.acquire(app.applicationDirPath());
        if (result == LibraryInstance::Activated) return 0;
        if (result == LibraryInstance::Failed) return 7;
    }
    std::unique_ptr<QTemporaryDir> temp;
    if (smoke) {
        temp = std::make_unique<QTemporaryDir>();
        if (!temp->isValid()) return 2;
        // Exercise the packaged Player probe and a managed entry without using personal data.
        try {
            QTemporaryDir source;
            if (!source.isValid()) return 2;
            QFile file(source.filePath("Cloud Orchard.gba"));
            QByteArray bytes(32768,0);
            bytes.replace(0,4,QByteArray::fromHex("2e0000ea"));
            bytes[0xb2] = char(0x96);
            bytes.replace(192,4,QByteArray::fromHex("feffffea"));
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return 3;
            file.close();
            auto rom = library::inspect(file.fileName());
            auto cover = source.filePath("cover.png");
            auto icon = source.filePath("icon.png");
            QImage image(128,160,QImage::Format_RGB32);
            image.fill(QColor("#343156"));
            QPainter painter(&image);
            painter.drawImage(16,32,app.windowIcon().pixmap(96).toImage());
            painter.end();
            if (!image.save(cover) || !app.windowIcon().pixmap(64).save(icon)) return 3;
            auto entry = library::importRom(QDir(temp->path()),rom,"Cloud Orchard",cover,false);
            library::changeArt(entry,"icon",icon);
        } catch (const std::exception& error) {
            qWarning("%s",error.what());
            return 8;
        }
        for (auto name : {"Lunar Post.gb", "Starlight Trail.gbc", "Wildflower.gba"}) {
            QFile file(temp->filePath(name));
            if (!file.open(QIODevice::WriteOnly)) return 3;
        }
    }
    Catalog catalog(smoke ? temp->path() : app.applicationDirPath());
    Actions actions(catalog, smoke ? temp->path() : app.applicationDirPath());
    LibraryView view;
    Sessions sessions(catalog,view,smoke ? temp->path() : app.applicationDirPath(),smoke);
    view.rootContext()->setContextProperty("sessions", &sessions);
    view.rootContext()->setContextProperty("actions", &actions);
    view.rootContext()->setContextProperty("catalog", &catalog);
    view.setTitle("ROMGarden");
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setMinimumSize({860,540});
    view.setSource(QUrl("qrc:/Main.qml"));
    if (view.status() != QQuickView::Ready) return 4;
    view.resize(1100,710);
    view.show();
    if (!smoke && !instance.publish(reinterpret_cast<HWND>(view.winId()))) return 7;
    Controller controller;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] { controller.poll(view); });
    if (!smoke) {
        poll.start(30);
        QObject::connect(&view,&QWindow::activeChanged,[&] { controller.reset(view); });
        QObject::connect(&view,&QWindow::visibleChanged,[&](bool visible) {
            if (visible) poll.start(30);
            else poll.stop();
        });
    }
    if (smoke) QTimer::singleShot(700, [&] {
        auto image = view.grabWindow();
        const bool preview = app.arguments().contains("--preview");
        if (preview) image.save("library.png");
        auto previewHover = [&](const char* path) {
            if (!preview) return;
            auto grid = view.rootObject()->findChild<QQuickItem*>("libraryGrid");
            auto card = grid ? grid->property("currentItem").value<QQuickItem*>() : nullptr;
            auto star = card ? card->findChild<QQuickItem*>("favouriteButton") : nullptr;
            if (star) {
                auto point = star->mapToScene(star->boundingRect().center());
                QMouseEvent move(QEvent::MouseMove, point, view.mapToGlobal(point.toPoint()),
                                 Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(&view, &move);
                // Let newly created QML canvases paint after the model changes.
                QEventLoop frame;
                QTimer::singleShot(100, &frame, &QEventLoop::quit);
                frame.exec();
                view.grabWindow().save(path);
            }
        };
        previewHover("hover.png");
        auto key = [&](int code) {
            QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier);
            QCoreApplication::sendEvent(&view, &press);
        };
        bool ok = !image.isNull() && catalog.games().size() == 4;
        for (int size : {16, 32, 256})
            ok &= app.windowIcon().availableSizes().contains(QSize(size, size));
        key(Qt::Key_I);
        ok &= view.rootObject()->property("importing").toBool();
        auto rows = view.rootObject()->findChild<QQuickItem*>("menuRows");
        if (!rows) { app.exit(10); return; }
        QMetaObject::invokeMethod(rows,"forceLayout");
        auto point = rows->mapToScene(QPointF(80,60));
        QMouseEvent hover(QEvent::MouseMove, point, view.mapToGlobal(point.toPoint()),
                          Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view,&hover);
        if (view.rootObject()->property("choice").toInt() != 1) {
            qWarning("Mouse did not select the second menu row");
            ok = false;
        }
        key(Qt::Key_Up);
        ok &= view.rootObject()->property("choice").toInt() == 0;
        view.rootObject()->setProperty("controller",true);
        QMouseEvent stationary(QEvent::MouseMove,point,view.mapToGlobal(point.toPoint()),
                               Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QCoreApplication::sendEvent(&view,&stationary);
        if (view.rootObject()->property("choice").toInt() != 0 || !view.rootObject()->property("controller").toBool()) {
            qWarning("Stationary pointer displaced controller navigation");
            ok = false;
        }
        auto moved = point + QPointF(24,0);
        QMouseEvent resumeHover(QEvent::MouseMove,moved,view.mapToGlobal(moved.toPoint()),
                                Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view,&resumeHover);
        if (view.rootObject()->property("choice").toInt() != 1) {
            qWarning("Mouse navigation did not resume");
            ok = false;
        }
        key(Qt::Key_Up);
        if (preview) view.grabWindow().save("import.png");
        key(Qt::Key_Escape);
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("details").toBool();
        ok &= view.rootObject()->property("managed").toBool();
        if (preview) view.grabWindow().save("managed.png");
        for (int i=0; i<6; ++i) key(Qt::Key_Down);
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("artwork").toBool();
        // Let Qt position the new delegates before hit-testing the two tiles.
        const auto artworkFrame = view.grabWindow();
        if (preview) artworkFrame.save("artwork.png");
        auto panel = view.rootObject()->findChild<QQuickItem*>("artPanel");
        if (!panel) { app.exit(15); return; }
        for (int tile : {0,1}) {
            const auto pos = panel->mapToScene(QPointF(149+tile*262,200));
            for (auto type : {QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent click(type,pos,view.mapToGlobal(pos.toPoint()),Qt::LeftButton,
                                  type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
                QCoreApplication::sendEvent(&view,&click);
            }
            auto other = panel->mapToScene(QPointF(tile ? 45 : 515,200));
            QMouseEvent crossTile(QEvent::MouseMove,other,view.mapToGlobal(other.toPoint()),
                                  Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QCoreApplication::sendEvent(&view,&crossTile);
            if (panel->property("stage").toInt() != 1 || panel->property("tile").toInt() != tile) {
                app.exit(18); return;
            }
            key(Qt::Key_Escape);
            key(tile ? Qt::Key_Right : Qt::Key_Left);
            key(Qt::Key_Return);
            if (panel->property("stage").toInt() != 1 || !panel->property("custom").toBool()) {
                app.exit(16); return;
            }
            if (preview) view.grabWindow().save(tile ? "icon-options.png" : "cover-options.png");
            key(Qt::Key_Down);
            key(Qt::Key_Return);
            if (panel->property("stage").toInt() != 2 || panel->property("option").toInt() != 0) {
                app.exit(17); return;
            }
            if (preview) view.grabWindow().save(tile ? "icon-reset.png" : "cover-reset.png");
            key(Qt::Key_Return); // Cancel
            ok &= panel->property("custom").toBool();
            key(Qt::Key_Down);
            key(Qt::Key_Return);
            key(Qt::Key_Down);
            key(Qt::Key_Return);
            const auto row = catalog.games().first().toMap();
            ok &= panel->property("stage").toInt() == 0 && row["cover"].toUrl().isEmpty()
                && row["icon"].toUrl().isEmpty() == bool(tile);
            if (preview) view.grabWindow().save(tile ? "defaults.png" : "default-cover.png");
        }
        key(Qt::Key_Escape);
        ok &= view.rootObject()->property("details").toBool() && !view.rootObject()->property("artwork").toBool();
        key(Qt::Key_Escape);
        key(Qt::Key_Return);
        key(Qt::Key_Up); // Close
        key(Qt::Key_Up); // Remove from library
        if (preview) view.grabWindow().save("remove-highlight.png");
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("removing").toBool();
        if (preview) view.grabWindow().save("remove.png");
        key(Qt::Key_Return); // Cancel is the default.
        ok &= !view.rootObject()->property("details").toBool() && catalog.games().size() == 4;
        key(Qt::Key_Return);
        // Launch the generated managed game via the same menu used on desktop.
        QEventLoop session;
        bool hidden = false;
        auto visibility = QObject::connect(&view,&QWindow::visibleChanged,[&](bool shown) {
            if (!shown) hidden = true;
            else if (hidden) session.quit();
        });
        QTimer::singleShot(10000,&session,&QEventLoop::quit);
        key(Qt::Key_Return);
        session.exec();
        QObject::disconnect(visibility);
        if (!hidden || !view.isVisible()) { app.exit(9); return; }
        key(Qt::Key_F);
        key(Qt::Key_E);
        ok &= catalog.games().size() == 1;
        key(Qt::Key_V);
        ok &= view.rootObject()->property("list").toBool();
        key(Qt::Key_Escape);
        previewHover("list-hover.png");
        key(Qt::Key_P);
        ok &= view.rootObject()->property("platformOpen").toBool();
        key(Qt::Key_Down);
        key(Qt::Key_Escape);
        ok &= catalog.games().size() == 4;
        key(Qt::Key_P);
        key(Qt::Key_Down);
        if (app.arguments().contains("--preview")) view.grabWindow().save("platform.png");
        key(Qt::Key_Return);
        ok &= !view.rootObject()->property("platformOpen").toBool();
        ok &= catalog.games().size() == 1 && catalog.games().first().toMap()["platform"] == "GB";
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        auto id = SDL_AttachVirtualJoystick(&desc);
        auto pad = SDL_OpenGamepad(id);
        if (!pad) { app.exit(6); return; }
        auto joystick = SDL_GetGamepadJoystick(pad);
        auto sample = [&] { SDL_UpdateGamepads(); controller.dispatch(view, pad); };
        sample();
        for (auto axis : {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}) {
            SDL_SetJoystickVirtualAxis(joystick,axis,32767);
            sample();
            if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
                ok &= view.rootObject()->property("importing").toBool();
                key(Qt::Key_Escape);
                sample();
                ok &= !view.rootObject()->property("importing").toBool();
            }
            SDL_SetJoystickVirtualAxis(joystick,axis,-32768);
            sample();
            ok &= view.rootObject()->property("platform").toInt() == 1;
        }
        auto favourite = [&] { return catalog.games().value(0).toMap().value("starred").toBool(); };
        const bool before = favourite();
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, true);
        sample();
        ok &= favourite() != before;
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, false);
        sample();
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, true);
        sample();
        ok &= view.rootObject()->property("platformOpen").toBool();
        if (preview) view.grabWindow().save("controller.png");
        sample();
        ok &= view.rootObject()->property("platformOpen").toBool();
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, false);
        sample();
        auto move = [&](int axis, Uint64 time, int index) {
            SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTY,axis);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,time);
            ok &= view.rootObject()->property("highlighted").toInt() == index;
        };
        move(30000,100,2);
        move(30000,499,2);
        move(30000,500,3);
        move(-30000,501,2);
        move(-30000,901,1);
        move(0,902,1);
        auto holdExit = [&](bool pressed, Uint64 time) {
            if (SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD))
                SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_TOUCHPAD,pressed);
            else SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, pressed ? 32767 : -32768);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,time);
        };
        for (auto button : {SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_SOUTH}) {
            SDL_SetJoystickVirtualButton(joystick,button,true);
            sample();
            SDL_SetJoystickVirtualButton(joystick,button,false);
            sample();
        }
        ok &= !view.rootObject()->property("platformOpen").toBool();
        ok &= view.rootObject()->property("platform").toInt() == 0;
        if (preview) {
            QPointF refresh(view.width()-90,42);
            QMouseEvent move(QEvent::MouseMove, refresh, view.mapToGlobal(refresh.toPoint()),
                             Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&view,&move);
            QEventLoop delay;
            QTimer::singleShot(450,&delay,&QEventLoop::quit);
            delay.exec();
            view.grabWindow().save("refresh.png");
        }
        auto progress = [&] { return view.rootObject()->property("exitProgress").toDouble(); };
        key(Qt::Key_F5);
        ok &= view.rootObject()->property("refreshText").toString().startsWith("Refreshing");
        QEventLoop refreshWait;
        QTimer::singleShot(200,&refreshWait,&QEventLoop::quit);
        refreshWait.exec();
        ok &= view.rootObject()->property("refreshText").toString() == "Refreshed";
        // Only the disposable smoke catalog is in scope here.
        key(Qt::Key_Return);
        key(Qt::Key_Up);
        key(Qt::Key_Up);
        key(Qt::Key_Return);
        if (!view.rootObject()->property("removing").toBool()) { app.exit(12); return; }
        key(Qt::Key_Down);
        key(Qt::Key_Return);
        ok &= catalog.games().size() == 3 && QDir(temp->path()).exists("Removed");
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_LEFT_STICK,true);
        sample();
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_LEFT_STICK,false);
        sample();
        auto bin = view.rootObject()->findChild<QQuickItem*>("recycleBin");
        if (!bin || !bin->isVisible()) { app.exit(13); return; }
        if (preview) {
            view.grabWindow().save("bin.png");
            view.rootObject()->setProperty("controller",false);
            view.grabWindow().save("bin-keyboard.png");
            view.rootObject()->setProperty("controller",true);
        }
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= bin->property("pending").toString() == "delete";
        if (preview) view.grabWindow().save("delete.png");
        key(Qt::Key_Return); // Cancel
        ok &= bin->property("pending").toString().isEmpty();
        key(Qt::Key_Return); // Restore
        ok &= catalog.games().size() == 4;
        key(Qt::Key_Escape);
        ok &= !bin->isVisible();
        // Exercise both irreversible paths only on the three temporary loose fixtures.
        for (auto name : {"Lunar Post.gb", "Starlight Trail.gbc", "Wildflower.gba"})
            catalog.removeGame(QString("file:")+name);
        key(Qt::Key_B);
        auto binCount = [&] {
            return actions.recycleBin().value("rows").toList().size();
        };
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= binCount() == 2;
        key(Qt::Key_Right);
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= bin->property("pending").toString() == "empty";
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= binCount() == 0 && catalog.games().size() == 1;
        key(Qt::Key_Escape);
        // Hold Down beyond one screen and insert a title before the selection.
        // Refresh must preserve the selected ID even when its index changes.
        auto addGame = [&](QString name) {
            QFile file(temp->filePath(name+".gb"));
            return file.open(QIODevice::WriteOnly | QIODevice::NewOnly);
        };
        for (int i=10; i<26; ++i) ok &= addGame("Test "+QString::number(i));
        catalog.rebuild();
        auto grid = view.rootObject()->findChild<QQuickItem*>("libraryGrid");
        if (!grid || !view.rootObject()->property("list").toBool()) { app.exit(14); return; }
        grid->setProperty("currentIndex",0);
        auto scroll = [&](bool down, Uint64 time) {
            SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_DPAD_DOWN,down);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,time);
        };
        scroll(true,100);
        for (int i=0;i<9;++i) scroll(true,500+i*120);
        scroll(false,1600);
        auto index = [&] { return grid->property("currentIndex").toInt(); };
        ok &= index() == 10;
        auto selected = catalog.games().value(index()).toMap()["id"].toString();
        ok &= addGame("Another");
        key(Qt::Key_F5);
        QTimer::singleShot(300,&refreshWait,&QEventLoop::quit);
        refreshWait.exec();
        ok &= index() == 11 && !selected.isEmpty() &&
              catalog.games().value(index()).toMap()["id"].toString() == selected &&
              grid->property("contentY").toDouble() > 0;
        if (preview) view.grabWindow().save("scrolled.png");
        holdExit(true,10);
        holdExit(false,70);
        ok &= !view.rootObject()->property("importing").toBool();
        holdExit(true,100);
        holdExit(true,1100);
        ok &= progress() == 0.5 && view.isVisible();
        if (preview) view.grabWindow().save("exit.png");
        holdExit(false,1200);
        ok &= progress() == 0 && view.rootObject()->property("platform").toInt() == 0;
        holdExit(true,1300);
        controller.reset(view);
        holdExit(true,3500);
        ok &= progress() == 0 && view.isVisible();
        holdExit(false,3600);
        holdExit(true,3700);
        holdExit(true,5699);
        ok &= view.isVisible();
        holdExit(true,5700);
        if (view.isVisible()) { qWarning("Exit did not close the window"); ok = false; }
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
        app.exit(ok ? 0 : 5);
    });
    return app.exec();
}
