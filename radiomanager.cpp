#include "radiomanager.h"
#include <QUrl>
#include <QUrlQuery>
#include <QMediaMetaData>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QSettings>
#include <QRegularExpression>
#include <QSet>
#include <QDebug>
#include "icymetadatareader.h"

static const QString LAST_FM_API_KEY = QStringLiteral("6c2fe6eb0badf9f9ead6b78bc59c89ea");

// Radio Browser sunucuları: biri çalışmazsa sıradakine geçilir.
static const QStringList API_SERVERS = {
    QStringLiteral("https://de1.api.radio-browser.info"),
    QStringLiteral("https://de2.api.radio-browser.info"),
    QStringLiteral("https://fi1.api.radio-browser.info"),
    QStringLiteral("https://at1.api.radio-browser.info"),
};

static constexpr int kConnectTimeoutMs = 15000;
static constexpr int kApiTimeoutMs     = 10000;
static constexpr int kMaxReconnects    = 2;
static const QByteArray kUserAgent     = QByteArrayLiteral("RadioApp/1.1");

static QNetworkRequest makeRequest(const QUrl &url, int timeoutMs)
{
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    req.setTransferTimeout(timeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    return req;
}

static bool isPlaylistUrl(const QString &url)
{
    const QString path = QUrl(url).path().toLower();
    return path.endsWith(QLatin1String(".pls")) || path.endsWith(QLatin1String(".m3u"))
        || path.endsWith(QLatin1String(".asx"));
}

RadioManager::RadioManager(QObject *parent)
    : QObject{parent}
{
    m_player      = new QMediaPlayer(this);
    m_audioOutput = new QAudioOutput(this);
    m_network     = new QNetworkAccessManager(this);
    m_network->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);

    m_player->setAudioOutput(m_audioOutput);
    m_audioOutput->setVolume(0.7f);

    m_icyReader = new IcyMetadataReader(m_network, this);
    connect(m_icyReader, &IcyMetadataReader::metadataChanged,
            this, &RadioManager::onIcyMetadataChanged);

    m_connectTimer.setSingleShot(true);
    connect(&m_connectTimer, &QTimer::timeout, this, &RadioManager::onConnectTimeout);

    connect(m_player, &QMediaPlayer::metaDataChanged, this, &RadioManager::onMetaDataChanged);
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, &RadioManager::onMediaStatusChanged);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, &RadioManager::onPlayerStateChanged);
    connect(m_player, &QMediaPlayer::errorOccurred, this, &RadioManager::onPlayerError);

    loadLibrary();
    updateStatus(QStringLiteral("Hazır"));

    loadCategory(QStringLiteral("tr"));
}

// ─────────────────────────────────────────────
// Property okuyucular
// ─────────────────────────────────────────────

bool RadioManager::isPlaying() const          { return m_wantPlaying; }
bool RadioManager::isConnecting() const       { return m_connecting; }
float RadioManager::volume() const            { return m_audioOutput->volume(); }
QString RadioManager::status() const          { return m_status; }
QString RadioManager::lastError() const       { return m_lastError; }
QString RadioManager::currentStationName() const { return m_currentName; }
QString RadioManager::currentStationUrl() const  { return m_currentUrl; }
QString RadioManager::currentFavicon() const     { return m_currentFavicon; }
QString RadioManager::nowPlaying() const      { return m_nowPlaying; }
QString RadioManager::songTitle() const       { return m_songTitle; }
QString RadioManager::songArtist() const      { return m_songArtist; }
QString RadioManager::albumArtUrl() const     { return m_albumArtUrl; }
QVariantList RadioManager::stations() const   { return m_stations; }
QVariantList RadioManager::searchResults() const { return m_searchResults; }
bool RadioManager::isSearching() const        { return m_searching; }
QString RadioManager::category() const        { return m_category; }
QString RadioManager::browseError() const     { return m_browseError; }

void RadioManager::setVolume(float v)
{
    const float clamped = qBound(0.0f, v, 1.0f);
    if (qAbs(m_audioOutput->volume() - clamped) < 0.0001f)
        return;
    m_audioOutput->setVolume(clamped);
    emit volumeChanged();
}

// ─────────────────────────────────────────────
// Oynatma
// ─────────────────────────────────────────────

void RadioManager::playStation(const QVariantMap &station)
{
    const QString url = station.value(QStringLiteral("url")).toString().trimmed();
    const QString alt = station.value(QStringLiteral("urlAlt")).toString().trimmed();
    if (url.isEmpty() && alt.isEmpty())
        return;

    m_currentUrl     = url.isEmpty() ? alt : url;
    m_currentName    = station.value(QStringLiteral("name")).toString().trimmed();
    if (m_currentName.isEmpty()) m_currentName = m_currentUrl;
    m_currentFavicon = station.value(QStringLiteral("favicon")).toString();
    m_currentUuid    = station.value(QStringLiteral("uuid")).toString();
    emit currentStationChanged();

    QStringList cands;
    for (const QString &u : {url, alt}) {
        if (!u.isEmpty() && !cands.contains(u))
            cands << u;
    }
    registerClick();
    beginPlayback(cands);
}

void RadioManager::play(const QString &url, const QString &name, const QString &favicon)
{
    QVariantMap s;
    s[QStringLiteral("url")] = url;
    s[QStringLiteral("name")] = name;
    s[QStringLiteral("favicon")] = favicon;
    playStation(s);
}

void RadioManager::beginPlayback(const QStringList &candidates)
{
    m_player->stop();
    m_icyReader->stop();
    m_connectTimer.stop();

    m_allCandidates = candidates;
    m_candidates    = candidates;
    m_reconnects    = 0;
    if (!m_wantPlaying) {
        m_wantPlaying = true;
        emit playingChanged();
    }
    setLastError(QString());
    clearSongInfo();
    tryNextCandidate();
}

void RadioManager::tryNextCandidate()
{
    if (!m_wantPlaying)
        return;
    if (m_candidates.isEmpty()) {
        handlePlaybackFailure(QStringLiteral("Kaynak yok"));
        return;
    }
    const QString url = m_candidates.takeFirst();
    ++m_playSerial;
    m_failureHandled = false;
    setConnecting(true);
    updateStatus(QStringLiteral("Bağlanıyor..."));
    m_connectTimer.start(kConnectTimeoutMs);

    if (isPlaylistUrl(url))
        resolvePlaylist(url, m_playSerial);
    else
        startStream(url);
}

void RadioManager::startStream(const QString &url)
{
    qDebug() << "[RadioManager] Yayın başlatılıyor:" << url;
    m_activeUrl = url;
    m_player->setSource(QUrl(url));
    m_player->play();
    m_icyReader->start(QUrl(url));
}

void RadioManager::resolvePlaylist(const QString &url, int serial)
{
    QNetworkReply *reply = m_network->get(makeRequest(QUrl(url), 8000));
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) {
        if (got > 256 * 1024) reply->abort();   // playlist değil, yayının kendisi
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, serial, url]() {
        reply->deleteLater();
        if (serial != m_playSerial || !m_wantPlaying)
            return;

        const QString body = QString::fromUtf8(reply->readAll());
        QString found;
        const QStringList lines = body.split(QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts);
        for (const QString &raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1String("#")) || line.startsWith(QLatin1String("["))) continue;
            QString candidate = line;
            const int eq = line.indexOf(QLatin1Char('='));
            if (line.startsWith(QLatin1String("File"), Qt::CaseInsensitive) && eq > 0)
                candidate = line.mid(eq + 1).trimmed();
            else if (line.startsWith(QLatin1String("Ref"), Qt::CaseInsensitive) && eq > 0)
                candidate = line.mid(eq + 1).trimmed();
            else if (line.contains(QLatin1String("href="), Qt::CaseInsensitive)) {
                const int q1 = line.indexOf(QLatin1Char('"'));
                const int q2 = line.indexOf(QLatin1Char('"'), q1 + 1);
                if (q1 >= 0 && q2 > q1) candidate = line.mid(q1 + 1, q2 - q1 - 1);
            }
            if (candidate.startsWith(QLatin1String("http"), Qt::CaseInsensitive)) {
                found = candidate;
                break;
            }
        }

        if (found.isEmpty() || found == url) {
            qWarning() << "[RadioManager] Playlist çözülemedi:" << url << reply->errorString();
            handlePlaybackFailure(QStringLiteral("Playlist çözülemedi"));
            return;
        }
        startStream(found);
    });
}

void RadioManager::handlePlaybackFailure(const QString &reason)
{
    if (!m_wantPlaying || m_failureHandled)
        return;
    m_failureHandled = true;
    m_connectTimer.stop();
    qWarning() << "[RadioManager] Oynatma hatası:" << reason << "url:" << m_activeUrl;

    m_player->stop();
    m_icyReader->stop();

    if (!m_candidates.isEmpty()) {
        QTimer::singleShot(0, this, [this]() { tryNextCandidate(); });
        return;
    }

    if (m_reconnects < kMaxReconnects && !m_allCandidates.isEmpty()) {
        ++m_reconnects;
        m_candidates = m_allCandidates;
        setConnecting(true);
        updateStatus(QStringLiteral("Yeniden bağlanılıyor (%1/%2)...").arg(m_reconnects).arg(kMaxReconnects));
        const int serial = m_playSerial;
        QTimer::singleShot(2000, this, [this, serial]() {
            if (serial == m_playSerial && m_wantPlaying)
                tryNextCandidate();
        });
        return;
    }

    // Tamamen başarısız
    m_wantPlaying = false;
    ++m_playSerial;
    setConnecting(false);
    emit playingChanged();
    updateStatus(QStringLiteral("Bağlanılamadı"));
    const QString msg = QStringLiteral("\"%1\" şu an çalınamıyor (%2). Başka bir radyo deneyin.")
                            .arg(m_currentName, reason);
    setLastError(msg);
    emit errorOccurred(msg);
}

void RadioManager::onConnectTimeout()
{
    handlePlaybackFailure(QStringLiteral("zaman aşımı"));
}

void RadioManager::stop()
{
    const bool wasPlaying = m_wantPlaying;
    m_wantPlaying = false;
    ++m_playSerial;
    m_connectTimer.stop();
    setConnecting(false);
    m_player->stop();
    m_icyReader->stop();
    if (wasPlaying)
        emit playingChanged();
    updateStatus(QStringLiteral("Durduruldu"));
}

void RadioManager::togglePlay()
{
    if (m_wantPlaying) {
        stop();
    } else if (!m_currentUrl.isEmpty()) {
        beginPlayback(m_allCandidates.isEmpty() ? QStringList{m_currentUrl} : m_allCandidates);
    }
}

void RadioManager::setConnecting(bool c)
{
    if (m_connecting == c) return;
    m_connecting = c;
    emit connectingChanged();
}

void RadioManager::clearSongInfo()
{
    if (m_songMetadataReply) {
        m_songMetadataReply->abort();
        m_songMetadataReply = nullptr;
    }
    m_nowPlaying.clear();
    m_songTitle.clear();
    m_songArtist.clear();
    m_albumArtUrl.clear();
    emit nowPlayingChanged();
    emit songMetadataChanged();
}

void RadioManager::registerClick()
{
    if (m_currentUuid.isEmpty())
        return;
    // Radio Browser'a oynatma bildirimi (popülerlik sayacı)
    QNetworkReply *r = m_network->get(makeRequest(
        QUrl(API_SERVERS.first() + QStringLiteral("/json/url/") + m_currentUuid), kApiTimeoutMs));
    connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
}

// ─────────────────────────────────────────────
// Player sinyalleri
// ─────────────────────────────────────────────

void RadioManager::onPlayerStateChanged(QMediaPlayer::PlaybackState)
{
    // Kullanıcı niyeti (m_wantPlaying) UI durumunu belirler; burada ek iş yok.
}

void RadioManager::onMediaStatusChanged(QMediaPlayer::MediaStatus s)
{
    if (!m_wantPlaying)
        return;
    switch (s) {
    case QMediaPlayer::LoadingMedia:
        updateStatus(QStringLiteral("Bağlanıyor..."));
        break;
    case QMediaPlayer::LoadedMedia:
    case QMediaPlayer::BufferedMedia:
        m_connectTimer.stop();
        m_reconnects = 0;
        setConnecting(false);
        updateStatus(QStringLiteral("Çalıyor: ") + m_currentName);
        onMetaDataChanged();
        break;
    case QMediaPlayer::BufferingMedia:
        m_connectTimer.stop();
        setConnecting(false);
        updateStatus(QStringLiteral("Tamponlanıyor..."));
        break;
    case QMediaPlayer::StalledMedia:
        updateStatus(QStringLiteral("Tamponlanıyor..."));
        break;
    case QMediaPlayer::InvalidMedia:
        handlePlaybackFailure(QStringLiteral("geçersiz yayın"));
        break;
    case QMediaPlayer::EndOfMedia:
        handlePlaybackFailure(QStringLiteral("yayın sona erdi"));
        break;
    default:
        break;
    }
}

void RadioManager::onPlayerError(QMediaPlayer::Error, const QString &errorString)
{
    qWarning() << "[RadioManager] Player hatası:" << errorString;
    handlePlaybackFailure(errorString.isEmpty() ? QStringLiteral("oynatıcı hatası") : errorString);
}

void RadioManager::onMetaDataChanged()
{
    const QMediaMetaData meta = m_player->metaData();

    QString title = meta.value(QMediaMetaData::Title).toString();
    QString artist = meta.value(QMediaMetaData::ContributingArtist).toString();
    if (artist.isEmpty()) artist = meta.value(QMediaMetaData::Author).toString();
    if (artist.isEmpty()) artist = meta.value(QMediaMetaData::AlbumArtist).toString();

    if (!title.isEmpty()) {
        const QString combined = artist.isEmpty() ? title : (artist + QStringLiteral(" - ") + title);
        handleMetadataUpdate(combined);
    }
}

void RadioManager::onIcyMetadataChanged(const QString &title)
{
    handleMetadataUpdate(title);
}

// ─────────────────────────────────────────────
// Kütüphane
// ─────────────────────────────────────────────

void RadioManager::addStation(const QString &name, const QString &url, const QString &favicon)
{
    if (name.isEmpty() || url.isEmpty())
        return;
    if (isFavorite(url))
        return;

    QVariantMap station;
    station[QStringLiteral("name")] = name;
    station[QStringLiteral("url")]  = url;
    station[QStringLiteral("favicon")] = favicon;
    m_stations.append(station);
    saveLibrary();
    emit stationsChanged();
}

void RadioManager::removeStation(int index)
{
    if (index < 0 || index >= m_stations.size())
        return;
    m_stations.removeAt(index);
    saveLibrary();
    emit stationsChanged();
}

bool RadioManager::isFavorite(const QString &url) const
{
    for (const auto &s : m_stations) {
        if (s.toMap().value(QStringLiteral("url")).toString() == url)
            return true;
    }
    return false;
}

void RadioManager::toggleFavorite(const QVariantMap &station)
{
    const QString url = station.value(QStringLiteral("url")).toString();
    if (url.isEmpty())
        return;
    for (int i = 0; i < m_stations.size(); ++i) {
        if (m_stations.at(i).toMap().value(QStringLiteral("url")).toString() == url) {
            removeStation(i);
            return;
        }
    }
    m_stations.append(station);
    saveLibrary();
    emit stationsChanged();
}

void RadioManager::loadLibrary()
{
    QSettings s;
    if (!s.contains(QStringLiteral("library"))) {
        loadDefaultStations();
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(s.value(QStringLiteral("library")).toByteArray());
    m_stations.clear();
    for (const QJsonValue &v : doc.array())
        m_stations.append(v.toObject().toVariantMap());
}

void RadioManager::saveLibrary() const
{
    QJsonArray arr;
    for (const auto &v : m_stations)
        arr.append(QJsonObject::fromVariantMap(v.toMap()));
    QSettings s;
    s.setValue(QStringLiteral("library"), QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void RadioManager::loadDefaultStations()
{
    const QList<QPair<QString, QString>> defaults = {
        { QStringLiteral("Super FM"),        QStringLiteral("https://27953.live.streamtheworld.com/SUPER_FM128AAC.aac") },
        { QStringLiteral("Virgin Radio TR"), QStringLiteral("https://29103.live.streamtheworld.com/VIRGIN_RADIO_SC") },
        { QStringLiteral("Power FM"),        QStringLiteral("https://listen.powergroup.com.tr/powerfm/mp3_192") },
    };
    for (const auto &[name, url] : defaults) {
        QVariantMap station;
        station[QStringLiteral("name")] = name;
        station[QStringLiteral("url")]  = url;
        m_stations.append(station);
    }
}

// ─────────────────────────────────────────────
// Keşfet / Radio Browser API
// ─────────────────────────────────────────────

void RadioManager::loadCategory(const QString &cat)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("300"));
    q.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));

    QString path;
    if (cat == QLatin1String("turkish")) {
        path = QStringLiteral("/json/stations/bylanguageexact/turkish");
        q.addQueryItem(QStringLiteral("order"), QStringLiteral("votes"));
    } else if (cat == QLatin1String("popular")) {
        path = QStringLiteral("/json/stations/bycountrycodeexact/TR");
        q.addQueryItem(QStringLiteral("order"), QStringLiteral("clickcount"));
    } else if (cat == QLatin1String("rock")) {
        path = QStringLiteral("/json/stations/search");
        q.addQueryItem(QStringLiteral("countrycode"), QStringLiteral("TR"));
        q.addQueryItem(QStringLiteral("tag"), QStringLiteral("rock"));
        q.addQueryItem(QStringLiteral("order"), QStringLiteral("clickcount"));
    } else { // "tr"
        path = QStringLiteral("/json/stations/bycountrycodeexact/TR");
        q.addQueryItem(QStringLiteral("order"), QStringLiteral("votes"));
        m_category = QStringLiteral("tr");
        emit categoryChanged();
        requestStations(path, q);
        return;
    }
    m_category = cat;
    emit categoryChanged();
    requestStations(path, q);
}

void RadioManager::searchStations(const QString &query)
{
    if (query.trimmed().isEmpty()) {
        loadCategory(QStringLiteral("tr"));
        return;
    }
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), query.trimmed());
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("100"));
    q.addQueryItem(QStringLiteral("order"), QStringLiteral("votes"));
    q.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    m_category = QStringLiteral("search");
    emit categoryChanged();
    requestStations(QStringLiteral("/json/stations/search"), q);
}

void RadioManager::browseByCountry(const QString &countryCode)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("300"));
    q.addQueryItem(QStringLiteral("order"), QStringLiteral("votes"));
    q.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    m_category = QStringLiteral("country");
    emit categoryChanged();
    requestStations(QStringLiteral("/json/stations/bycountrycodeexact/") + countryCode, q);
}

void RadioManager::browseTopVoted(int limit)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    q.addQueryItem(QStringLiteral("order"), QStringLiteral("votes"));
    q.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    m_category = QStringLiteral("top");
    emit categoryChanged();
    requestStations(QStringLiteral("/json/stations"), q);
}

void RadioManager::browseByTag(const QString &tag)
{
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("200"));
    q.addQueryItem(QStringLiteral("order"), QStringLiteral("votes"));
    q.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    m_category = QStringLiteral("tag");
    emit categoryChanged();
    requestStations(QStringLiteral("/json/stations/bytag/") + QString::fromUtf8(QUrl::toPercentEncoding(tag)), q);
}

void RadioManager::reloadCurrent()
{
    if (!m_pendingPath.isEmpty())
        requestStations(m_pendingPath, m_pendingQuery);
    else
        loadCategory(QStringLiteral("tr"));
}

void RadioManager::requestStations(const QString &path, const QUrlQuery &query)
{
    m_pendingPath  = path;
    m_pendingQuery = query;
    ++m_apiSerial;

    if (m_apiReply) {
        QNetworkReply *old = m_apiReply;
        m_apiReply = nullptr;
        old->abort();
    }

    setBrowseError(QString());
    if (!m_searching) {
        m_searching = true;
        emit searchingChanged();
    }
    sendApiRequest(m_apiSerial, 0);
}

void RadioManager::sendApiRequest(int serial, int serverIndex)
{
    QUrl url(API_SERVERS.at(serverIndex) + m_pendingPath);
    url.setQuery(m_pendingQuery);
    qDebug() << "[RadioManager] API isteği:" << url.toString();

    QNetworkReply *reply = m_network->get(makeRequest(url, kApiTimeoutMs));
    m_apiReply = reply;

    connect(reply, &QNetworkReply::finished, this, [this, reply, serial, serverIndex]() {
        reply->deleteLater();
        if (reply == m_apiReply)
            m_apiReply = nullptr;
        if (serial != m_apiSerial)
            return; // eski istek

        bool ok = reply->error() == QNetworkReply::NoError;
        QByteArray data;
        if (ok) {
            data = reply->readAll();
            ok = QJsonDocument::fromJson(data).isArray();
        }

        if (!ok) {
            qWarning() << "[RadioManager] API hatası (" << API_SERVERS.at(serverIndex) << "):" << reply->errorString();
            if (serverIndex + 1 < API_SERVERS.size()) {
                sendApiRequest(serial, serverIndex + 1);
                return;
            }
            m_searching = false;
            emit searchingChanged();
            const QString msg = QStringLiteral("Radyo listesi alınamadı. İnternet bağlantınızı kontrol edin.");
            setBrowseError(msg);
            emit errorOccurred(msg);
            return;
        }

        m_searching = false;
        emit searchingChanged();
        parseStations(data);
    });
}

void RadioManager::parseStations(const QByteArray &data)
{
    const QJsonArray arr = QJsonDocument::fromJson(data).array();
    QVariantList result;
    QSet<QString> seen;

    for (const QJsonValue &val : arr) {
        const QJsonObject obj = val.toObject();

        const QString name = obj.value(QStringLiteral("name")).toString().simplified();
        const QString resolved = obj.value(QStringLiteral("url_resolved")).toString().trimmed();
        const QString original = obj.value(QStringLiteral("url")).toString().trimmed();

        QString url = resolved.isEmpty() ? original : resolved;
        QString alt = (resolved.isEmpty() || resolved == original) ? QString() : original;

        auto valid = [](const QString &u) {
            return u.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
                || u.startsWith(QLatin1String("https://"), Qt::CaseInsensitive);
        };
        if (!valid(url)) { url = alt; alt.clear(); }
        if (name.isEmpty() || !valid(url))
            continue;
        if (!valid(alt)) alt.clear();

        const QString key = url.toLower();
        if (seen.contains(key))
            continue;
        seen.insert(key);

        QString favicon = obj.value(QStringLiteral("favicon")).toString().trimmed();
        if (!favicon.startsWith(QLatin1String("http"), Qt::CaseInsensitive))
            favicon.clear();

        QString tags = obj.value(QStringLiteral("tags")).toString();
        tags.replace(QLatin1Char(','), QStringLiteral(", "));

        QVariantMap s;
        s[QStringLiteral("uuid")]       = obj.value(QStringLiteral("stationuuid")).toString();
        s[QStringLiteral("name")]       = name;
        s[QStringLiteral("url")]        = url;
        s[QStringLiteral("urlAlt")]     = alt;
        s[QStringLiteral("country")]    = obj.value(QStringLiteral("country")).toString();
        s[QStringLiteral("language")]   = obj.value(QStringLiteral("language")).toString();
        s[QStringLiteral("tags")]       = tags;
        s[QStringLiteral("favicon")]    = favicon;
        s[QStringLiteral("homepage")]   = obj.value(QStringLiteral("homepage")).toString();
        s[QStringLiteral("bitrate")]    = obj.value(QStringLiteral("bitrate")).toInt();
        s[QStringLiteral("codec")]      = obj.value(QStringLiteral("codec")).toString();
        s[QStringLiteral("votes")]      = obj.value(QStringLiteral("votes")).toInt();
        s[QStringLiteral("clickcount")] = obj.value(QStringLiteral("clickcount")).toInt();
        result.append(s);
    }

    m_searchResults = result;
    if (result.isEmpty())
        setBrowseError(QStringLiteral("Sonuç bulunamadı."));
    emit searchResultsChanged();
}

// ─────────────────────────────────────────────
// Şarkı bilgisi (Last.fm)
// ─────────────────────────────────────────────

void RadioManager::handleMetadataUpdate(const QString &fullTitleIn)
{
    const QString fullTitle = fullTitleIn.simplified();
    if (fullTitle.isEmpty() || m_nowPlaying == fullTitle)
        return;

    // Bazı radyolar yalnızca kendi adını gönderir
    if (fullTitle.compare(m_currentName, Qt::CaseInsensitive) == 0)
        return;

    m_nowPlaying = fullTitle;
    emit nowPlayingChanged();

    QString searchArtist;
    QString searchTitle;

    int dashIndex = fullTitle.indexOf(QStringLiteral(" - "));
    if (dashIndex != -1) {
        searchArtist = fullTitle.left(dashIndex).trimmed();
        searchTitle = fullTitle.mid(dashIndex + 3).trimmed();
    } else {
        searchTitle = fullTitle;
    }

    if (searchTitle.isEmpty())
        return;

    m_songTitle = searchTitle;
    m_songArtist = searchArtist;
    m_albumArtUrl.clear();
    emit songMetadataChanged();

    if (m_songMetadataReply) {
        QNetworkReply *old = m_songMetadataReply;
        m_songMetadataReply = nullptr;
        old->abort();
    }

    auto cleanString = [](QString s) {
        static const QStringList filters = { "(Official", "(Radio", "[Official", "(Video", "[Video", "(Lyric", "feat.", "ft.", " - Single" };
        for (const auto &f : filters) {
            const int idx = s.indexOf(f, 0, Qt::CaseInsensitive);
            if (idx > 0) s = s.left(idx).trimmed();
        }
        return s.trimmed();
    };

    const QString cleanArtist = cleanString(searchArtist);
    const QString cleanTitle = cleanString(searchTitle);

    QString endpoint;
    if (!cleanArtist.isEmpty()) {
        endpoint = QStringLiteral("https://ws.audioscrobbler.com/2.0/?method=track.getInfo&api_key=")
                 + LAST_FM_API_KEY
                 + QStringLiteral("&artist=") + QString::fromUtf8(QUrl::toPercentEncoding(cleanArtist))
                 + QStringLiteral("&track=") + QString::fromUtf8(QUrl::toPercentEncoding(cleanTitle))
                 + QStringLiteral("&format=json&autocorrect=1");
    } else {
        endpoint = QStringLiteral("https://ws.audioscrobbler.com/2.0/?method=track.search&track=")
                 + QString::fromUtf8(QUrl::toPercentEncoding(cleanTitle))
                 + QStringLiteral("&api_key=") + LAST_FM_API_KEY
                 + QStringLiteral("&format=json&limit=1");
    }

    QNetworkReply *reply = m_network->get(makeRequest(QUrl(endpoint), kApiTimeoutMs));
    m_songMetadataReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onSongMetadataFinished(reply);
    });
}

void RadioManager::onSongMetadataFinished(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply != m_songMetadataReply)
        return;
    m_songMetadataReply = nullptr;

    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "[RadioManager] Last.fm hatası:" << reply->errorString();
        return;
    }

    const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
    if (root.contains(QStringLiteral("error")))
        return;

    QJsonObject track;
    const bool fromSearch = root.contains(QStringLiteral("results"));
    if (root.contains(QStringLiteral("track"))) {
        track = root.value(QStringLiteral("track")).toObject();
    } else if (fromSearch) {
        const QJsonArray matches = root.value(QStringLiteral("results")).toObject()
                                       .value(QStringLiteral("trackmatches")).toObject()
                                       .value(QStringLiteral("track")).toArray();
        if (!matches.isEmpty())
            track = matches.first().toObject();
    }
    if (track.isEmpty())
        return;

    const QString name = track.value(QStringLiteral("name")).toString();
    const QJsonValue artistVal = track.value(QStringLiteral("artist"));
    const QString artist = artistVal.isObject()
        ? artistVal.toObject().value(QStringLiteral("name")).toString()
        : artistVal.toString();

    QJsonArray imageArr;
    if (track.contains(QStringLiteral("album")))
        imageArr = track.value(QStringLiteral("album")).toObject().value(QStringLiteral("image")).toArray();
    else
        imageArr = track.value(QStringLiteral("image")).toArray();

    QString bestImg;
    for (const auto &val : imageArr) {
        const QJsonObject imgObj = val.toObject();
        const QString url = imgObj.value(QStringLiteral("#text")).toString();
        if (url.isEmpty() || url.contains(QStringLiteral("2a96cbd8b46e442fc41c2b86b821562f")))
            continue; // Last.fm'in boş yıldız görseli
        bestImg = url;
    }

    if (!name.isEmpty()) m_songTitle = name;
    if (!artist.isEmpty()) m_songArtist = artist;

    if (bestImg.isEmpty() && fromSearch && !artist.isEmpty() && !name.isEmpty()) {
        // Arama sonucunda görsel yok; getInfo ile detay iste
        const QString endpoint = QStringLiteral("https://ws.audioscrobbler.com/2.0/?method=track.getInfo&api_key=")
                               + LAST_FM_API_KEY
                               + QStringLiteral("&artist=") + QString::fromUtf8(QUrl::toPercentEncoding(artist))
                               + QStringLiteral("&track=") + QString::fromUtf8(QUrl::toPercentEncoding(name))
                               + QStringLiteral("&format=json&autocorrect=1");
        QNetworkReply *r2 = m_network->get(makeRequest(QUrl(endpoint), kApiTimeoutMs));
        m_songMetadataReply = r2;
        connect(r2, &QNetworkReply::finished, this, [this, r2]() { onSongMetadataFinished(r2); });
        emit songMetadataChanged();
        return;
    }

    m_albumArtUrl = bestImg;
    emit songMetadataChanged();
}

// ─────────────────────────────────────────────
// Yardımcılar
// ─────────────────────────────────────────────

void RadioManager::updateStatus(const QString &text)
{
    if (m_status == text)
        return;
    m_status = text;
    emit statusChanged();
}

void RadioManager::setLastError(const QString &text)
{
    if (m_lastError == text)
        return;
    m_lastError = text;
    emit lastErrorChanged();
}

void RadioManager::setBrowseError(const QString &text)
{
    if (m_browseError == text)
        return;
    m_browseError = text;
    emit browseErrorChanged();
}
