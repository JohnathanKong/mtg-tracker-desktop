#include "DeckStore.h"
#include "TrackerPolicy.h"

#include <QDir>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImage>
#include <QPainter>
#include <memory>
#include <iterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QDebug>
#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
QStringList strings(const QVariant &value) {
    if (value.canConvert<QStringList>())
        return value.toStringList();
    QStringList out;
    for (const QVariant &item : value.toList())
        out.append(item.toString());
    return out;
}
QStringList uniqueValues(const QStringList &values) {
    QStringList out;
    for(const QString &entry:values) {
        const QString normalized=entry.trimmed();
        if(!normalized.isEmpty() && !out.contains(normalized))
            out.append(normalized);
    }
    return out;
}
QVariantList normalizeCustoms(const QVariantList &input, bool emblems = false) {
    QVariantList output;
    QStringList ids;
    for (const QVariant &item : input) {
        const QVariantMap map = item.toMap();
        const QString id = map.value(QStringLiteral("id")).toString();
        const QString label = map.value(QStringLiteral("label")).toString().trimmed().left(64);
        if (id.isEmpty() || id.size() > 90 || label.isEmpty() || ids.contains(id))
            continue;
        if (emblems ? !id.startsWith(QStringLiteral("emblem-")) :
            !(id.startsWith(QStringLiteral("custom-")) ||
              id == QStringLiteral("custom_1") || id == QStringLiteral("custom_2")))
            continue;
        output.append(QVariantMap{{QStringLiteral("id"),id},{QStringLiteral("label"),label},
            {QStringLiteral("icon"),map.value(QStringLiteral("icon")).toString()}});
        ids.append(id);
        if (output.size() >= 100) break;
    }
    return output;
}
QUrl validatedLink(const QString &value) {
    const QString url = value.trimmed();
    if (url.size() > 2048 || url.contains(QChar::Space))
        return {};
    const QUrl parsed(url, QUrl::StrictMode);
    if (!parsed.isValid() || parsed.host().isEmpty() || !parsed.userInfo().isEmpty() ||
        (parsed.scheme() != QStringLiteral("http") && parsed.scheme() != QStringLiteral("https")))
        return {};
    return parsed;
}
QString imageUrl(const QString &filename) {
    if (filename.isEmpty() || !QFileInfo::exists(filename))
        return {};
    return QUrl::fromLocalFile(filename).toString();
}
}

DeckStore::DeckStore(QObject *parent,const QString &storageFolder) : QAbstractListModel(parent) {
    m_folder = storageFolder.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
          + QStringLiteral("/MTGTrackerDesktop") : storageFolder;
    if (!QDir().mkpath(m_folder + QStringLiteral("/images")))
        report(QStringLiteral("Could not create application data folder"));
    load();
}

DeckStore::~DeckStore() {
    if(m_saveThread) {
        m_saveThread->wait();
        delete m_saveThread;
        m_saveThread = nullptr;
    }
}

int DeckStore::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : int(m_decks.size());
}

int DeckStore::count() const { return int(m_decks.size()); }

QVariant DeckStore::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count())
        return {};
    const auto &d = m_decks[size_t(index.row())];
    switch (role) {
    case IdRole: return d.id;
    case NameRole: return d.name;
    case CommanderRole: return d.commander;
    case ArtworkRole: return imageUrl(d.artwork);
    case TrackerCountRole: return d.trackers.size();
    case ColorsRole: return d.colors;
    default: return {};
    }
}

QHash<int, QByteArray> DeckStore::roleNames() const {
    return {
        {IdRole, "deckId"},
        {NameRole, "deckName"},
        {CommanderRole, "commanderName"},
        {ArtworkRole, "artUrl"},
        {TrackerCountRole, "trackerCount"},
        {ColorsRole, "manaColors"}
    };
}

QVariantMap DeckStore::toMap(const DeckProfile &d) {
    return {
        {QStringLiteral("id"), d.id},
        {QStringLiteral("name"), d.name},
        {QStringLiteral("commander"), d.commander},
        {QStringLiteral("artwork"), d.artwork},
        {QStringLiteral("deckUrl"), d.deckUrl},
        {QStringLiteral("customTrackers"), d.customTrackers},
        {QStringLiteral("customEmblems"), d.customEmblems},
        {QStringLiteral("artworkUrl"), imageUrl(d.artwork)},
        {QStringLiteral("trackers"), d.trackers},
        {QStringLiteral("startingValues"), d.startingValues},
        {QStringLiteral("colors"), d.colors},
        {QStringLiteral("trackerCount"), d.trackers.size()}
    };
}

DeckProfile DeckStore::fromMap(const QVariantMap &map) {
    DeckProfile d;
    d.id = map.value(QStringLiteral("id")).toString();
    d.name = map.value(QStringLiteral("name")).toString().trimmed();
    d.commander = map.value(QStringLiteral("commander")).toString().trimmed();
    d.artwork = map.value(QStringLiteral("artwork")).toString();
    d.deckUrl = map.value(QStringLiteral("deckUrl")).toString().trimmed();
    d.customTrackers = normalizeCustoms(map.value(QStringLiteral("customTrackers")).toList());
    d.customEmblems = normalizeCustoms(map.value(QStringLiteral("customEmblems")).toList(),true);
    // Profiles from v0.2 used two unnamed custom slots. Preserve them as
    // editable named trackers so existing deck configurations still work.
    const QStringList previous = strings(map.value(QStringLiteral("trackers")));
    for (int n=1; n<=2; ++n) {
        const QString id = QStringLiteral("custom_") + QString::number(n);
        bool exists = false;
        for (const auto &custom : d.customTrackers)
            if (custom.toMap().value(QStringLiteral("id")).toString() == id)
                exists = true;
        if (previous.contains(id) && !exists)
            d.customTrackers.append(QVariantMap{
                {QStringLiteral("id"), id},
                {QStringLiteral("label"), QStringLiteral("Custom ") + QString::number(n)}
            });
    }
    d.trackers = tracker_policy::withoutRetired(uniqueValues(strings(map.value(QStringLiteral("trackers")))));
    d.colors = uniqueValues(strings(map.value(QStringLiteral("colors"))));
    const auto values=map.value(QStringLiteral("startingValues")).toMap();
    for(auto it=values.cbegin();it!=values.cend();++it) {
        const QString key=it.key();
        const bool life=key==QStringLiteral("life");
        const bool damage=key==QStringLiteral("commander_damage");
        if(!life && !damage && !d.trackers.contains(key)) continue;
        bool ok=false;
        const int value=it.value().toInt(&ok);
        if(ok) d.startingValues.insert(key,std::clamp(value,life?-999:0,damage?999:9999));
    }
    return d;
}

QVariantList DeckStore::allDecks() const {
    QVariantList list;
    for (const auto &d : m_decks)
        list.append(toMap(d));
    return list;
}

QVariantMap DeckStore::deck(const QString &id) const {
    for (const auto &d : m_decks)
        if (d.id == id) return toMap(d);
    return {};
}

void DeckStore::report(const QString &message) {
    m_lastError = message;
    qWarning().noquote() << "MTG Tracker:" << message;
    emit errorOccurred(message);
}

void DeckStore::load() {
    const QString path=m_folder+QStringLiteral("/decks.json");
    if(!QFileInfo::exists(path)) {
        migrateLegacy();
        return;
    }
    auto blockWrites=[this](const QString &reason) {
        m_loadError=reason+QStringLiteral(" The original library is untouched. Repair or restore decks.json, then restart the app.");
        report(m_loadError);
    };
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) {
        blockWrites(QStringLiteral("Unable to open saved deck library: ")+file.errorString());
        return;
    }
    const QByteArray bytes=file.readAll();
    if(file.error()!=QFileDevice::NoError) {
        blockWrites(QStringLiteral("Unable to read saved deck library: ")+file.errorString());
        return;
    }
    QJsonParseError error;
    const QJsonDocument json=QJsonDocument::fromJson(bytes,&error);
    if(error.error!=QJsonParseError::NoError || !json.isObject()) {
        blockWrites(QStringLiteral("Invalid deck library: ")+error.errorString());
        return;
    }
    const auto root=json.object();
    if(root.value(QStringLiteral("formatVersion")).toInt()!=1 ||
        !root.value(QStringLiteral("decks")).isArray()) {
        blockWrites(QStringLiteral("Unsupported or invalid deck library format."));
        return;
    }
    std::vector<DeckProfile> loaded;
    QStringList ids;
    for(const auto &value:root.value(QStringLiteral("decks")).toArray()) {
        if(!value.isObject()) {
            blockWrites(QStringLiteral("Invalid deck entry."));return;
        }
        DeckProfile profile=fromMap(value.toObject().toVariantMap());
        if(profile.id.isEmpty() || profile.name.isEmpty() || ids.contains(profile.id)) {
            blockWrites(QStringLiteral("Deck has missing or duplicate identity."));return;
        }
        ids.append(profile.id);
        loaded.push_back(std::move(profile));
    }
    m_decks=std::move(loaded);
}

QString DeckStore::writeLibrary(const QString &folder, const std::vector<DeckProfile> &decks) {
    QJsonArray arr;
    for (const auto &d : decks) {
        QJsonObject object{
            {QStringLiteral("id"), d.id},
            {QStringLiteral("name"), d.name},
            {QStringLiteral("commander"), d.commander},
            {QStringLiteral("artwork"), d.artwork},
            {QStringLiteral("deckUrl"), d.deckUrl},
            {QStringLiteral("customTrackers"), QJsonArray::fromVariantList(d.customTrackers)},
            {QStringLiteral("customEmblems"), QJsonArray::fromVariantList(d.customEmblems)},
            {QStringLiteral("startingValues"), QJsonObject::fromVariantMap(d.startingValues)}
        };
        QJsonArray trackers;
        for (const auto &tracker : d.trackers) trackers.append(tracker);
        QJsonArray colors;
        for (const auto &color : d.colors) colors.append(color);
        object.insert(QStringLiteral("trackers"), trackers);
        object.insert(QStringLiteral("colors"), colors);
        arr.append(object);
    }
    const QJsonObject root{
        {QStringLiteral("formatVersion"), 1},
        {QStringLiteral("decks"), arr}
    };
    QSaveFile file(folder + QStringLiteral("/decks.json"));
    if (!file.open(QIODevice::WriteOnly))
        return QStringLiteral("Unable to save deck library: ") + file.errorString();
    const QByteArray json=QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(json)!=json.size()) {
        const QString error=QStringLiteral("Unable to write deck library: ") + file.errorString();
        file.cancelWriting();
        return error;
    }
    if (!file.commit())
        return QStringLiteral("Unable to finish saving deck library: ") + file.errorString();
    return {};
}
bool DeckStore::persist() {
    const QString error=writeLibrary(m_folder,m_decks);
    if(!error.isEmpty()) report(error);
    return error.isEmpty();
}
void DeckStore::saveDeckAsync(const QVariantMap &data) {
    if(saving()) return;
    if(!m_loadError.isEmpty()) {
        report(m_loadError);emit saveFinished({},m_loadError);return;
    }
    DeckProfile profile=fromMap(data);
    QString problem;
    if(profile.name.isEmpty())
        problem=QStringLiteral("Give your deck a name first.");
    else if(!profile.deckUrl.isEmpty() && !validatedLink(profile.deckUrl).isValid())
        problem=QStringLiteral("Deck list URL must begin with https:// or http:// and have a valid host.");
    if(!problem.isEmpty()) {
        report(problem);emit saveFinished({},problem);return;
    }
    if(profile.id.isEmpty()) profile.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto next=std::make_shared<std::vector<DeckProfile>>(m_decks);
    auto it=std::find_if(next->begin(),next->end(),
        [&profile](const DeckProfile &d){return d.id==profile.id;});
    const int row=int(std::distance(next->begin(),it));
    const bool inserting=it==next->end();
    if(inserting) next->push_back(profile);
    else *it=profile;
    auto error=std::make_shared<QString>();
    const QString folder=m_folder;
    QThread *thread=QThread::create([next,error,folder] {
        *error=writeLibrary(folder,*next);
    });
    m_saveThread=thread;
    connect(thread,&QThread::finished,this,[this,thread,next,error,profile,row,inserting] {
        if(error->isEmpty()) {
            if(inserting) {
                beginInsertRows(QModelIndex(),row,row);
                m_decks=std::move(*next);
                endInsertRows();
            } else {
                m_decks=std::move(*next);
                emit dataChanged(index(row,0),index(row,0));
            }
            emit decksChanged();
        } else report(*error);
        m_saveThread=nullptr;
        thread->deleteLater();
        emit savingChanged();
        emit saveFinished(error->isEmpty()?profile.id:QString(),*error);
    });
    emit savingChanged();
    thread->start();
}
bool DeckStore::deleteDeck(const QString &id) {
    if(saving()) return false;
    if(!m_loadError.isEmpty()) {report(m_loadError);return false;}
    auto it=std::find_if(m_decks.begin(),m_decks.end(),
        [&id](const DeckProfile &d){return d.id==id;});
    if(it==m_decks.end()) return false;
    const int row=int(std::distance(m_decks.begin(),it));
    auto next=m_decks;
    next.erase(next.begin()+row);
    const QString error=writeLibrary(m_folder,next);
    if(!error.isEmpty()) {report(error);return false;}
    beginRemoveRows(QModelIndex(),row,row);
    m_decks=std::move(next);
    endRemoveRows();
    emit decksChanged();
    return true;
}
QString DeckStore::importArtwork(const QUrl &source) {
    if (!source.isLocalFile()) {
        report(QStringLiteral("Select an image saved on this computer."));
        return {};
    }
    const QString filePath = source.toLocalFile();
    const QFileInfo file(filePath);
    if (!file.exists() || file.size() > 25 * 1024 * 1024) {
        report(QStringLiteral("Image is missing or larger than 25 MB."));
        return {};
    }

    QImageReader reader(filePath);
    if (!reader.canRead()) {
        report(QStringLiteral("Unsupported or unreadable image."));
        return {};
    }
    const QString suffix = file.suffix().toLower();
    if (!QStringList{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                      QStringLiteral("bmp"), QStringLiteral("gif"), QStringLiteral("webp")}
              .contains(suffix)) {
        report(QStringLiteral("Choose a PNG, JPEG, WEBP, GIF or BMP image."));
        return {};
    }
    const QString destination = m_folder + QStringLiteral("/images/")
        + QUuid::createUuid().toString(QUuid::WithoutBraces)
        + QStringLiteral(".") + suffix;
    if (!QFile::copy(filePath, destination)) {
        report(QStringLiteral("Could not copy artwork to application storage."));
        return {};
    }
    return destination;
}

QString DeckStore::localImageUrl(const QString &path) const { return imageUrl(path); }

QString DeckStore::importIcon(const QUrl &source) {
    if(!source.isLocalFile()) {report(QStringLiteral("Choose a local icon image."));return {};}
    const QFileInfo info(source.toLocalFile());
    if(!info.isFile() || info.size()>25*1024*1024) {
        report(QStringLiteral("Icon is missing or larger than 25 MB."));return {};
    }
    QImageReader reader(info.absoluteFilePath());
    reader.setAutoTransform(true);
    const QSize size=reader.size();
    if(!reader.canRead() || !size.isValid() || size.width()>8192 || size.height()>8192) {
        report(QStringLiteral("Choose a readable image no larger than 8192 pixels per side."));return {};
    }
    reader.setScaledSize(size.scaled(96,96,Qt::KeepAspectRatio));
    const QImage image=reader.read();
    if(image.isNull()) {report(QStringLiteral("Unable to decode icon."));return {};}
    // 'small' is a Windows SDK macro, not a portable C++ identifier.
    const QImage scaledIcon=image.scaled(24,24,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    if(scaledIcon.isNull()) {report(QStringLiteral("Unable to resize icon."));return {};}
    QImage icon(24,24,QImage::Format_ARGB32_Premultiplied);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.drawImage((24-scaledIcon.width())/2,(24-scaledIcon.height())/2,scaledIcon);
    painter.end();
    const QString destination=m_folder+QStringLiteral("/images/")+
        QUuid::createUuid().toString(QUuid::WithoutBraces)+QStringLiteral(".png");
    QSaveFile file(destination);
    if(!file.open(QIODevice::WriteOnly) || !icon.save(&file,"PNG") || !file.commit()) {
        report(QStringLiteral("Unable to save icon."));return {};
    }
    return destination;
}

bool DeckStore::openDeckUrl(const QString &url) {
    const QUrl parsed = validatedLink(url);
    if (!parsed.isValid()) {
        report(QStringLiteral("Enter a valid HTTPS or HTTP deck list URL."));
        return false;
    }
    if (!QDesktopServices::openUrl(parsed)) {
        report(QStringLiteral("Couldn't open the link in your browser."));
        return false;
    }
    return true;
}

QString DeckStore::dataDirectory() const { return m_folder; }

void DeckStore::migrateLegacy() {
#ifdef Q_OS_WIN
    const QString path = m_folder + QStringLiteral("/decks.ini");
    if (!QFileInfo::exists(path)) return;

    auto readIni = [&path](const std::wstring &section, const wchar_t *key) -> QString {
        std::vector<wchar_t> buffer(32768, L'\0');
        const std::wstring iniPath = path.toStdWString();
        GetPrivateProfileStringW(section.c_str(), key, L"",
                                 buffer.data(), DWORD(buffer.size()), iniPath.c_str());
        return QString::fromWCharArray(buffer.data());
    };

    const QStringList ids = readIni(L"decks", L"ids").split(',', Qt::SkipEmptyParts);
    for (const QString &id : ids) {
        const std::wstring section = (QStringLiteral("deck_") + id).toStdWString();
        DeckProfile deck;
        deck.id = id;
        deck.name = readIni(section, L"name");
        deck.commander = readIni(section, L"commander");
        deck.artwork = readIni(section, L"image");
        deck.trackers = tracker_policy::withoutRetired(readIni(section, L"counters").split(',', Qt::SkipEmptyParts));
        if (deck.name.isEmpty()) deck.name = QStringLiteral("Untitled deck");
        m_decks.push_back(std::move(deck));
    }
    if (!m_decks.empty())
        persist(); // Keep the original .ini as an untouched backup.
#endif
}
