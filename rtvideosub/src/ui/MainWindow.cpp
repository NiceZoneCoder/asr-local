#include "MainWindow.h"
#include "SubtitleOverlay.h"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QtGlobal>
#include <QStringList>
#include "pipeline/SignalSlotPipeline.h"

namespace rtvs {

namespace {

QString resolveModelDir(const QString& modelName) {
    QStringList bases;
    const QString configuredModelDir = qEnvironmentVariable("RTVIDEOSUB_MODEL_DIR");
    if (!configuredModelDir.isEmpty()) {
        bases << configuredModelDir;
    }

    bases << QStringList{
        QCoreApplication::applicationDirPath() + "/models",
        QDir::currentPath() + "/rtvideosub/models",
        QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../../../rtvideosub/models")
    };

    for (const QString& base : bases) {
        const QString candidate = QDir::cleanPath(base + "/" + modelName);
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }

    return QDir::cleanPath(bases.front() + "/" + modelName);
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(tr("rtVideoSub 控制台"));
    resize(520, 420);

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);

    // ---- 运行状态 ----
    auto *statusBox = new QGroupBox(tr("运行状态"), central);
    auto *statusLayout = new QVBoxLayout(statusBox);

    m_statusLabel = new QLabel(tr("等待初始化..."), central);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setStyleSheet("color: gray;");

    statusLayout->addWidget(m_statusLabel);

    // ---- 设置分组 ----
    auto *settingsBox = new QGroupBox(tr("识别与翻译设置"), central);
    auto *form = new QFormLayout(settingsBox);

    m_sourceLangCombo = new QComboBox(settingsBox);
    m_sourceLangCombo->addItems({tr("自动"), QStringLiteral("zh"), QStringLiteral("en"),
   		  	  	  	     QStringLiteral("ja"), QStringLiteral("ko")});

    m_targetLangCombo = new QComboBox(settingsBox);
    m_targetLangCombo->addItems({tr("中文"), tr("英文"), tr("中 + 英")});

    m_backendCombo = new QComboBox(settingsBox);
    m_backendCombo->addItem(QStringLiteral("CPU"), QStringLiteral("cpu"));
    m_backendCombo->addItem(QStringLiteral("CUDA"), QStringLiteral("cuda"));
    m_backendCombo->addItem(QStringLiteral("DirectML"), QStringLiteral("directml"));
    m_backendCombo->addItem(QStringLiteral("OpenVINO-GPU"), QStringLiteral("openvino-gpu"));
    m_backendCombo->addItem(QStringLiteral("OpenVINO-NPU"), QStringLiteral("openvino-npu"));

    form->addRow(tr("源语言"),   m_sourceLangCombo);
    form->addRow(tr("目标语言"), m_targetLangCombo);
    form->addRow(tr("推理后端"), m_backendCombo);

    // ---- 操作按钮 ----
    auto *buttonsBox = new QGroupBox(tr("控制"), central);
    auto *btnLayout = new QVBoxLayout(buttonsBox);

    m_toggleOverlayBtn = new QPushButton(tr("显示 / 隐藏字幕悬浮窗"), buttonsBox);
    m_demoSubtitleBtn  = new QPushButton(tr("发送一条测试字幕"), buttonsBox);
    m_startBtn = new QPushButton(tr("开始实时字幕"), buttonsBox);
    m_stopBtn = new QPushButton(tr("停止"), buttonsBox);

    m_stopBtn->setEnabled(false);

    btnLayout->addWidget(m_startBtn);
    btnLayout->addWidget(m_stopBtn);
    btnLayout->addWidget(m_toggleOverlayBtn);
    btnLayout->addWidget(m_demoSubtitleBtn);

    // ---- 调试信息 ----
    auto *debugBox = new QGroupBox(tr("调试"), central);
    auto *debugLayout = new QVBoxLayout(debugBox);

    auto *debugLabel = new QLabel(tr("M4 — 管线已接入，正在完善实时运行稳定性"), central);
    debugLabel->setWordWrap(true);
    debugLayout->addWidget(debugLabel);

    rootLayout->addWidget(statusBox);
    rootLayout->addWidget(settingsBox);
    rootLayout->addWidget(buttonsBox);
    rootLayout->addWidget(debugBox);
    rootLayout->addStretch();

    setCentralWidget(central);
    statusBar()->showMessage(tr("就绪"));

    connect(m_toggleOverlayBtn, &QPushButton::clicked, this, &MainWindow::onToggleOverlay);
    connect(m_demoSubtitleBtn,  &QPushButton::clicked, this, &MainWindow::onSendDemoSubtitle);
    connect(m_startBtn, &QPushButton::clicked, this, &MainWindow::onStartPipeline);
    connect(m_stopBtn, &QPushButton::clicked, this, &MainWindow::onStopPipeline);
}

void MainWindow::bindOverlay(SubtitleOverlay *overlay) {
    m_overlay = overlay;
}

void MainWindow::bindPipeline(pipeline::ISubtitlePipeline *pipeline) {
    m_pipeline = pipeline;
    m_pipeline->setSubtitleSink(this);
    updateStatus(tr("管线已连接，准备初始化"));
}

void MainWindow::onToggleOverlay() {
    if (!m_overlay) return;
    m_overlay->setVisible(!m_overlay->isVisible());
}

void MainWindow::onSendDemoSubtitle() {
    if (!m_overlay) return;
    m_overlay->setSubtitle(
        QStringLiteral("The quick brown fox jumps over the lazy dog."),
        QStringLiteral("敏捷的棕色狐狸跳过了懒狗。"));
    m_overlay->show();
}

void MainWindow::onStartPipeline() {
    if (!m_pipeline) {
        updateStatus(tr("管线未初始化"));
        return;
    }

    pipeline::PipelineConfig config;
    config.asrProvider = m_backendCombo->currentData().toString().toStdString();
    config.asrNumThreads = 2;
    config.enableTranslation = true;
    config.translateDirection = (m_targetLangCombo->currentIndex() == 0) ? "en" : "zh";
    config.uiUpdateRateHz = 5;

    const QString asrModelDir = resolveModelDir(QStringLiteral("streaming-zipformer-zh-en"));
    const QString translateModelDir = resolveModelDir(QStringLiteral("nllb-200-distilled-600M"));

    if (!QFileInfo::exists(asrModelDir)) {
        updateStatus(tr("初始化失败：ASR 模型目录不存在：") + asrModelDir);
        return;
    }

    config.asrModelDir = asrModelDir.toStdString();
    if (QFileInfo::exists(translateModelDir)) {
        config.translateModelDir = translateModelDir.toStdString();
    } else {
        config.enableTranslation = false;
    }

    if (!m_pipeline->initialize(config)) {
        updateStatus(tr("初始化失败：") + QString::fromStdString(m_pipeline->lastError()));
        return;
    }

    if (!m_pipeline->start()) {
        updateStatus(tr("启动失败：") + QString::fromStdString(m_pipeline->lastError()));
        return;
    }

    m_startBtn->setEnabled(false);
    m_stopBtn->setEnabled(true);
    m_sourceLangCombo->setEnabled(false);
    m_targetLangCombo->setEnabled(false);
    m_backendCombo->setEnabled(false);

    updateStatus(tr("运行中..."));
    statusBar()->showMessage(tr("正在采集系统音频"));
}

void MainWindow::onStopPipeline() {
    if (m_pipeline) {
        m_pipeline->stop();
    }

    m_startBtn->setEnabled(true);
    m_stopBtn->setEnabled(false);
    m_sourceLangCombo->setEnabled(true);
    m_targetLangCombo->setEnabled(true);
    m_backendCombo->setEnabled(true);

    updateStatus(tr("已停止"));
    statusBar()->showMessage(tr("就绪"));
}

void MainWindow::updateStatus(const QString& status) {
    m_statusLabel->setText(status);
    if (status.contains("运行")) {
        m_statusLabel->setStyleSheet("color: green; font-weight: bold;");
    } else if (status.contains("失败")) {
        m_statusLabel->setStyleSheet("color: red;");
    } else {
        m_statusLabel->setStyleSheet("color: gray;");
    }
}

void MainWindow::updateSubtitle(const pipeline::SubtitleEvent& event) {
    if (!m_overlay) return;

    QString original = QString::fromUtf8(event.original.c_str());
    QString translated = QString::fromUtf8(event.translated.c_str());

    // 必须在主线程中更新 UI
    QMetaObject::invokeMethod(this, [this, original, translated]() {
        m_overlay->setSubtitle(original, translated);
        m_overlay->show();
    }, Qt::QueuedConnection);
}

} // namespace rtvs
