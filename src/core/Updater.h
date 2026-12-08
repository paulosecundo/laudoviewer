#pragma once
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QFile;

// Atualização automática pela página de versões (Releases) do GitHub.
//  - consulta a última versão publicada (API pública, sem conta);
//  - baixa o instalador só de endereços HTTPS do GitHub e confere o SHA-256 publicado junto;
//  - o instalador (Inno Setup, por usuário) roda em modo silencioso por cima da instalação atual: licença,
//    configurações, protocolos e banco de exames ficam como estão.
namespace update {

constexpr const char* kLatestApi = "https://api.github.com/repos/paulosecundo/laudoviewer/releases/latest";

struct Release {
    QString version;        // "0.37.0"
    QString tag;            // "v0.37.0"
    QString notes;          // novidades (texto da página de versões)
    QString pageUrl;        // página da versão
    QString installerName;  // LaudoViewer-Instalador-0.37.0.exe
    QUrl installerUrl;
    qint64 installerSize = 0;
    QString sha256;         // em hexadecimal minúsculo (do campo "digest" ou do arquivo .sha256)
    QUrl sha256Url;         // arquivo .sha256 publicado junto, quando não houver "digest"
};

// <0, 0, >0 como strcmp ("0.10.0" > "0.9.3"; "v" no começo é ignorado; partes ausentes valem 0)
int compareVersions(const QString& a, const QString& b);
bool parseRelease(const QByteArray& json, Release* out, QString* error);
// Só HTTPS do GitHub (a API, a página e o armazenamento dos arquivos)
bool isTrustedUrl(const QUrl& url);
QString sha256OfFile(const QString& path);
// Lê o hash de um arquivo .sha256 ("<hash>  nome" ou só o hash)
QString parseSha256File(const QByteArray& text);
// Pasta onde o instalador baixado fica até ser usado
QString downloadDir();
// Parâmetros do instalador silencioso. allUsers: a instalação atual está numa pasta do sistema (Arquivos de
// Programas). relaunch: abrir o programa ao terminar.
QStringList installerArguments(bool allUsers, bool relaunch);

// Verificação e download (assíncronos). Para os testes, a URL da API pode ser trocada e endereços file:// liberados.
class Updater : public QObject {
    Q_OBJECT
public:
    explicit Updater(QObject* parent = nullptr);
    ~Updater() override;
    void setApiUrl(const QUrl& url) { m_api = url; }
    void setAllowLocalFiles(bool on) { m_allowLocal = on; }
    void setCurrentVersion(const QString& v) { m_current = v; }
    QString currentVersion() const { return m_current; }

    void check();                       // → checked()
    void download(const Release& r);    // → progress(), downloaded()
    bool busy() const { return m_reply != nullptr; }

signals:
    // newer = há versão mais nova que a atual; error vazio = deu certo
    void checked(bool newer, const update::Release& release, const QString& error);
    void progress(qint64 received, qint64 total);
    void downloaded(const QString& path, const QString& error);

private:
    bool allowed(const QUrl& url) const;
    void fetchSha(const Release& r);
    void startInstaller(const Release& r);
    void finishDownload(const Release& r);

    QNetworkAccessManager* m_net;
    QPointer<QNetworkReply> m_reply;
    QFile* m_file = nullptr;
    QUrl m_api;
    QString m_current;
    bool m_allowLocal = false;
};

} // namespace update

Q_DECLARE_METATYPE(update::Release)
