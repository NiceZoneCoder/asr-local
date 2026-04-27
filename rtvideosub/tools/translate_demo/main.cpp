#include "translate/CTranslate2NllbTranslator.h"
#include "translate/CloudTranslator.h"
#include <chrono>
#include <iostream>
#include <string>
#include <memory>
#include <QCoreApplication>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    if (argc < 4) {
        std::cerr << "用法: rtvs_translate_demo <engine> <config> <zh|en>\n"
                     "  engine: local | cloud\n"
                     "  config: 模型目录 (local) | 'appid:secret' (cloud)\n"
                     "  zh  — 中文 → 英文\n"
                     "  en  — 英文 → 中文\n"
                     "从 stdin 逐行读入文本，输出翻译结果。\n";
        return 2;
    }

    const std::string engineType = argv[1];
    const std::string config = argv[2];
    const std::string lang = argv[3];

    rtvs::translate::TranslateDirection dir;
    if (lang == "zh")
        dir = rtvs::translate::TranslateDirection::ZhToEn;
    else if (lang == "en")
        dir = rtvs::translate::TranslateDirection::EnToZh;
    else {
        std::cerr << "未知语言方向: " << lang << "（请填 zh 或 en）\n";
        return 2;
    }

    std::unique_ptr<rtvs::translate::ITranslateEngine> engine;
    if (engineType == "local") {
        engine = std::make_unique<rtvs::translate::CTranslate2NllbTranslator>();
    } else if (engineType == "cloud") {
        engine = std::make_unique<rtvs::translate::CloudTranslator>();
    } else {
        std::cerr << "未知引擎类型: " << engineType << "（请填 local 或 cloud）\n";
        return 2;
    }

    std::cerr << "正在初始化翻译引擎 (" << engineType << ")..." << std::flush;
    if (!engine->init(config, dir)) {
        std::cerr << "\n初始化失败: " << engine->lastError() << "\n";
        return 3;
    }
    std::cerr << " 就绪。\n";

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        const auto t0 = std::chrono::steady_clock::now();
        const auto result = engine->translate(line);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        std::cout << result << "  [" << ms << " ms]\n" << std::flush;
    }
    return 0;
}
