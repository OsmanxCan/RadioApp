#ifndef ICYMETADATAREADER_H
#define ICYMETADATAREADER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>

/**
 * @brief IcyMetadataReader, bir radyo yayını akışını (Stream) düşük seviyede takip ederek
 * içindeki ICY metadata (StreamTitle) bilgisini ayıklar.
 */
class IcyMetadataReader : public QObject
{
    Q_OBJECT
public:
    explicit IcyMetadataReader(QNetworkAccessManager *manager, QObject *parent = nullptr);
    
    void start(const QUrl &url);
    void stop();

signals:
    void metadataChanged(const QString &title);

private slots:
    void onReadyRead();
    void onFinished();
    void onHeadersReceived();

private:
    QNetworkAccessManager *m_manager;
    QNetworkReply *m_reply = nullptr;
    
    int m_metaint = 0;      // Metadata aralığı (byte)
    int m_byteCount = 0;    // Okunan ses verisi sayacı
    bool m_headersParsed = false;
    bool m_isReadingMetadata = false;
    int m_metadataLength = 0;
};

#endif // ICYMETADATAREADER_H
