// The app has no use for the internet, so its pages cannot reach it: whatever a name, a theme or a mistake asks for.
#pragma once
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QQmlNetworkAccessManagerFactory>

namespace argussweep::app {

class OfflineManager final : public QNetworkAccessManager {
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &, QIODevice *) override
    {
        return QNetworkAccessManager::createRequest(GetOperation, QNetworkRequest(QUrl(QStringLiteral("data:,"))), nullptr);  // empty
    }
};

class Offline final : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager *create(QObject *parent) override { return new OfflineManager(parent); }
};

}  // namespace argussweep::app
