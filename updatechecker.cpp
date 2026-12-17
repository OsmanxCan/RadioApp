#include "updatechecker.h"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QVersionNumber>
#include <QDebug>

#ifndef APP_VERSION
#define APP_VERSION "0.0.0"
#endif

static const QUrl kLatestApi{QStringLiteral("https://api.github.com/repos/OsmanxCan/RadioApp/releases/latest")};
static const QString kReleasesPage = QStringLiteral("https://github.com/OsmanxCan/RadioApp/releases");

static QVersionNumber parseVersion(QString tag)
{
    tag = tag.trimmed();
    if (tag.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        tag.remove(0, 1);
    return QVersionNumber::fromString(tag);   // "1.2.3-beta" -> 1.2.3
}

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this))
{
    // Açılıştan kısa süre sonra, sonra 6 saatte bir kontrol et
    QTimer::singleShot(3000, this, &UpdateChecker::checkNow);
    m_timer.setInterval(6 * 60 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &UpdateChecker::checkNow);
    m_timer.start();
}

QString UpdateChecker::currentVersion() const
{
    return QStringLiteral(APP_VERSION);
}

void UpdateChecker::checkNow()
{
    if (m_checking)
        return;
    m_checking = true;
    emit checkingChanged();

    QNetworkRequest req(kLatestApi);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", "RadioApp-UpdateChecker");
    req.setTransferTimeout(10000);

    QNetworkReply *reply = m_network->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_checking = false;
        emit checkingChanged();

        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "[UpdateChecker] Kontrol başarısız:" << reply->errorString();
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (obj.value(QStringLiteral("draft")).toBool() || obj.value(QStringLiteral("prerelease")).toBool())
            return;

        const QString tag = obj.value(QStringLiteral("tag_name")).toString();
        const QVersionNumber remote = parseVersion(tag);
        const QVersionNumber local = parseVersion(currentVersion());
        if (remote.isNull())
            return;

        QSettings s;
        const bool dismissed = s.value(QStringLiteral("dismissedUpdate")).toString() == tag;
        const bool newer = QVersionNumber::compare(remote, local) > 0;

        m_latest = tag;
        m_url = obj.value(QStringLiteral("html_url")).toString(kReleasesPage);
        m_notes = obj.value(QStringLiteral("body")).toString();
        m_available = newer && !dismissed;
        qDebug() << "[UpdateChecker] yerel" << currentVersion() << "uzak" << tag << "güncelleme:" << m_available;
        emit updateChanged();
    });
}

void UpdateChecker::dismiss()
{
    QSettings().setValue(QStringLiteral("dismissedUpdate"), m_latest);
    m_available = false;
    emit updateChanged();
}

void UpdateChecker::openReleasePage()
{
    QDesktopServices::openUrl(QUrl(m_url.isEmpty() ? kReleasesPage : m_url));
}
