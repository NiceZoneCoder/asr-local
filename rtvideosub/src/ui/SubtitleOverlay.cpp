#include "SubtitleOverlay.h"

#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRect>
#include <QScreen>

namespace rtvs {

namespace {

void drawOutlinedText(QPainter &p, const QRect &rect, const QString &text,
                      const QFont &font, const QColor &fill, const QColor &stroke,
                      int strokeWidth) {
    if (text.isEmpty()) return;

    QFontMetrics fm(font);
    const int textWidth = fm.horizontalAdvance(text);
    const int x = rect.center().x() - textWidth / 2;
    const int y = rect.center().y() + fm.ascent() / 2 - fm.descent() / 2;

    QPainterPath path;
    path.addText(x, y, font, text);

    QPen pen(stroke);
    pen.setWidth(strokeWidth);
    pen.setJoinStyle(Qt::RoundJoin);

    p.setRenderHint(QPainter::Antialiasing, true);
    p.strokePath(path, pen);
    p.fillPath(path, fill);
}

} // namespace

SubtitleOverlay::SubtitleOverlay(QWidget *parent)
    : QWidget(parent,
              Qt::FramelessWindowHint
              | Qt::WindowStaysOnTopHint
              | Qt::Tool) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);

    resize(1000, 140);

    // 初始位置：屏幕底部居中，距底 80px
    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect geo = screen->availableGeometry();
        move(geo.center().x() - width() / 2,
             geo.bottom() - height() - 80);
    }
}

void SubtitleOverlay::setSubtitle(const QString &original, const QString &translated) {
    m_original   = original;
    m_translated = translated;
    update();
}

void SubtitleOverlay::paintEvent(QPaintEvent *) {
    QPainter p(this);

    QFont originalFont = font();
    originalFont.setPixelSize(34);
    originalFont.setBold(true);

    QFont translatedFont = font();
    translatedFont.setPixelSize(24);

    const QRect topRow   (0, 0,              width(), height() / 2);
    const QRect bottomRow(0, height() / 2,   width(), height() / 2);

    drawOutlinedText(p, topRow,    m_original,   originalFont,
                     Qt::white,            Qt::black, 4);
    drawOutlinedText(p, bottomRow, m_translated, translatedFont,
                     QColor(255, 230, 0),  Qt::black, 3);
}

void SubtitleOverlay::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragOffset = e->globalPos() - frameGeometry().topLeft();
        e->accept();
    }
}

void SubtitleOverlay::mouseMoveEvent(QMouseEvent *e) {
    if (m_dragging && (e->buttons() & Qt::LeftButton)) {
        move(e->globalPos() - m_dragOffset);
        e->accept();
    }
}

void SubtitleOverlay::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton) {
        m_dragging = false;
        e->accept();
    }
}

} // namespace rtvs
