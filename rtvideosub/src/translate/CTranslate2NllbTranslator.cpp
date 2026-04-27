#include "CTranslate2NllbTranslator.h"
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace rtvs::translate;

CTranslate2NllbTranslator::CTranslate2NllbTranslator() = default;
CTranslate2NllbTranslator::~CTranslate2NllbTranslator() = default;

bool CTranslate2NllbTranslator::init(const std::string& modelDir, TranslateDirection dir) {
    m_srcLang = (dir == TranslateDirection::ZhToEn) ? "zho_Hans" : "eng_Latn";
    m_tgtLang = (dir == TranslateDirection::ZhToEn) ? "eng_Latn" : "zho_Hans";

    const auto spmPath = fs::path(modelDir) / "sentencepiece.bpe.model";
    if (!fs::exists(spmPath)) {
        m_lastError = "sentencepiece.bpe.model not found in " + modelDir;
        return false;
    }

    const auto status = m_sp.Load(spmPath.string());
    if (!status.ok()) {
        m_lastError = "Failed to load sentencepiece model: " + status.ToString();
        return false;
    }

    try {
        m_translator = std::make_unique<ctranslate2::Translator>(
            modelDir, ctranslate2::Device::CPU);
    } catch (const std::exception& e) {
        m_lastError = std::string("Failed to load CT2 model: ") + e.what();
        return false;
    }
    return true;
}

std::string CTranslate2NllbTranslator::translate(const std::string& text) {
    if (!m_translator || text.empty()) return "";

    // Tokenize with SentencePiece BPE
    std::vector<std::string> tokens;
    m_sp.Encode(text, &tokens);

    // NLLB source format: [tokens..., "</s>", src_lang_code]
    tokens.emplace_back("</s>");
    tokens.push_back(m_srcLang);

    ctranslate2::TranslationOptions opts;
    opts.beam_size = 4;
    opts.max_decoding_length = 256;

    const auto results = m_translator->translate_batch(
        {tokens}, {{m_tgtLang}}, opts);

    if (results.empty() || results[0].hypotheses.empty()) return "";

    const auto& hyp = results[0].hypotheses[0];
    if (hyp.size() <= 1) return "";

    // Skip leading tgt_lang token, strip trailing </s>
    auto outTokens = std::vector<std::string>(hyp.begin() + 1, hyp.end());
    if (!outTokens.empty() && outTokens.back() == "</s>")
        outTokens.pop_back();

    std::string output;
    m_sp.Decode(outTokens, &output);
    return output;
}

std::string CTranslate2NllbTranslator::lastError() const { return m_lastError; }
