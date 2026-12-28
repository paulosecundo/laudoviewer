#pragma once
#include <QByteArray>
#include <QDate>
#include <QString>
#include <QVector>

// Licenças do Natila Dicom Viewer: chaves assinadas (EdDSA, Monocypher) com nome, emissão, validade e, opcionalmente, o
// identificador do computador. O programa só tem a chave pública (não consegue gerar licenças); o autor emite as
// licenças no Gerenciador de licenças com a chave privada, que fica só com ele.
//
// Formato da chave: "LV1-" + base64url(texto da licença em UTF-8 + assinatura de 64 bytes). O texto tem uma linha
// por campo: versão, identificador, nome, emissão (AAAA-MM-DD), validade (AAAA-MM-DD) e computador (pode ser vazio).
namespace license {

struct Info {
    QString id;        // identificador curto da licença (ex.: "A1B2C3")
    QString name;      // para quem foi emitida
    QDate issued;
    QDate expires;     // vale até este dia, inclusive
    QString machine;   // identificador do computador; vazio = qualquer computador
};

enum class Status {
    Valid,
    Missing,        // nenhuma chave informada
    Malformed,      // texto não é uma chave do Natila Dicom Viewer
    BadSignature,   // chave alterada ou de outra origem
    Expired,
    OtherMachine,   // emitida para outro computador
    ClockBack,      // data do computador anterior à emissão ou ao último uso
};

struct Check {
    Status status = Status::Missing;
    Info info;
    int daysLeft = 0;   // dias até a validade (0 = vence hoje)
    bool ok() const { return status == Status::Valid; }
    QString message() const;   // explicação para o usuário
};

// Chaves (bytes crus): privada 64, pública 32
bool generateKeyPair(QByteArray* secretKey, QByteArray* publicKey);
QByteArray publicKeyOf(const QByteArray& secretKey);   // a pública fica nos 32 bytes finais da privada

QString encode(const Info& info, const QByteArray& secretKey);   // vazio se a chave privada for inválida
// Lê a chave sem conferir datas nem computador (só formato e assinatura)
Status decode(const QString& key, const QByteArray& publicKey, Info* info);
// Verificação completa. lastSeen: último dia em que o programa foi usado (inválido = nunca)
Check verify(const QString& key, const QByteArray& publicKey, const QDate& today, const QString& machineId,
             const QDate& lastSeen = QDate());

// Identificador deste computador (curto, para o usuário ditar ou copiar): "XXXX-XXXX-XXXX"
QString machineId();
QString newLicenseId();

// Chave pública oficial (embutida no programa)
QByteArray productionPublicKey();

// Licença gravada neste computador (preferências do usuário)
QString storedKey();
void store(const QString& key);
QDate lastSeen();
void touch(const QDate& today);   // guarda o maior dia de uso já visto
// Verifica a licença gravada com a chave oficial, hoje e neste computador
Check current();

// Arquivo da chave privada (texto, com a pública junto para conferência)
bool saveSecretKeyFile(const QString& path, const QByteArray& secretKey, QString* error = nullptr);
QByteArray loadSecretKeyFile(const QString& path, QString* error = nullptr);

QString formatDate(const QDate& d);   // DD/MM/AAAA

// Aviso de uso não médico (o mesmo texto do instalador), em texto simples
QString usageNotice();
bool noticeAccepted();
void setNoticeAccepted(bool accepted);

// Registro das licenças emitidas (Gerenciador de licenças), num arquivo JSON ao lado da chave privada
struct Issued {
    Info info;
    QString contact;   // e-mail/telefone (só no registro, não vai na chave)
    QString note;
    QString key;
};
QVector<Issued> loadRegistry(const QString& path, QString* error = nullptr);
bool saveRegistry(const QString& path, const QVector<Issued>& items, QString* error = nullptr);
// Situação para a tabela: "Válida (120 dias)", "Vence em 5 dias", "Vence hoje", "Vencida há 3 dias"
QString situation(const Info& info, const QDate& today);
// Texto pronto para enviar ao colega, com a chave e as instruções de ativação
QString shareMessage(const Issued& item);

} // namespace license
