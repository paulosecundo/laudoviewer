#include "ToolbarDialog.h"
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

static const char* kSeparatorText = "──────── separador ────────";

ToolbarDialog::ToolbarDialog(std::vector<ToolbarItem> catalog, const QStringList& current, const QStringList& defaults,
                             QWidget* parent)
    : QDialog(parent), m_catalog(std::move(catalog)), m_defaults(defaults)
{
    setWindowTitle(QStringLiteral("Personalizar barra de ferramentas"));
    resize(720, 560);
    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(QStringLiteral(
        "Escolha os botões da barra, as abas e a ordem. Cada \"Aba\" começa uma aba nova da barra; os separadores "
        "dividem os grupos dentro da aba. Arraste ou use os botões; duplo clique move o item (numa aba, renomeia).")));

    auto* lists = new QHBoxLayout;
    auto* left = new QVBoxLayout;
    left->addWidget(new QLabel(QStringLiteral("<b>Comandos disponíveis</b>")));
    auto* filter = new QLineEdit;
    filter->setPlaceholderText(QStringLiteral("Procurar..."));
    filter->setClearButtonEnabled(true);
    left->addWidget(filter);
    m_available = new QListWidget;
    m_available->setObjectName(QStringLiteral("disponiveis"));
    m_available->setIconSize(QSize(22, 22));
    m_available->setSelectionMode(QAbstractItemView::ExtendedSelection);
    left->addWidget(m_available);
    lists->addLayout(left, 1);

    auto* mid = new QVBoxLayout;
    mid->addStretch();
    auto* addBtn = new QPushButton(QStringLiteral("Adicionar →"));
    auto* removeBtn = new QPushButton(QStringLiteral("← Remover"));
    auto* sepBtn = new QPushButton(QStringLiteral("Separador"));
    auto* tabBtn = new QPushButton(QStringLiteral("Nova aba..."));
    tabBtn->setObjectName(QStringLiteral("novaAba"));
    auto* upBtn = new QPushButton(QStringLiteral("↑ Subir"));
    auto* downBtn = new QPushButton(QStringLiteral("↓ Descer"));
    for (QPushButton* b : {addBtn, removeBtn, sepBtn, tabBtn, upBtn, downBtn})
        mid->addWidget(b);
    mid->addStretch();
    lists->addLayout(mid);

    auto* right = new QVBoxLayout;
    right->addWidget(new QLabel(QStringLiteral("<b>Na barra (da esquerda para a direita)</b>")));
    m_bar = new QListWidget;
    m_bar->setObjectName(QStringLiteral("naBarra"));
    m_bar->setIconSize(QSize(22, 22));
    m_bar->setDragDropMode(QAbstractItemView::InternalMove);
    m_bar->setSelectionMode(QAbstractItemView::SingleSelection);
    right->addWidget(m_bar);
    lists->addLayout(right, 1);
    root->addLayout(lists, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults);
    buttons->button(QDialogButtonBox::RestoreDefaults)->setText(QStringLiteral("Restaurar padrão"));
    root->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, &ToolbarDialog::restoreDefaults);
    auto addSelected = [this]() {
        for (QListWidgetItem* it : m_available->selectedItems())
            addItem(it->data(Qt::UserRole).toString());
    };
    auto removeSelected = [this]() {
        if (QListWidgetItem* it = m_bar->currentItem())
            removeItem(it->data(Qt::UserRole).toString());
    };
    connect(addBtn, &QPushButton::clicked, this, addSelected);
    connect(m_available, &QListWidget::itemDoubleClicked, this, addSelected);
    connect(removeBtn, &QPushButton::clicked, this, removeSelected);
    connect(m_bar, &QListWidget::itemDoubleClicked, this, [this, removeSelected](QListWidgetItem* it) {
        const QString id = it->data(Qt::UserRole).toString();
        if (!id.startsWith(QLatin1Char('#'))) {
            removeSelected();
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("Renomear aba"), QStringLiteral("Nome da aba:"),
                                                   QLineEdit::Normal, id.mid(1), &ok).trimmed();
        if (ok && !name.isEmpty())
            renameTab(id.mid(1), name);
    });
    connect(tabBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("Nova aba"), QStringLiteral("Nome da aba:"),
                                                   QLineEdit::Normal, QString(), &ok).trimmed();
        if (ok && !name.isEmpty())
            addTab(name);
    });
    connect(sepBtn, &QPushButton::clicked, this, &ToolbarDialog::addSeparator);
    auto move = [this](int delta) {
        const int row = m_bar->currentRow();
        const int to = row + delta;
        if (row < 0 || to < 0 || to >= m_bar->count())
            return;
        QListWidgetItem* it = m_bar->takeItem(row);
        m_bar->insertItem(to, it);
        m_bar->setCurrentRow(to);
    };
    connect(upBtn, &QPushButton::clicked, this, [move]() { move(-1); });
    connect(downBtn, &QPushButton::clicked, this, [move]() { move(+1); });
    connect(filter, &QLineEdit::textChanged, this, [this](const QString& text) {
        for (int i = 0; i < m_available->count(); ++i)
            m_available->item(i)->setHidden(!text.isEmpty() && !m_available->item(i)->text().contains(text, Qt::CaseInsensitive));
    });
    fill(current.isEmpty() ? defaults : current);
}

QListWidgetItem* ToolbarDialog::makeItem(const QString& id) const
{
    if (id.startsWith(QLatin1Char('#'))) {
        auto* it = new QListWidgetItem(QStringLiteral("▼ Aba: %1").arg(id.mid(1)));
        it->setData(Qt::UserRole, id);
        QFont f = it->font();
        f.setBold(true);
        it->setFont(f);
        it->setBackground(QColor(60, 80, 110));
        it->setForeground(QColor(235, 240, 250));
        return it;
    }
    if (id == QLatin1String("|")) {
        auto* it = new QListWidgetItem(QString::fromUtf8(kSeparatorText));
        it->setData(Qt::UserRole, id);
        it->setForeground(QColor(150, 150, 150));
        return it;
    }
    for (const ToolbarItem& c : m_catalog)
        if (c.id == id) {
            auto* it = new QListWidgetItem(c.icon, c.text);
            it->setData(Qt::UserRole, id);
            return it;
        }
    return nullptr;
}

void ToolbarDialog::fill(const QStringList& ids)
{
    m_bar->clear();
    for (const QString& id : ids)
        if (QListWidgetItem* it = makeItem(id))
            m_bar->addItem(it);
    refreshAvailable();
}

void ToolbarDialog::refreshAvailable()
{
    const QStringList used = items();
    m_available->clear();
    for (const ToolbarItem& c : m_catalog)
        if (!used.contains(c.id)) {
            auto* it = new QListWidgetItem(c.icon, c.text);
            it->setData(Qt::UserRole, c.id);
            m_available->addItem(it);
        }
}

QStringList ToolbarDialog::items() const
{
    QStringList out;
    for (int i = 0; i < m_bar->count(); ++i)
        out << m_bar->item(i)->data(Qt::UserRole).toString();
    return out;
}

int ToolbarDialog::rowOf(const QString& id) const
{
    for (int i = 0; i < m_bar->count(); ++i)
        if (m_bar->item(i)->data(Qt::UserRole).toString() == id)
            return i;
    return -1;
}

bool ToolbarDialog::addItem(const QString& id)
{
    if (rowOf(id) >= 0)
        return false;
    QListWidgetItem* it = makeItem(id);
    if (!it)
        return false;
    const int at = m_bar->currentRow() >= 0 ? m_bar->currentRow() + 1 : m_bar->count();
    m_bar->insertItem(at, it);
    m_bar->setCurrentRow(at);
    refreshAvailable();
    return true;
}

bool ToolbarDialog::removeItem(const QString& id)
{
    const int row = m_bar->currentItem() && m_bar->currentItem()->data(Qt::UserRole).toString() == id ? m_bar->currentRow()
                                                                                                       : rowOf(id);
    if (row < 0)
        return false;
    delete m_bar->takeItem(row);
    refreshAvailable();
    return true;
}

bool ToolbarDialog::moveItem(const QString& id, int delta)
{
    const int row = rowOf(id), to = row + delta;
    if (row < 0 || to < 0 || to >= m_bar->count())
        return false;
    QListWidgetItem* it = m_bar->takeItem(row);
    m_bar->insertItem(to, it);
    m_bar->setCurrentRow(to);
    return true;
}

void ToolbarDialog::addSeparator()
{
    const int at = m_bar->currentRow() >= 0 ? m_bar->currentRow() + 1 : m_bar->count();
    m_bar->insertItem(at, makeItem(QStringLiteral("|")));
    m_bar->setCurrentRow(at);
}

void ToolbarDialog::restoreDefaults()
{
    fill(m_defaults);
}

bool ToolbarDialog::addTab(const QString& name)
{
    const QString id = QLatin1Char('#') + name.trimmed();
    if (name.trimmed().isEmpty() || rowOf(id) >= 0)
        return false;
    const int at = m_bar->currentRow() >= 0 ? m_bar->currentRow() + 1 : m_bar->count();
    m_bar->insertItem(at, makeItem(id));
    m_bar->setCurrentRow(at);
    return true;
}

bool ToolbarDialog::renameTab(const QString& from, const QString& to)
{
    const int row = rowOf(QLatin1Char('#') + from);
    if (row < 0 || to.trimmed().isEmpty() || rowOf(QLatin1Char('#') + to.trimmed()) >= 0)
        return false;
    delete m_bar->takeItem(row);
    m_bar->insertItem(row, makeItem(QLatin1Char('#') + to.trimmed()));
    m_bar->setCurrentRow(row);
    return true;
}
