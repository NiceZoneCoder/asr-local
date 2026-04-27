#include "CloudTranslator.h"
#include <QEventLoop>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QUrlQuery>
#include <QDebug>

namespace rtvs::translate {

CloudTranslator::CloudTranslator(QObject* parent)
    : QObject(parent), m_networkManager(new QNetworkAccessManager(this)) {}

bool CloudTranslator::init(const std::string& apiKey, TranslateDirection dir) {
    // For Baidu, we actually need AppID and Secret to generate the sign.
    // To keep the interface ITranslateEngine simple, we'll assume apiKey
    // is passed as "appid:secret".
    if (apiKey.find(':') == std::string::npos) {
        m_lastError = "API Key must be in format 'appid:secret'";
        return false;
    }
    m_apiKey = apiKey;
    m_dir = dir;
    return true;
}

std::string CloudTranslator::translate(const std::string& text) {
    if (text.empty()) return "";

    // Parse appid and secret
    size_t pos = m_apiKey.find(':');
    QString appid = QString::fromStdString(m_apiKey.substr(0, pos));
    QString secret = QString::fromStdString(m_apiKey.substr(pos + 1));

    QString from = (m_dir == TranslateDirection::ZhToEn) ? "zh" : "en";
    QString to = (m_dir == TranslateDirection::ZhToEn) ? "en" : "zh";

    // Baidu sign: MD5(appid + q + salt)
    QString salt = QString::number(qrand()); // Simplified salt
    QString qText = QString::fromStdString(text);
    QString signStr = appid + qText + salt;
    QByteArray sign = QCryptographicHash::hash(signStr.toUtf8(), QCryptographicHash::Md5).toHex();

    QUrl url("https://fanyi-api.baidu.com/api/trans/vip/translate");
    QUrlQuery query;
    query.addQueryItem("q", qText);
    query.addQueryItem("from", from);
    query.addQueryItem("to", to);
    query.addQueryItem("appid", appid);
    query.addQueryItem("salt", salt);
    query.addQueryItem("sign", QString(sign));

    url.setQuery(query);
    QNetworkRequest request(url);

    QNetworkReply* reply = m_networkManager->get(request);

    // Synchronous wait using QEventLoop
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    if (reply->error() != QNetworkReply::NoError) {
        m_lastError = QString("Network error: %1").arg(reply->errorString()).toStdString();
        reply->deleteLater();
        return "";
    }

    QByteArray data = reply->readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonObject obj = doc.object();

    if (obj.contains("error_code") && obj["error_code"].toInt() != 0) {
        m_lastError = QString("API error: %1").arg(obj["error_msg"].toString()).toStdString();
        reply->deleteLater();
        return "";
    }

    QJsonArray transResult = obj["trans_result"].toArray();
    if (transResult.isEmpty()) {
        reply->deleteLater();
        return "";
    }

    QJsonObject firstRes = transResult[0].toObject();
    QString translatedText = firstRes["dst"].toString();

    reply->deleteLater();
    return translatedText.toStdString();
}

std::string CloudTranslator::lastError() const {
    return m_lastError;
}

} // namespace rtvs::translate
