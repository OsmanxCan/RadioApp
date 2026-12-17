#include "icymetadatareader.h"
#include <QNetworkRequest>
#include <QDebug>

IcyMetadataReader::IcyMetadataReader(QNetworkAccessManager *manager, QObject *parent)
    : QObject(parent), m_manager(manager)
{
}

void IcyMetadataReader::start(const QUrl &url)
{
    stop();
    
    m_headersParsed = false;
    m_byteCount = 0;
    m_metaint = 0;
    m_isReadingMetadata = false;
    m_metadataLength = 0;

    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    // ICY metadata desteği istediğimizi belirtiyoruz
    request.setRawHeader("Icy-MetaData", "1");
    // User-Agent bazen zorunlu olabiliyor
    request.setRawHeader("User-Agent", "RadioApp/1.0");

    m_reply = m_manager->get(request);
    
    connect(m_reply, &QNetworkReply::readyRead, this, &IcyMetadataReader::onReadyRead);
    connect(m_reply, &QNetworkReply::finished, this, &IcyMetadataReader::onFinished);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, &IcyMetadataReader::onHeadersReceived);
}

void IcyMetadataReader::stop()
{
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
}

void IcyMetadataReader::onHeadersReceived()
{
    if (m_headersParsed || !m_reply) return;

    // icy-metaint başlığını ara
    if (m_reply->hasRawHeader("icy-metaint")) {
        m_metaint = m_reply->rawHeader("icy-metaint").toInt();
        m_headersParsed = true;
        qDebug() << "[IcyReader] ICY MetaInt bulundu:" << m_metaint;
    }
}

void IcyMetadataReader::onReadyRead()
{
    if (!m_reply) return;
    
    // Başlıklar henüz gelmediyse veya metaint 0 ise normal okuma yap ama ICY arayışına devam et
    if (!m_headersParsed) {
        onHeadersReceived();
        if (!m_headersParsed) {
            // Başlıklar geldi ama icy-metaint yok: bu yayında metadata yok, ikinci bağlantıyı kapat
            if (m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid()) {
                m_reply->abort();
                return;
            }
            m_reply->readAll(); 
            return;
        }
    }

    if (m_metaint <= 0) {
        m_reply->readAll();
        return;
    }

    while (m_reply->bytesAvailable() > 0) {
        if (!m_isReadingMetadata) {
            // Ses verisi kısmındayız. Bir sonraki metadata bloğuna ne kadar var?
            int remainingToMetadata = m_metaint - m_byteCount;
            qint64 available = m_reply->bytesAvailable();
            
            if (available < remainingToMetadata) {
                // Metadata bloğuna henüz ulaşmadık
                m_reply->read(available);
                m_byteCount += available;
            } else {
                // Metadata bloğuna ulaştık!
                m_reply->read(remainingToMetadata);
                m_byteCount = 0;
                m_isReadingMetadata = true;
            }
        } else {
            // Metadata bloğundayız. İlk byte uzunluğu (L) belirtir. Uzunluk = L * 16.
            if (m_metadataLength == 0) {
                char lenChar;
                if (m_reply->read(&lenChar, 1) == 1) {
                    m_metadataLength = static_cast<unsigned char>(lenChar) * 16;
                    if (m_metadataLength == 0) {
                        // Uzunluk 0 ise metadata yok demektir, ses verisine dön
                        m_isReadingMetadata = false;
                        continue;
                    }
                } else {
                    break;
                }
            }

            // Tam metadata bloğunu okuyabilecek kadar veri var mı?
            if (m_reply->bytesAvailable() >= m_metadataLength) {
                QByteArray metadata = m_reply->read(m_metadataLength);
                QString raw = QString::fromUtf8(metadata);
                
                // StreamTitle='...'; formatını ayıkla
                if (raw.contains("StreamTitle='")) {
                    int start = raw.indexOf("StreamTitle='") + 13;
                    int end = raw.indexOf("';", start);
                    if (end != -1) {
                        QString title = raw.mid(start, end - start);
                        if (!title.isEmpty()) {
                            emit metadataChanged(title);
                        }
                    }
                }
                
                m_metadataLength = 0;
                m_isReadingMetadata = false;
            } else {
                // Tamamını okumak için bekle
                break;
            }
        }
    }
}

void IcyMetadataReader::onFinished()
{
    qDebug() << "[IcyReader] Bağlantı sonlandı.";
}
