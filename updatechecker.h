#ifndef UPDATECHECKER_H
#define UPDATECHECKER_H

#include <QObject>
#include <QTimer>
#include <QNetworkAccessManager>
#include <QtQml/qqmlregistration.h>

// GitHub Releases üzerinden yeni sürüm kontrolü yapar.
class UpdateChecker : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateChanged)
    Q_PROPERTY(QString releaseUrl READ releaseUrl NOTIFY updateChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY updateChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY checkingChanged)

public:
    explicit UpdateChecker(QObject *parent = nullptr);

    QString currentVersion() const;
    QString latestVersion() const { return m_latest; }
    QString releaseUrl() const { return m_url; }
    QString releaseNotes() const { return m_notes; }
    bool updateAvailable() const { return m_available; }
    bool checking() const { return m_checking; }

public slots:
    void checkNow();
    void dismiss();          // bu sürüm için bildirimi gizle
    void openReleasePage();

signals:
    void updateChanged();
    void checkingChanged();

private:
    QNetworkAccessManager *m_network = nullptr;
    QTimer m_timer;
    QString m_latest, m_url, m_notes;
    bool m_available = false;
    bool m_checking = false;
};

#endif
