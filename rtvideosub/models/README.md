# 模型下载指引

`rtvs_asr_demo.exe` / 未来的 `rtvideosub.exe` 启动时需要指定一个 **sherpa-onnx 流式 ASR 模型目录**。本目录约定：

- 每个模型一个子目录，子目录名自己取（比如 `streaming-zipformer-zh-en/`）。
- 模型文件不入版本库（`.gitignore` 已排除整个 `models/` 目录，只保留 `.gitkeep` 和本 README）。
- 第一次使用请按下面步骤手动下载、解压。

---

## 推荐首发模型：中英双语流式 zipformer

- 名称：`sherpa-onnx-streaming-zipformer-bilingual-zh-en-2023-02-20`
- 适用：中英文混说；MVP 阶段默认就是它
- 体积：约 500 MB（含多版本）
- 权威下载入口：<https://k2-fsa.github.io/sherpa/onnx/pretrained_models/online-transducer/zipformer-transducer-models.html>
- 直链（GitHub Releases，上游可能有新版本，按需替换）：
  <https://github.com/k2-fsa/sherpa-onnx/releases>

下载 `sherpa-onnx-streaming-zipformer-bilingual-zh-en-2023-02-20.tar.bz2` 后解压到：

```
rtvideosub/models/streaming-zipformer-zh-en/
├── encoder-epoch-99-avg-1.onnx
├── decoder-epoch-99-avg-1.onnx
├── joiner-epoch-99-avg-1.onnx
└── tokens.txt
```

`rtvs_asr_demo` 会自动识别以 `encoder`/`decoder`/`joiner` 开头、以 `.onnx` 结尾的文件，所以不用改文件名。

## 启动 rtvs_asr_demo

```bash
# 从项目根目录
cd <repo>
./build/rtvideosub/Release/rtvs_asr_demo.exe rtvideosub/models/streaming-zipformer-zh-en 30
```

期望：播放任意中英文音频时，stderr 持续打印 `[partial]` 与 `[FINAL]` 文本。

GUI 程序默认按以下顺序查找模型目录：

1. `RTVIDEOSUB_MODEL_DIR` 环境变量
2. 可执行文件同级的 `models/`
3. 当前工作目录下的 `rtvideosub/models/`

开发时通常把模型放在 `rtvideosub/models/` 即可；打包后可把模型放在 exe 同级 `models/`，或用 `RTVIDEOSUB_MODEL_DIR` 指向共享模型目录。

## 其他可选模型

- **非流式 Whisper（多语言，延迟更高但语种覆盖最广）**：后续 M6 接入，模型名形如 `sherpa-onnx-whisper-small`。
- **Paraformer 中文流式**：`sherpa-onnx-streaming-paraformer-bilingual-zh-en-*`，中文准确率更高。

选用其他模型时须根据模型类型调整 `SherpaOnnxStreamingConfig::modelType`（默认 `"zipformer"`；paraformer 填 `"paraformer"`；zipformer2-CTC 填 `"zipformer2"`）。

## 故障排查

| 现象 | 可能原因 |
|---|---|
| `模型文件缺失` | 解压目录结构不对；必须直接放 `.onnx` 和 `tokens.txt`，别再嵌套一层 |
| `OnlineRecognizer 初始化异常: Failed to open ...onnx` | 路径错 / 文件没下载完整（断点续传容易损坏大文件，建议完整重下） |
| 启动时间很长（>30 s）才出首字 | 第一次推理 ORT 会做图优化；`SherpaOnnxStreamingConfig.warmupRuns = 3` 可以提前摊销 |
| `[partial]` 乱码 | 模型与本项目 UTF-8 控制台不匹配；Windows 下用 `chcp 65001` 切 UTF-8 输出 |
