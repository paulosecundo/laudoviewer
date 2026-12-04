#pragma once
#include <QDate>
#include <QMainWindow>
#include "core/License.h"

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTableWidget;

// Gerenciador de licenças (ferramenta do autor, não vai no instalador): abre ou cria a chave privada, emite licenças
// com validade e as guarda num registro (licencas-emitidas.json, na pasta da chave privada).
class LicenseManagerWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit LicenseManagerWindow(QWidget* parent = nullptr);

    bool openKeyFile(const QString& path);              // carrega a chave privada e o registro
    bool createKeyFile(const QString& path);            // novo par de chaves (não sobrescreve arquivo existente)
    QString keyFile() const { return m_keyPath; }
    QString registryFile() const;
    QByteArray publicKey() const { return license::publicKeyOf(m_secret); }

    // Emite com os dados do formulário; devolve a chave (vazio se faltar algo)
    QString issue();
    void setToday(const QDate& d);   // testes
    const QVector<license::Issued>& issued() const { return m_items; }
    void renew(int row);             // preenche o formulário com os dados da licença para emitir outra
    void removeRow(int row);

    // Prazos do formulário
    void setName(const QString& s);
    void setContact(const QString& s);
    void setMachine(const QString& s);
    void setValidityDays(int days);   // 0 = data escolhida no calendário
    void setExpiry(const QDate& d);

private:
    void refreshTable();
    void refreshKeyStatus();
    void updateExpiryFromCombo();
    int selectedRow() const;

    QString m_keyPath;
    QByteArray m_secret;
    QVector<license::Issued> m_items;
    QDate m_today;

    QLabel* m_keyStatus = nullptr;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_contact = nullptr;
    QLineEdit* m_machine = nullptr;
    QLineEdit* m_note = nullptr;
    QComboBox* m_validity = nullptr;
    QDateEdit* m_expiry = nullptr;
    QPlainTextEdit* m_result = nullptr;
    QTableWidget* m_table = nullptr;
    QWidget* m_form = nullptr;
};
