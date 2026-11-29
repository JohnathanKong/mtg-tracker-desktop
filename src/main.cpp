#include "DeckStore.h"
#include "DeviceSync.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTimer>
#include <QDebug>
#include <QTemporaryDir>
#include <QQmlError>
#include <memory>

int main(int argc, char *argv[]) {
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("MTGTrackerDesktop"));
    app.setOrganizationName(QStringLiteral("MTGTracker"));
    app.setApplicationVersion(QStringLiteral("0.3.0"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    const bool smoke=app.arguments().contains(QStringLiteral("--smoke-test"));
    // Smoke tests must never read or mutate the user's actual decks.
    std::unique_ptr<QTemporaryDir> smokeStorage;
    if(smoke) {
        smokeStorage=std::make_unique<QTemporaryDir>();
        if(!smokeStorage->isValid()) return 2;
    }
    DeckStore store(nullptr,smokeStorage?smokeStorage->path():QString());
    DeviceSync deviceSync;
    bool qmlError=false;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("deckStore"), &store);
    engine.rootContext()->setContextProperty(QStringLiteral("deviceSync"), &deviceSync);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
    if(smoke) QObject::connect(&engine,&QQmlEngine::warnings,&app,[&qmlError](const QList<QQmlError> &warnings) {
        for(const auto &warning:warnings) {
            const auto message=warning.description();
            if(message.contains(QStringLiteral("ReferenceError")) ||
                message.contains(QStringLiteral("TypeError")) ||
                message.contains(QStringLiteral("Cannot assign")) ||
                message.contains(QStringLiteral("Unable to assign"))) {
                qmlError=true;
                qCritical().noquote()<<warning.toString();
            }
        }
    });
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));

    if (engine.rootObjects().isEmpty()) {
        qCritical() << "QML root failed to load";
        return 2;
    }

    if(smoke) {
        // Visit and verify every loader in sequence instead of racing timers.
        const QStringList pages{"links","editor","device"};
        const QStringList loaders{"linksLoader","editorLoader","deviceLoader"};
        auto stage=std::make_shared<int>(0);
        auto *timer=new QTimer(&app);
        timer->setInterval(400);
        auto *root=engine.rootObjects().first();
        root->setProperty("page",pages.first());
        QObject::connect(timer,&QTimer::timeout,&app,[&,timer,stage,pages,loaders,root] {
            const int i=*stage;
            auto *loader=root->findChild<QObject *>(loaders[i]);
            if(qmlError || !loader || loader->property("item").isNull()) {
                qCritical()<<"QML page failed smoke test:"<<pages[i];
                timer->stop();app.exit(3);return;
            }
            if(++*stage==pages.size()) {
                timer->stop();app.quit();return;
            }
            root->setProperty("page",pages[*stage]);
        });
        timer->start();
    }

    return app.exec();
}
