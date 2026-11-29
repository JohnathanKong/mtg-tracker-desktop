#pragma once

#include <QAbstractListModel>
#include <QJsonObject>
#include <QUrl>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>
#include <QStringList>
#include <vector>

struct DeckProfile {
    QString id;
    QString name;
    QString commander;
    QString artwork;
    QString deckUrl;
    QVariantList customTrackers;
    QVariantList customEmblems;
    QStringList trackers;
    QStringList colors;
    QVariantMap startingValues;
};

class DeckStore final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY decksChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        CommanderRole,
        ArtworkRole,
        TrackerCountRole,
        ColorsRole
    };

    explicit DeckStore(QObject *parent = nullptr, const QString &storageFolder = {});
    ~DeckStore() override;
    bool saving() const { return m_saveThread != nullptr; }
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const;

    Q_INVOKABLE QVariantList allDecks() const;
    Q_INVOKABLE QVariantMap deck(const QString &id) const;
    Q_INVOKABLE void saveDeckAsync(const QVariantMap &profile);
    Q_INVOKABLE bool deleteDeck(const QString &id);
    Q_INVOKABLE QString importArtwork(const QUrl &source);
    Q_INVOKABLE QString importIcon(const QUrl &source);
    Q_INVOKABLE QString localImageUrl(const QString &path) const;
    Q_INVOKABLE bool openDeckUrl(const QString &url);
    Q_INVOKABLE QString dataDirectory() const;
    Q_INVOKABLE QString lastError() const { return m_lastError; }

signals:
    void decksChanged();
    void savingChanged();
    void saveFinished(const QString &id, const QString &error);
    void errorOccurred(const QString &message);

private:
    std::vector<DeckProfile> m_decks;
    QString m_folder;
    QString m_lastError;
    QString m_loadError; // Block writes when an existing library could not be read.
    QThread *m_saveThread = nullptr;

    static QVariantMap toMap(const DeckProfile &deck);
    static DeckProfile fromMap(const QVariantMap &map);
    void load();
    bool persist();
    static QString writeLibrary(const QString &folder, const std::vector<DeckProfile> &decks);
    void migrateLegacy();
    void report(const QString &message);
};
