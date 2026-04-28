#pragma once

#include <QMainWindow>
#include <QSystemTrayIcon>
#include <QString>
#include "pipeline/ISubtitlePipeline.h"

class QAction;
class QCheckBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QComboBox;
class QCloseEvent;

namespace rtvs {

class SubtitleOverlay;

class MainWindow : public QMainWindow, public rtvs::pipeline::ISubtitleSink {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void bindOverlay(SubtitleOverlay *overlay);
    void bindPipeline(rtvs::pipeline::ISubtitlePipeline* pipeline);

private slots:
    void onToggleOverlay();
    void onSendDemoSubtitle();
    void onStartPipeline();
    void onStopPipeline();
    void onBrowseAsrModel();
    void onBrowseTranslateModel();
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void onPipelineStateChanged(rtvs::pipeline::PipelineState state);
    void onPipelineError(const QString& message);

public:
    // ISubtitleSink 实现
    void updateSubtitle(const rtvs::pipeline::SubtitleEvent& event) override;

protected:
    void closeEvent(QCloseEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, long *result) override;

private:
    void createTrayIcon();
    void registerGlobalHotkeys();
    void unregisterGlobalHotkeys();
    void loadSettings();
    void saveSettings() const;
    void updateStatus(const QString& status);
    void setControlsRunning(bool running);
    void togglePipelineRunning();
    void setOverlayVisibleByUser(bool visible);
    void syncOverlayVisibilityUi();
    QString chooseDirectory(const QString& currentPath, const QString& title);

    rtvs::pipeline::ISubtitlePipeline* m_pipeline = nullptr;
    SubtitleOverlay *m_overlay = nullptr;

    QLabel       *m_statusLabel       = nullptr;
    QLabel       *m_runtimeLabel      = nullptr;
    QComboBox    *m_sourceLangCombo   = nullptr;
    QComboBox    *m_targetLangCombo   = nullptr;
    QComboBox    *m_backendCombo      = nullptr;
    QLineEdit    *m_asrModelEdit      = nullptr;
    QLineEdit    *m_translateModelEdit = nullptr;
    QCheckBox    *m_translationCheck  = nullptr;
    QPushButton  *m_toggleOverlayBtn  = nullptr;
    QPushButton  *m_demoSubtitleBtn   = nullptr;
    QPushButton  *m_startBtn          = nullptr;
    QPushButton  *m_stopBtn           = nullptr;
    QSystemTrayIcon *m_trayIcon       = nullptr;
    QMenu        *m_trayMenu          = nullptr;
    QAction      *m_showAction        = nullptr;
    QAction      *m_toggleOverlayAction = nullptr;
    QAction      *m_quitAction        = nullptr;
    int           m_partialCount      = 0;
    int           m_finalCount        = 0;
    QString       m_lastObservedText;
    bool          m_lastObservedFinal = false;
    bool          m_hotkeysRegistered = false;
    bool          m_overlayVisibleByUser = true;
};

} // namespace rtvs
