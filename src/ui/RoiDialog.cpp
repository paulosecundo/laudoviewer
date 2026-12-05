#include "RoiDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <limits>
#include <QSettings>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {
QString num(double v, int prec = 1)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', prec);
}

int seriesNumberOf(const QString& context)   // "S3 Im 12 (...)" → 3
{
    const auto m = QRegularExpression(QStringLiteral("^S(\\d+)")).match(context);
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}
} // namespace

// Histograma dos valores da ROI selecionada (32 faixas)
class HistogramWidget : public QWidget {
public:
    HistogramWidget() { setMinimumHeight(130); }
    void setValues(const QVector<double>& v, const QString& units)
    {
        m_values = v;
        m_units = units;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(24, 24, 28));
        p.setPen(QColor(150, 150, 160));
        if (m_values.isEmpty()) {
            p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Selecione uma ROI para ver o histograma"));
            return;
        }
        const auto [mn, mx] = std::minmax_element(m_values.begin(), m_values.end());
        const double lo = *mn, hi = std::max(*mx, lo + 1);
        constexpr int kBins = 32;
        std::vector<int> bins(kBins, 0);
        for (double v : m_values)
            ++bins[size_t(std::clamp(int((v - lo) / (hi - lo) * kBins), 0, kBins - 1))];
        const int peak = *std::max_element(bins.begin(), bins.end());
        const QRect area = rect().adjusted(8, 8, -8, -22);
        const double bw = double(area.width()) / kBins;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(90, 160, 230));
        for (int i = 0; i < kBins; ++i) {
            const double h = peak > 0 ? double(bins[size_t(i)]) / peak * area.height() : 0;
            p.drawRect(QRectF(area.left() + i * bw + 1, area.bottom() - h, bw - 2, h));
        }
        p.setPen(QColor(190, 190, 200));
        p.drawText(QRect(area.left(), area.bottom() + 4, area.width(), 16), Qt::AlignLeft, num(lo, 0) + m_units);
        p.drawText(QRect(area.left(), area.bottom() + 4, area.width(), 16), Qt::AlignRight, num(hi, 0) + m_units);
        p.drawText(QRect(area.left(), area.bottom() + 4, area.width(), 16), Qt::AlignHCenter,
                   QStringLiteral("%1 pixels").arg(m_values.size()));
    }

private:
    QVector<double> m_values;
    QString m_units;
};

RoiDialog::RoiDialog(ImageLookup images, Propagate propagate, QWidget* parent)
    : QDialog(parent), m_images(std::move(images)), m_propagate(std::move(propagate))
{
    setObjectName(QStringLiteral("estatisticasRoi"));
    setWindowTitle(QStringLiteral("Estatísticas das ROIs"));
    resize(860, 560);
    auto* lay = new QVBoxLayout(this);
    m_table = new QTableWidget(0, 9);
    m_table->setObjectName(QStringLiteral("tabelaRoi"));
    m_table->setHorizontalHeaderLabels({QStringLiteral("ROI"), QStringLiteral("Local"), QStringLiteral("Área (cm²)"),
                                        QStringLiteral("Média"), QStringLiteral("DP"), QStringLiteral("Mediana"),
                                        QStringLiteral("Mín"), QStringLiteral("Máx"), QStringLiteral("Pixels")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    lay->addWidget(m_table, 1);
    m_hist = new HistogramWidget;
    lay->addWidget(m_hist);
    m_info = new QLabel(QStringLiteral("Desenhe ROIs com Elipse (E), Retângulo ou Polígono. Valores em UH na TC; na RM, "
                                       "intensidade de sinal (sem unidade)."));
    m_info->setWordWrap(true);
    lay->addWidget(m_info);

    auto* buttons = new QHBoxLayout;
    auto* copy = new QPushButton(QStringLiteral("Copiar tabela"));
    auto* csv = new QPushButton(QStringLiteral("Exportar CSV..."));
    auto* toReport = new QPushButton(QStringLiteral("Inserir no laudo"));
    toReport->setObjectName(QStringLiteral("roiInserirLaudo"));
    auto* prop = new QPushButton(QStringLiteral("Copiar ROI para as outras séries"));
    prop->setObjectName(QStringLiteral("roiPropagar"));
    prop->setToolTip(QStringLiteral("Põe a ROI selecionada no mesmo lugar (mesma posição no paciente) nas outras séries do "
                                    "exame com o mesmo plano: fases do contraste, sequências da RM..."));
    m_washout = new QPushButton(QStringLiteral("Washout adrenal"));
    m_washout->setObjectName(QStringLiteral("roiWashout"));
    m_washout->setToolTip(QStringLiteral("Selecione 3 ROIs (sem contraste, portal e tardia, na ordem das séries) ou 2 "
                                         "(portal e tardia)"));
    auto* close = new QPushButton(QStringLiteral("Fechar"));
    for (QPushButton* b : {copy, csv, toReport, prop, m_washout})
        buttons->addWidget(b);
    buttons->addStretch();
    buttons->addWidget(close);
    lay->addLayout(buttons);

    connect(copy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(tableText(false)); });
    connect(csv, &QPushButton::clicked, this, [this]() {
        QSettings s;
        const QString f = QFileDialog::getSaveFileName(this, QStringLiteral("Exportar CSV"),
                                                       s.value(QStringLiteral("roi/csv"), QStringLiteral("rois.csv")).toString(),
                                                       QStringLiteral("CSV (*.csv)"));
        if (f.isEmpty())
            return;
        s.setValue(QStringLiteral("roi/csv"), f);
        if (!exportCsv(f))
            QMessageBox::warning(this, windowTitle(), QStringLiteral("Não foi possível gravar %1").arg(f));
    });
    connect(toReport, &QPushButton::clicked, this, [this]() {
        const QString t = reportText();
        if (!t.isEmpty())
            emit insertIntoReport(t);
    });
    connect(prop, &QPushButton::clicked, this, [this]() {
        const int n = propagateSelected();
        m_info->setText(n > 0 ? QStringLiteral("%1 ROI(s) copiada(s) para as outras séries.").arg(n)
                              : QStringLiteral("Nenhuma série do mesmo exame no mesmo plano e na mesma posição."));
    });
    connect(m_washout, &QPushButton::clicked, this, [this]() {
        double pre = 0, portal = 0, delayed = 0;
        if (washoutFromSelection(&pre, &portal, &delayed))
            emit washoutRequested(pre, portal, delayed);
        else
            m_info->setText(QStringLiteral("Para o washout, selecione 3 ROIs (sem contraste, portal e tardia) ou 2 "
                                           "(portal e tardia), em séries diferentes."));
    });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &RoiDialog::updateHistogram);
    connect(&MeasurementNotifier::instance(), &MeasurementNotifier::changed, this, [this]() {
        if (isVisible())
            refresh();
    });
    refresh();
}

void RoiDialog::refresh()
{
    QVector<quint64> selected;
    for (int r : selectedRows())
        selected << m_rows[r].m.seq;
    m_rows.clear();
    for (const Measurement& m : MeasurementStore::all()) {
        if (!measure::isRoi(m.type))
            continue;
        const ImagePtr img = m_images ? m_images(m.imageKey) : nullptr;
        if (!img)
            continue;
        Row r;
        r.m = m;
        r.stats = measure::roiStats(m, *img, &r.values);
        r.units = img->units;
        m_rows << r;
    }
    m_table->setRowCount(int(m_rows.size()));
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        const QStringList cells = {QStringLiteral("%1 %2").arg(toolName(r.m.type)).arg(i + 1),
                                   r.m.context,
                                   num(r.stats.areaMm2 / 100.0, 2),
                                   num(r.stats.mean),
                                   num(r.stats.sd),
                                   num(r.stats.median),
                                   num(r.stats.min, 0),
                                   num(r.stats.max, 0),
                                   QString::number(r.stats.count)};
        for (int c = 0; c < cells.size(); ++c) {
            auto* it = new QTableWidgetItem(cells[c]);
            if (c >= 2)
                it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            m_table->setItem(i, c, it);
        }
        if (selected.contains(r.m.seq))
            m_table->selectRow(i);
    }
    m_table->resizeColumnsToContents();
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    updateHistogram();
}

QVector<int> RoiDialog::selectedRows() const
{
    QVector<int> out;
    for (const QModelIndex& i : m_table->selectionModel()->selectedRows())
        if (i.row() < m_rows.size())
            out << i.row();
    std::sort(out.begin(), out.end());
    return out;
}

void RoiDialog::updateHistogram()
{
    const QVector<int> sel = selectedRows();
    if (sel.size() == 1) {
        const Row& r = m_rows[sel.first()];
        m_hist->setValues(r.values, r.units.isEmpty() ? QString() : QLatin1Char(' ') + r.units);
    } else {
        m_hist->setValues({}, {});
    }
}

QString RoiDialog::tableText(bool csv) const
{
    const QString sep = csv ? QStringLiteral(";") : QStringLiteral("\t");
    QStringList lines;
    QStringList head;
    for (int c = 0; c < m_table->columnCount(); ++c)
        head << m_table->horizontalHeaderItem(c)->text();
    lines << head.join(sep);
    for (int r = 0; r < m_table->rowCount(); ++r) {
        QStringList cells;
        for (int c = 0; c < m_table->columnCount(); ++c) {
            QString t = m_table->item(r, c) ? m_table->item(r, c)->text() : QString();
            if (csv && t.contains(sep))
                t = QLatin1Char('"') + t.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
            cells << t;
        }
        lines << cells.join(sep);
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

bool RoiDialog::exportCsv(const QString& path) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    f.write("\xEF\xBB\xBF");   // BOM: o Excel abre os acentos certos
    f.write(tableText(true).toUtf8());
    return true;
}

QString RoiDialog::reportText() const
{
    QVector<int> rows = selectedRows();
    if (rows.isEmpty())
        for (int i = 0; i < m_rows.size(); ++i)
            rows << i;
    QStringList out;
    for (int i : rows) {
        const Row& r = m_rows[i];
        const QString u = r.units.isEmpty() ? QString() : QLatin1Char(' ') + r.units;
        out << QStringLiteral("ROI %1 (%2): área de %3 cm², média de %4%5 (DP %6; mín. %7, máx. %8).")
                   .arg(i + 1)
                   .arg(r.m.context, num(r.stats.areaMm2 / 100.0, 2), num(r.stats.mean), u, num(r.stats.sd),
                        num(r.stats.min, 0), num(r.stats.max, 0));
    }
    return out.join(QLatin1Char('\n'));
}

int RoiDialog::propagateSelected()
{
    if (!m_propagate)
        return 0;
    QVector<int> rows = selectedRows();
    if (rows.isEmpty() && m_rows.size() == 1)
        rows << 0;
    QVector<Measurement> src;
    for (int i : rows)
        src << m_rows[i].m;
    int n = 0;
    for (const Measurement& m : src)
        n += m_propagate(m);
    refresh();
    return n;
}

bool RoiDialog::washoutFromSelection(double* unenhanced, double* portal, double* delayed) const
{
    QVector<int> rows = selectedRows();
    if (rows.size() != 2 && rows.size() != 3)
        return false;
    std::sort(rows.begin(), rows.end(), [this](int a, int b) {
        return seriesNumberOf(m_rows[a].m.context) < seriesNumberOf(m_rows[b].m.context);
    });
    QSet<int> series;
    for (int r : rows)
        series.insert(seriesNumberOf(m_rows[r].m.context));
    if (series.size() != rows.size())
        return false;   // precisam ser fases (séries) diferentes
    const bool three = rows.size() == 3;
    *unenhanced = three ? m_rows[rows[0]].stats.mean : std::numeric_limits<double>::quiet_NaN();
    *portal = m_rows[rows[three ? 1 : 0]].stats.mean;
    *delayed = m_rows[rows[three ? 2 : 1]].stats.mean;
    return true;
}
