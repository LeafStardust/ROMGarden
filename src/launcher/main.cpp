#include "catalog.hpp"
#include "instance.hpp"
#include "sessions.hpp"
#include "actions.hpp"
#include "library.hpp"
#include <QApplication>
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
    bool touchBlocked = true;
    Uint64 touchStart = 0;
public:
    void reset() {
        held = touchBlocked = true;
        touchStart = 0;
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
            reset();
        }
        if (!pad) {
            int count = 0;
            auto ids = SDL_GetGamepads(&count);
            if (count) pad = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }
        if (!pad || !view.isActive()) { reset(); return; }
        dispatch(view, pad);
    }
    void dispatch(QQuickView& view, SDL_Gamepad* device, Uint64 now = SDL_GetTicks()) {
        auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(device,b); };
        if (down(SDL_GAMEPAD_BUTTON_TOUCHPAD)) {
            held = true;
            if (touchBlocked) return;
            if (!touchStart) touchStart = now;
            if (now - touchStart >= 1000) {
                touchBlocked = true;
                view.rootObject()->forceActiveFocus();
                QMetaObject::invokeMethod(view.rootObject(),"confirmExit");
            }
            return;
        }
        touchBlocked = false;
        touchStart = 0;
        int x = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTX);
        int y = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTY);
        int key = 0;
        if (SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) key = Qt::Key_PageUp;
        else if (SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) key = Qt::Key_PageDown;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -20000) key = Qt::Key_Left;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > 20000) key = Qt::Key_Right;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -20000) key = Qt::Key_Up;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > 20000) key = Qt::Key_Down;
        else if (down(SDL_GAMEPAD_BUTTON_SOUTH)) key = Qt::Key_Return;
        else if (down(SDL_GAMEPAD_BUTTON_EAST)) key = Qt::Key_Escape;
        else if (down(SDL_GAMEPAD_BUTTON_WEST)) key = Qt::Key_F;
        else if (down(SDL_GAMEPAD_BUTTON_NORTH)) key = Qt::Key_V;
        else if (down(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) key = Qt::Key_Q;
        else if (down(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) key = Qt::Key_E;
        else if (down(SDL_GAMEPAD_BUTTON_BACK)) key = Qt::Key_P;
        else if (down(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) key = Qt::Key_I;
        else if (down(SDL_GAMEPAD_BUTTON_START)) key = Qt::Key_F5;
        if (key && !held) {
            view.rootObject()->forceActiveFocus();
            view.rootObject()->setProperty("controller", true);
            QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
            QCoreApplication::sendEvent(&view, &press);
        }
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
            library::importRom(QDir(temp->path()),rom,"Cloud Orchard",{},false);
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
        QObject::connect(&view,&QWindow::activeChanged,[&] { controller.reset(); });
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
        if (preview) view.grabWindow().save("import.png");
        key(Qt::Key_Escape);
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("details").toBool();
        ok &= view.rootObject()->property("managed").toBool();
        if (preview) view.grabWindow().save("managed.png");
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
        auto trigger = [&](SDL_GamepadAxis axis, int expected) {
            sample();
            SDL_SetJoystickVirtualAxis(joystick, axis, 32767);
            sample();
            sample();
            ok &= view.rootObject()->property("platform").toInt() == expected;
            SDL_SetJoystickVirtualAxis(joystick, axis, -32768);
            sample();
        };
        trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);
        trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 3);
        trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0);
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, true);
        sample();
        ok &= view.rootObject()->property("platformOpen").toBool();
        if (preview) view.grabWindow().save("controller.png");
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, false);
        sample();
        auto touch = [&](bool pressed, Uint64 time) {
            SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_TOUCHPAD, pressed);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,time);
        };
        touch(true,100);
        touch(true,1099);
        ok &= !view.rootObject()->property("exiting").toBool();
        touch(true,1100);
        ok &= view.rootObject()->property("exiting").toBool();
        ok &= view.rootObject()->property("choice").toInt() == 0;
        key(Qt::Key_Return);
        touch(true,2300);
        ok &= !view.rootObject()->property("exiting").toBool();
        touch(false,2400);
        touch(true,2500);
        touch(true,3500);
        touch(false,3600);
        if (preview) view.grabWindow().save("exit.png");
        if (!view.rootObject()->property("exiting").toBool()) { app.exit(11); return; }
        key(Qt::Key_Down);
        key(Qt::Key_Return);
        if (view.isVisible()) { qWarning("Exit did not close the window"); ok = false; }
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
        app.exit(ok ? 0 : 5);
    });
    return app.exec();
}
