#include "SettingsDialog.h"
#include "core/GpuVolumeRender.h"
#include "core/DicomNetwork.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QApplication>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const AppSettings& cur, QWidget* parent) : QDialog(parent), m_base(cur)
{
    setWindowTitle(QStringLiteral("Configurações"));
    resize(640, 500);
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
    m_autoOrient = new QCheckBox(QStringLiteral("Orientar os cortes automaticamente (anterior para cima, direita do paciente à esquerda)"));
    m_autoOrient->setObjectName(QStringLiteral("orientacaoAutomatica"));
    m_autoOrient->setToolTip(QStringLiteral("Gira e espelha na tela as séries gravadas em outra orientação, como algumas RM de mamas. "
                                            "Sagital: anterior à esquerda. Não altera os arquivos."));
    m_autoOrient->setChecked(cur.autoOrient);
    m_syncWindow->setChecked(cur.syncWindowDefault);
    m_syncZoom->setChecked(cur.syncZoomDefault);
    m_smooth->setChecked(cur.smoothInterpolation);
    m_overlay->setChecked(cur.showOverlay);
    vf->addRow(m_autoMammo);
    vf->addRow(m_autoOrient);
    m_mprWindow = new QCheckBox(QStringLiteral("Abrir o MPR (3 planos) numa janela separada"));
    m_mprWindow->setObjectName(QStringLiteral("mprJanelaSeparada"));
    m_mprWindow->setChecked(cur.mprSeparateWindow);
    vf->addRow(m_mprWindow);
    vf->addRow(m_syncWindow);
    vf->addRow(m_syncZoom);
    vf->addRow(m_smooth);
    m_gpu = new QCheckBox(QStringLiteral("Usar a placa de vídeo (GPU) no Volume 3D"));
    m_gpu->setObjectName(QStringLiteral("usarGpu"));
    m_gpu->setChecked(cur.useGpu);
    m_gpu->setToolTip(vr::gpu::available()
                          ? QStringLiteral("Placa detectada: %1").arg(vr::gpu::rendererName())
                          : QStringLiteral("Sem aceleração disponível (%1): o 3D usa todos os núcleos do processador")
                                .arg(vr::gpu::lastError()));
    vf->addRow(m_gpu);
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
    m_autoUpdate = new QCheckBox(QStringLiteral("Atualizar automaticamente pela internet (procura uma vez por dia; instala ao fechar)"));
    m_autoUpdate->setObjectName(QStringLiteral("atualizacaoAutomatica"));
    m_autoUpdate->setToolTip(QStringLiteral("Baixa as versões novas da página de versões do LaudoViewer no GitHub, confere o arquivo "
                                            "e instala por cima, mantendo licença, configurações e exames."));
    m_autoUpdate->setChecked(cur.autoUpdate);
    vf->addRow(m_autoUpdate);
    tabs->addTab(vpage, QStringLiteral("Visualização"));

    // --- Banco de exames e rede DICOM
    auto* npage = new QWidget;
    auto* nl = new QVBoxLayout(npage);
    auto* libBox = new QGroupBox(QStringLiteral("Banco de exames"));
    auto* lf = new QFormLayout(libBox);
    m_library = new QLineEdit(cur.libraryDir);
    m_library->setPlaceholderText(cur.effectiveLibraryDir());
    auto* browse = new QPushButton(QStringLiteral("Escolher..."));
    auto* libRow = new QHBoxLayout;
    libRow->addWidget(m_library);
    libRow->addWidget(browse);
    lf->addRow(QStringLiteral("Pasta da biblioteca:"), libRow);
    m_importCopy = new QCheckBox(QStringLiteral("Importar copia os arquivos para a biblioteca (recomendado para CD)"));
    m_importCopy->setChecked(cur.importCopy);
    lf->addRow(m_importCopy);
    m_cleanupDays = new QSpinBox;
    m_cleanupDays->setObjectName(QStringLiteral("limpezaDias"));
    m_cleanupDays->setRange(0, 3650);
    m_cleanupDays->setSpecialValueText(QStringLiteral("nunca"));
    m_cleanupDays->setSuffix(QStringLiteral(" dias"));
    m_cleanupDays->setValue(cur.cleanupDays);
    m_cleanupDays->setToolTip(QStringLiteral("Ao abrir o programa, apaga da biblioteca os exames importados ou recebidos há mais "
                                             "tempo que isso (com as cópias dos arquivos). Pastas e CDs abertos direto não são tocados."));
    lf->addRow(QStringLiteral("Apagar exames da biblioteca com mais de:"), m_cleanupDays);
    connect(browse, &QPushButton::clicked, this, [this]() {
        const QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Pasta da biblioteca"),
                                                            m_library->text().isEmpty() ? m_library->placeholderText()
                                                                                        : m_library->text());
        if (!d.isEmpty())
            m_library->setText(d);
    });
    nl->addWidget(libBox);

    auto* localBox = new QGroupBox(QStringLiteral("Esta estação (recebimento)"));
    auto* nf = new QFormLayout(localBox);
    m_ae = new QLineEdit(cur.localAeTitle);
    m_ae->setMaxLength(16);
    m_port = new QSpinBox;
    m_port->setRange(1, 65535);
    m_port->setValue(cur.localPort);
    m_autoServer = new QCheckBox(QStringLiteral("Ligar o recebimento ao abrir o programa"));
    m_autoServer->setChecked(cur.serverAutoStart);
    nf->addRow(QStringLiteral("AE Title:"), m_ae);
    nf->addRow(QStringLiteral("Porta:"), m_port);
    nf->addRow(m_autoServer);
    nl->addWidget(localBox);

    auto* nodesBox = new QGroupBox(QStringLiteral("PACS e estações remotas"));
    auto* rl = new QVBoxLayout(nodesBox);
    m_nodes = new QTableWidget(0, 6);
    m_nodes->setObjectName(QStringLiteral("tabelaEstacoes"));
    m_nodes->setHorizontalHeaderLabels({QStringLiteral("Nome"), QStringLiteral("AE Title"), QStringLiteral("IP / host"),
                                        QStringLiteral("Porta"), QStringLiteral("C-GET"), QStringLiteral("Formato")});
    m_nodes->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_nodes->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_nodes->setToolTip(QStringLiteral("C-GET: baixa pela mesma conexão, sem precisar cadastrar esta estação no PACS. "
                                       "Desmarcado: C-MOVE (o PACS precisa conhecer o AE, IP e porta desta estação).\n"
                                       "Formato: como as imagens são pedidas no C-GET. Automático oferece sem compressão "
                                       "e comprimido e, se o PACS falhar, tenta de novo sem compressão. Se as imagens "
                                       "falharem, escolha Explicit VR Little Endian (ou Implicit), como em outros "
                                       "visualizadores."));
    rl->addWidget(m_nodes);
    auto* nb = new QHBoxLayout;
    auto* nAdd = new QPushButton(QStringLiteral("Adicionar"));
    auto* nDel = new QPushButton(QStringLiteral("Remover"));
    auto* nTest = new QPushButton(QStringLiteral("Testar conexão (C-ECHO)"));
    nb->addWidget(nAdd);
    nb->addWidget(nDel);
    nb->addStretch();
    nb->addWidget(nTest);
    rl->addLayout(nb);
    m_autoPrior = new QCheckBox(QStringLiteral("Ao abrir um exame, baixar do primeiro PACS da lista o exame anterior do paciente"));
    m_autoPrior->setChecked(cur.autoFetchPrior);
    rl->addWidget(m_autoPrior);
    nl->addWidget(nodesBox);
    for (const DicomNode& d : cur.nodes)
        addNodeRow(d);
    connect(nAdd, &QPushButton::clicked, this, [this]() {
        addNodeRow({QStringLiteral("PACS"), QStringLiteral("PACS"), QStringLiteral("192.168.0.10"), 104, false});
        m_nodes->setCurrentCell(m_nodes->rowCount() - 1, 0);
    });
    connect(nDel, &QPushButton::clicked, this, [this]() {
        if (m_nodes->currentRow() >= 0)
            m_nodes->removeRow(m_nodes->currentRow());
    });
    connect(nTest, &QPushButton::clicked, this, [this]() {
        const int r = m_nodes->currentRow() >= 0 ? m_nodes->currentRow() : 0;
        const std::vector<DicomNode> list = nodes();
        if (r >= int(list.size()))
            return;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString err;
        const bool ok = dicomnet::echo(m_ae->text().trimmed(), list[size_t(r)], &err, 5);
        QApplication::restoreOverrideCursor();
        if (ok)
            QMessageBox::information(this, QStringLiteral("Testar conexão"),
                                     QStringLiteral("%1 respondeu.").arg(list[size_t(r)].name));
        else
            QMessageBox::warning(this, QStringLiteral("Testar conexão"), err);
    });
    tabs->addTab(npage, QStringLiteral("Banco e rede"));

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

void SettingsDialog::addNodeRow(const DicomNode& d)
{
    const int r = m_nodes->rowCount();
    m_nodes->insertRow(r);
    m_nodes->setItem(r, 0, new QTableWidgetItem(d.name));
    m_nodes->setItem(r, 1, new QTableWidgetItem(d.aeTitle));
    m_nodes->setItem(r, 2, new QTableWidgetItem(d.host));
    m_nodes->setItem(r, 3, new QTableWidgetItem(QString::number(d.port)));
    auto* get = new QTableWidgetItem;
    get->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
    get->setCheckState(d.useGet ? Qt::Checked : Qt::Unchecked);
    m_nodes->setItem(r, 4, get);
    auto* fmt = new QComboBox;
    fmt->addItems(dicomnet::transferSyntaxNames());
    fmt->setCurrentIndex(qBound(0, d.transferSyntax, fmt->count() - 1));
    fmt->setToolTip(QStringLiteral("Formato das imagens pedido ao PACS no C-GET"));
    m_nodes->setCellWidget(r, 5, fmt);
}

std::vector<DicomNode> SettingsDialog::nodes() const
{
    std::vector<DicomNode> out;
    for (int r = 0; r < m_nodes->rowCount(); ++r) {
        auto text = [&](int c) { return m_nodes->item(r, c) ? m_nodes->item(r, c)->text().trimmed() : QString(); };
        DicomNode d;
        d.aeTitle = text(1);
        d.host = text(2);
        d.name = text(0).isEmpty() ? d.aeTitle : text(0);
        d.port = text(3).toInt();
        d.useGet = m_nodes->item(r, 4) && m_nodes->item(r, 4)->checkState() == Qt::Checked;
        if (auto* fmt = qobject_cast<QComboBox*>(m_nodes->cellWidget(r, 5)))
            d.transferSyntax = fmt->currentIndex();
        if (!d.aeTitle.isEmpty() && !d.host.isEmpty() && d.port > 0)
            out.push_back(d);
    }
    return out;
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
    AppSettings a = m_base; // preserva o que esta tela não edita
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
    a.autoOrient = m_autoOrient->isChecked();
    a.mprSeparateWindow = m_mprWindow->isChecked();
    a.autoUpdate = m_autoUpdate->isChecked();
    a.syncWindowDefault = m_syncWindow->isChecked();
    a.syncZoomDefault = m_syncZoom->isChecked();
    a.smoothInterpolation = m_smooth->isChecked();
    a.useGpu = m_gpu->isChecked();
    a.showOverlay = m_overlay->isChecked();
    a.magnifierSize = m_magSize->value();
    a.magnifierFactor = m_magFactor->value();
    a.libraryDir = m_library->text().trimmed();
    a.importCopy = m_importCopy->isChecked();
    a.cleanupDays = m_cleanupDays->value();
    a.localAeTitle = m_ae->text().trimmed().isEmpty() ? QStringLiteral("LAUDOVIEWER") : m_ae->text().trimmed();
    a.localPort = m_port->value();
    a.serverAutoStart = m_autoServer->isChecked();
    a.nodes = nodes();
    a.autoFetchPrior = m_autoPrior->isChecked();
    return a;
}
