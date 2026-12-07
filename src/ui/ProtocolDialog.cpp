#include "ProtocolDialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

static const QStringList kPlanes = {QString(), QStringLiteral("axial"), QStringLiteral("coronal"), QStringLiteral("sagital")};
static const QStringList kPlaneLabels = {QStringLiteral("qualquer"), QStringLiteral("axial"), QStringLiteral("coronal"),
                                         QStringLiteral("sagital")};

ProtocolDialog::ProtocolDialog(std::vector<ViewProtocol> list, std::function<ViewProtocol()> fromScreen, QWidget* parent)
    : QDialog(parent), m_list(std::move(list)), m_fromScreen(std::move(fromScreen))
{
    setWindowTitle(QStringLiteral("Protocolos de visualização"));
    resize(900, 600);
    auto* root = new QVBoxLayout(this);
    auto* help = new QLabel(QStringLiteral(
        "Ao abrir um exame, o protocolo que combina com ele (modalidade e termos na descrição do estudo ou na região) "
        "escolhe o layout e a série de cada quadro. Termos separados por ponto e vírgula; basta um aparecer; "
        "acentos e maiúsculas não importam."));
    help->setWordWrap(true);
    root->addWidget(help);

    auto* body = new QHBoxLayout;
    auto* left = new QVBoxLayout;
    m_names = new QListWidget;
    m_names->setObjectName(QStringLiteral("listaProtocolos"));
    left->addWidget(m_names, 1);
    auto* add = new QPushButton(QStringLiteral("Novo"));
    auto* fromScreenBtn = new QPushButton(QStringLiteral("Criar a partir da tela"));
    fromScreenBtn->setToolTip(QStringLiteral("Usa o layout atual e as séries de cada quadro do exame aberto"));
    fromScreenBtn->setEnabled(bool(m_fromScreen));
    auto* dup = new QPushButton(QStringLiteral("Duplicar"));
    auto* del = new QPushButton(QStringLiteral("Apagar"));
    auto* up = new QPushButton(QStringLiteral("↑"));
    auto* down = new QPushButton(QStringLiteral("↓"));
    up->setToolTip(QStringLiteral("Em empate, vale o protocolo de cima"));
    auto* btns = new QGridLayout;
    btns->addWidget(add, 0, 0);
    btns->addWidget(dup, 0, 1);
    btns->addWidget(fromScreenBtn, 1, 0, 1, 2);
    btns->addWidget(del, 2, 0);
    auto* updown = new QHBoxLayout;
    updown->addWidget(up);
    updown->addWidget(down);
    btns->addLayout(updown, 2, 1);
    left->addLayout(btns);
    body->addLayout(left, 1);

    auto* right = new QVBoxLayout;
    auto* form = new QFormLayout;
    m_name = new QLineEdit;
    m_modality = new QComboBox;
    m_modality->setEditable(true);
    m_modality->addItems({QString(), QStringLiteral("CT"), QStringLiteral("MR"), QStringLiteral("CR"), QStringLiteral("DX"),
                          QStringLiteral("US"), QStringLiteral("MG"), QStringLiteral("PT"), QStringLiteral("NM"),
                          QStringLiteral("XA")});
    m_modality->setToolTip(QStringLiteral("Vazio = qualquer modalidade"));
    m_studyTerms = new QLineEdit;
    m_studyTerms->setPlaceholderText(QStringLiteral("ex.: cranio; encefalo; brain"));
    auto* layoutRow = new QHBoxLayout;
    m_rows = new QSpinBox;
    m_rows->setRange(1, 6);
    m_cols = new QSpinBox;
    m_cols->setRange(1, 8);
    layoutRow->addWidget(m_rows);
    layoutRow->addWidget(new QLabel(QStringLiteral("linhas ×")));
    layoutRow->addWidget(m_cols);
    layoutRow->addWidget(new QLabel(QStringLiteral("colunas")));
    layoutRow->addStretch();
    m_fillRest = new QCheckBox(QStringLiteral("Quadros sem série encontrada recebem as outras séries do exame"));
    m_autoApply = new QCheckBox(QStringLiteral("Aplicar sozinho ao abrir exames deste tipo (desmarcado: só pelo menu)"));
    m_autoApply->setObjectName(QStringLiteral("aplicarSozinho"));
    form->addRow(QStringLiteral("Nome:"), m_name);
    form->addRow(QStringLiteral("Modalidade:"), m_modality);
    form->addRow(QStringLiteral("Termos do exame:"), m_studyTerms);
    form->addRow(QStringLiteral("Layout:"), layoutRow);
    form->addRow(QString(), m_fillRest);
    form->addRow(QString(), m_autoApply);
    right->addLayout(form);
    m_table = new QTableWidget(0, 3);
    m_table->setObjectName(QStringLiteral("quadros"));
    m_table->setHorizontalHeaderLabels({QStringLiteral("Série contém (termos)"), QStringLiteral("Plano"),
                                        QStringLiteral("Reconstrução / janela")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    right->addWidget(new QLabel(QStringLiteral("<b>Quadros</b> (em ordem de leitura: da esquerda para a direita, de cima para baixo)")));
    right->addWidget(m_table, 1);
    body->addLayout(right, 2);
    root->addLayout(body, 1);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    root->addWidget(box);
    connect(box, &QDialogButtonBox::accepted, this, [this]() {
        store();
        accept();
    });
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_names, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_loading)
            return;
        store();
        load(row);
    });
    connect(add, &QPushButton::clicked, this, [this]() {
        ViewProtocol p;
        p.name = QStringLiteral("Novo protocolo");
        p.rows = 1;
        p.cols = 2;
        p.cells.resize(2);
        addProtocol(p);
    });
    connect(fromScreenBtn, &QPushButton::clicked, this, [this]() {
        if (m_fromScreen)
            addProtocol(m_fromScreen());
    });
    connect(dup, &QPushButton::clicked, this, [this]() {
        store();
        if (m_current < 0)
            return;
        ViewProtocol p = m_list[size_t(m_current)];
        p.name += QStringLiteral(" (cópia)");
        addProtocol(p);
    });
    connect(del, &QPushButton::clicked, this, &ProtocolDialog::removeCurrent);
    auto move = [this](int delta) {
        store();
        const int to = m_current + delta;
        if (m_current < 0 || to < 0 || to >= int(m_list.size()))
            return;
        std::swap(m_list[size_t(m_current)], m_list[size_t(to)]);
        m_current = to;
        refreshList();
    };
    connect(up, &QPushButton::clicked, this, [move]() { move(-1); });
    connect(down, &QPushButton::clicked, this, [move]() { move(+1); });
    auto relayout = [this]() {
        if (m_loading || m_current < 0)
            return;
        store();
        ViewProtocol& p = m_list[size_t(m_current)];
        p.rows = m_rows->value();
        p.cols = m_cols->value();
        p.cells.resize(size_t(p.rows * p.cols));
        rebuildTable();
    };
    connect(m_rows, &QSpinBox::valueChanged, this, relayout);
    connect(m_cols, &QSpinBox::valueChanged, this, relayout);
    connect(m_name, &QLineEdit::textEdited, this, [this](const QString& t) {
        if (m_current >= 0 && m_names->item(m_current))
            m_names->item(m_current)->setText(t);
    });
    refreshList();
}

void ProtocolDialog::refreshList()
{
    m_loading = true;
    m_names->clear();
    for (const ViewProtocol& p : m_list) {
        QString label = p.name;
        if (!p.modality.isEmpty())
            label += QStringLiteral("  [%1]").arg(p.modality);
        m_names->addItem(p.name);
        m_names->item(m_names->count() - 1)->setToolTip(label);
    }
    m_loading = false;
    if (m_list.empty()) {
        m_current = -1;
        load(-1);
    } else {
        const int row = std::clamp(m_current, 0, int(m_list.size()) - 1);
        m_loading = true;   // sem gravar os campos (ainda do item anterior) no item novo
        m_names->setCurrentRow(row);
        m_loading = false;
        load(row);
    }
}

void ProtocolDialog::load(int index)
{
    m_current = index;
    m_loading = true;
    const bool ok = index >= 0 && index < int(m_list.size());
    for (QWidget* w : std::initializer_list<QWidget*>{m_name, m_modality, m_studyTerms, m_rows, m_cols, m_fillRest, m_autoApply, m_table})
        w->setEnabled(ok);
    if (ok) {
        const ViewProtocol& p = m_list[size_t(index)];
        m_name->setText(p.name);
        m_modality->setCurrentText(p.modality);
        m_studyTerms->setText(p.studyTerms);
        m_rows->setValue(p.rows);
        m_cols->setValue(p.cols);
        m_fillRest->setChecked(p.fillRest);
        m_autoApply->setChecked(p.autoApply);
    }
    m_loading = false;
    rebuildTable();
}

void ProtocolDialog::rebuildTable()
{
    m_loading = true;
    m_table->setRowCount(0);
    if (m_current >= 0) {
        const ViewProtocol& p = m_list[size_t(m_current)];
        m_table->setRowCount(p.rows * p.cols);
        QStringList labels;
        for (int i = 0; i < p.rows * p.cols; ++i) {
            const ProtocolSlot s = i < int(p.cells.size()) ? p.cells[size_t(i)] : ProtocolSlot{};
            labels << QStringLiteral("Quadro %1 (L%2 C%3)").arg(i + 1).arg(i / p.cols + 1).arg(i % p.cols + 1);
            m_table->setItem(i, 0, new QTableWidgetItem(s.seriesTerms));
            auto* combo = new QComboBox;
            combo->addItems(kPlaneLabels);
            combo->setCurrentIndex(std::max(0, int(kPlanes.indexOf(s.plane))));
            m_table->setCellWidget(i, 1, combo);
            // gravado pela tela (Salvar a tela como protocolo): só leitura aqui
            QStringList extra;
            if (s.repeatOf >= 0)
                extra << QStringLiteral("mesma série do quadro %1").arg(s.repeatOf + 1);
            if (!protocol::describeExtras(s).isEmpty())
                extra << protocol::describeExtras(s);
            auto* info = new QTableWidgetItem(extra.join(QStringLiteral("; ")));
            info->setFlags(info->flags() & ~Qt::ItemIsEditable);
            m_table->setItem(i, 2, info);
        }
        m_table->setVerticalHeaderLabels(labels);
    }
    m_loading = false;
}

void ProtocolDialog::store()
{
    if (m_current < 0 || m_current >= int(m_list.size()))
        return;
    ViewProtocol& p = m_list[size_t(m_current)];
    p.name = m_name->text().trimmed().isEmpty() ? QStringLiteral("Sem nome") : m_name->text().trimmed();
    p.modality = m_modality->currentText().trimmed().toUpper();
    p.studyTerms = m_studyTerms->text().trimmed();
    p.rows = m_rows->value();
    p.cols = m_cols->value();
    p.fillRest = m_fillRest->isChecked();
    p.autoApply = m_autoApply->isChecked();
    p.cells.resize(size_t(p.rows * p.cols));
    for (int i = 0; i < m_table->rowCount() && i < int(p.cells.size()); ++i) {
        p.cells[size_t(i)].seriesTerms = m_table->item(i, 0) ? m_table->item(i, 0)->text().trimmed() : QString();
        auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(i, 1));
        p.cells[size_t(i)].plane = combo ? kPlanes.value(combo->currentIndex()) : QString();
    }
}

std::vector<ViewProtocol> ProtocolDialog::protocols()
{
    store();
    return m_list;
}

int ProtocolDialog::current() const
{
    return m_current;
}

void ProtocolDialog::select(int index)
{
    store();
    m_names->setCurrentRow(index);
}

void ProtocolDialog::addProtocol(const ViewProtocol& p)
{
    store();
    m_list.push_back(p);
    m_list.back().cells.resize(size_t(std::max(1, p.rows) * std::max(1, p.cols)));
    m_current = int(m_list.size()) - 1;
    refreshList();
}

void ProtocolDialog::removeCurrent()
{
    if (m_current < 0)
        return;
    m_list.erase(m_list.begin() + m_current);
    m_current = std::min(m_current, int(m_list.size()) - 1);
    refreshList();
}

void ProtocolDialog::setLayout(int rows, int cols)
{
    m_rows->setValue(rows);
    m_cols->setValue(cols);
}

void ProtocolDialog::setSlot(int index, const QString& terms, const QString& plane)
{
    if (index < 0 || index >= m_table->rowCount())
        return;
    m_table->item(index, 0)->setText(terms);
    if (auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(index, 1)))
        combo->setCurrentIndex(std::max(0, int(kPlanes.indexOf(plane))));
}

void ProtocolDialog::setHeader(const QString& name, const QString& modality, const QString& studyTerms)
{
    m_name->setText(name);
    m_modality->setCurrentText(modality);
    m_studyTerms->setText(studyTerms);
}
