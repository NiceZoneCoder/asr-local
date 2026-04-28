#include "MainWindow.h"
#include "SubtitleOverlay.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QVBoxLayout>
#include <QWidget>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QtGlobal>
#include <QStringList>
#include "pipeline/SignalSlotPipeline.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace rtvs {

namespace {

#ifdef Q_OS_WIN
constexpr int kHotkeyToggleOverlay = 1001;
constexpr int kHotkeyTogglePipeline = 1002;
#endif

QString pipelineStateText(pipeline::PipelineState state) {
    switch (state) {
    case pipeline::PipelineState::Stopped:
        return QObject::tr("已停止");
    case pipeline::PipelineState::Initializing:
        return QObject::tr("正在初始化...");
    case pipeline::PipelineState::Running:
        return QObject::tr("运行中...");
    case pipeline::PipelineState::Error:
        return QObject::tr("错误");
    }
    return QObject::tr("未知状态");
}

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
    resize(680, 520);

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

    m_translationCheck = new QCheckBox(tr("启用翻译"), settingsBox);
    m_translationCheck->setChecked(true);
    form->addRow(QString(), m_translationCheck);

    m_asrModelEdit = new QLineEdit(settingsBox);
    m_asrModelEdit->setText(resolveModelDir(QStringLiteral("streaming-zipformer-zh-en")));
    auto *asrModelRow = new QWidget(settingsBox);
    auto *asrModelLayout = new QHBoxLayout(asrModelRow);
    asrModelLayout->setContentsMargins(0, 0, 0, 0);
    auto *asrBrowseBtn = new QPushButton(tr("浏览..."), asrModelRow);
    asrModelLayout->addWidget(m_asrModelEdit);
    asrModelLayout->addWidget(asrBrowseBtn);
    form->addRow(tr("ASR 模型"), asrModelRow);

    m_translateModelEdit = new QLineEdit(settingsBox);
    m_translateModelEdit->setText(resolveModelDir(QStringLiteral("nllb-200-distilled-600M")));
    auto *translateModelRow = new QWidget(settingsBox);
    auto *translateModelLayout = new QHBoxLayout(translateModelRow);
    translateModelLayout->setContentsMargins(0, 0, 0, 0);
    auto *translateBrowseBtn = new QPushButton(tr("浏览..."), translateModelRow);
    translateModelLayout->addWidget(m_translateModelEdit);
    translateModelLayout->addWidget(translateBrowseBtn);
    form->addRow(tr("翻译模型"), translateModelRow);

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
    m_runtimeLabel = new QLabel(tr("识别统计：partial 0 / final 0"), central);
    m_runtimeLabel->setWordWrap(true);
    debugLayout->addWidget(debugLabel);
    debugLayout->addWidget(m_runtimeLabel);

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
    connect(asrBrowseBtn, &QPushButton::clicked, this, &MainWindow::onBrowseAsrModel);
    connect(translateBrowseBtn, &QPushButton::clicked, this, &MainWindow::onBrowseTranslateModel);
    connect(m_translationCheck, &QCheckBox::toggled, m_translateModelEdit, &QLineEdit::setEnabled);
    connect(m_translationCheck, &QCheckBox::toggled, translateBrowseBtn, &QPushButton::setEnabled);

    createTrayIcon();
    registerGlobalHotkeys();
    loadSettings();
}

MainWindow::~MainWindow() {
    unregisterGlobalHotkeys();
}

void MainWindow::bindOverlay(SubtitleOverlay *overlay) {
    m_overlay = overlay;
    m_overlayVisibleByUser = !m_overlay || m_overlay->isVisible();
    syncOverlayVisibilityUi();
}

void MainWindow::bindPipeline(pipeline::ISubtitlePipeline *pipeline) {
    m_pipeline = pipeline;
    m_pipeline->setSubtitleSink(this);
    connect(m_pipeline, &pipeline::ISubtitlePipeline::stateChanged,
            this, &MainWindow::onPipelineStateChanged);
    connect(m_pipeline, &pipeline::ISubtitlePipeline::errorOccurred,
            this, &MainWindow::onPipelineError);
    connect(m_pipeline, &pipeline::ISubtitlePipeline::subtitleReady,
            this, [this](const QString& original, const QString&, bool isFinal) {
        if (original.isEmpty()) {
            return;
        }
        if (original == m_lastObservedText && isFinal == m_lastObservedFinal) {
            return;
        }
        m_lastObservedText = original;
        m_lastObservedFinal = isFinal;
        if (isFinal) {
            ++m_finalCount;
        } else {
            ++m_partialCount;
        }
        if (m_runtimeLabel) {
            m_runtimeLabel->setText(
                tr("识别统计：partial %1 / final %2").arg(m_partialCount).arg(m_finalCount));
        }
    });
    updateStatus(tr("管线已连接，准备初始化"));
}

void MainWindow::onToggleOverlay() {
    setOverlayVisibleByUser(!m_overlayVisibleByUser);
}

void MainWindow::onSendDemoSubtitle() {
    if (!m_overlay) return;
    m_overlay->setSubtitle(
        QStringLiteral("The quick brown fox jumps over the lazy dog."),
        QStringLiteral("敏捷的棕色狐狸跳过了懒狗。"));
    setOverlayVisibleByUser(true);
}

void MainWindow::onStartPipeline() {
    if (!m_pipeline) {
        updateStatus(tr("管线未初始化"));
        return;
    }

    m_partialCount = 0;
    m_finalCount = 0;
    m_lastObservedText.clear();
    m_lastObservedFinal = false;
    if (m_runtimeLabel) {
        m_runtimeLabel->setText(tr("识别统计：partial 0 / final 0"));
    }

    saveSettings();

    pipeline::PipelineConfig config;
    config.asrProvider = m_backendCombo->currentData().toString().toStdString();
    config.asrNumThreads = 2;
    config.enableTranslation = m_translationCheck->isChecked();
    config.translateDirection = (m_targetLangCombo->currentIndex() == 0) ? "en" : "zh";
    config.uiUpdateRateHz = 5;

    const QString asrModelDir = QDir::cleanPath(m_asrModelEdit->text().trimmed());
    const QString translateModelDir = QDir::cleanPath(m_translateModelEdit->text().trimmed());

    if (!QFileInfo::exists(asrModelDir)) {
        updateStatus(tr("初始化失败：ASR 模型目录不存在：") + asrModelDir);
        return;
    }

    config.asrModelDir = asrModelDir.toStdString();
    if (config.enableTranslation && QFileInfo::exists(translateModelDir)) {
        config.translateModelDir = translateModelDir.toStdString();
    } else if (config.enableTranslation) {
        config.enableTranslation = false;
        updateStatus(tr("翻译模型目录不存在，已仅启动原文字幕：") + translateModelDir);
    }

    if (!m_pipeline->initialize(config)) {
        updateStatus(tr("初始化失败：") + QString::fromStdString(m_pipeline->lastError()));
        return;
    }

    if (!m_pipeline->start()) {
        updateStatus(tr("启动失败：") + QString::fromStdString(m_pipeline->lastError()));
        return;
    }

    setControlsRunning(true);

    updateStatus(tr("运行中..."));
    statusBar()->showMessage(tr("正在采集系统音频"));
}

void MainWindow::onStopPipeline() {
    if (m_pipeline) {
        m_pipeline->stop();
    }

    setControlsRunning(false);

    updateStatus(tr("已停止"));
    statusBar()->showMessage(tr("就绪"));
}

void MainWindow::onBrowseAsrModel() {
    const QString dir = chooseDirectory(m_asrModelEdit->text(), tr("选择 ASR 模型目录"));
    if (!dir.isEmpty()) {
        m_asrModelEdit->setText(QDir::cleanPath(dir));
    }
}

void MainWindow::onBrowseTranslateModel() {
    const QString dir = chooseDirectory(m_translateModelEdit->text(), tr("选择翻译模型目录"));
    if (!dir.isEmpty()) {
        m_translateModelEdit->setText(QDir::cleanPath(dir));
    }
}

void MainWindow::onTrayActivated(QSystemTrayIcon::ActivationReason reason) {
    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
        showNormal();
        raise();
        activateWindow();
    }
}

void MainWindow::onPipelineStateChanged(pipeline::PipelineState state) {
    updateStatus(pipelineStateText(state));
    if (state == pipeline::PipelineState::Stopped || state == pipeline::PipelineState::Error) {
        setControlsRunning(false);
    } else if (state == pipeline::PipelineState::Running) {
        setControlsRunning(true);
    }
}

void MainWindow::onPipelineError(const QString& message) {
    updateStatus(tr("错误：") + message);
    statusBar()->showMessage(message);
}

void MainWindow::closeEvent(QCloseEvent *event) {
    saveSettings();
    if (m_trayIcon && m_trayIcon->isVisible()) {
        hide();
        event->ignore();
        statusBar()->showMessage(tr("已最小化到系统托盘"));
        return;
    }
    QMainWindow::closeEvent(event);
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, long *result) {
    Q_UNUSED(result);
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        auto *msg = static_cast<MSG *>(message);
        if (msg && msg->message == WM_HOTKEY) {
            switch (static_cast<int>(msg->wParam)) {
            case kHotkeyToggleOverlay:
                onToggleOverlay();
                return true;
            case kHotkeyTogglePipeline:
                togglePipelineRunning();
                return true;
            default:
                break;
            }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::createTrayIcon() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    m_trayIcon = new QSystemTrayIcon(this);
    m_trayIcon->setIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
    m_trayIcon->setToolTip(tr("rtVideoSub"));

    m_trayMenu = new QMenu(this);
    m_showAction = m_trayMenu->addAction(tr("显示控制台"), this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    m_toggleOverlayAction = m_trayMenu->addAction(tr("显示 / 隐藏字幕"), this, &MainWindow::onToggleOverlay);
    m_trayMenu->addSeparator();
    m_quitAction = m_trayMenu->addAction(tr("退出"), this, [this]() {
        if (m_pipeline) {
            m_pipeline->stop();
        }
        saveSettings();
        qApp->quit();
    });

    m_trayIcon->setContextMenu(m_trayMenu);
    connect(m_trayIcon, &QSystemTrayIcon::activated, this, &MainWindow::onTrayActivated);
    m_trayIcon->show();
}

void MainWindow::registerGlobalHotkeys() {
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(winId());
    const bool overlayOk = RegisterHotKey(hwnd, kHotkeyToggleOverlay, MOD_CONTROL | MOD_ALT, 'S') != 0;
    const bool pipelineOk = RegisterHotKey(hwnd, kHotkeyTogglePipeline, MOD_CONTROL | MOD_ALT, 'P') != 0;
    m_hotkeysRegistered = overlayOk || pipelineOk;
    if (overlayOk && pipelineOk) {
        statusBar()->showMessage(tr("热键：Ctrl+Alt+S 显隐字幕，Ctrl+Alt+P 开始/停止"));
    } else if (m_hotkeysRegistered) {
        statusBar()->showMessage(tr("部分全局热键注册失败，可能已被其他程序占用"));
    } else {
        statusBar()->showMessage(tr("全局热键注册失败，可能已被其他程序占用"));
    }
#endif
}

void MainWindow::unregisterGlobalHotkeys() {
#ifdef Q_OS_WIN
    if (!m_hotkeysRegistered) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(winId());
    UnregisterHotKey(hwnd, kHotkeyToggleOverlay);
    UnregisterHotKey(hwnd, kHotkeyTogglePipeline);
    m_hotkeysRegistered = false;
#endif
}

void MainWindow::loadSettings() {
    QSettings settings;
    m_sourceLangCombo->setCurrentIndex(settings.value(QStringLiteral("ui/sourceLang"), 0).toInt());
    m_targetLangCombo->setCurrentIndex(settings.value(QStringLiteral("ui/targetLang"), 1).toInt());
    const QString backend = settings.value(QStringLiteral("asr/provider"), QStringLiteral("cpu")).toString();
    const int backendIndex = m_backendCombo->findData(backend);
    if (backendIndex >= 0) {
        m_backendCombo->setCurrentIndex(backendIndex);
    }
    m_translationCheck->setChecked(settings.value(QStringLiteral("translate/enabled"), true).toBool());
    m_asrModelEdit->setText(settings.value(QStringLiteral("asr/modelDir"), m_asrModelEdit->text()).toString());
    m_translateModelEdit->setText(settings.value(QStringLiteral("translate/modelDir"), m_translateModelEdit->text()).toString());
    m_translateModelEdit->setEnabled(m_translationCheck->isChecked());
}

void MainWindow::saveSettings() const {
    QSettings settings;
    settings.setValue(QStringLiteral("ui/sourceLang"), m_sourceLangCombo->currentIndex());
    settings.setValue(QStringLiteral("ui/targetLang"), m_targetLangCombo->currentIndex());
    settings.setValue(QStringLiteral("asr/provider"), m_backendCombo->currentData().toString());
    settings.setValue(QStringLiteral("asr/modelDir"), m_asrModelEdit->text());
    settings.setValue(QStringLiteral("translate/enabled"), m_translationCheck->isChecked());
    settings.setValue(QStringLiteral("translate/modelDir"), m_translateModelEdit->text());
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

void MainWindow::setControlsRunning(bool running) {
    m_startBtn->setEnabled(!running);
    m_stopBtn->setEnabled(running);
    m_sourceLangCombo->setEnabled(!running);
    m_targetLangCombo->setEnabled(!running);
    m_backendCombo->setEnabled(!running);
    m_asrModelEdit->setEnabled(!running);
    m_translateModelEdit->setEnabled(!running && m_translationCheck->isChecked());
    m_translationCheck->setEnabled(!running);
}

void MainWindow::togglePipelineRunning() {
    if (m_pipeline && m_pipeline->state() == pipeline::PipelineState::Running) {
        onStopPipeline();
    } else {
        onStartPipeline();
    }
}

void MainWindow::setOverlayVisibleByUser(bool visible) {
    m_overlayVisibleByUser = visible;
    if (m_overlay) {
        m_overlay->setVisible(m_overlayVisibleByUser);
    }
    syncOverlayVisibilityUi();
    statusBar()->showMessage(m_overlayVisibleByUser
        ? tr("字幕悬浮窗已显示")
        : tr("字幕悬浮窗已隐藏"));
}

void MainWindow::syncOverlayVisibilityUi() {
    const QString text = m_overlayVisibleByUser
        ? tr("隐藏字幕悬浮窗")
        : tr("显示字幕悬浮窗");
    if (m_toggleOverlayBtn) {
        m_toggleOverlayBtn->setText(text);
    }
    if (m_toggleOverlayAction) {
        m_toggleOverlayAction->setText(text);
    }
}

QString MainWindow::chooseDirectory(const QString& currentPath, const QString& title) {
    QString startDir = currentPath.trimmed();
    if (startDir.isEmpty() || !QFileInfo::exists(startDir)) {
        startDir = QDir::currentPath();
    }
    return QFileDialog::getExistingDirectory(this, title, startDir);
}

void MainWindow::updateSubtitle(const pipeline::SubtitleEvent& event) {
    if (!m_overlay) return;

    QString original = QString::fromUtf8(event.original.c_str());
    QString translated = QString::fromUtf8(event.translated.c_str());

    // 必须在主线程中更新 UI
    QMetaObject::invokeMethod(this, [this, original, translated]() {
        m_overlay->setSubtitle(original, translated);
        m_overlay->setVisible(m_overlayVisibleByUser);
    }, Qt::QueuedConnection);
}

} // namespace rtvs
