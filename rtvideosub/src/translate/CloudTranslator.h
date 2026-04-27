#pragma once
#include "ITranslateEngine.h"
#include <QObject>
#include <QNetworkAccessManager>
#include <QString>

namespace rtvs::translate {

class CloudTranslator : public QObject, public ITranslateEngine {
    Q_OBJECT
public:
    explicit CloudTranslator(QObject* parent = nullptr);
    ~CloudTranslator() override = default;

    // ITranslateEngine implementation
    bool init(const std::string& apiKey, TranslateDirection dir) override;
    std::string translate(const std::string& text) override;
    std::string lastError() const override;

private:
    std::string m_apiKey;
    TranslateDirection m_dir;
    std::string m_lastError;
    QNetworkAccessManager* m_networkManager;
};

} // namespace rtvs::translate
