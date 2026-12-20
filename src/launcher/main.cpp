#include "catalog.hpp"
#include <QGuiApplication>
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
public:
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
            held = true;
        }
        if (!pad) {
            int count = 0;
            auto ids = SDL_GetGamepads(&count);
            if (count) pad = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }
        if (!pad || !view.isActive()) { held = true; return; }
        auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad,b); };
        int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        int y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        int key = 0;
        if (down(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -20000) key = Qt::Key_Left;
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
        else if (down(SDL_GAMEPAD_BUTTON_START)) key = Qt::Key_F5;
        if (key && !held) {
            view.rootObject()->setProperty("controller", true);
            QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
            QCoreApplication::sendEvent(&view, &press);
        }
        held = key != 0;
    }
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    bool smoke = app.arguments().contains("--smoke");
    std::unique_ptr<QTemporaryDir> temp;
    if (smoke) {
        temp = std::make_unique<QTemporaryDir>();
        if (!temp->isValid()) return 2;
        for (auto name : {"Cloud Orchard.gba", "Lunar Post.gb", "Starlight Trail.gbc", "Wildflower.gba"}) {
            QFile file(temp->filePath(name));
            if (!file.open(QIODevice::WriteOnly)) return 3;
        }
    }
    Catalog catalog(smoke ? temp->path() : app.applicationDirPath());
    QQuickView view;
    view.rootContext()->setContextProperty("catalog", &catalog);
    view.setTitle("ROMGarden");
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setMinimumSize({860,540});
    view.setSource(QUrl("qrc:/Main.qml"));
    if (view.status() != QQuickView::Ready) return 4;
    view.resize(1100,710);
    view.show();
    Controller controller;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] { controller.poll(view); });
    poll.start(30);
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
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("details").toBool();
        key(Qt::Key_Escape);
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
        app.exit(ok ? 0 : 5);
    });
    return app.exec();
}
