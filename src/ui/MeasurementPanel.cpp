#include "MeasurementPanel.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

static QString num(double v, int prec = 1)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', prec);
}

MeasurementPanel::MeasurementPanel(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 4, 4, 4);
    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({QStringLiteral("Imagem"), QStringLiteral("Medida")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->setToolTip(QStringLiteral("Duplo clique: ir para a imagem. Selecione 3 diâmetros (ou uma bidimensional "
                                      "e uma distância) para calcular o volume."));
    lay->addWidget(m_tree);
    m_volume = new QLabel;
    m_volume->setWordWrap(true);
    m_volume->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(m_volume);
    auto* row = new QHBoxLayout;
    auto* copy = new QPushButton(QStringLiteral("Copiar para o laudo"));
    auto* del = new QPushButton(QStringLiteral("Apagar"));
    row->addWidget(copy);
    row->addWidget(del);
    lay->addLayout(row);

    connect(copy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(reportText()); });
    connect(del, &QPushButton::clicked, this, [this]() {
        // Apaga as selecionadas (procura pela ordem de criação dentro da imagem)
        QList<QPair<QString, quint64>> victims;
        for (QTreeWidgetItem* it : m_tree->selectedItems()) {
            const int i = it->data(0, Qt::UserRole).toInt();
            victims << qMakePair(m_items[i].imageKey, m_items[i].seq);
        }
        for (const auto& v : victims) {
            const auto& list = MeasurementStore::forImage(v.first);
            for (int k = 0; k < list.size(); ++k)
                if (list[k].seq == v.second) {
                    MeasurementStore::removeAt(v.first, k);
                    break;
                }
        }
    });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &MeasurementPanel::updateVolume);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) {
        emit measurementActivated(m_items[it->data(0, Qt::UserRole).toInt()].imageKey);
    });
    connect(&MeasurementNotifier::instance(), &MeasurementNotifier::changed, this, &MeasurementPanel::refresh);
    refresh();
}

void MeasurementPanel::refresh()
{
    m_tree->clear();
    m_items.clear();
    for (const Measurement& m : MeasurementStore::all()) {
        if (m.summary.isEmpty())
            continue; // seta e anotações sem valor
        // Coluna curta ("S2 Im 12"); descrição da série e detalhes ficam na dica
        auto* it = new QTreeWidgetItem(m_tree, {m.context.section(QStringLiteral(" ("), 0, 0),
                                                m.summary.join(QStringLiteral("; "))});
        const QString tip = m.context + QLatin1Char('\n') + toolName(m.type) + QStringLiteral(":\n")
                            + m.summary.join(QLatin1Char('\n'));
        it->setToolTip(0, tip);
        it->setToolTip(1, tip);
        it->setData(0, Qt::UserRole, int(m_items.size()));
        m_items << m;
    }
    m_tree->scrollToBottom();
    updateVolume();
}

void MeasurementPanel::selectAll()
{
    m_tree->selectAll();
}

std::vector<double> MeasurementPanel::chosenDiameters(QString* source) const
{
    std::vector<double> d;
    const auto sel = m_tree->selectedItems();
    if (!sel.isEmpty()) {
        QList<int> idx;
        for (QTreeWidgetItem* it : sel)
            idx << it->data(0, Qt::UserRole).toInt();
        std::sort(idx.begin(), idx.end());
        for (int i : idx)
            d.insert(d.end(), m_items[i].diametersMm.begin(), m_items[i].diametersMm.end());
        *source = QStringLiteral("selecionados");
        return d;
    }
    // Sem seleção: os 3 diâmetros mais recentes (ex.: bidimensional no transversal + distância no longitudinal)
    for (int i = int(m_items.size()) - 1; i >= 0 && d.size() < 3; --i) {
        const auto& md = m_items[i].diametersMm;
        for (auto it = md.rbegin(); it != md.rend() && d.size() < 3; ++it)
            d.insert(d.begin(), *it);
    }
    *source = QStringLiteral("3 últimos diâmetros");
    return d;
}

QString MeasurementPanel::volumeText() const
{
    QString source;
    const std::vector<double> d = chosenDiameters(&source);
    if (d.size() != 3)
        return {};
    const double v = measure::ellipsoidVolumeMl(d[0], d[1], d[2]);
    return QStringLiteral("Volume (elipsoide): %1 × %2 × %3 cm × 0,523 = %4 cm³")
        .arg(num(d[0] / 10.0), num(d[1] / 10.0), num(d[2] / 10.0), num(v, v < 10 ? 2 : 1));
}

void MeasurementPanel::updateVolume()
{
    const QString t = volumeText();
    QString source;
    const size_t n = chosenDiameters(&source).size();
    if (!t.isEmpty())
        m_volume->setText(t + QStringLiteral("\n(") + source + QLatin1Char(')'));
    else if (!m_tree->selectedItems().isEmpty())
        m_volume->setText(QStringLiteral("Selecione exatamente 3 diâmetros para o volume (selecionados: %1).").arg(n));
    else
        m_volume->setText(QStringLiteral("Volume: faça 3 diâmetros (distância ou bidimensional)."));
}

QString MeasurementPanel::reportText() const
{
    QStringList lines;
    const auto sel = m_tree->selectedItems();
    for (int i = 0; i < m_items.size(); ++i) {
        bool include = sel.isEmpty();
        for (QTreeWidgetItem* it : sel)
            include |= it->data(0, Qt::UserRole).toInt() == i;
        if (include)
            lines << m_items[i].context + QStringLiteral(" — ") + toolName(m_items[i].type) + QStringLiteral(": ")
                         + m_items[i].summary.join(QStringLiteral("; "));
    }
    const QString vol = volumeText();
    if (!vol.isEmpty())
        lines << vol;
    return lines.join(QLatin1Char('\n'));
}
