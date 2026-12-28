#include "ReportEditor.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

namespace {

QString draftsDir()
{
    const QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/laudos");
    QDir().mkpath(d);
    return d;
}

QString draftBase(const QString& studyUid)
{
    return draftsDir() + QLatin1Char('/') +
           QString::fromLatin1(QCryptographicHash::hash(studyUid.toUtf8(), QCryptographicHash::Sha1).toHex().left(20));
}

QString setting(const char* key)
{
    return QSettings().value(QLatin1String("laudo/") + QLatin1String(key)).toString();
}

} // namespace

ReportEditor::ReportEditor(QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("laudo"));
    setWindowTitle(QStringLiteral("Laudo"));
    setWindowFlag(Qt::WindowMaximizeButtonHint, true);
    resize(820, 860);
    auto* lay = new QVBoxLayout(this);

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel(QStringLiteral("Modelo:")));
    m_templates = new QComboBox;
    m_templates->setObjectName(QStringLiteral("modeloLaudo"));
    m_templates->setMinimumWidth(220);
    top->addWidget(m_templates, 1);
    auto* apply = new QPushButton(QStringLiteral("Aplicar modelo"));
    apply->setObjectName(QStringLiteral("aplicarModelo"));
    auto* editT = new QPushButton(QStringLiteral("Modelos..."));
    auto* editM = new QPushButton(QStringLiteral("Macros..."));
    auto* head = new QPushButton(QStringLiteral("Cabeçalho e assinatura..."));
    for (QPushButton* b : {apply, editT, editM, head})
        top->addWidget(b);
    lay->addLayout(top);

    auto* tb = new QToolBar;
    tb->setIconSize(QSize(16, 16));
    auto fmt = [this](const QString& text, const QString& key, const std::function<void(QTextCharFormat&, bool)>& set,
                      const std::function<bool(const QTextCharFormat&)>& get) {
        auto* a = new QAction(text, this);
        a->setShortcut(QKeySequence(key));
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        a->setToolTip(QStringLiteral("%1 (%2)").arg(text, key));
        connect(a, &QAction::triggered, this, [this, set, get]() {
            QTextCharFormat f;
            set(f, !get(m_edit->currentCharFormat()));
            m_edit->mergeCurrentCharFormat(f);
        });
        addAction(a);
        return a;
    };
    QAction* bold = fmt(QStringLiteral("Negrito"), QStringLiteral("Ctrl+B"),
                        [](QTextCharFormat& f, bool on) { f.setFontWeight(on ? QFont::Bold : QFont::Normal); },
                        [](const QTextCharFormat& f) { return f.fontWeight() >= QFont::DemiBold; });
    QAction* italic = fmt(QStringLiteral("Itálico"), QStringLiteral("Ctrl+I"),
                          [](QTextCharFormat& f, bool on) { f.setFontItalic(on); },
                          [](const QTextCharFormat& f) { return f.fontItalic(); });
    QAction* under = fmt(QStringLiteral("Sublinhado"), QStringLiteral("Ctrl+U"),
                         [](QTextCharFormat& f, bool on) { f.setFontUnderline(on); },
                         [](const QTextCharFormat& f) { return f.fontUnderline(); });
    tb->addAction(bold);
    tb->addAction(italic);
    tb->addAction(under);
    tb->addSeparator();
    QAction* center = tb->addAction(QStringLiteral("Centralizar"), this, [this]() {
        m_edit->setAlignment(m_edit->alignment() & Qt::AlignHCenter ? Qt::AlignLeft : Qt::AlignHCenter);
    });
    center->setToolTip(QStringLiteral("Centralizar o parágrafo (de novo volta à esquerda)"));
    tb->addSeparator();
    QAction* meas = tb->addAction(QStringLiteral("Inserir medidas"), this, &ReportEditor::insertMeasurements);
    meas->setObjectName(QStringLiteral("inserirMedidas"));
    QAction* keys = tb->addAction(QStringLiteral("Inserir imagens-chave"), this, &ReportEditor::insertKeyImages);
    keys->setObjectName(QStringLiteral("inserirImagens"));
    lay->addWidget(tb);

    m_edit = new QTextEdit;
    m_edit->setObjectName(QStringLiteral("textoDoLaudo"));
    m_edit->setAcceptRichText(true);
    QFont f = m_edit->font();
    f.setPointSizeF(11);
    m_edit->document()->setDefaultFont(f);
    m_edit->setStyleSheet(QStringLiteral("QTextEdit{background:#fbfbf8;color:#1a1a1a;padding:18px}"));
    m_edit->installEventFilter(this);
    lay->addWidget(m_edit, 1);

    m_status = new QLabel;
    m_status->setStyleSheet(QStringLiteral("color:#9a9ea6"));
    m_status->setText(QStringLiteral("Macros: digite @chave e espaço (ex.: @normal). Campos dos modelos: ") +
                      report::fieldNames().join(QStringLiteral(" ")));
    m_status->setWordWrap(true);
    lay->addWidget(m_status);

    auto* bottom = new QHBoxLayout;
    auto* copy = new QPushButton(QStringLiteral("Copiar texto"));
    auto* pdf = new QPushButton(QStringLiteral("Exportar PDF..."));
    pdf->setObjectName(QStringLiteral("exportarPdf"));
    auto* docx = new QPushButton(QStringLiteral("Exportar Word (.docx)..."));
    docx->setObjectName(QStringLiteral("exportarDocx"));
    auto* close = new QPushButton(QStringLiteral("Fechar"));
    bottom->addWidget(copy);
    bottom->addStretch(1);
    bottom->addWidget(pdf);
    bottom->addWidget(docx);
    bottom->addWidget(close);
    lay->addLayout(bottom);

    connect(apply, &QPushButton::clicked, this, [this]() { applyTemplate(m_templates->currentIndex()); });
    connect(editT, &QPushButton::clicked, this, &ReportEditor::editTemplates);
    connect(editM, &QPushButton::clicked, this, &ReportEditor::editMacros);
    connect(head, &QPushButton::clicked, this, [this]() {
        QDialog d(this);
        d.setWindowTitle(QStringLiteral("Cabeçalho e assinatura"));
        auto* fl = new QFormLayout(&d);
        auto* inst = new QLineEdit(setting("instituicao"));
        inst->setPlaceholderText(QStringLiteral("Vazio: usa a instituição do exame"));
        auto* extra = new QLineEdit(setting("cabecalhoExtra"));
        extra->setPlaceholderText(QStringLiteral("Endereço, telefone..."));
        auto* doc = new QLineEdit(setting("medico"));
        doc->setPlaceholderText(QStringLiteral("Nome e CRM (campo {medico} dos modelos)"));
        fl->addRow(QStringLiteral("Clínica:"), inst);
        fl->addRow(QStringLiteral("Linha extra:"), extra);
        fl->addRow(QStringLiteral("Médico:"), doc);
        auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        fl->addRow(bb);
        connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        if (d.exec() == QDialog::Accepted) {
            QSettings s;
            s.setValue(QStringLiteral("laudo/instituicao"), inst->text().trimmed());
            s.setValue(QStringLiteral("laudo/cabecalhoExtra"), extra->text().trimmed());
            s.setValue(QStringLiteral("laudo/medico"), doc->text().trimmed());
            m_ctx.physician = doc->text().trimmed();
        }
    });
    connect(copy, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(m_edit->toPlainText()); });
    connect(pdf, &QPushButton::clicked, this, [this]() { exportWithDialog(true); });
    connect(docx, &QPushButton::clicked, this, [this]() { exportWithDialog(false); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    // rascunho guardado alguns segundos depois de cada mudança
    auto* autosave = new QTimer(this);
    autosave->setSingleShot(true);
    autosave->setInterval(1500);
    connect(autosave, &QTimer::timeout, this, &ReportEditor::saveDraft);
    connect(m_edit, &QTextEdit::textChanged, autosave, qOverload<>(&QTimer::start));

    m_macros = report::loadMacros();
    reloadTemplates();
}

void ReportEditor::reloadTemplates()
{
    const QString cur = m_templates->currentText();
    m_list = report::loadTemplates();
    m_templates->clear();
    for (const report::Template& t : m_list)
        m_templates->addItem(t.name);
    const int i = m_templates->findText(cur);
    if (i >= 0)
        m_templates->setCurrentIndex(i);
}

void ReportEditor::setStudy(const QString& studyUid, const report::Context& ctx)
{
    if (!m_studyUid.isEmpty() && studyUid != m_studyUid)
        saveDraft();
    const bool changed = studyUid != m_studyUid;
    m_ctx = ctx;
    if (m_ctx.physician.isEmpty())
        m_ctx.physician = setting("medico");
    if (!changed)
        return;
    m_studyUid = studyUid;
    const int s = report::suggestTemplate(m_list, ctx.modality, ctx.studyDescription);
    if (s >= 0)
        m_templates->setCurrentIndex(s);
    // rascunho do exame, se houver
    QFile f(draftBase(studyUid) + QStringLiteral(".html"));
    m_edit->blockSignals(true);
    if (!studyUid.isEmpty() && f.open(QIODevice::ReadOnly)) {
        m_edit->setHtml(QString::fromUtf8(f.readAll()));
        m_status->setText(QStringLiteral("Rascunho do exame recuperado."));
    } else {
        m_edit->clear();
    }
    m_edit->blockSignals(false);
    setWindowTitle(ctx.patientName.isEmpty() ? QStringLiteral("Laudo")
                                             : QStringLiteral("Laudo — %1").arg(ctx.patientName));
}

void ReportEditor::saveDraft()
{
    if (m_studyUid.isEmpty())
        return;
    const QString path = draftBase(m_studyUid) + QStringLiteral(".html");
    if (m_edit->document()->isEmpty()) {
        QFile::remove(path);
        return;
    }
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(m_edit->toHtml().toUtf8());
}

void ReportEditor::applyTemplate(int index, bool ask)
{
    if (index < 0 || index >= m_list.size())
        return;
    if (ask && !m_edit->document()->isEmpty() &&
        QMessageBox::question(this, QStringLiteral("Aplicar modelo"),
                              QStringLiteral("Substituir o texto atual pelo modelo \"%1\"?").arg(m_list[index].name)) !=
            QMessageBox::Yes)
        return;
    report::Context c = m_ctx;
    if (m_measurements)
        c.measurements = m_measurements();
    m_edit->setHtml(report::toHtml(report::fill(m_list[index].body, c)));
    // cursor no começo da análise, para digitar
    QTextCursor cur = m_edit->document()->find(QStringLiteral("ANÁLISE:"));
    if (!cur.isNull()) {
        cur.movePosition(QTextCursor::NextBlock);
        m_edit->setTextCursor(cur);
    }
    m_edit->setFocus();
}

void ReportEditor::insertText(const QString& text)
{
    QTextCursor c = m_edit->textCursor();
    if (c.positionInBlock() > 0)
        c.insertBlock();
    c.insertText(text);
    m_edit->setTextCursor(c);
    m_edit->setFocus();
}

void ReportEditor::insertMeasurements()
{
    const QString text = m_measurements ? m_measurements() : QString();
    if (text.trimmed().isEmpty()) {
        m_status->setText(QStringLiteral("Não há medidas para inserir."));
        return;
    }
    insertText(text);
}

void ReportEditor::insertKeyImages()
{
    const auto items = m_keyImages ? m_keyImages() : QVector<QPair<QString, QImage>>();
    if (items.isEmpty()) {
        m_status->setText(QStringLiteral("Não há imagens-chave (Ctrl+K marca a imagem do quadro ativo)."));
        return;
    }
    QTextCursor c = m_edit->textCursor();
    if (c.positionInBlock() > 0)
        c.insertBlock();
    const QString base = m_studyUid.isEmpty() ? draftsDir() + QStringLiteral("/sem-exame") : draftBase(m_studyUid);
    for (const auto& it : items) {
        // a imagem fica num arquivo ao lado do rascunho, para o rascunho reabrir com ela
        const QString file = QStringLiteral("%1_img%2_%3.png").arg(base).arg(QDateTime::currentMSecsSinceEpoch()).arg(++m_imageSeq);
        it.second.save(file, "PNG");
        const QUrl url = QUrl::fromLocalFile(file);
        m_edit->document()->addResource(QTextDocument::ImageResource, url, it.second);
        QTextImageFormat f;
        f.setName(url.toString());
        const double w = std::min(300.0, double(it.second.width()));
        f.setWidth(w);
        f.setHeight(w * it.second.height() / std::max(1, it.second.width()));
        c.insertImage(f);
        c.insertText(QStringLiteral("  "));
        if (!it.first.isEmpty()) {
            QTextCharFormat small;
            small.setFontPointSize(8.5);
            c.insertText(it.first, small);
            c.setCharFormat(QTextCharFormat());
        }
        c.insertBlock();
    }
    m_edit->setTextCursor(c);
}

QStringList ReportEditor::headerLines() const
{
    QStringList h;
    const QString inst = setting("instituicao").isEmpty() ? m_ctx.institution : setting("instituicao");
    if (!inst.isEmpty())
        h << inst;
    if (!setting("cabecalhoExtra").isEmpty())
        h << setting("cabecalhoExtra");
    QStringList pat;
    if (!m_ctx.patientName.isEmpty())
        pat << QStringLiteral("Paciente: ") + m_ctx.patientName;
    if (!m_ctx.age.isEmpty())
        pat << m_ctx.age;
    if (!m_ctx.studyDate.isEmpty())
        pat << QStringLiteral("Exame de ") + m_ctx.studyDate;
    if (!pat.isEmpty())
        h << pat.join(QStringLiteral(" · "));
    if (h.size() == 1 && inst.isEmpty())
        h.prepend(QStringLiteral("Laudo"));
    return h;
}

QString ReportEditor::footerText() const
{
    return QStringLiteral("Documento gerado no Natila Dicom Viewer em %1. O Natila Dicom Viewer não é dispositivo médico e não tem "
                          "registro na ANVISA.")
        .arg(QDate::currentDate().toString(QStringLiteral("dd/MM/yyyy")));
}

bool ReportEditor::exportPdf(const QString& path)
{
    QString err;
    if (!report::writePdf(*m_edit->document(), path, headerLines(), footerText(), &err)) {
        m_status->setText(QStringLiteral("Falha ao gravar o PDF: ") + err);
        return false;
    }
    m_status->setText(QStringLiteral("PDF gravado: ") + QDir::toNativeSeparators(path));
    return true;
}

bool ReportEditor::exportDocx(const QString& path)
{
    QString err;
    if (!report::writeDocx(*m_edit->document(), path, headerLines(), footerText(), &err)) {
        m_status->setText(QStringLiteral("Falha ao gravar o arquivo do Word: ") + err);
        return false;
    }
    m_status->setText(QStringLiteral("Arquivo do Word gravado: ") + QDir::toNativeSeparators(path));
    return true;
}

void ReportEditor::exportWithDialog(bool pdf)
{
    QString name = m_ctx.patientName.isEmpty() ? QStringLiteral("laudo") : QStringLiteral("laudo ") + m_ctx.patientName;
    name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|^]")), QStringLiteral(" "));
    const QString dir = QSettings().value(QStringLiteral("laudo/pastaExportar"),
                                          QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
    const QString path = QFileDialog::getSaveFileName(
        this, pdf ? QStringLiteral("Exportar PDF") : QStringLiteral("Exportar Word"),
        dir + QLatin1Char('/') + name.simplified() + (pdf ? QStringLiteral(".pdf") : QStringLiteral(".docx")),
        pdf ? QStringLiteral("PDF (*.pdf)") : QStringLiteral("Documento do Word (*.docx)"));
    if (path.isEmpty())
        return;
    QSettings().setValue(QStringLiteral("laudo/pastaExportar"), QFileInfo(path).absolutePath());
    if (!(pdf ? exportPdf(path) : exportDocx(path)))
        QMessageBox::warning(this, QStringLiteral("Exportar"), m_status->text());
}

bool ReportEditor::expandMacroAtCursor()
{
    QTextCursor c = m_edit->textCursor();
    const QString block = c.block().text().left(c.positionInBlock());
    const int at = block.lastIndexOf(QLatin1Char('@'));
    if (at < 0)
        return false;
    const QString word = block.mid(at);
    if (word.contains(QLatin1Char(' ')) || word.size() < 2)
        return false;
    const QString text = report::expandMacro(m_macros, word);
    if (text.isEmpty())
        return false;
    c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, int(word.size()));
    c.insertText(text);
    m_edit->setTextCursor(c);
    return true;
}

bool ReportEditor::eventFilter(QObject* obj, QEvent* e)
{
    if (obj == m_edit && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_Space || k->key() == Qt::Key_Tab) {
            if (expandMacroAtCursor()) {
                if (k->key() == Qt::Key_Space)
                    m_edit->insertPlainText(QStringLiteral(" "));
                return true;
            }
        } else if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            expandMacroAtCursor();   // expande e segue com a quebra de linha
        }
    }
    return QDialog::eventFilter(obj, e);
}

void ReportEditor::closeEvent(QCloseEvent* e)
{
    saveDraft();
    QDialog::closeEvent(e);
}

void ReportEditor::editTemplates()
{
    QDialog d(this);
    d.setWindowTitle(QStringLiteral("Modelos de laudo"));
    d.resize(860, 600);
    auto* lay = new QHBoxLayout(&d);
    auto* left = new QVBoxLayout;
    auto* list = new QListWidget;
    left->addWidget(list, 1);
    auto* add = new QPushButton(QStringLiteral("Novo"));
    auto* dup = new QPushButton(QStringLiteral("Duplicar"));
    auto* del = new QPushButton(QStringLiteral("Apagar"));
    auto* reset = new QPushButton(QStringLiteral("Restaurar padrão"));
    for (QPushButton* b : {add, dup, del, reset})
        left->addWidget(b);
    lay->addLayout(left, 1);
    auto* right = new QFormLayout;
    auto* name = new QLineEdit;
    auto* mod = new QLineEdit;
    mod->setPlaceholderText(QStringLiteral("CT, MR, US, MG, CR/DX... (vazio = qualquer)"));
    auto* body = new QPlainTextEdit;
    auto* help = new QLabel(QStringLiteral("Linhas em MAIÚSCULAS terminadas em \":\" viram títulos. Campos: ") +
                            report::fieldNames().join(QStringLiteral(" ")));
    help->setWordWrap(true);
    help->setStyleSheet(QStringLiteral("color:#9a9ea6"));
    right->addRow(QStringLiteral("Nome:"), name);
    right->addRow(QStringLiteral("Modalidade:"), mod);
    right->addRow(body);
    right->addRow(help);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    right->addRow(bb);
    lay->addLayout(right, 3);

    QVector<report::Template> items = m_list;
    int cur = -1;
    auto store = [&]() {
        if (cur >= 0 && cur < items.size())
            items[cur] = {name->text().trimmed(), mod->text().trimmed().toUpper(), body->toPlainText()};
    };
    auto refill = [&](int select) {
        list->blockSignals(true);
        list->clear();
        for (const report::Template& t : items)
            list->addItem(t.name);
        list->blockSignals(false);
        cur = -1;
        list->setCurrentRow(std::clamp(select, -1, int(items.size()) - 1));
    };
    connect(list, &QListWidget::currentRowChanged, &d, [&](int row) {
        store();
        if (cur >= 0 && cur < list->count())
            list->item(cur)->setText(items[cur].name);
        cur = row;
        const bool ok = row >= 0 && row < items.size();
        name->setText(ok ? items[row].name : QString());
        mod->setText(ok ? items[row].modality : QString());
        body->setPlainText(ok ? items[row].body : QString());
    });
    connect(add, &QPushButton::clicked, &d, [&]() {
        store();
        items.push_back({QStringLiteral("Novo modelo"), QString(), QStringLiteral("NOME DO EXAME\n\nANÁLISE:\n\n"
                                                                                   "IMPRESSÃO:\n")});
        refill(int(items.size()) - 1);
    });
    connect(dup, &QPushButton::clicked, &d, [&]() {
        store();
        if (cur < 0)
            return;
        report::Template t = items[cur];
        t.name += QStringLiteral(" (cópia)");
        items.push_back(t);
        refill(int(items.size()) - 1);
    });
    connect(del, &QPushButton::clicked, &d, [&]() {
        if (cur < 0)
            return;
        const int row = cur;
        cur = -1;
        items.removeAt(row);
        refill(row);
    });
    connect(reset, &QPushButton::clicked, &d, [&]() {
        if (QMessageBox::question(&d, QStringLiteral("Modelos"), QStringLiteral("Trocar todos pelos modelos padrão?")) ==
            QMessageBox::Yes) {
            items = report::defaultTemplates();
            cur = -1;
            refill(0);
        }
    });
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    refill(m_templates->currentIndex());
    if (d.exec() != QDialog::Accepted)
        return;
    store();
    report::saveTemplates(items);
    reloadTemplates();
}

void ReportEditor::editMacros()
{
    QDialog d(this);
    d.setWindowTitle(QStringLiteral("Macros de texto"));
    d.resize(720, 480);
    auto* lay = new QVBoxLayout(&d);
    lay->addWidget(new QLabel(QStringLiteral("No laudo, digite @chave e espaço para inserir o texto.")));
    auto* table = new QTableWidget(int(m_macros.size()), 2);
    table->setHorizontalHeaderLabels({QStringLiteral("Chave"), QStringLiteral("Texto")});
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    for (int i = 0; i < m_macros.size(); ++i) {
        table->setItem(i, 0, new QTableWidgetItem(m_macros[i].key));
        table->setItem(i, 1, new QTableWidgetItem(m_macros[i].text));
    }
    lay->addWidget(table, 1);
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(QStringLiteral("Nova"));
    auto* del = new QPushButton(QStringLiteral("Apagar"));
    row->addWidget(add);
    row->addWidget(del);
    row->addStretch(1);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    row->addWidget(bb);
    lay->addLayout(row);
    connect(add, &QPushButton::clicked, &d, [table]() {
        table->insertRow(table->rowCount());
        table->setItem(table->rowCount() - 1, 0, new QTableWidgetItem(QStringLiteral("chave")));
        table->setItem(table->rowCount() - 1, 1, new QTableWidgetItem);
        table->editItem(table->item(table->rowCount() - 1, 0));
    });
    connect(del, &QPushButton::clicked, &d, [table]() { table->removeRow(table->currentRow()); });
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted)
        return;
    QVector<report::Macro> out;
    for (int i = 0; i < table->rowCount(); ++i) {
        QString key = table->item(i, 0) ? table->item(i, 0)->text().trimmed() : QString();
        if (key.startsWith(QLatin1Char('@')))
            key.remove(0, 1);
        const QString text = table->item(i, 1) ? table->item(i, 1)->text() : QString();
        if (!key.isEmpty() && !key.contains(QLatin1Char(' ')) && !text.isEmpty())
            out.push_back({key, text});
    }
    m_macros = out;
    report::saveMacros(out);
}
