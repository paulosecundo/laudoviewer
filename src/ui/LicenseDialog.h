#pragma once
#include <QDate>
#include <QDialog>
#include "core/License.h"

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

// Ativação e consulta da licença, com o aviso de uso não médico.
// Required: aberto na inicialização sem licença válida (ou sem o aviso aceito); "Sair" fecha o programa.
// Manage: Ajuda › Licença, para ver a validade ou trocar a chave.
class LicenseDialog : public QDialog {
    Q_OBJECT
public:
    enum class Mode { Required, Manage };
    explicit LicenseDialog(Mode mode, QWidget* parent = nullptr);

    // Para os testes: outra chave pública e outra data de hoje
    void setPublicKey(const QByteArray& publicKey) { m_publicKey = publicKey; refreshStatus(); }
    void setToday(const QDate& today) { m_today = today; refreshStatus(); }

    // Confere a chave; se valer (e o aviso estiver aceito), grava e, no modo Required, fecha o diálogo
    license::Check activate(const QString& key);
    license::Check currentCheck() const;

private:
    void refreshStatus();
    void showResult(const license::Check& c);

    Mode m_mode;
    QByteArray m_publicKey;
    QDate m_today;
    QLabel* m_status = nullptr;
    QPlainTextEdit* m_key = nullptr;
    QCheckBox* m_accept = nullptr;
    QPushButton* m_activate = nullptr;
};
