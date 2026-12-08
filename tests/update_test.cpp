// Testes da atualização automática: versões, leitura da página de versões, endereços permitidos, download conferido.
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "core/Settings.h"
#include "core/Updater.h"
#include "ui/MainWindow.h"

using namespace update;

static QByteArray releaseJson(const QString& version, const QUrl& installer, const QString& sha, const QUrl& shaFile = {})
{
    QJsonArray assets;
    QJsonObject inst{{QStringLiteral("name"), QStringLiteral("LaudoViewer-Instalador-%1.exe").arg(version)},
                     {QStringLiteral("browser_download_url"), installer.toString()},
                     {QStringLiteral("size"), 10}};
    if (!sha.isEmpty())
        inst.insert(QStringLiteral("digest"), QStringLiteral("sha256:") + sha);
    assets.append(inst);
    if (shaFile.isValid())
        assets.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("LaudoViewer-Instalador-%1.exe.sha256").arg(version)},
                                  {QStringLiteral("browser_download_url"), shaFile.toString()}});
    assets.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("outro.zip")},
                              {QStringLiteral("browser_download_url"), QStringLiteral("https://github.com/z")}});
    const QJsonObject o{{QStringLiteral("tag_name"), QStringLiteral("v") + version},
                        {QStringLiteral("body"), QStringLiteral("Novidades da versão ") + version},
                        {QStringLiteral("html_url"), QStringLiteral("https://github.com/x/y/releases/v") + version},
                        {QStringLiteral("draft"), false},
                        {QStringLiteral("prerelease"), false},
                        {QStringLiteral("assets"), assets}};
    return QJsonDocument(o).toJson();
}

class UpdateTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    QString write(const QString& name, const QByteArray& data)
    {
        const QString p = m_dir.filePath(name);
        QFile f(p);
        f.open(QIODevice::WriteOnly);
        f.write(data);
        return p;
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("LaudoViewerTeste"));
        QCoreApplication::setApplicationName(QStringLiteral("update_test"));
        QSettings().clear();
        QDir(downloadDir()).removeRecursively();
    }

    void versions()
    {
        QVERIFY(compareVersions(QStringLiteral("0.10.0"), QStringLiteral("0.9.3")) > 0);
        QVERIFY(compareVersions(QStringLiteral("v0.36.0"), QStringLiteral("0.36.0")) == 0);
        QVERIFY(compareVersions(QStringLiteral("0.36"), QStringLiteral("0.36.1")) < 0);
        QVERIFY(compareVersions(QStringLiteral("1.0.0"), QStringLiteral("0.99.99")) > 0);
        QVERIFY(compareVersions(QStringLiteral("0.37.0-beta"), QStringLiteral("0.37.0")) == 0);
    }

    void parsing()
    {
        Release r;
        QString err;
        const QString sha(64, QLatin1Char('a'));
        QVERIFY(parseRelease(releaseJson(QStringLiteral("0.37.0"), QUrl(QStringLiteral("https://github.com/a.exe")), sha), &r, &err));
        QCOMPARE(r.version, QStringLiteral("0.37.0"));
        QCOMPARE(r.installerName, QStringLiteral("LaudoViewer-Instalador-0.37.0.exe"));
        QCOMPARE(r.sha256, sha);
        QVERIFY(r.notes.contains(QStringLiteral("Novidades")));
        // sem "digest": usa o arquivo .sha256 publicado junto
        QVERIFY(parseRelease(releaseJson(QStringLiteral("0.37.0"), QUrl(QStringLiteral("https://github.com/a.exe")), {},
                                         QUrl(QStringLiteral("https://github.com/a.exe.sha256"))),
                             &r, &err));
        QVERIFY(r.sha256.isEmpty() && r.sha256Url.isValid());
        // sem soma de verificação nenhuma: recusa
        QVERIFY(!parseRelease(releaseJson(QStringLiteral("0.37.0"), QUrl(QStringLiteral("https://github.com/a.exe")), {}), &r, &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(!parseRelease("{\"tag_name\":\"v1\",\"prerelease\":true}", &r, &err));
        QVERIFY(!parseRelease("lixo", &r, &err));
        QCOMPARE(parseSha256File(QByteArray(64, 'B') + "  LaudoViewer-Instalador-0.37.0.exe\n"), QString(64, QLatin1Char('b')));
        QVERIFY(parseSha256File("curto").isEmpty());
    }

    void trustedUrls()
    {
        QVERIFY(isTrustedUrl(QUrl(QStringLiteral("https://github.com/paulosecundo/laudoviewer/releases/download/v1/a.exe"))));
        QVERIFY(isTrustedUrl(QUrl(QStringLiteral("https://objects.githubusercontent.com/x"))));
        QVERIFY(isTrustedUrl(QUrl(QStringLiteral("https://api.github.com/repos/a/b/releases/latest"))));
        QVERIFY(!isTrustedUrl(QUrl(QStringLiteral("http://github.com/a.exe"))));            // sem HTTPS
        QVERIFY(!isTrustedUrl(QUrl(QStringLiteral("https://github.com.example.org/a.exe"))));
        QVERIFY(!isTrustedUrl(QUrl(QStringLiteral("https://evilgithubusercontent.com/a.exe"))));
        QVERIFY(!isTrustedUrl(QUrl::fromLocalFile(QStringLiteral("/tmp/a.exe"))));
        const QStringList a = installerArguments(false, true);
        QVERIFY(a.contains(QStringLiteral("/VERYSILENT")) && a.contains(QStringLiteral("/CURRENTUSER")) && a.contains(QStringLiteral("/RELANCAR=1")));
        QVERIFY(installerArguments(true, false).contains(QStringLiteral("/ALLUSERS")));
        QVERIFY(!installerArguments(true, false).contains(QStringLiteral("/RELANCAR=1")));
    }

    void checkAndDownload()
    {
        const QByteArray payload = QByteArray("instalador de teste ").repeated(500);
        const QString sha = QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
        const QUrl inst = QUrl::fromLocalFile(write(QStringLiteral("LaudoViewer-Instalador-0.99.0.exe"), payload));
        const QUrl api = QUrl::fromLocalFile(write(QStringLiteral("latest.json"), releaseJson(QStringLiteral("0.99.0"), inst, sha)));

        Updater u;
        u.setCurrentVersion(QStringLiteral("0.36.0"));
        u.setApiUrl(api);
        // endereço local recusado sem a liberação dos testes
        QSignalSpy refused(&u, &Updater::checked);
        u.check();
        QTRY_COMPARE(refused.count(), 1);
        QVERIFY(!refused.at(0).at(2).toString().isEmpty());

        u.setAllowLocalFiles(true);
        QSignalSpy checked(&u, &Updater::checked);
        u.check();
        QTRY_COMPARE(checked.count(), 1);
        QVERIFY(checked.at(0).at(2).toString().isEmpty());
        QVERIFY(checked.at(0).at(0).toBool());   // 0.99.0 > 0.36.0
        const Release r = checked.at(0).at(1).value<Release>();
        QCOMPARE(r.version, QStringLiteral("0.99.0"));

        QSignalSpy done(&u, &Updater::downloaded);
        u.download(r);
        QTRY_COMPARE(done.count(), 1);
        const QString path = done.at(0).at(0).toString();
        QVERIFY2(done.at(0).at(1).toString().isEmpty(), qPrintable(done.at(0).at(1).toString()));
        QVERIFY(path.startsWith(downloadDir()));
        QCOMPARE(sha256OfFile(path), sha);

        // mesma versão: não há atualização
        u.setCurrentVersion(QStringLiteral("0.99.0"));
        QSignalSpy same(&u, &Updater::checked);
        u.check();
        QTRY_COMPARE(same.count(), 1);
        QVERIFY(!same.at(0).at(0).toBool());

        // soma que não confere: descarta o arquivo
        QFile::remove(path);
        Release bad = r;
        bad.sha256 = QString(64, QLatin1Char('0'));
        QSignalSpy badDone(&u, &Updater::downloaded);
        u.download(bad);
        QTRY_COMPARE(badDone.count(), 1);
        QVERIFY(badDone.at(0).at(0).toString().isEmpty());
        QVERIFY(badDone.at(0).at(1).toString().contains(QStringLiteral("não confere")));
        QVERIFY(!QFile::exists(path));
        QVERIFY(!QFile::exists(path + QStringLiteral(".parcial")));

        // soma pelo arquivo .sha256
        const QUrl shaFile = QUrl::fromLocalFile(write(QStringLiteral("inst.sha256"), sha.toLatin1() + "  LaudoViewer-Instalador-0.99.0.exe\n"));
        Release viaFile = r;
        viaFile.sha256.clear();
        viaFile.sha256Url = shaFile;
        QSignalSpy fileDone(&u, &Updater::downloaded);
        u.download(viaFile);
        QTRY_COMPARE(fileDone.count(), 1);
        QVERIFY2(fileDone.at(0).at(1).toString().isEmpty(), qPrintable(fileDone.at(0).at(1).toString()));
        QFile::remove(fileDone.at(0).at(0).toString());
    }

    void mainWindowFlow()
    {
        const QByteArray payload("instalador");
        const QString sha = QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
        const QUrl inst = QUrl::fromLocalFile(write(QStringLiteral("LaudoViewer-Instalador-0.98.0.exe"), payload));
        const QUrl api = QUrl::fromLocalFile(write(QStringLiteral("latest2.json"), releaseJson(QStringLiteral("0.98.0"), inst, sha)));
        MainWindow w;
        QVERIFY(w.findChild<QAction*>(QStringLiteral("procurar_atualizacoes")));
        QVERIFY(appSettings().autoUpdate);   // ligada por padrão
        w.updater()->setApiUrl(api);
        w.updater()->setAllowLocalFiles(true);
        w.updater()->setProperty("permitirSemWindows", true);
        w.updater()->setCurrentVersion(QStringLiteral("0.36.0"));
        QSignalSpy ready(&w, &MainWindow::updateReady);
        w.checkForUpdates(true);
        QTRY_COMPARE(ready.count(), 1);
        QVERIFY2(!ready.at(0).at(0).toString().isEmpty(), qPrintable(ready.at(0).at(1).toString()));
        QCOMPARE(w.pendingInstaller(), ready.at(0).at(0).toString());
        QVERIFY(QSettings().value(QStringLiteral("atualizacao/ultimaVerificacao")).toDateTime().isValid());
        // de novo: já baixada, não baixa outra vez
        w.checkForUpdates(true);
        QTRY_COMPARE(ready.count(), 2);
        QCOMPARE(ready.at(1).at(0).toString(), w.pendingInstaller());
        QFile::remove(w.pendingInstaller());
    }

    void cleanupTestCase()
    {
        QDir(downloadDir()).removeRecursively();
        QSettings().clear();
    }
};

QTEST_MAIN(UpdateTest)
#include "update_test.moc"
