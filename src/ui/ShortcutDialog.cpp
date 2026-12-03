#include "ShortcutDialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <map>

namespace {
// Só a primeira tecla (o editor do Qt aceita sequências de até 4 teclas)
QKeySequence firstKey(const QKeySequence& k)
{
    return k.isEmpty() ? QKeySequence() : QKeySequence(k[0]);
}
} // namespace

ShortcutDialog::ShortcutDialog(const std::vector<ShortcutEntry>& entries, QWidget* parent)
    : QDialog(parent), m_entries(entries)
{
    setWindowTitle(QStringLiteral("Atalhos de teclado"));
    resize(640, 620);
    auto* lay = new QVBoxLayout(this);

    auto* help = new QLabel(QStringLiteral(
        "Clique no atalho e pressione a nova tecla (ex.: G, Ctrl+D, F5). O botão ✕ deixa o comando sem atalho. "
        "Teclas fixas da imagem: setas, Page Up/Down, Home/End, 0–9 (janelas de TC), I, R, H, V, vírgula, ponto, "
        "Espaço, +, −, Esc e Delete; um atalho escolhido aqui tem prioridade sobre elas."));
    help->setWordWrap(true);
    lay->addWidget(help);

    m_search = new QLineEdit;
    m_search->setPlaceholderText(QStringLiteral("Procurar comando..."));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, &ShortcutDialog::filter);
    lay->addWidget(m_search);

    m_table = new QTableWidget(int(m_entries.size()), 4);
    m_table->setHorizontalHeaderLabels({QStringLiteral("Menu"), QStringLiteral("Comando"), QStringLiteral("Atalho"),
                                        QString()});
    m_table->verticalHeader()->hide();
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->setColumnWidth(2, 150);
    for (int r = 0; r < int(m_entries.size()); ++r) {
        const ShortcutEntry& e = m_entries[size_t(r)];
        m_table->setItem(r, 0, new QTableWidgetItem(e.group));
        auto* name = new QTableWidgetItem(e.label);
        name->setToolTip(e.defaultKey.isEmpty() ? QStringLiteral("Sem atalho padrão")
                                                : QStringLiteral("Padrão: ") + e.defaultKey.toString(QKeySequence::NativeText));
        m_table->setItem(r, 1, name);
        auto* edit = new QKeySequenceEdit(e.key);
        if (auto* line = edit->findChild<QLineEdit*>())   // o texto padrão do Qt vem em inglês
            line->setPlaceholderText(QStringLiteral("sem atalho"));
        m_editors.push_back(edit);
        m_table->setCellWidget(r, 2, edit);
        connect(edit, &QKeySequenceEdit::editingFinished, this, [this, r]() {
            QKeySequenceEdit* ed = m_editors[size_t(r)];
            const QKeySequence k = firstKey(ed->keySequence());
            if (k != ed->keySequence())
                ed->setKeySequence(k);
            m_entries[size_t(r)].key = k;
            refreshConflicts();
        });
        auto* clear = new QToolButton;
        clear->setText(QStringLiteral("✕"));
        clear->setToolTip(QStringLiteral("Sem atalho"));
        connect(clear, &QToolButton::clicked, this, [this, r]() { setKey(m_entries[size_t(r)].id, QKeySequence()); });
        m_table->setCellWidget(r, 3, clear);
    }
    lay->addWidget(m_table, 1);

    m_conflictLabel = new QLabel;
    m_conflictLabel->setWordWrap(true);
    m_conflictLabel->setStyleSheet(QStringLiteral("color: #ff7070;"));
    lay->addWidget(m_conflictLabel);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Salvar"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancelar"));
    QPushButton* defaults = buttons->addButton(QStringLiteral("Restaurar padrões"), QDialogButtonBox::ResetRole);
    connect(defaults, &QPushButton::clicked, this, &ShortcutDialog::restoreDefaults);
    connect(buttons, &QDialogButtonBox::accepted, this, &ShortcutDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);
    refreshConflicts();
}

bool ShortcutDialog::setKey(const QString& id, const QKeySequence& key)
{
    for (size_t i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].id == id) {
            m_entries[i].key = firstKey(key);
            m_editors[i]->setKeySequence(m_entries[i].key);
            refreshConflicts();
            return true;
        }
    return false;
}

QKeySequence ShortcutDialog::key(const QString& id) const
{
    for (const ShortcutEntry& e : m_entries)
        if (e.id == id)
            return e.key;
    return {};
}

void ShortcutDialog::restoreDefaults()
{
    for (size_t i = 0; i < m_entries.size(); ++i) {
        m_entries[i].key = m_entries[i].defaultKey;
        m_editors[i]->setKeySequence(m_entries[i].key);
    }
    refreshConflicts();
}

std::map<QString, QString> ShortcutDialog::overrides() const
{
    std::map<QString, QString> out;
    for (const ShortcutEntry& e : m_entries)
        if (e.key != e.defaultKey)
            out[e.id] = e.key.toString(QKeySequence::PortableText);
    return out;
}

QStringList ShortcutDialog::conflicts() const
{
    std::map<QString, QStringList> byKey;
    for (const ShortcutEntry& e : m_entries)
        if (!e.key.isEmpty())
            byKey[e.key.toString(QKeySequence::NativeText)] << e.label;
    QStringList out;
    for (const auto& kv : byKey)
        if (kv.second.size() > 1)
            out << kv.first + QStringLiteral(": ") + kv.second.join(QStringLiteral(", "));
    return out;
}

void ShortcutDialog::refreshConflicts()
{
    std::map<QString, int> count;
    for (const ShortcutEntry& e : m_entries)
        if (!e.key.isEmpty())
            ++count[e.key.toString(QKeySequence::PortableText)];
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const bool dup = !m_entries[i].key.isEmpty() && count[m_entries[i].key.toString(QKeySequence::PortableText)] > 1;
        m_table->item(int(i), 1)->setForeground(dup ? QColor(255, 112, 112) : palette().color(QPalette::Text));
    }
    const QStringList c = conflicts();
    m_conflictLabel->setText(c.isEmpty() ? QString() : QStringLiteral("Atalhos repetidos: ") + c.join(QStringLiteral("; ")));
}

void ShortcutDialog::filter(const QString& text)
{
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const bool match = text.isEmpty() || m_table->item(r, 1)->text().contains(text, Qt::CaseInsensitive)
                           || m_table->item(r, 0)->text().contains(text, Qt::CaseInsensitive);
        m_table->setRowHidden(r, !match);
    }
}

void ShortcutDialog::accept()
{
    // O editor pode estar com uma tecla ainda não confirmada
    for (size_t i = 0; i < m_entries.size(); ++i)
        m_entries[i].key = firstKey(m_editors[i]->keySequence());
    refreshConflicts();
    const QStringList c = conflicts();
    if (!c.isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("Há atalhos repetidos. Troque um deles antes de salvar:\n\n") + c.join(QLatin1Char('\n')));
        return;
    }
    QDialog::accept();
}
