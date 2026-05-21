#ifndef RADIOMANAGER_H
#define RADIOMANAGER_H

#include <QObject>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QVariantList>
#include <QVariantMap>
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
    Q_PROPERTY(float volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

    // --- Aktif istasyon ---
    Q_PROPERTY(QString currentStationName READ currentStationName NOTIFY currentStationChanged)
    Q_PROPERTY(QString currentStationUrl  READ currentStationUrl  NOTIFY currentStationChanged)
    Q_PROPERTY(QString currentFavicon     READ currentFavicon     NOTIFY currentStationChanged)

    // --- Şarkı bilgileri (iTunes/Last.fm) ---
    Q_PROPERTY(QString nowPlaying READ nowPlaying NOTIFY nowPlayingChanged)
    Q_PROPERTY(QString songTitle  READ songTitle  NOTIFY songMetadataChanged)
    Q_PROPERTY(QString songArtist READ songArtist NOTIFY songMetadataChanged)
    Q_PROPERTY(QString albumArtUrl READ albumArtUrl NOTIFY songMetadataChanged)

    // --- İstasyon listesi ---
    Q_PROPERTY(QVariantList stations READ stations NOTIFY stationsChanged)

    // --- Arama sonuçları ---
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)
    Q_PROPERTY(bool searching READ isSearching NOTIFY searchingChanged)

public:
    explicit RadioManager(QObject *parent = nullptr);
    ~RadioManager() override = default;

    // Property okuyucular
    bool         isPlaying()          const;
    float        volume()             const;
    QString      status()             const;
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

    // Volume yazıcı
    void setVolume(float v);

public slots:
    // QML'den çağrılacak metotlar
    void play(const QString &url, const QString &name = QString(), const QString &favicon = QString());
    void stop();
    void togglePlay();

    void addStation(const QString &name, const QString &url, const QString &favicon = QString());
    void removeStation(int index);

    // Arama metotları
    void searchStations(const QString &query);
    void browseByCountry(const QString &countryCode = QStringLiteral("TR"));
    void browseTopVoted(int limit = 50);
    void browseByTag(const QString &tag);

signals:
    void playingChanged();
    void volumeChanged();
    void statusChanged();
    void currentStationChanged();
    void nowPlayingChanged();
    void stationsChanged();
    void errorOccurred(const QString &message);
    void songMetadataChanged();
    void searchResultsChanged();
    void searchingChanged();

private slots:
    void onPlayerStateChanged(QMediaPlayer::PlaybackState state);
    void onMediaStatusChanged(QMediaPlayer::MediaStatus mediaStatus);
    void onPlayerErrorChanged();
    void onMetaDataChanged();
    void onSearchFinished(QNetworkReply *reply);
    void onSongMetadataFinished(QNetworkReply *reply);
    void onIcyMetadataChanged(const QString &title);
    void handleMetadataUpdate(const QString &fullTitle);

private:
    void loadDefaultStations();
    void updateStatus(const QString &text);
    void doApiRequest(const QString &endpoint);

    QMediaPlayer *m_player      = nullptr;
    QAudioOutput *m_audioOutput = nullptr;
    QNetworkAccessManager *m_network = nullptr;

    QString      m_currentName;
    QString      m_currentUrl;
    QString      m_currentFavicon;
    QString      m_status;
    QString      m_nowPlaying;
    QString      m_songTitle;
    QString      m_songArtist;
    QString      m_albumArtUrl;
    QVariantList m_stations;        // Her eleman: QVariantMap { "name", "url" }
    QVariantList m_searchResults;   // Her eleman: QVariantMap { "name", "url", "country", "tags", "favicon", "bitrate", "codec", "votes" }
    bool         m_searching = false;
    QNetworkReply *m_songMetadataReply = nullptr;
    IcyMetadataReader *m_icyReader = nullptr;
};

#endif // RADIOMANAGER_H