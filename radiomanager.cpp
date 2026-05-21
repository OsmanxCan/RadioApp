#include "radiomanager.h"
#include <QUrl>
#include <QUrlQuery>
#include <QMediaMetaData>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QDebug>
#include <QTimer>
#include "icymetadatareader.h"

// Radio Browser API base URL
static const QString LAST_FM_API_KEY = QStringLiteral("6c2fe6eb0badf9f9ead6b78bc59c89ea");
static const QString API_BASE = QStringLiteral("https://de1.api.radio-browser.info/json");

RadioManager::RadioManager(QObject *parent)
    : QObject{parent}
{
    m_player      = new QMediaPlayer(this);
    m_audioOutput = new QAudioOutput(this);
    m_network     = new QNetworkAccessManager(this);

    m_player->setAudioOutput(m_audioOutput);
    m_audioOutput->setVolume(0.7f);

    m_icyReader = new IcyMetadataReader(m_network, this);
    connect(m_icyReader, &IcyMetadataReader::metadataChanged,
            this, &RadioManager::onIcyMetadataChanged);

    // Sinyalleri bağla
    connect(m_player, &QMediaPlayer::playingChanged,
            this, &RadioManager::playingChanged);
    connect(m_player, &QMediaPlayer::metaDataChanged,
            this, &RadioManager::onMetaDataChanged);

    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s){
        qDebug() << "[RadioManager] Player MediaStatus:" << s;
        if (s == QMediaPlayer::BufferedMedia || s == QMediaPlayer::LoadedMedia) {
            onMetaDataChanged();
        }
    });

    connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState s){
        qDebug() << "[RadioManager] Player PlaybackState:" << s;
        if (s == QMediaPlayer::PlayingState) {
            onMetaDataChanged();
        }
    });

    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error e, const QString &err){
        qWarning() << "[RadioManager] Player Hatası:" << e << err;
        emit errorOccurred(err);
    });

    loadDefaultStations();
    updateStatus(QStringLiteral("Hazır"));

    // Başlangıçta popüler Türkiye istasyonlarını yükle
    browseByCountry(QStringLiteral("TR"));
}

// ─────────────────────────────────────────────
// Property okuyucular
// ─────────────────────────────────────────────

bool RadioManager::isPlaying() const
{
    return m_player->playbackState() == QMediaPlayer::PlayingState;
}

float RadioManager::volume() const
{
    return m_audioOutput->volume();
}

QString RadioManager::status() const
{
    return m_status;
}

QString RadioManager::currentStationName() const
{
    return m_currentName;
}

QString RadioManager::currentStationUrl() const
{
    return m_currentUrl;
}

QString RadioManager::currentFavicon() const
{
    return m_currentFavicon;
}

QString RadioManager::nowPlaying() const
{
    return m_nowPlaying;
}

QString RadioManager::songTitle() const
{
    return m_songTitle;
}

QString RadioManager::songArtist() const
{
    return m_songArtist;
}

QString RadioManager::albumArtUrl() const
{
    return m_albumArtUrl;
}

QVariantList RadioManager::stations() const
{
    return m_stations;
}

QVariantList RadioManager::searchResults() const
{
    return m_searchResults;
}

bool RadioManager::isSearching() const
{
    return m_searching;
}

// ─────────────────────────────────────────────
// Property yazıcılar
// ─────────────────────────────────────────────

void RadioManager::setVolume(float v)
{
    float clamped = qBound(0.0f, v, 1.0f);
    if (qFuzzyCompare(m_audioOutput->volume(), clamped))
        return;
    m_audioOutput->setVolume(clamped);
    emit volumeChanged();
}

// ─────────────────────────────────────────────
// Public Slots (QML'den çağrılır)
// ─────────────────────────────────────────────

void RadioManager::play(const QString &url, const QString &name, const QString &favicon)
{
    if (url.isEmpty())
        return;

    if (url == m_currentUrl && m_player->playbackState() == QMediaPlayer::PausedState) {
        m_player->play();
        return;
    }

    m_currentUrl  = url;
    m_currentName = name.isEmpty() ? url : name;
    m_currentFavicon = favicon;
    m_nowPlaying.clear();

    emit currentStationChanged();
    emit nowPlayingChanged();

    m_player->setSource(QUrl(url));
    m_player->play();

    // Manuel ICY okuyucuyu başlat
    m_icyReader->start(QUrl(url));

    updateStatus(QStringLiteral("Bağlanıyor..."));
}

void RadioManager::stop()
{
    m_player->stop();
    m_icyReader->stop();
    updateStatus(QStringLiteral("Durduruldu"));
}

void RadioManager::togglePlay()
{
    if (isPlaying())
        stop();
    else if (!m_currentUrl.isEmpty())
        play(m_currentUrl, m_currentName, m_currentFavicon);
}

void RadioManager::addStation(const QString &name, const QString &url, const QString &favicon)
{
    if (name.isEmpty() || url.isEmpty())
        return;

    // Aynı URL zaten varsa ekleme
    for (const auto &s : m_stations) {
        if (s.toMap().value(QStringLiteral("url")).toString() == url)
            return;
    }

    QVariantMap station;
    station[QStringLiteral("name")] = name;
    station[QStringLiteral("url")]  = url;
    station[QStringLiteral("favicon")] = favicon;
    m_stations.append(station);
    emit stationsChanged();
}

void RadioManager::removeStation(int index)
{
    if (index < 0 || index >= m_stations.size())
        return;
    m_stations.removeAt(index);
    emit stationsChanged();
}

// ─────────────────────────────────────────────
// Arama metotları
// ─────────────────────────────────────────────

void RadioManager::searchStations(const QString &query)
{
    if (query.trimmed().isEmpty()) {
        browseByCountry(QStringLiteral("TR"));
        return;
    }

    QString endpoint = API_BASE + QStringLiteral("/stations/search?name=")
                       + QUrl::toPercentEncoding(query)
                       + QStringLiteral("&limit=60&order=votes&reverse=true&hidebroken=true");
    doApiRequest(endpoint);
}

void RadioManager::browseByCountry(const QString &countryCode)
{
    QString endpoint = API_BASE + QStringLiteral("/stations/bycountrycodeexact/")
                       + countryCode
                       + QStringLiteral("?limit=60&order=votes&reverse=true&hidebroken=true");
    doApiRequest(endpoint);
}

void RadioManager::browseTopVoted(int limit)
{
    QString endpoint = API_BASE + QStringLiteral("/stations?limit=")
                       + QString::number(limit)
                       + QStringLiteral("&order=votes&reverse=true&hidebroken=true");
    doApiRequest(endpoint);
}

void RadioManager::browseByTag(const QString &tag)
{
    QString endpoint = API_BASE + QStringLiteral("/stations/bytag/")
                       + QUrl::toPercentEncoding(tag)
                       + QStringLiteral("?limit=60&order=votes&reverse=true&hidebroken=true");
    doApiRequest(endpoint);
}

void RadioManager::doApiRequest(const QString &endpoint)
{
    m_searching = true;
    emit searchingChanged();

    QUrl url{endpoint};
    QNetworkRequest request{url};
    request.setRawHeader(QByteArrayLiteral("User-Agent"), QByteArrayLiteral("RadioApp/1.0"));

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onSearchFinished(reply);
    });
}

void RadioManager::onSearchFinished(QNetworkReply *reply)
{
    m_searching = false;
    emit searchingChanged();

    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "[RadioManager] API hatası:" << reply->errorString();
        emit errorOccurred(QStringLiteral("İstasyon aranırken hata: ") + reply->errorString());
        reply->deleteLater();
        return;
    }

    const QByteArray data = reply->readAll();
    reply->deleteLater();

    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray()) {
        emit errorOccurred(QStringLiteral("API'den beklenmeyen yanıt geldi."));
        return;
    }

    m_searchResults.clear();
    const QJsonArray arr = doc.array();

    for (const QJsonValue &val : arr) {
        const QJsonObject obj = val.toObject();

        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        // url_resolved daha güvenilir
        QString url = obj.value(QStringLiteral("url_resolved")).toString().trimmed();
        if (url.isEmpty())
            url = obj.value(QStringLiteral("url")).toString().trimmed();

        if (name.isEmpty() || url.isEmpty())
            continue;

        QVariantMap station;
        station[QStringLiteral("name")]     = name;
        station[QStringLiteral("url")]      = url;
        station[QStringLiteral("country")]  = obj.value(QStringLiteral("country")).toString();
        station[QStringLiteral("tags")]     = obj.value(QStringLiteral("tags")).toString();
        station[QStringLiteral("favicon")]  = obj.value(QStringLiteral("favicon")).toString();
        station[QStringLiteral("bitrate")]  = obj.value(QStringLiteral("bitrate")).toInt();
        station[QStringLiteral("codec")]    = obj.value(QStringLiteral("codec")).toString();
        station[QStringLiteral("votes")]    = obj.value(QStringLiteral("votes")).toInt();

        m_searchResults.append(station);
    }

    emit searchResultsChanged();
}

// ─────────────────────────────────────────────
// Private Slots
// ─────────────────────────────────────────────

void RadioManager::onPlayerStateChanged(QMediaPlayer::PlaybackState state)
{
    emit playingChanged();

    switch (state) {
    case QMediaPlayer::PlayingState:
        updateStatus(QStringLiteral("Bağlandı: ") + m_currentName);
        break;
    case QMediaPlayer::PausedState:
        updateStatus(QStringLiteral("Duraklatıldı"));
        break;
    case QMediaPlayer::StoppedState:
        updateStatus(QStringLiteral("Durduruldu"));
        break;
    }
}

void RadioManager::onMediaStatusChanged(QMediaPlayer::MediaStatus mediaStatus)
{
    switch (mediaStatus) {
    case QMediaPlayer::LoadingMedia:
        updateStatus(QStringLiteral("Bağlanıyor..."));
        break;
    case QMediaPlayer::BufferingMedia:
        updateStatus(QStringLiteral("Tamponlanıyor..."));
        break;
    case QMediaPlayer::BufferedMedia:
        updateStatus(QStringLiteral("Bağlandı: ") + m_currentName);
        break;
    case QMediaPlayer::InvalidMedia:
        updateStatus(QStringLiteral("Geçersiz kaynak"));
        emit errorOccurred(QStringLiteral("Bu URL oynatılamıyor."));
        break;
    case QMediaPlayer::EndOfMedia:
        updateStatus(QStringLiteral("Yayın sona erdi"));
        break;
    default:
        break;
    }
}

void RadioManager::onPlayerErrorChanged()
{
    const QString msg = m_player->errorString();
    if (!msg.isEmpty()) {
        updateStatus(QStringLiteral("Hata: ") + msg);
        emit errorOccurred(msg);
        qWarning() << "[RadioManager] Hata:" << msg;
    }
}

void RadioManager::onMetaDataChanged()
{
    const QMediaMetaData meta = m_player->metaData();
    qDebug() << "[RadioManager] Qt MetaData güncellendi:" << meta.keys();

    QString title = meta.value(QMediaMetaData::Title).toString();
    QString artist = meta.value(QMediaMetaData::ContributingArtist).toString();
    if (artist.isEmpty()) artist = meta.value(QMediaMetaData::Author).toString();
    if (artist.isEmpty()) artist = meta.value(QMediaMetaData::AlbumArtist).toString();

    if (!title.isEmpty()) {
        QString combined = artist.isEmpty() ? title : (artist + QStringLiteral(" - ") + title);
        handleMetadataUpdate(combined);
    }
}

void RadioManager::onIcyMetadataChanged(const QString &title)
{
    qDebug() << "[RadioManager] ICY Metadata alındı:" << title;
    handleMetadataUpdate(title);
}

void RadioManager::handleMetadataUpdate(const QString &fullTitle)
{
    if (fullTitle.isEmpty() || m_nowPlaying == fullTitle)
        return;

    // İstasyon adıyla aynıysa (bazı radyolar sadece ismini gönderir) geç
    if (fullTitle.toLower() == m_currentName.toLower())
        return;

    m_nowPlaying = fullTitle;
    emit nowPlayingChanged();

    // Sanatçı ve Şarkı adını ayır
    QString searchArtist;
    QString searchTitle;

    int dashIndex = fullTitle.indexOf(QStringLiteral(" - "));
    if (dashIndex != -1) {
        searchArtist = fullTitle.left(dashIndex).trimmed();
        searchTitle = fullTitle.mid(dashIndex + 3).trimmed();
    } else {
        dashIndex = fullTitle.indexOf(QStringLiteral(" : "));
        if (dashIndex != -1) {
            searchArtist = fullTitle.left(dashIndex).trimmed();
            searchTitle = fullTitle.mid(dashIndex + 3).trimmed();
        } else {
            searchTitle = fullTitle;
        }
    }

    if (!searchTitle.isEmpty()) {
        m_songTitle = searchTitle;
        m_songArtist = searchArtist;

        // Last.fm araması başlat
        if (m_songMetadataReply) {
            m_songMetadataReply->abort();
            m_songMetadataReply->deleteLater();
            m_songMetadataReply = nullptr;
        }

        auto cleanString = [](QString s) {
            static const QStringList filters = { "(Official", "(Radio", "[Official", "(Video", "[Video", "(Lyric", "feat.", "ft.", " - Single", "HQ", "HD" };
            for (const auto& f : filters) {
                int idx = s.indexOf(f, 0, Qt::CaseInsensitive);
                if (idx != -1) s = s.left(idx).trimmed();
            }
            return s.trimmed();
        };

        QString cleanArtist = cleanString(searchArtist);
        QString cleanTitle = cleanString(searchTitle);

        QString endpoint;
        if (!cleanArtist.isEmpty()) {
            endpoint = QStringLiteral("https://ws.audioscrobbler.com/2.0/?method=track.getInfo&api_key=")
                     + LAST_FM_API_KEY
                     + QStringLiteral("&artist=") + QUrl::toPercentEncoding(cleanArtist)
                     + QStringLiteral("&track=") + QUrl::toPercentEncoding(cleanTitle)
                     + QStringLiteral("&format=json&autocorrect=1");
        } else {
            endpoint = QStringLiteral("https://ws.audioscrobbler.com/2.0/?method=track.search&track=")
                     + QUrl::toPercentEncoding(cleanTitle)
                     + QStringLiteral("&api_key=") + LAST_FM_API_KEY
                     + QStringLiteral("&format=json&limit=1");
        }

        qDebug() << "[RadioManager] Last.fm isteği tetiklendi:" << endpoint;

        QNetworkRequest request{QUrl{endpoint}};
        request.setRawHeader(QByteArrayLiteral("User-Agent"), QByteArrayLiteral("RadioApp/1.0"));
        
        QNetworkReply *reply = m_network->get(request);
        m_songMetadataReply = reply;
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            onSongMetadataFinished(reply);
        });
    }
}

void RadioManager::onSongMetadataFinished(QNetworkReply *reply)
{
    if (reply != m_songMetadataReply) return;
    m_songMetadataReply = nullptr;

    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "[RadioManager] Last.fm API hatası:" << reply->errorString();
        reply->deleteLater();
        emit songMetadataChanged();
        return;
    }

    const QByteArray data = reply->readAll();
    reply->deleteLater();

    const QJsonDocument doc = QJsonDocument::fromJson(data);
    const QJsonObject root = doc.object();
    
    if (root.contains(QStringLiteral("error"))) {
        qWarning() << "[RadioManager] Last.fm API hatası (JSON):" << root.value(QStringLiteral("message")).toString();
        m_albumArtUrl.clear();
        emit songMetadataChanged();
        return;
    }

    QJsonObject track;
    if (root.contains(QStringLiteral("track"))) {
        track = root.value(QStringLiteral("track")).toObject();
    } else if (root.contains(QStringLiteral("results"))) {
        QJsonObject results = root.value(QStringLiteral("results")).toObject();
        QJsonArray trackmatches = results.value(QStringLiteral("trackmatches")).toObject().value(QStringLiteral("track")).toArray();
        if (!trackmatches.isEmpty()) {
            track = trackmatches.first().toObject();
        }
    }

    if (!track.isEmpty()) {
        m_songTitle = track.value(QStringLiteral("name")).toString();
        m_songArtist = track.value(QStringLiteral("artist")).isObject() 
            ? track.value(QStringLiteral("artist")).toObject().value(QStringLiteral("name")).toString()
            : track.value(QStringLiteral("artist")).toString();
        
        QJsonArray imageArr;
        if (track.contains(QStringLiteral("album"))) {
            imageArr = track.value(QStringLiteral("album")).toObject().value(QStringLiteral("image")).toArray();
        } else if (track.contains(QStringLiteral("image"))) {
            imageArr = track.value(QStringLiteral("image")).toArray();
        }

        QString bestImg;
        for (const auto& val : imageArr) {
            QJsonObject imgObj = val.toObject();
            QString size = imgObj.value(QStringLiteral("size")).toString();
            QString url = imgObj.value(QStringLiteral("#text")).toString();
            if (url.isEmpty() || url.contains(QStringLiteral("default_album"))) continue;
            bestImg = url;
            if (size == QStringLiteral("extralarge") || size == QStringLiteral("mega")) break;
        }

        if (bestImg.isEmpty() && root.contains(QStringLiteral("results"))) {
            qDebug() << "[RadioManager] Arama sonucundan detaylı bilgi alınıyor...";
            QString endpoint = QStringLiteral("https://ws.audioscrobbler.com/2.0/?method=track.getInfo&api_key=")
                             + LAST_FM_API_KEY
                             + QStringLiteral("&artist=") + QUrl::toPercentEncoding(m_songArtist)
                             + QStringLiteral("&track=") + QUrl::toPercentEncoding(m_songTitle)
                             + QStringLiteral("&format=json&autocorrect=1");

            QNetworkRequest request{QUrl{endpoint}};
            request.setRawHeader(QByteArrayLiteral("User-Agent"), QByteArrayLiteral("RadioApp/1.0"));
            QNetworkReply *reply = m_network->get(request);
            m_songMetadataReply = reply;
            connect(reply, &QNetworkReply::finished, this, [this, reply]() {
                onSongMetadataFinished(reply);
            });
            return;
        }

        m_albumArtUrl = bestImg;
        qDebug() << "[RadioManager] Şarkı bilgisi güncellendi:" << m_songArtist << "-" << m_songTitle << "Görsel:" << m_albumArtUrl;
    } else {
        m_albumArtUrl.clear();
    }

    // Metadata geldiyse bağlandık demektir, durumu güncelle
    if (m_status.contains(QStringLiteral("Bağlanıyor"))) {
        updateStatus(QStringLiteral("Bağlandı: ") + m_currentName);
    }

    emit songMetadataChanged();
}

// ─────────────────────────────────────────────
// Private helpers
// ─────────────────────────────────────────────

void RadioManager::loadDefaultStations()
{
    const QList<QPair<QString, QString>> defaults = {
        { QStringLiteral("Super FM"),       QStringLiteral("https://27953.live.streamtheworld.com/SUPER_FM128AAC.aac") },
        { QStringLiteral("Virgin Radio TR"),QStringLiteral("http://29103.live.streamtheworld.com/VIRGIN_RADIO_SC") },
        { QStringLiteral("Power FM"),       QStringLiteral("http://listen.powergroup.com.tr/powerfm/mp3_192") },
        { QStringLiteral("Kral FM"),        QStringLiteral("http://kralmuzik.com.tr/tv/kral-fm") },
    };

    for (const auto &[name, url] : defaults)
        addStation(name, url);
}

void RadioManager::updateStatus(const QString &text)
{
    if (m_status == text)
        return;
    m_status = text;
    emit statusChanged();
}