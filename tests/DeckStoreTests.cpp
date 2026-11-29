#include "DeckStore.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTimer>
#include <QDebug>

static void require(bool condition,const char *message) {
    if(!condition) qFatal("%s",message);
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QTemporaryDir folder;
    require(folder.isValid(),"temporary storage");
    const QString source=folder.filePath(QStringLiteral("original.png"));
    QImage image(48,24,QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    image.setPixelColor(24,12,Qt::red);
    require(image.save(source),"test image");
    QString id,icon;
    {
        DeckStore store(nullptr,folder.path());
        icon=store.importIcon(QUrl::fromLocalFile(source));
        require(!icon.isEmpty(),"icon import");
        QImage normalized(icon);
        require(normalized.size()==QSize(24,24) && normalized.hasAlphaChannel(),"24px transparent icon");
        QVariantMap tracker{{"id","custom-one"},{"label","Goblin tokens"},{"icon",icon}};
        QVariantMap emblem{{"id","emblem-one"},{"label","Flying"},{"icon",icon}};
        QVariantMap profile{
            {"name","Test deck"},
            {"trackers",QStringList{"custom-one","poison","energy"}},
            {"customTrackers",QVariantList{tracker}},
            {"customEmblems",QVariantList{emblem}},
            {"startingValues",QVariantMap{{"life",40},{"custom-one",3}}}
        };
        QEventLoop wait;
        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout,&QTimer::timeout,&wait,&QEventLoop::quit);
        QObject::connect(&store,&DeckStore::saveFinished,&wait,[&](const QString &saved,const QString &error) {
            require(error.isEmpty(),"save error");
            id=saved;wait.quit();
        });
        timeout.start(5000);
        store.saveDeckAsync(profile);
        require(store.saving(),"save must run asynchronously");
        wait.exec();
        require(!id.isEmpty() && !store.saving() && store.count()==1,"save completion");
    }
    {
        DeckStore store(nullptr,folder.path());
        const auto deck=store.deck(id);
        require(deck.value("trackers").toStringList()==QStringList({"custom-one","poison","energy"}),"tracker order round trip");
        const auto counters=deck.value("customTrackers").toList();
        const auto emblems=deck.value("customEmblems").toList();
        require(counters.size()==1 && counters[0].toMap().value("icon").toString()==icon,"counter icon round trip");
        require(emblems.size()==1 && emblems[0].toMap().value("label").toString()=="Flying" &&
            emblems[0].toMap().value("icon").toString()==icon,"emblem round trip");
        require(deck.value("startingValues").toMap().value("custom-one").toInt()==3,"starting values round trip");
        require(store.deleteDeck(id) && store.count()==0,"delete deck");
        require(QFile::exists(icon),"deleting deck retains image files");
    }
    DeckStore empty(nullptr,folder.path());
    require(empty.count()==0,"deletion persisted");

    // A parse error or unsupported format must never become a new empty
    // library on the next Save click.
    for(const QByteArray bad:{QByteArray("{ broken"),QByteArray("{\"formatVersion\":99,\"decks\":[]}")}) {
        const QString filePath=folder.filePath("decks.json");
        {
            QFile file(filePath);
            require(file.open(QIODevice::WriteOnly|QIODevice::Truncate),"write damaged fixture");
            require(file.write(bad)==bad.size(),"fixture bytes");
        }
        DeckStore damaged(nullptr,folder.path());
        bool rejected=false;
        QObject::connect(&damaged,&DeckStore::saveFinished,&damaged,
            [&](const QString &id,const QString &error){rejected=id.isEmpty()&&!error.isEmpty();});
        damaged.saveDeckAsync(QVariantMap{{"name","Do not overwrite"}});
        require(rejected&&!damaged.saving(),"damaged library blocks save");
        QFile file(filePath);
        require(file.open(QIODevice::ReadOnly)&&file.readAll()==bad,"original damaged bytes preserved");
    }
}
