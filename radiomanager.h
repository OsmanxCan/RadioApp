#ifndef RADIOMANAGER_H
#define RADIOMANAGER_H

#include <QObject>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QVariantList>
#include <QVariantMap>
#include <QStringList>
#include <QUrlQuery>
#include <QTimer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QtQml/qqmlregistration.h>

class IcyMetadataReader;

class RadioManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // --- Oynatma durumu ---
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool connecting READ isConnecting NOTIFY connectingChanged)
    Q_PROPERTY(float volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

    // --- Aktif istasyon ---
    Q_PROPERTY(QString currentStationName READ currentStationName NOTIFY currentStationChanged)
    Q_PROPERTY(QString currentStationUrl  READ currentStationUrl  NOTIFY currentStationChanged)
    Q_PROPERTY(QString currentFavicon     READ currentFavicon     NOTIFY currentStationChanged)

    // --- Şarkı bilgileri (Last.fm) ---
    Q_PROPERTY(QString nowPlaying READ nowPlaying NOTIFY nowPlayingChanged)
    Q_PROPERTY(QString songTitle  READ songTitle  NOTIFY songMetadataChanged)
    Q_PROPERTY(QString songArtist READ songArtist NOTIFY songMetadataChanged)
    Q_PROPERTY(QString albumArtUrl READ albumArtUrl NOTIFY songMetadataChanged)

    // --- Kütüphane ---
    Q_PROPERTY(QVariantList stations READ stations NOTIFY stationsChanged)

    // --- Keşfet ---
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)
    Q_PROPERTY(bool searching READ isSearching NOTIFY searchingChanged)
    Q_PROPERTY(QString category READ category NOTIFY categoryChanged)
    Q_PROPERTY(QString browseError READ browseError NOTIFY browseErrorChanged)

public:
    explicit RadioManager(QObject *parent = nullptr);
    ~RadioManager() override = default;

    bool         isPlaying()          const;
    bool         isConnecting()       const;
    float        volume()             const;
    QString      status()             const;
    QString      lastError()          const;
    QString      currentStationName() const;
    QString      currentStationUrl()  const;
    QString      currentFavicon()     const;
    QString      nowPlaying()         const;
    QString      songTitle()          const;
    QString      songArtist()         const;
    QString      albumArtUrl()        const;
    QVariantList stations()           const;
    QVariantList searchResults()      const;
    bool         isSearching()        const;
    QString      category()           const;
    QString      browseError()        const;

    void setVolume(float v);

public slots:
    // Oynatma
    void playStation(const QVariantMap &station);
    void play(const QString &url, const QString &name = QString(), const QString &favicon = QString());
    void stop();
    void togglePlay();

    // Kütüphane
    void addStation(const QString &name, const QString &url, const QString &favicon = QString());
    void removeStation(int index);
    void toggleFavorite(const QVariantMap &station);
    bool isFavorite(const QString &url) const;

    // Keşfet
    // Kategoriler: "tr" (Türkiye), "turkish" (Türkçe yayın), "popular" (Türkiye popüler), "rock" (Türkiye rock)
    void loadCategory(const QString &category);
    void searchStations(const QString &query);
    void browseByCountry(const QString &countryCode = QStringLiteral("TR"));
    void browseTopVoted(int limit = 50);
    void browseByTag(const QString &tag);
    void reloadCurrent();

signals:
    void playingChanged();
    void connectingChanged();
    void volumeChanged();
    void statusChanged();
    void lastErrorChanged();
    void currentStationChanged();
    void nowPlayingChanged();
    void stationsChanged();
    void errorOccurred(const QString &message);
    void songMetadataChanged();
    void searchResultsChanged();
    void searchingChanged();
    void categoryChanged();
    void browseErrorChanged();

private slots:
    void onPlayerStateChanged(QMediaPlayer::PlaybackState state);
    void onMediaStatusChanged(QMediaPlayer::MediaStatus mediaStatus);
    void onPlayerError(QMediaPlayer::Error error, const QString &errorString);
    void onMetaDataChanged();
    void onSongMetadataFinished(QNetworkReply *reply);
    void onIcyMetadataChanged(const QString &title);
    void handleMetadataUpdate(const QString &fullTitle);
    void onConnectTimeout();

private:
    // API
    void requestStations(const QString &path, const QUrlQuery &query);
    void sendApiRequest(int serial, int serverIndex);
    void parseStations(const QByteArray &data);

    // Oynatma
    void beginPlayback(const QStringList &candidates);
    void tryNextCandidate();
    void startStream(const QString &url);
    void resolvePlaylist(const QString &url, int serial);
    void handlePlaybackFailure(const QString &reason);
    void setConnecting(bool c);
    void clearSongInfo();
    void registerClick();

    // Yardımcılar
    void loadLibrary();
    void saveLibrary() const;
    void loadDefaultStations();
    void updateStatus(const QString &text);
    void setLastError(const QString &text);
    void setBrowseError(const QString &text);

    QMediaPlayer *m_player      = nullptr;
    QAudioOutput *m_audioOutput = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    IcyMetadataReader *m_icyReader = nullptr;
    QTimer m_connectTimer;

    // Mevcut istasyon
    QString      m_currentName;
    QString      m_currentUrl;
    QString      m_currentFavicon;
    QString      m_currentUuid;
    QStringList  m_allCandidates;   // istasyonun tüm olası URL'leri
    QStringList  m_candidates;      // henüz denenmemiş URL'ler
    QString      m_activeUrl;
    int          m_reconnects = 0;
    int          m_playSerial = 0;
    bool         m_connecting = false;
    bool         m_wantPlaying = false;
    bool         m_failureHandled = false;

    QString      m_status;
    QString      m_lastError;
    QString      m_nowPlaying;
    QString      m_songTitle;
    QString      m_songArtist;
    QString      m_albumArtUrl;

    QVariantList m_stations;
    QVariantList m_searchResults;
    bool         m_searching = false;
    QString      m_category;
    QString      m_browseError;
    QString      m_pendingPath;
    QUrlQuery    m_pendingQuery;
    int          m_apiSerial = 0;
    QNetworkReply *m_apiReply = nullptr;
    QNetworkReply *m_songMetadataReply = nullptr;
};

#endif // RADIOMANAGER_H
