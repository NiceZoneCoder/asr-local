#pragma once

#include <QPoint>
#include <QString>
#include <QWidget>

namespace rtvs {

// 字幕悬浮窗：无边框、置顶、半透明、可拖动。
// 双行显示：上 = 原文，下 = 译文。
class SubtitleOverlay : public QWidget {
    Q_OBJECT
public:
    explicit SubtitleOverlay(QWidget *parent = nullptr);

public slots:
    void setSubtitle(const QString &original, const QString &translated);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QString m_original;
    QString m_translated;

    QPoint m_dragOffset;
    bool   m_dragging = false;
};

} // namespace rtvs
