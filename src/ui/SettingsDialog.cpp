#include "SettingsDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const AppSettings& cur, QWidget* parent) : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Configurações"));
    resize(560, 460);
    auto* lay = new QVBoxLayout(this);
    auto* tabs = new QTabWidget;
    lay->addWidget(tabs);

    // --- Janelas de TC
    auto* wpage = new QWidget;
    auto* wl = new QVBoxLayout(wpage);
    wl->addWidget(new QLabel(QStringLiteral("Presets de janela para TC (teclas 1 a 9, na ordem da tabela). Valores em HU.")));
    m_presets = new QTableWidget(0, 3);
    m_presets->setHorizontalHeaderLabels({QStringLiteral("Nome"), QStringLiteral("Largura (WW)"), QStringLiteral("Nível (WL)")});
    m_presets->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    wl->addWidget(m_presets);
    auto* btns = new QHBoxLayout;
    auto* add = new QPushButton(QStringLiteral("Adicionar"));
    auto* del = new QPushButton(QStringLiteral("Remover"));
    auto* def = new QPushButton(QStringLiteral("Restaurar padrão"));
    btns->addWidget(add);
    btns->addWidget(del);
    btns->addStretch();
    btns->addWidget(def);
    wl->addLayout(btns);
    connect(add, &QPushButton::clicked, this, [this]() {
        if (m_presets->rowCount() >= 9)
            return;
        const int r = m_presets->rowCount();
        m_presets->insertRow(r);
        m_presets->setItem(r, 0, new QTableWidgetItem(QStringLiteral("Novo")));
        m_presets->setItem(r, 1, new QTableWidgetItem(QStringLiteral("400")));
        m_presets->setItem(r, 2, new QTableWidgetItem(QStringLiteral("40")));
    });
    connect(del, &QPushButton::clicked, this, [this]() {
        if (m_presets->currentRow() >= 0)
            m_presets->removeRow(m_presets->currentRow());
    });
    connect(def, &QPushButton::clicked, this, [this]() { fillPresets(defaultCtPresets()); });
    fillPresets(cur.ctPresets);
    tabs->addTab(wpage, QStringLiteral("Janelas de TC"));

    // --- Visualização
    auto* vpage = new QWidget;
    auto* vf = new QFormLayout(vpage);
    m_autoMammo = new QCheckBox(QStringLiteral("Aplicar protocolo de 4 incidências ao abrir mamografia"));
    m_syncWindow = new QCheckBox(QStringLiteral("Sincronizar janela/nível entre séries da mesma modalidade"));
    m_syncZoom = new QCheckBox(QStringLiteral("Sincronizar zoom e posição entre viewports"));
    m_smooth = new QCheckBox(QStringLiteral("Interpolação suave ao ampliar"));
    m_overlay = new QCheckBox(QStringLiteral("Mostrar textos sobre a imagem (paciente, série, janela)"));
    m_autoMammo->setChecked(cur.autoMammoProtocol);
    m_syncWindow->setChecked(cur.syncWindowDefault);
    m_syncZoom->setChecked(cur.syncZoomDefault);
    m_smooth->setChecked(cur.smoothInterpolation);
    m_overlay->setChecked(cur.showOverlay);
    vf->addRow(m_autoMammo);
    vf->addRow(m_syncWindow);
    vf->addRow(m_syncZoom);
    vf->addRow(m_smooth);
    vf->addRow(m_overlay);
    m_magSize = new QSpinBox;
    m_magSize->setRange(120, 600);
    m_magSize->setSuffix(QStringLiteral(" px"));
    m_magSize->setValue(cur.magnifierSize);
    m_magFactor = new QDoubleSpinBox;
    m_magFactor->setRange(1.5, 8.0);
    m_magFactor->setSingleStep(0.5);
    m_magFactor->setSuffix(QStringLiteral(" ×"));
    m_magFactor->setValue(cur.magnifierFactor);
    vf->addRow(QStringLiteral("Tamanho da lupa:"), m_magSize);
    vf->addRow(QStringLiteral("Ampliação da lupa:"), m_magFactor);
    tabs->addTab(vpage, QStringLiteral("Visualização"));

    // --- Desempenho
    auto* ppage = new QWidget;
    auto* pf = new QFormLayout(ppage);
    m_cache = new QSpinBox;
    m_cache->setRange(256, 32768);
    m_cache->setSingleStep(256);
    m_cache->setSuffix(QStringLiteral(" MB"));
    m_cache->setValue(cur.cacheMb);
    pf->addRow(QStringLiteral("Memória para imagens (cache):"), m_cache);
    pf->addRow(new QLabel(QStringLiteral("Sugestão: até metade da RAM. Uma TC de 1.000 cortes 512×512 usa cerca de 1 GB.")));
    tabs->addTab(ppage, QStringLiteral("Desempenho"));

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(box);
}

void SettingsDialog::fillPresets(const std::vector<WindowPreset>& presets)
{
    m_presets->setRowCount(0);
    for (const WindowPreset& p : presets) {
        const int r = m_presets->rowCount();
        m_presets->insertRow(r);
        m_presets->setItem(r, 0, new QTableWidgetItem(p.name));
        m_presets->setItem(r, 1, new QTableWidgetItem(QString::number(p.width)));
        m_presets->setItem(r, 2, new QTableWidgetItem(QString::number(p.center)));
    }
}

AppSettings SettingsDialog::result() const
{
    AppSettings a;
    a.ctPresets.clear();
    for (int r = 0; r < m_presets->rowCount() && r < 9; ++r) {
        auto text = [&](int c) { return m_presets->item(r, c) ? m_presets->item(r, c)->text().trimmed() : QString(); };
        bool okW = false, okL = false;
        const double w = text(1).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&okW);
        const double l = text(2).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&okL);
        if (text(0).isEmpty() || !okW || !okL || w <= 0)
            continue;
        a.ctPresets.push_back({text(0), w, l, QString::number(a.ctPresets.size() + 1)});
    }
    if (a.ctPresets.empty())
        a.ctPresets = defaultCtPresets();
    a.cacheMb = m_cache->value();
    a.autoMammoProtocol = m_autoMammo->isChecked();
    a.syncWindowDefault = m_syncWindow->isChecked();
    a.syncZoomDefault = m_syncZoom->isChecked();
    a.smoothInterpolation = m_smooth->isChecked();
    a.showOverlay = m_overlay->isChecked();
    a.magnifierSize = m_magSize->value();
    a.magnifierFactor = m_magFactor->value();
    return a;
}
