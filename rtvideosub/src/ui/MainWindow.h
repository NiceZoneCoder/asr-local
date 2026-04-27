#pragma once

#include <QMainWindow>
#include "pipeline/ISubtitlePipeline.h"

class QLabel;
class QPushButton;
class QComboBox;

namespace rtvs {

class SubtitleOverlay;

class MainWindow : public QMainWindow, public rtvs::pipeline::ISubtitleSink {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    void bindOverlay(SubtitleOverlay *overlay);
    void bindPipeline(rtvs::pipeline::ISubtitlePipeline* pipeline);

private slots:
    void onToggleOverlay();
    void onSendDemoSubtitle();
    void onStartPipeline();
    void onStopPipeline();

public:
    // ISubtitleSink 实现
    void updateSubtitle(const rtvs::pipeline::SubtitleEvent& event) override;

private:
    void updateStatus(const QString& status);

    rtvs::pipeline::ISubtitlePipeline* m_pipeline = nullptr;
    SubtitleOverlay *m_overlay = nullptr;

    QLabel       *m_statusLabel       = nullptr;
    QComboBox    *m_sourceLangCombo   = nullptr;
    QComboBox    *m_targetLangCombo   = nullptr;
    QComboBox    *m_backendCombo      = nullptr;
    QPushButton  *m_toggleOverlayBtn  = nullptr;
    QPushButton  *m_demoSubtitleBtn   = nullptr;
    QPushButton  *m_startBtn          = nullptr;
    QPushButton  *m_stopBtn           = nullptr;
};

} // namespace rtvs
