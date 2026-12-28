#include "LicenseDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

LicenseDialog::LicenseDialog(Mode mode, QWidget* parent)
    : QDialog(parent), m_mode(mode), m_publicKey(license::productionPublicKey()), m_today(QDate::currentDate())
{
    setObjectName(QStringLiteral("dialogoLicenca"));
    setWindowTitle(mode == Mode::Required ? QStringLiteral("Ativar o Natila Dicom Viewer") : QStringLiteral("Licença do Natila Dicom Viewer"));
    resize(620, 600);
    auto* lay = new QVBoxLayout(this);

    auto* notice = new QTextBrowser;
    notice->setObjectName(QStringLiteral("avisoUso"));
    notice->setPlainText(license::usageNotice());
    notice->setMinimumHeight(200);
    lay->addWidget(notice, 1);
    m_accept = new QCheckBox(QStringLiteral("Li e concordo com o aviso de uso não médico"));
    m_accept->setObjectName(QStringLiteral("aceitoAviso"));
    m_accept->setChecked(license::noticeAccepted());
    lay->addWidget(m_accept);

    m_status = new QLabel;
    m_status->setObjectName(QStringLiteral("estadoLicenca"));
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(m_status);

    auto* idRow = new QHBoxLayout;
    idRow->addWidget(new QLabel(QStringLiteral("Identificador deste computador:")));
    auto* id = new QLineEdit(license::machineId());
    id->setObjectName(QStringLiteral("idComputador"));
    id->setReadOnly(true);
    id->setToolTip(QStringLiteral("Envie este código ao autor se a licença for só para este computador"));
    idRow->addWidget(id, 1);
    auto* copyId = new QPushButton(QStringLiteral("Copiar"));
    idRow->addWidget(copyId);
    lay->addLayout(idRow);

    lay->addWidget(new QLabel(QStringLiteral("Chave de licença (recebida do autor, começa por LV1-):")));
    m_key = new QPlainTextEdit;
    m_key->setObjectName(QStringLiteral("chaveLicenca"));
    m_key->setPlaceholderText(QStringLiteral("Cole aqui a chave"));
    m_key->setMaximumHeight(80);
    lay->addWidget(m_key);

    auto* buttons = new QDialogButtonBox;
    m_activate = buttons->addButton(QStringLiteral("Ativar"), QDialogButtonBox::AcceptRole);
    m_activate->setObjectName(QStringLiteral("ativarLicenca"));
    QPushButton* close = buttons->addButton(mode == Mode::Required ? QStringLiteral("Sair") : QStringLiteral("Fechar"),
                                            QDialogButtonBox::RejectRole);
    close->setAutoDefault(false);
    lay->addWidget(buttons);

    connect(copyId, &QPushButton::clicked, this, [id]() { QApplication::clipboard()->setText(id->text()); });
    connect(m_activate, &QPushButton::clicked, this, [this]() { activate(m_key->toPlainText()); });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_accept, &QCheckBox::toggled, this, [this](bool on) {
        // no modo de consulta, só gravar o aceite; desmarcar não desfaz (o aviso já foi aceito ao ativar)
        if (on)
            license::setNoticeAccepted(true);
        refreshStatus();
    });
    refreshStatus();
}

license::Check LicenseDialog::currentCheck() const
{
    return license::verify(license::storedKey(), m_publicKey, m_today, license::machineId(), license::lastSeen());
}

void LicenseDialog::refreshStatus()
{
    showResult(currentCheck());
}

void LicenseDialog::showResult(const license::Check& c)
{
    QString text = c.message();
    if (c.ok() && !c.info.id.isEmpty())
        text += QStringLiteral(" Licença %1, emitida em %2.").arg(c.info.id, license::formatDate(c.info.issued));
    if (!c.ok() && c.status != license::Status::Missing && c.status != license::Status::Malformed)
        text = QStringLiteral("<b>%1</b>").arg(text.toHtmlEscaped());
    m_status->setText(text);
    m_status->setStyleSheet(c.ok() ? QStringLiteral("color:#7fd07f") : QStringLiteral("color:#e0a040"));
}

license::Check LicenseDialog::activate(const QString& key)
{
    license::Check c = license::verify(key, m_publicKey, m_today, license::machineId(), license::lastSeen());
    if (c.ok() && !m_accept->isChecked()) {
        m_status->setText(QStringLiteral("<b>Marque \"Li e concordo com o aviso de uso não médico\" para ativar.</b>"));
        m_status->setStyleSheet(QStringLiteral("color:#e0a040"));
        c.status = license::Status::Missing;
        return c;
    }
    showResult(c);
    if (!c.ok())
        return c;
    license::store(key);
    license::setNoticeAccepted(true);
    license::touch(m_today);
    m_key->clear();
    if (m_mode == Mode::Required)
        accept();
    return c;
}
