#include "LayoutPicker.h"

#include <QMouseEvent>
#include <QPainter>

LayoutPicker::LayoutPicker(int maxRows, int maxCols, QWidget* parent)
    : QWidget(parent), m_maxRows(maxRows), m_maxCols(maxCols)
{
    setMouseTracking(true);
    setToolTip(QString());
}

QSize LayoutPicker::sizeHint() const
{
    return {kMargin * 2 + m_maxCols * kCell + (m_maxCols - 1) * kGap,
            kMargin * 2 + m_maxRows * kCell + (m_maxRows - 1) * kGap + kLabel};
}

void LayoutPicker::setCurrent(int rows, int cols)
{
    m_rows = rows;
    m_cols = cols;
    update();
}

QRect LayoutPicker::cellRect(int row, int col) const
{
    return {kMargin + col * (kCell + kGap), kMargin + row * (kCell + kGap), kCell, kCell};
}

bool LayoutPicker::cellAt(const QPoint& p, int* row, int* col) const
{
    const int c = (p.x() - kMargin) / (kCell + kGap), r = (p.y() - kMargin) / (kCell + kGap);
    if (p.x() < kMargin || p.y() < kMargin || r < 0 || c < 0 || r >= m_maxRows || c >= m_maxCols)
        return false;
    *row = r;
    *col = c;
    return true;
}

void LayoutPicker::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const bool hovering = m_hoverRows > 0;
    const int rows = hovering ? m_hoverRows : m_rows, cols = hovering ? m_hoverCols : m_cols;
    for (int r = 0; r < m_maxRows; ++r)
        for (int c = 0; c < m_maxCols; ++c) {
            const bool on = r < rows && c < cols;
            const QRect cr = cellRect(r, c);
            p.fillRect(cr, on ? (hovering ? QColor(255, 170, 40) : QColor(150, 150, 150)) : QColor(70, 70, 72));
            p.setPen(on ? QColor(255, 255, 255, 120) : QColor(95, 95, 98));
            p.drawRect(cr.adjusted(0, 0, -1, -1));
        }
    p.setPen(palette().color(QPalette::WindowText));
    const QRect label(0, height() - kLabel - kMargin / 2, width(), kLabel);
    p.drawText(label, Qt::AlignCenter,
               QStringLiteral("%1 × %2%3").arg(rows).arg(cols).arg(hovering ? QString() : QStringLiteral(" (atual)")));
}

void LayoutPicker::mouseMoveEvent(QMouseEvent* e)
{
    int r = 0, c = 0;
    if (cellAt(e->pos(), &r, &c)) {
        if (r + 1 != m_hoverRows || c + 1 != m_hoverCols) {
            m_hoverRows = r + 1;
            m_hoverCols = c + 1;
            update();
        }
    }
}

void LayoutPicker::mouseReleaseEvent(QMouseEvent* e)
{
    int r = 0, c = 0;
    if (e->button() == Qt::LeftButton && cellAt(e->pos(), &r, &c)) {
        m_hoverRows = m_hoverCols = 0;
        emit picked(r + 1, c + 1);
    }
}

void LayoutPicker::leaveEvent(QEvent*)
{
    m_hoverRows = m_hoverCols = 0;
    update();
}
