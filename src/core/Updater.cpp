#include "Updater.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>

namespace update {

int compareVersions(const QString& a, const QString& b)
{
    auto parts = [](QString v) {
        v = v.trimmed();
        if (v.startsWith(QLatin1Char('v')) || v.startsWith(QLatin1Char('V')))
            v.remove(0, 1);
        const int dash = v.indexOf(QLatin1Char('-'));
        if (dash >= 0)
            v.truncate(dash);
        QList<int> out;
        for (const QString& p : v.split(QLatin1Char('.')))
            out << p.toInt();
        return out;
    };
    const QList<int> x = parts(a), y = parts(b);
    for (int i = 0; i < std::max(x.size(), y.size()); ++i) {
        const int u = i < x.size() ? x[i] : 0, w = i < y.size() ? y[i] : 0;
        if (u != w)
            return u < w ? -1 : 1;
    }
    return 0;
}

bool parseRelease(const QByteArray& json, Release* out, QString* error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (!doc.isObject()) {
        *error = QStringLiteral("Resposta inválida da página de versões.");
        return false;
    }
    const QJsonObject o = doc.object();
    if (o.value(QStringLiteral("draft")).toBool() || o.value(QStringLiteral("prerelease")).toBool()) {
        *error = QStringLiteral("A última versão publicada ainda é de teste.");
        return false;
    }
    Release r;
    r.tag = o.value(QStringLiteral("tag_name")).toString();
    r.version = r.tag.startsWith(QLatin1Char('v')) ? r.tag.mid(1) : r.tag;
    r.notes = o.value(QStringLiteral("body")).toString();
    r.pageUrl = o.value(QStringLiteral("html_url")).toString();
    static const QRegularExpression installerRe(QStringLiteral("^LaudoViewer-Instalador-[\\d.]+\\.exe$"));
    QString shaFromDigest;
    for (const QJsonValue& v : o.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString name = a.value(QStringLiteral("name")).toString();
        if (installerRe.match(name).hasMatch()) {
            r.installerName = name;
            r.installerUrl = QUrl(a.value(QStringLiteral("browser_download_url")).toString());
            r.installerSize = qint64(a.value(QStringLiteral("size")).toDouble());
            const QString digest = a.value(QStringLiteral("digest")).toString();
            if (digest.startsWith(QLatin1String("sha256:")))
                shaFromDigest = digest.mid(7).toLower();
        }
    }
    for (const QJsonValue& v : o.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject a = v.toObject();
        if (!r.installerName.isEmpty() && a.value(QStringLiteral("name")).toString() == r.installerName + QStringLiteral(".sha256"))
            r.sha256Url = QUrl(a.value(QStringLiteral("browser_download_url")).toString());
    }
    r.sha256 = shaFromDigest;
    if (r.version.isEmpty() || r.installerName.isEmpty() || !r.installerUrl.isValid()) {
        *error = QStringLiteral("A versão publicada não tem o instalador.");
        return false;
    }
    if (r.sha256.isEmpty() && !r.sha256Url.isValid()) {
        *error = QStringLiteral("A versão publicada não tem a soma de verificação do instalador.");
        return false;
    }
    *out = r;
    return true;
}

bool isTrustedUrl(const QUrl& url)
{
    if (url.scheme() != QLatin1String("https"))
        return false;
    const QString h = url.host().toLower();
    return h == QLatin1String("github.com") || h == QLatin1String("api.github.com")
           || h.endsWith(QLatin1String(".githubusercontent.com"));
}

QString sha256OfFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f))
        return {};
    return QString::fromLatin1(h.result().toHex());
}

QString parseSha256File(const QByteArray& text)
{
    static const QRegularExpression re(QStringLiteral("\\b([0-9a-fA-F]{64})\\b"));
    const auto m = re.match(QString::fromLatin1(text));
    return m.hasMatch() ? m.captured(1).toLower() : QString();
}

QString downloadDir()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return QDir(base).filePath(QStringLiteral("atualizacao"));
}

QStringList installerArguments(bool allUsers, bool relaunch)
{
    QStringList a = {QStringLiteral("/VERYSILENT"), QStringLiteral("/SUPPRESSMSGBOXES"), QStringLiteral("/NORESTART"),
                     QStringLiteral("/CLOSEAPPLICATIONS"), allUsers ? QStringLiteral("/ALLUSERS") : QStringLiteral("/CURRENTUSER")};
    if (relaunch)
        a << QStringLiteral("/RELANCAR=1");
    return a;
}

// ---------------------------------------------------------------- Updater

Updater::Updater(QObject* parent) : QObject(parent), m_net(new QNetworkAccessManager(this)), m_api(QString::fromLatin1(kLatestApi))
{
    m_net->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

Updater::~Updater()
{
    if (m_reply)
        m_reply->abort();
    delete m_file;
}

bool Updater::allowed(const QUrl& url) const
{
    return isTrustedUrl(url) || (m_allowLocal && url.isLocalFile());
}

static QNetworkRequest makeRequest(const QUrl& url, bool json)
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("LaudoViewer-atualizador"));
    if (json)
        req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(60000);
    return req;
}

void Updater::check()
{
    if (m_reply)
        return;
    if (!allowed(m_api)) {
        emit checked(false, {}, QStringLiteral("Endereço de atualização não permitido."));
        return;
    }
    m_reply = m_net->get(makeRequest(m_api, true));
    QNetworkReply* reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_reply = nullptr;
        if (reply->error() != QNetworkReply::NoError) {
            emit checked(false, {}, QStringLiteral("Sem conexão com a página de versões (%1).").arg(reply->errorString()));
            return;
        }
        Release r;
        QString err;
        if (!parseRelease(reply->readAll(), &r, &err)) {
            emit checked(false, {}, err);
            return;
        }
        emit checked(compareVersions(r.version, m_current) > 0, r, {});
    });
}

void Updater::download(const Release& r)
{
    if (m_reply)
        return;
    if (!allowed(r.installerUrl) || (r.sha256.isEmpty() && !allowed(r.sha256Url))) {
        emit downloaded({}, QStringLiteral("Endereço do instalador não permitido."));
        return;
    }
    if (r.sha256.isEmpty())
        fetchSha(r);
    else
        startInstaller(r);
}

void Updater::fetchSha(const Release& r)
{
    m_reply = m_net->get(makeRequest(r.sha256Url, false));
    QNetworkReply* reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, r]() {
        reply->deleteLater();
        m_reply = nullptr;
        Release withSha = r;
        withSha.sha256 = reply->error() == QNetworkReply::NoError ? parseSha256File(reply->readAll()) : QString();
        if (withSha.sha256.isEmpty()) {
            emit downloaded({}, QStringLiteral("Não foi possível ler a soma de verificação do instalador."));
            return;
        }
        startInstaller(withSha);
    });
}

void Updater::startInstaller(const Release& r)
{
    QDir().mkpath(downloadDir());
    const QString path = QDir(downloadDir()).filePath(r.installerName);
    if (QFile::exists(path) && sha256OfFile(path) == r.sha256) {   // já baixado antes
        emit downloaded(path, {});
        return;
    }
    delete m_file;
    m_file = new QFile(path + QStringLiteral(".parcial"));
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit downloaded({}, QStringLiteral("Não foi possível gravar em %1.").arg(downloadDir()));
        return;
    }
    m_reply = m_net->get(makeRequest(r.installerUrl, false));
    QNetworkReply* reply = m_reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (m_file)
            m_file->write(reply->readAll());
    });
    connect(reply, &QNetworkReply::downloadProgress, this, &Updater::progress);
    connect(reply, &QNetworkReply::finished, this, [this, reply, r]() {
        reply->deleteLater();
        m_reply = nullptr;
        // redirecionamentos: o destino final também precisa ser do GitHub
        if (reply->error() != QNetworkReply::NoError || !allowed(reply->url())) {
            m_file->remove();
            emit downloaded({}, reply->error() != QNetworkReply::NoError
                                    ? QStringLiteral("Falha ao baixar o instalador (%1).").arg(reply->errorString())
                                    : QStringLiteral("O download foi redirecionado para um endereço não permitido."));
            return;
        }
        m_file->write(reply->readAll());
        finishDownload(r);
    });
}

void Updater::finishDownload(const Release& r)
{
    const QString part = m_file->fileName();
    m_file->close();
    const QString path = part.left(part.size() - int(qstrlen(".parcial")));
    if (sha256OfFile(part) != r.sha256) {
        QFile::remove(part);
        emit downloaded({}, QStringLiteral("O instalador baixado não confere com a soma de verificação publicada; foi descartado."));
        return;
    }
    QFile::remove(path);
    if (!QFile::rename(part, path)) {
        emit downloaded({}, QStringLiteral("Não foi possível guardar o instalador baixado."));
        return;
    }
    emit downloaded(path, {});
}

} // namespace update
