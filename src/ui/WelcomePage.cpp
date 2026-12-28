#include "WelcomePage.h"

#include <QDir>
#include <QHBoxLayout>
#include <QLocale>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "Icons.h"
#include "core/DicomUtils.h"
#include "core/License.h"
#include "core/Settings.h"

namespace {

QToolButton* actionCard(const QString& icon, const QString& title, const QString& hint, const QString& name)
{
    auto* b = new QToolButton;
    b->setObjectName(name);
    b->setIcon(icons::get(icon));
    b->setIconSize(QSize(30, 30));
    b->setText(title + QLatin1Char('\n') + hint);
    b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);   // cartões de mesma largura (stretch igual)
    b->setMinimumWidth(150);
    b->setMinimumHeight(104);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(QStringLiteral(
        "QToolButton{background:#222327;border:1px solid #33363b;border-radius:10px;color:#e2e4e8;"
        "font-size:13px;padding:10px}"
        "QToolButton:hover{border-color:#ff8c00;background:#2a2620}"
        "QToolButton:pressed{background:#3a2a14}"));
    return b;
}

} // namespace

WelcomePage::WelcomePage(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("telaInicial"));
    setAutoFillBackground(true);
    setStyleSheet(QStringLiteral("#telaInicial{background:#1a1b1e}"));
    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(40, 40, 40, 24);
    auto* col = new QWidget;
    col->setMaximumWidth(1000);
    outer->addStretch(1);
    outer->addWidget(col, 20);
    outer->addStretch(1);
    auto* lay = new QVBoxLayout(col);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(22);

    // cabeçalho
    auto* head = new QHBoxLayout;
    auto* titles = new QVBoxLayout;
    titles->setSpacing(4);
    auto* title = new QLabel(QStringLiteral("Natila Dicom Viewer"));
    title->setStyleSheet(QStringLiteral("font-size:30px;font-weight:700;color:#f2f3f5"));
    auto* sub = new QLabel(QStringLiteral("Abra um exame para começar, ou arraste uma pasta, um CD ou um arquivo .zip "
                                          "para esta janela."));
    sub->setStyleSheet(QStringLiteral("font-size:14px;color:#9a9ea6"));
    sub->setWordWrap(true);
    titles->addWidget(title);
    titles->addWidget(sub);
    head->addLayout(titles, 1);
    auto* right = new QVBoxLayout;
    m_license = new QLabel;
    m_license->setObjectName(QStringLiteral("licencaInicial"));
    m_license->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_back = new QPushButton(QStringLiteral("Voltar ao exame"));
    m_back->setObjectName(QStringLiteral("voltarExame"));
    m_back->setVisible(false);
    right->addWidget(m_license);
    right->addWidget(m_back, 0, Qt::AlignRight);
    head->addLayout(right);
    lay->addLayout(head);

    // ações
    auto* actions = new QHBoxLayout;
    actions->setSpacing(12);
    QToolButton* folder = actionCard(QStringLiteral("open"), QStringLiteral("Abrir pasta"), QStringLiteral("Ctrl+O"),
                                     QStringLiteral("inicioPasta"));
    QToolButton* cd = actionCard(QStringLiteral("prior"), QStringLiteral("Abrir CD/DVD"), QStringLiteral("lê o DICOMDIR"),
                                 QStringLiteral("inicioCd"));
    QToolButton* zip = actionCard(QStringLiteral("open"), QStringLiteral("Abrir .zip"), QStringLiteral("exame compactado"),
                                  QStringLiteral("inicioZip"));
    QToolButton* db = actionCard(QStringLiteral("database"), QStringLiteral("Banco de exames"), QStringLiteral("Ctrl+B"),
                                 QStringLiteral("inicioBanco"));
    QToolButton* pacs = actionCard(QStringLiteral("pacs"), QStringLiteral("Buscar no PACS"), QStringLiteral("Ctrl+Shift+F"),
                                   QStringLiteral("inicioPacs"));
    for (QToolButton* b : {folder, cd, zip, db, pacs})
        actions->addWidget(b, 1);
    lay->addLayout(actions);

    // recentes
    auto* recentBox = new QWidget;
    recentBox->setObjectName(QStringLiteral("caixaRecentes"));
    recentBox->setStyleSheet(QStringLiteral("#caixaRecentes{background:#1e1f23;border:1px solid #2c2e33;border-radius:10px}"));
    auto* rl = new QVBoxLayout(recentBox);
    rl->setContentsMargins(14, 12, 14, 12);
    auto* rh = new QHBoxLayout;
    auto* rt = new QLabel(QStringLiteral("Exames recentes"));
    rt->setStyleSheet(QStringLiteral("font-size:14px;font-weight:600;color:#e8e8e8"));
    rh->addWidget(rt);
    rh->addStretch(1);
    auto* hint = new QLabel(QStringLiteral("Duplo clique abre · botão direito remove"));
    hint->setStyleSheet(QStringLiteral("color:#8a8f98"));
    rh->addWidget(hint);
    m_clear = new QPushButton(QStringLiteral("Limpar lista"));
    m_clear->setObjectName(QStringLiteral("limparRecentes"));
    rh->addWidget(m_clear);
    rl->addLayout(rh);
    m_recent = new QTreeWidget;
    m_recent->setObjectName(QStringLiteral("examesRecentes"));
    m_recent->setColumnCount(5);
    m_recent->setHeaderLabels({QStringLiteral("Paciente"), QStringLiteral("Mod."), QStringLiteral("Descrição"),
                               QStringLiteral("Data"), QStringLiteral("Imagens")});
    m_recent->setRootIsDecorated(false);
    m_recent->setUniformRowHeights(true);
    m_recent->setAlternatingRowColors(false);
    m_recent->setContextMenuPolicy(Qt::CustomContextMenu);
    m_recent->setStyleSheet(QStringLiteral(
        "QTreeWidget{background:transparent;border:0;font-size:13px}"
        "QTreeWidget::item{padding:6px 2px;border-top:1px solid #2c2e33}"
        "QTreeWidget::item:selected{background:#3a2a14;color:#ffd9a8}"));
    m_recent->header()->setStretchLastSection(false);
    m_recent->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_recent->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_recent->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_recent->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_recent->header()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    rl->addWidget(m_recent, 1);
    m_empty = new QLabel(QStringLiteral("Os exames que você abrir aparecem aqui."));
    m_empty->setStyleSheet(QStringLiteral("color:#8a8f98;padding:18px 0"));
    m_empty->setAlignment(Qt::AlignCenter);
    rl->addWidget(m_empty);
    lay->addWidget(recentBox, 1);

    // aviso
    auto* notice = new QLabel(QStringLiteral("⚠  Uso não médico: o Natila Dicom Viewer não é dispositivo médico e não tem registro "
                                             "na ANVISA. Não use para diagnóstico ou laudo."));
    notice->setObjectName(QStringLiteral("avisoInicial"));
    notice->setWordWrap(true);
    notice->setStyleSheet(QStringLiteral("background:#2a2316;color:#e8c58a;border-radius:8px;padding:10px 14px;font-size:12.5px"));
    lay->addWidget(notice);

    connect(folder, &QToolButton::clicked, this, &WelcomePage::openFolderRequested);
    connect(cd, &QToolButton::clicked, this, &WelcomePage::openCdRequested);
    connect(zip, &QToolButton::clicked, this, &WelcomePage::openZipRequested);
    connect(db, &QToolButton::clicked, this, &WelcomePage::databaseRequested);
    connect(pacs, &QToolButton::clicked, this, &WelcomePage::pacsRequested);
    connect(m_back, &QPushButton::clicked, this, &WelcomePage::backRequested);
    connect(m_recent, &QTreeWidget::itemActivated, this, &WelcomePage::activate);
    connect(m_clear, &QPushButton::clicked, this, [this]() {
        recent::clear();
        refresh();
    });
    connect(m_recent, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QTreeWidgetItem* it = m_recent->itemAt(pos);
        if (!it)
            return;
        QMenu menu(this);
        QAction* open = menu.addAction(QStringLiteral("Abrir"));
        QAction* del = menu.addAction(QStringLiteral("Remover da lista"));
        QAction* chosen = menu.exec(m_recent->viewport()->mapToGlobal(pos));
        if (chosen == open)
            activate(it);
        else if (chosen == del) {
            recent::remove(m_recent->indexOfTopLevelItem(it));
            refresh();
        }
    });
    refresh();
}

void WelcomePage::setBackVisible(bool on)
{
    m_back->setVisible(on);
}

void WelcomePage::refresh()
{
    const license::Check c = license::current();
    m_license->setText(c.ok() ? QStringLiteral("Licença válida até %1").arg(license::formatDate(c.info.expires))
                              : QStringLiteral("Sem licença ativa"));
    m_license->setStyleSheet(c.ok() && c.daysLeft > 15 ? QStringLiteral("color:#7fd07f;font-size:12px")
                                                       : QStringLiteral("color:#e0a040;font-size:12px"));

    m_entries = recent::load();
    m_recent->clear();
    const bool hide = appSettings().hidePatientData;
    for (const recent::Entry& e : m_entries) {
        const bool ok = recent::available(e);
        auto* it = new QTreeWidgetItem(m_recent);
        it->setText(0, hide ? QStringLiteral("(dados ocultos)") : e.patientName);
        it->setText(1, e.modalities);
        it->setText(2, e.description);
        it->setText(3, dicomutil::formatDate(e.studyDate));
        it->setText(4, e.images > 0 ? QLocale(QLocale::Portuguese, QLocale::Brazil).toString(e.images) : QString());
        it->setTextAlignment(4, Qt::AlignRight | Qt::AlignVCenter);
        it->setToolTip(0, QDir::toNativeSeparators(e.paths.join(QStringLiteral("\n"))) +
                              (ok ? QString() : QStringLiteral("\n(indisponível: pasta, CD ou arquivo não encontrado)")));
        if (!ok)
            for (int c2 = 0; c2 < 5; ++c2)
                it->setForeground(c2, QColor(110, 114, 120));
    }
    m_recent->setVisible(!m_entries.isEmpty());
    m_empty->setVisible(m_entries.isEmpty());
    m_clear->setEnabled(!m_entries.isEmpty());
}

void WelcomePage::activate(QTreeWidgetItem* item)
{
    const int i = m_recent->indexOfTopLevelItem(item);
    if (i < 0 || i >= m_entries.size())
        return;
    const recent::Entry& e = m_entries[i];
    if (!recent::available(e)) {
        QMessageBox::information(this, QStringLiteral("Exames recentes"),
                                 QStringLiteral("Não foi possível encontrar este exame:\n%1\n\nSe estava num CD ou "
                                                "pendrive, coloque-o de volta e tente de novo.")
                                     .arg(QDir::toNativeSeparators(e.paths.join(QLatin1Char('\n')))));
        return;
    }
    emit openRecentRequested(e.paths);
}
