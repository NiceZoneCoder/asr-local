#pragma once
#include "ITranslateEngine.h"
#include <ctranslate2/translator.h>
#include <sentencepiece_processor.h>
#include <memory>

namespace rtvs::translate {

class CTranslate2NllbTranslator : public ITranslateEngine {
public:
    CTranslate2NllbTranslator();
    ~CTranslate2NllbTranslator() override;

    bool init(const std::string& modelDir, TranslateDirection dir) override;
    std::string translate(const std::string& text) override;
    std::string lastError() const override;

private:
    std::unique_ptr<ctranslate2::Translator> m_translator;
    sentencepiece::SentencePieceProcessor m_sp;
    std::string m_srcLang;
    std::string m_tgtLang;
    std::string m_lastError;
};

} // namespace rtvs::translate
