#include "EnhancementCurveDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

static const QLocale kBr(QLocale::Portuguese, QLocale::Brazil);

CurveChart::CurveChart(QWidget* parent) : QWidget(parent)
{
    setMinimumSize(420, 260);
}

void CurveChart::setCurve(const std::vector<perfusion::CurvePoint>& curve, const perfusion::Analysis& analysis)
{
    m_curve = curve;
    m_analysis = analysis;
    update();
}

void CurveChart::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(25, 25, 25));
    if (m_curve.empty())
        return;
    const bool times = std::all_of(m_curve.begin(), m_curve.end(), [](const auto& c) { return c.time >= 0; });
    // Eixo y em % de realce (se houver análise) ou no valor da ROI
    std::vector<double> ys;
    for (size_t i = 0; i < m_curve.size(); ++i)
        ys.push_back(m_analysis.enhancementPct.size() == m_curve.size() ? m_analysis.enhancementPct[i] : m_curve[i].mean);
    double y0 = std::min(0.0, *std::min_element(ys.begin(), ys.end()));
    double y1 = std::max(*std::max_element(ys.begin(), ys.end()), y0 + 1);
    // Passo "redondo" (1, 2 ou 5 × 10^n) para 4 a 5 divisões
    const double raw = (y1 - y0) / 4;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    const double step = raw / mag <= 1 ? mag : raw / mag <= 2 ? 2 * mag : raw / mag <= 5 ? 5 * mag : 10 * mag;
    y0 = std::floor(y0 / step) * step;
    y1 = std::ceil(y1 / step) * step;
    if (*std::max_element(ys.begin(), ys.end()) > y1 - step * 0.1) // folga acima do pico
        y1 += step;
    const int divisions = int(std::lround((y1 - y0) / step));
    const double x0 = times ? m_curve.front().time : 0;
    double x1 = times ? m_curve.back().time : double(m_curve.size() - 1);
    if (x1 <= x0)
        x1 = x0 + 1;
    const QRectF area = QRectF(rect()).adjusted(58, 16, -16, -36);
    auto map = [&](double x, double y) {
        return QPointF(area.left() + (x - x0) / (x1 - x0) * area.width(), area.bottom() - (y - y0) / (y1 - y0) * area.height());
    };
    // Grade e eixos
    p.setPen(QColor(70, 70, 70));
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.9);
    p.setFont(f);
    for (int i = 0; i <= divisions; ++i) {
        const double y = y0 + step * i;
        const QPointF a = map(x0, y);
        p.setPen(QColor(60, 60, 60));
        p.drawLine(a, QPointF(area.right(), a.y()));
        p.setPen(QColor(170, 170, 170));
        const QString label = m_analysis.enhancementPct.empty() ? kBr.toString(y, 'f', 0) : kBr.toString(y, 'f', 0) + QStringLiteral("%");
        p.drawText(QRectF(0, a.y() - 8, area.left() - 6, 16), Qt::AlignRight | Qt::AlignVCenter, label);
    }
    for (size_t i = 0; i < m_curve.size(); ++i) {
        const double x = times ? m_curve[i].time : double(i);
        const QPointF a = map(x, y0);
        p.setPen(QColor(170, 170, 170));
        const QString label = times ? kBr.toString(m_curve[i].time - x0, 'f', 0) + QStringLiteral(" s") : QString::number(i + 1);
        p.drawText(QRectF(a.x() - 30, area.bottom() + 4, 60, 16), Qt::AlignCenter, label);
    }
    p.drawText(QRectF(area.left(), area.bottom() + 18, area.width(), 16), Qt::AlignCenter,
               times ? QStringLiteral("tempo desde a 1ª fase") : QStringLiteral("fase"));
    // Curva
    const QColor color = m_analysis.type == perfusion::CurveType::Washout   ? QColor(255, 90, 90)
                         : m_analysis.type == perfusion::CurveType::Plateau ? QColor(255, 210, 60)
                                                                            : QColor(110, 210, 255);
    QPainterPath path;
    for (size_t i = 0; i < m_curve.size(); ++i) {
        const QPointF pt = map(times ? m_curve[i].time : double(i), ys[i]);
        i == 0 ? path.moveTo(pt) : path.lineTo(pt);
    }
    p.setPen(QPen(color, 2));
    p.drawPath(path);
    p.setBrush(color);
    for (size_t i = 0; i < m_curve.size(); ++i)
        p.drawEllipse(map(times ? m_curve[i].time : double(i), ys[i]), 3.5, 3.5);
}

EnhancementCurveDialog::EnhancementCurveDialog(const QString& title, const QStringList& phaseNames,
                                               const std::vector<perfusion::CurvePoint>& curve, const QString& units,
                                               QWidget* parent)
    : QDialog(parent), m_analysis(perfusion::analyze(curve)), m_table(new QTableWidget(this))
{
    setWindowTitle(QStringLiteral("Curva de realce — %1").arg(title));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(620, 640);
    auto* chart = new CurveChart(this);
    chart->setCurve(curve, m_analysis);
    auto* result = new QLabel(this);
    result->setWordWrap(true);
    result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    result->setText(QStringLiteral("<b>%1</b>").arg(m_analysis.summary().toHtmlEscaped()));

    const bool times = std::all_of(curve.begin(), curve.end(), [](const auto& c) { return c.time >= 0; });
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels({QStringLiteral("Fase"), QStringLiteral("Tempo"),
                                        units.isEmpty() ? QStringLiteral("Média") : QStringLiteral("Média (%1)").arg(units),
                                        QStringLiteral("Realce")});
    m_table->setRowCount(int(curve.size()));
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 0; i < int(curve.size()); ++i) {
        const auto& c = curve[size_t(i)];
        m_table->setItem(i, 0, new QTableWidgetItem(i < phaseNames.size() ? phaseNames[i] : QString::number(i + 1)));
        m_table->setItem(i, 1, new QTableWidgetItem(times ? kBr.toString(c.time - curve.front().time, 'f', 0) + QStringLiteral(" s")
                                                          : QStringLiteral("—")));
        m_table->setItem(i, 2, new QTableWidgetItem(kBr.toString(c.mean, 'f', 1)));
        const QString pct = i < int(m_analysis.enhancementPct.size())
                                ? kBr.toString(m_analysis.enhancementPct[size_t(i)], 'f', 0) + QStringLiteral("%")
                                : QStringLiteral("—");
        m_table->setItem(i, 3, new QTableWidgetItem(pct));
    }
    auto* note = new QLabel(QStringLiteral("Classificação de Kuhl: após o realce inicial (até 2 min), subida > 10% = tipo I, "
                                           "±10% = tipo II, queda > 10% = tipo III. Confira se a ROI está na mesma lesão "
                                           "em todas as fases (movimento)."),
                            this);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: gray"));

    auto* buttons = new QDialogButtonBox(this);
    buttons->addButton(QStringLiteral("Fechar"), QDialogButtonBox::RejectRole);
    auto* copy = buttons->addButton(QStringLiteral("Copiar para o laudo"), QDialogButtonBox::ActionRole);
    connect(copy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(reportText()); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* lay = new QVBoxLayout(this);
    lay->addWidget(chart, 1);
    lay->addWidget(result);
    lay->addWidget(m_table, 1);
    lay->addWidget(note);
    lay->addWidget(buttons);
}
