#pragma once
#include <string>

namespace rtvs::translate {

enum class TranslateDirection { ZhToEn, EnToZh };

class ITranslateEngine {
public:
    virtual ~ITranslateEngine() = default;
    virtual bool init(const std::string& modelDir, TranslateDirection dir) = 0;
    virtual std::string translate(const std::string& text) = 0;
    virtual std::string lastError() const = 0;
};

} // namespace rtvs::translate
