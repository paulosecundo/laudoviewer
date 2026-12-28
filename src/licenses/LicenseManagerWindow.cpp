#include "LicenseManagerWindow.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDateEdit>
#include <QDir>
#include <QRegularExpression>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>

namespace {
const char* kRegistryName = "licencas-emitidas.json";
}

LicenseManagerWindow::LicenseManagerWindow(QWidget* parent) : QMainWindow(parent), m_today(QDate::currentDate())
{
    setWindowTitle(QStringLiteral("Natila Dicom Viewer: Gerenciador de licenças"));
    resize(980, 760);
    auto* central = new QWidget;
    auto* lay = new QVBoxLayout(central);

    // chave privada
    auto* keyBox = new QGroupBox(QStringLiteral("Chave privada (só sua: quem tiver o arquivo emite licenças)"));
    auto* keyLay = new QVBoxLayout(keyBox);
    m_keyStatus = new QLabel;
    m_keyStatus->setObjectName(QStringLiteral("estadoChave"));
    m_keyStatus->setWordWrap(true);
    m_keyStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    keyLay->addWidget(m_keyStatus);
    auto* keyRow = new QHBoxLayout;
    auto* open = new QPushButton(QStringLiteral("Abrir chave privada..."));
    auto* create = new QPushButton(QStringLiteral("Criar novo par de chaves..."));
    create->setToolTip(QStringLiteral("Só para trocar de chave: o programa precisa ser recompilado com a nova chave "
                                      "pública e as licenças antigas deixam de valer"));
    keyRow->addWidget(open);
    keyRow->addWidget(create);
    keyRow->addStretch(1);
    keyLay->addLayout(keyRow);
    lay->addWidget(keyBox);

    // nova licença
    auto* formBox = new QGroupBox(QStringLiteral("Nova licença"));
    m_form = formBox;
    auto* form = new QFormLayout(formBox);
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("nome"));
    m_name->setPlaceholderText(QStringLiteral("Nome de quem vai usar (aparece no programa)"));
    form->addRow(QStringLiteral("Nome:"), m_name);
    m_contact = new QLineEdit;
    m_contact->setPlaceholderText(QStringLiteral("E-mail ou telefone (só no seu registro)"));
    form->addRow(QStringLiteral("Contato:"), m_contact);
    auto* valRow = new QHBoxLayout;
    m_validity = new QComboBox;
    m_validity->setObjectName(QStringLiteral("validade"));
    m_validity->addItem(QStringLiteral("30 dias"), 30);
    m_validity->addItem(QStringLiteral("90 dias"), 90);
    m_validity->addItem(QStringLiteral("6 meses"), 182);
    m_validity->addItem(QStringLiteral("1 ano"), 365);
    m_validity->addItem(QStringLiteral("2 anos"), 730);
    m_validity->addItem(QStringLiteral("Data escolhida"), 0);
    m_validity->setCurrentIndex(3);
    m_expiry = new QDateEdit;
    m_expiry->setObjectName(QStringLiteral("vencimento"));
    m_expiry->setCalendarPopup(true);
    m_expiry->setDisplayFormat(QStringLiteral("dd/MM/yyyy"));
    valRow->addWidget(m_validity);
    valRow->addWidget(new QLabel(QStringLiteral("vence em")));
    valRow->addWidget(m_expiry);
    valRow->addStretch(1);
    form->addRow(QStringLiteral("Validade:"), valRow);
    m_machine = new QLineEdit;
    m_machine->setObjectName(QStringLiteral("computador"));
    m_machine->setPlaceholderText(QStringLiteral("Opcional: identificador do computador (XXXX-XXXX-XXXX), mostrado "
                                                 "na janela de ativação do colega"));
    form->addRow(QStringLiteral("Computador:"), m_machine);
    m_note = new QLineEdit;
    form->addRow(QStringLiteral("Observação:"), m_note);
    auto* issueBtn = new QPushButton(QStringLiteral("Emitir licença"));
    issueBtn->setObjectName(QStringLiteral("emitir"));
    form->addRow(issueBtn);
    m_result = new QPlainTextEdit;
    m_result->setObjectName(QStringLiteral("chaveEmitida"));
    m_result->setReadOnly(true);
    m_result->setMaximumHeight(70);
    form->addRow(QStringLiteral("Chave:"), m_result);
    auto* copyRow = new QHBoxLayout;
    auto* copyKey = new QPushButton(QStringLiteral("Copiar chave"));
    auto* copyMsg = new QPushButton(QStringLiteral("Copiar mensagem para enviar"));
    copyRow->addWidget(copyKey);
    copyRow->addWidget(copyMsg);
    copyRow->addStretch(1);
    form->addRow(copyRow);
    lay->addWidget(formBox);

    // registro
    auto* regBox = new QGroupBox(QStringLiteral("Licenças emitidas"));
    auto* regLay = new QVBoxLayout(regBox);
    m_table = new QTableWidget(0, 8);
    m_table->setObjectName(QStringLiteral("registro"));
    m_table->setHorizontalHeaderLabels({QStringLiteral("Nome"), QStringLiteral("Contato"), QStringLiteral("Emitida"),
                                        QStringLiteral("Vence"), QStringLiteral("Situação"),
                                        QStringLiteral("Computador"), QStringLiteral("Licença"),
                                        QStringLiteral("Observação")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->hide();
    regLay->addWidget(m_table, 1);
    auto* regRow = new QHBoxLayout;
    auto* rowKey = new QPushButton(QStringLiteral("Copiar chave"));
    auto* rowMsg = new QPushButton(QStringLiteral("Copiar mensagem"));
    auto* rowRenew = new QPushButton(QStringLiteral("Renovar..."));
    rowRenew->setToolTip(QStringLiteral("Preenche o formulário com os dados desta licença para emitir uma nova, com "
                                        "nova validade"));
    auto* rowDel = new QPushButton(QStringLiteral("Excluir do registro"));
    auto* csv = new QPushButton(QStringLiteral("Exportar CSV..."));
    for (QPushButton* b : {rowKey, rowMsg, rowRenew, rowDel, csv})
        regRow->addWidget(b);
    regRow->addStretch(1);
    regLay->addLayout(regRow);
    auto* note = new QLabel(QStringLiteral(
        "As licenças funcionam sem internet, por isso não dá para cancelar uma chave já enviada: o controle é a "
        "validade. Prefira prazos curtos e renove quando quiser continuar liberando."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color:#a0a0a0"));
    regLay->addWidget(note);
    lay->addWidget(regBox, 1);
    setCentralWidget(central);

    connect(open, &QPushButton::clicked, this, [this]() {
        const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Abrir chave privada"), m_keyPath,
                                                       QStringLiteral("Chave do Natila Dicom Viewer (*.txt);;Todos (*)"));
        if (!f.isEmpty())
            openKeyFile(f);
    });
    connect(create, &QPushButton::clicked, this, [this]() {
        if (QMessageBox::warning(this, QStringLiteral("Novo par de chaves"),
                                 QStringLiteral("Um novo par de chaves só funciona depois que a chave pública dele for "
                                                "colocada no programa (nova versão do Natila Dicom Viewer). As licenças "
                                                "emitidas com a chave atual deixam de valer nessa versão.\n\nContinuar?"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        const QString f = QFileDialog::getSaveFileName(this, QStringLiteral("Salvar nova chave privada"),
                                                       QStringLiteral("laudoviewer-chave-privada.txt"),
                                                       QStringLiteral("Texto (*.txt)"));
        if (!f.isEmpty())
            createKeyFile(f);
    });
    connect(m_validity, &QComboBox::currentIndexChanged, this, &LicenseManagerWindow::updateExpiryFromCombo);
    connect(issueBtn, &QPushButton::clicked, this, [this]() { issue(); });
    connect(copyKey, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(m_result->toPlainText()); });
    connect(copyMsg, &QPushButton::clicked, this, [this]() {
        if (!m_items.isEmpty() && m_items.last().key == m_result->toPlainText())
            QApplication::clipboard()->setText(license::shareMessage(m_items.last()));
    });
    connect(rowKey, &QPushButton::clicked, this, [this]() {
        if (selectedRow() >= 0)
            QApplication::clipboard()->setText(m_items[selectedRow()].key);
    });
    connect(rowMsg, &QPushButton::clicked, this, [this]() {
        if (selectedRow() >= 0)
            QApplication::clipboard()->setText(license::shareMessage(m_items[selectedRow()]));
    });
    connect(rowRenew, &QPushButton::clicked, this, [this]() { renew(selectedRow()); });
    connect(rowDel, &QPushButton::clicked, this, [this]() {
        const int r = selectedRow();
        if (r < 0)
            return;
        if (QMessageBox::question(this, QStringLiteral("Excluir"),
                                  QStringLiteral("Excluir a licença de %1 do registro? A chave continua valendo até "
                                                 "%2 no computador de quem a recebeu.")
                                      .arg(m_items[r].info.name, license::formatDate(m_items[r].info.expires))) ==
            QMessageBox::Yes)
            removeRow(r);
    });
    connect(csv, &QPushButton::clicked, this, [this]() {
        const QString f = QFileDialog::getSaveFileName(this, QStringLiteral("Exportar"), QStringLiteral("licencas.csv"),
                                                       QStringLiteral("CSV (*.csv)"));
        if (f.isEmpty())
            return;
        QSaveFile out(f);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
            return;
        QTextStream ts(&out);
        ts << "\xEF\xBB\xBF";   // BOM: o Excel reconhece os acentos
        ts << "Nome;Contato;Emitida;Vence;Situação;Computador;Licença;Observação\n";
        for (const license::Issued& it : m_items)
            ts << QStringList{it.info.name, it.contact, license::formatDate(it.info.issued),
                              license::formatDate(it.info.expires), license::situation(it.info, m_today),
                              it.info.machine, it.info.id, it.note}
                      .replaceInStrings(QStringLiteral(";"), QStringLiteral(","))
                      .join(QLatin1Char(';'))
               << '\n';
        ts.flush();
        out.commit();
    });

    updateExpiryFromCombo();
    const QString last = QSettings().value(QStringLiteral("ultimaChave")).toString();
    if (!last.isEmpty() && QFileInfo::exists(last))
        openKeyFile(last);
    else
        refreshKeyStatus();
}

QString LicenseManagerWindow::registryFile() const
{
    return m_keyPath.isEmpty() ? QString() : QFileInfo(m_keyPath).dir().filePath(QString::fromLatin1(kRegistryName));
}

bool LicenseManagerWindow::openKeyFile(const QString& path)
{
    QString err;
    const QByteArray sk = license::loadSecretKeyFile(path, &err);
    if (sk.isEmpty()) {
        if (isVisible())
            QMessageBox::warning(this, QStringLiteral("Chave privada"), err);
        return false;
    }
    m_secret = sk;
    m_keyPath = path;
    QSettings().setValue(QStringLiteral("ultimaChave"), path);
    m_items = license::loadRegistry(registryFile(), &err);
    refreshKeyStatus();
    refreshTable();
    return true;
}

bool LicenseManagerWindow::createKeyFile(const QString& path)
{
    if (QFileInfo::exists(path)) {
        if (isVisible())
            QMessageBox::warning(this, QStringLiteral("Chave privada"),
                                 QStringLiteral("O arquivo já existe; escolha outro nome para não perder a chave atual."));
        return false;
    }
    QByteArray sk;
    license::generateKeyPair(&sk, nullptr);
    QString err;
    if (!license::saveSecretKeyFile(path, sk, &err)) {
        if (isVisible())
            QMessageBox::warning(this, QStringLiteral("Chave privada"), err);
        return false;
    }
    return openKeyFile(path);
}

void LicenseManagerWindow::refreshKeyStatus()
{
    m_form->setEnabled(!m_secret.isEmpty());
    if (m_secret.isEmpty()) {
        m_keyStatus->setText(QStringLiteral("Nenhuma chave aberta. Clique em <b>Abrir chave privada...</b> e escolha "
                                            "o arquivo laudoviewer-chave-privada.txt."));
        return;
    }
    const QByteArray pk = publicKey();
    const bool official = pk == license::productionPublicKey();
    QString text = QStringLiteral("Arquivo: %1<br>Chave pública: <code>%2</code><br>")
                       .arg(QDir::toNativeSeparators(m_keyPath).toHtmlEscaped(), QString::fromLatin1(pk.toHex()));
    text += official ? QStringLiteral("<span style='color:#3a9a3a'>✔ É a chave desta versão do Natila Dicom Viewer: as "
                                      "licenças emitidas funcionam.</span>")
                     : QStringLiteral("<span style='color:#d07000'><b>Atenção:</b> esta chave não é a desta versão do "
                                      "Natila Dicom Viewer. As licenças só funcionarão numa versão compilada com a chave "
                                      "pública acima.</span>");
    m_keyStatus->setText(text);
}

void LicenseManagerWindow::updateExpiryFromCombo()
{
    const int days = m_validity->currentData().toInt();
    m_expiry->setEnabled(days == 0);
    if (days > 0)
        m_expiry->setDate(m_today.addDays(days));
}

void LicenseManagerWindow::setToday(const QDate& d)
{
    m_today = d;
    updateExpiryFromCombo();
    refreshTable();
}

void LicenseManagerWindow::setName(const QString& s) { m_name->setText(s); }
void LicenseManagerWindow::setContact(const QString& s) { m_contact->setText(s); }
void LicenseManagerWindow::setMachine(const QString& s) { m_machine->setText(s); }
void LicenseManagerWindow::setExpiry(const QDate& d) { m_expiry->setDate(d); }

void LicenseManagerWindow::setValidityDays(int days)
{
    const int i = m_validity->findData(days);
    m_validity->setCurrentIndex(i >= 0 ? i : m_validity->count() - 1);
    updateExpiryFromCombo();
}

QString LicenseManagerWindow::issue()
{
    auto fail = [this](const QString& msg) {
        if (isVisible())
            QMessageBox::warning(this, QStringLiteral("Emitir licença"), msg);
        return QString();
    };
    if (m_secret.isEmpty())
        return fail(QStringLiteral("Abra a chave privada primeiro."));
    license::Issued it;
    it.info.name = m_name->text().simplified();
    if (it.info.name.isEmpty())
        return fail(QStringLiteral("Preencha o nome."));
    it.info.machine = m_machine->text().trimmed().toUpper();
    if (!it.info.machine.isEmpty() &&
        !QRegularExpression(QStringLiteral("^[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$"))
             .match(it.info.machine)
             .hasMatch())
        return fail(QStringLiteral("Identificador do computador inválido (formato XXXX-XXXX-XXXX)."));
    it.info.issued = m_today;
    it.info.expires = m_expiry->date();
    if (it.info.expires < m_today)
        return fail(QStringLiteral("A validade não pode ser anterior a hoje."));
    it.info.id = license::newLicenseId();
    it.contact = m_contact->text().trimmed();
    it.note = m_note->text().trimmed();
    it.key = license::encode(it.info, m_secret);
    if (it.key.isEmpty())
        return fail(QStringLiteral("Não foi possível assinar a licença."));
    m_items.push_back(it);
    QString err;
    if (!license::saveRegistry(registryFile(), m_items, &err))
        fail(QStringLiteral("A licença foi emitida, mas o registro não foi gravado: %1").arg(err));
    m_result->setPlainText(it.key);
    // limpa os dados da pessoa para a próxima emissão (o prazo continua)
    m_name->clear();
    m_contact->clear();
    m_machine->clear();
    m_note->clear();
    refreshTable();
    m_table->selectRow(m_table->rowCount() - 1);
    return it.key;
}

void LicenseManagerWindow::renew(int row)
{
    if (row < 0 || row >= m_items.size())
        return;
    const license::Issued& it = m_items[row];
    m_name->setText(it.info.name);
    m_contact->setText(it.contact);
    m_machine->setText(it.info.machine);
    m_note->setText(it.note);
    // nova validade com o mesmo prazo, contada a partir do vencimento atual (ou de hoje, se já venceu)
    const QDate base = std::max(it.info.expires, m_today);
    const int span = int(it.info.issued.daysTo(it.info.expires));
    m_validity->setCurrentIndex(m_validity->count() - 1);
    m_expiry->setEnabled(true);
    m_expiry->setDate(base.addDays(std::max(span, 30)));
    m_result->clear();
    m_name->setFocus();
}

void LicenseManagerWindow::removeRow(int row)
{
    if (row < 0 || row >= m_items.size())
        return;
    m_items.removeAt(row);
    license::saveRegistry(registryFile(), m_items);
    refreshTable();
}

int LicenseManagerWindow::selectedRow() const
{
    const auto rows = m_table->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.first().row();
}

void LicenseManagerWindow::refreshTable()
{
    m_table->setRowCount(m_items.size());
    for (int r = 0; r < m_items.size(); ++r) {
        const license::Issued& it = m_items[r];
        const QStringList cols{it.info.name,
                               it.contact,
                               license::formatDate(it.info.issued),
                               license::formatDate(it.info.expires),
                               license::situation(it.info, m_today),
                               it.info.machine.isEmpty() ? QStringLiteral("qualquer") : it.info.machine,
                               it.info.id,
                               it.note};
        const int d = int(m_today.daysTo(it.info.expires));
        for (int c = 0; c < cols.size(); ++c) {
            auto* item = new QTableWidgetItem(cols[c]);
            if (c == 4)
                item->setForeground(d < 0 ? QColor(200, 60, 60) : d <= 15 ? QColor(210, 130, 0) : QColor(40, 150, 40));
            m_table->setItem(r, c, item);
        }
    }
    m_table->resizeColumnsToContents();
}
