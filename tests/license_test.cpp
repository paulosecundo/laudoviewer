// Licenças: assinatura, validade, computador, relógio atrasado, arquivo da chave privada e diálogo de ativação.
#include <QCheckBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
#include "core/License.h"
#include "licenses/LicenseManagerWindow.h"
#include "ui/LicenseDialog.h"
#include <QTableWidget>

using namespace license;

class LicenseTest : public QObject {
    Q_OBJECT
    QByteArray m_sk, m_pk;

    Info sample() const
    {
        return Info{QStringLiteral("AB12CD34"), QStringLiteral("Dra. Conceição Araújo"), QDate(2026, 12, 1),
                    QDate(2027, 5, 31), QString()};
    }

private slots:
    void initTestCase()
    {
        // preferências isoladas dos testes
        QCoreApplication::setOrganizationName(QStringLiteral("LaudoViewerTesteLicenca"));
        QCoreApplication::setApplicationName(QStringLiteral("LaudoViewerTesteLicenca"));
        QSettings().clear();
        QVERIFY(generateKeyPair(&m_sk, &m_pk));
        QCOMPARE(m_sk.size(), 64);
        QCOMPARE(m_pk.size(), 32);
        QCOMPARE(publicKeyOf(m_sk), m_pk);
    }

    void cleanupTestCase() { QSettings().clear(); }

    void roundTrip()
    {
        const QString key = encode(sample(), m_sk);
        QVERIFY(key.startsWith(QStringLiteral("LV1-")));
        QVERIFY(!key.contains(QLatin1Char('=')) && !key.contains(QLatin1Char('+')) && !key.contains(QLatin1Char('/')));
        Info i;
        QCOMPARE(decode(key, m_pk, &i), Status::Valid);
        QCOMPARE(i.name, sample().name);
        QCOMPARE(i.id, sample().id);
        QCOMPARE(i.issued, sample().issued);
        QCOMPARE(i.expires, sample().expires);
        QVERIFY(i.machine.isEmpty());
        // quebras de linha e espaços ao colar não atrapalham
        QString pasted = key;
        pasted.insert(30, QStringLiteral("\r\n  "));
        QCOMPARE(decode(QStringLiteral("  ") + pasted + QStringLiteral("\n"), m_pk, &i), Status::Valid);
        // a mensagem inteira colada (texto antes e depois da chave)
        const QString msg = QStringLiteral("Olá! Sua chave do Natila Dicom Viewer:\n\n") + key +
                            QStringLiteral("\n\nVálida até 03/12/2028. Uso não médico.");
        QCOMPARE(decode(msg, m_pk, &i), Status::Valid);
        // chave quebrada em linhas pelo e-mail e texto logo na linha seguinte
        QString wrapped = key;
        for (int at = 60; at < wrapped.size(); at += 62)
            wrapped.insert(at, QStringLiteral("\r\n"));
        QCOMPARE(decode(QStringLiteral("Chave:\r\n") + wrapped + QStringLiteral("\r\nObrigado"), m_pk, &i), Status::Valid);
        QCOMPARE(decode(QStringLiteral("texto sem chave"), m_pk, &i), Status::Malformed);
    }

    void tamperingAndForeignKeys()
    {
        const QString key = encode(sample(), m_sk);
        // troca um caractere no meio
        QString bad = key;
        bad[20] = bad[20] == QLatin1Char('A') ? QLatin1Char('B') : QLatin1Char('A');
        const Status s = decode(bad, m_pk, nullptr);
        QVERIFY(s == Status::BadSignature || s == Status::Malformed);
        // outra chave pública (licença feita por outra pessoa)
        QByteArray otherSk, otherPk;
        generateKeyPair(&otherSk, &otherPk);
        QCOMPARE(decode(key, otherPk, nullptr), Status::BadSignature);
        QCOMPARE(decode(encode(sample(), otherSk), m_pk, nullptr), Status::BadSignature);
        // alterar a validade no texto e reassinar sem a chave certa não funciona: só a assinatura original vale
        QCOMPARE(decode(QString(), m_pk, nullptr), Status::Missing);
        QCOMPARE(decode(QStringLiteral("abc"), m_pk, nullptr), Status::Malformed);
        QCOMPARE(decode(QStringLiteral("LV1-!!!!"), m_pk, nullptr), Status::Malformed);
        QCOMPARE(decode(QStringLiteral("LV1-AAAA"), m_pk, nullptr), Status::Malformed);
        QVERIFY(encode(sample(), QByteArray(10, 'x')).isEmpty());
        // a chave oficial embutida tem o tamanho certo e não aceita licenças desta chave de teste
        QCOMPARE(productionPublicKey().size(), 32);
        QCOMPARE(decode(key, productionPublicKey(), nullptr), Status::BadSignature);
    }

    void expiry()
    {
        const QString key = encode(sample(), m_sk);
        Check c = verify(key, m_pk, QDate(2027, 1, 1), QString());
        QVERIFY(c.ok());
        QCOMPARE(c.daysLeft, int(QDate(2027, 1, 1).daysTo(QDate(2027, 5, 31))));
        QVERIFY2(c.message().contains(QStringLiteral("31/05/2027")), qPrintable(c.message()));
        c = verify(key, m_pk, QDate(2027, 5, 31), QString());   // último dia ainda vale
        QVERIFY(c.ok());
        QCOMPARE(c.daysLeft, 0);
        QVERIFY(c.message().contains(QStringLiteral("até hoje")));
        c = verify(key, m_pk, QDate(2027, 6, 1), QString());
        QCOMPARE(c.status, Status::Expired);
        QVERIFY(c.message().contains(QStringLiteral("venceu em 31/05/2027")));
        QCOMPARE(c.info.name, sample().name);   // dados lidos mesmo vencida
    }

    void clockBack()
    {
        const QString key = encode(sample(), m_sk);
        // antes da emissão (um dia de folga)
        QVERIFY(verify(key, m_pk, QDate(2026, 11, 30), QString()).ok());
        QCOMPARE(verify(key, m_pk, QDate(2026, 11, 20), QString()).status, Status::ClockBack);
        // antes do último uso registrado
        QCOMPARE(verify(key, m_pk, QDate(2027, 1, 10), QString(), QDate(2027, 3, 1)).status, Status::ClockBack);
        QVERIFY(verify(key, m_pk, QDate(2027, 3, 1), QString(), QDate(2027, 3, 1)).ok());
        // relógio atrasado também não "ressuscita" uma licença vencida
        QCOMPARE(verify(key, m_pk, QDate(2027, 5, 1), QString(), QDate(2027, 7, 1)).status, Status::ClockBack);
    }

    void machineBinding()
    {
        const QString id = machineId();
        QVERIFY2(QRegularExpression(QStringLiteral("^[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$"))
                     .match(id)
                     .hasMatch(),
                 qPrintable(id));
        QCOMPARE(machineId(), id);   // estável
        Info i = sample();
        i.machine = id;
        const QString key = encode(i, m_sk);
        QVERIFY(verify(key, m_pk, QDate(2027, 1, 1), id).ok());
        QVERIFY(verify(key, m_pk, QDate(2027, 1, 1), id.toLower()).ok());
        const Check c = verify(key, m_pk, QDate(2027, 1, 1), QStringLiteral("2222-3333-4444"));
        QCOMPARE(c.status, Status::OtherMachine);
        QVERIFY(c.message().contains(id));
        QCOMPARE(newLicenseId().size(), 8);
        QVERIFY(newLicenseId() != newLicenseId());
    }

    void secretKeyFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("chave.txt"));
        QVERIFY(saveSecretKeyFile(path, m_sk));
        QString err;
        QCOMPARE(loadSecretKeyFile(path, &err), m_sk);
        // corrompida: pública não corresponde
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray text = f.readAll();
        f.close();
        const int at = text.indexOf("publica: ") + 9;
        text[at] = text[at] == 'a' ? 'b' : 'a';
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(text);
        f.close();
        QVERIFY(loadSecretKeyFile(path, &err).isEmpty());
        QVERIFY(!err.isEmpty());
        QVERIFY(loadSecretKeyFile(dir.filePath(QStringLiteral("nao-existe.txt")), &err).isEmpty());
        // salvo pelo Bloco de Notas: BOM e CRLF
        QVERIFY(saveSecretKeyFile(path + QStringLiteral(".2"), m_sk));
        QFile g(path + QStringLiteral(".2"));
        QVERIFY(g.open(QIODevice::ReadOnly));
        QByteArray t = g.readAll().replace("\n", "\r\n");
        g.close();
        QVERIFY(g.open(QIODevice::WriteOnly | QIODevice::Truncate));
        g.write("\xEF\xBB\xBF" + t);
        g.close();
        QCOMPARE(loadSecretKeyFile(path + QStringLiteral(".2"), &err), m_sk);
    }

    void storage()
    {
        QSettings().clear();
        QVERIFY(storedKey().isEmpty());
        QVERIFY(!lastSeen().isValid());
        QVERIFY(!noticeAccepted());
        store(QStringLiteral(" LV1-ab\ncd "));
        QCOMPARE(storedKey(), QStringLiteral("LV1-abcd"));
        touch(QDate(2027, 2, 1));
        touch(QDate(2027, 1, 1));   // nunca volta
        QCOMPARE(lastSeen(), QDate(2027, 2, 1));
        setNoticeAccepted(true);
        QVERIFY(noticeAccepted());
        QVERIFY(usageNotice().contains(QStringLiteral("ANVISA")));
        QVERIFY(usageNotice().contains(QStringLiteral("NÃO MÉDICO")));
        QSettings().clear();
    }

    void installerNoticeMatches()
    {
        // o aviso do instalador é o mesmo texto do programa
        QFile f(QStringLiteral(LV_SOURCE_DIR "/installer/aviso-de-uso.txt"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString text = QString::fromUtf8(f.readAll());
        text.remove(QChar(0xFEFF)).remove(QLatin1Char('\r'));
        QCOMPARE(text.trimmed(), usageNotice().trimmed());
    }

    void activationDialog()
    {
        QSettings().clear();
        LicenseDialog dlg(LicenseDialog::Mode::Required);
        dlg.setPublicKey(m_pk);
        dlg.setToday(QDate(2027, 1, 1));
        auto* status = dlg.findChild<QLabel*>(QStringLiteral("estadoLicenca"));
        auto* accept = dlg.findChild<QCheckBox*>(QStringLiteral("aceitoAviso"));
        auto* keyEdit = dlg.findChild<QPlainTextEdit*>(QStringLiteral("chaveLicenca"));
        auto* activate = dlg.findChild<QPushButton*>(QStringLiteral("ativarLicenca"));
        QVERIFY(status && accept && keyEdit && activate);
        QVERIFY(status->text().contains(QStringLiteral("Nenhuma licença")));
        QVERIFY(!accept->isChecked());
        dlg.show();

        // vencida: recusa e explica
        Info old = sample();
        old.expires = QDate(2026, 12, 20);
        keyEdit->setPlainText(encode(old, m_sk));
        accept->setChecked(true);
        activate->click();
        QVERIFY(status->text().contains(QStringLiteral("venceu")));
        QVERIFY(storedKey().isEmpty());
        QVERIFY(dlg.isVisible());

        // válida, mas sem aceitar o aviso: não ativa
        QSettings().clear();
        accept->setChecked(false);
        const QString key = encode(sample(), m_sk);
        keyEdit->setPlainText(key);
        activate->click();
        QVERIFY(status->text().contains(QStringLiteral("aviso de uso")));
        QVERIFY(storedKey().isEmpty());

        // aceita: grava, registra o uso e fecha
        accept->setChecked(true);
        activate->click();
        QCOMPARE(storedKey(), key);
        QVERIFY(noticeAccepted());
        QCOMPARE(lastSeen(), QDate(2027, 1, 1));
        QCOMPARE(dlg.result(), int(QDialog::Accepted));
        QVERIFY(!dlg.isVisible());

        // consulta: mostra a validade
        LicenseDialog manage(LicenseDialog::Mode::Manage);
        manage.setPublicKey(m_pk);
        manage.setToday(QDate(2027, 1, 1));
        const QString text = manage.findChild<QLabel*>(QStringLiteral("estadoLicenca"))->text();
        QVERIFY2(text.contains(QStringLiteral("Conceição")) && text.contains(QStringLiteral("31/05/2027")) &&
                     text.contains(QStringLiteral("AB12CD34")),
                 qPrintable(text));
        QVERIFY(manage.findChild<QCheckBox*>(QStringLiteral("aceitoAviso"))->isChecked());
        QSettings().clear();
    }

    void registryAndSituation()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("reg.json"));
        Issued a{sample(), QStringLiteral("a@b.com"), QStringLiteral("residente"), encode(sample(), m_sk)};
        QVERIFY(saveRegistry(path, {a}));
        const auto back = loadRegistry(path);
        QCOMPARE(back.size(), 1);
        QCOMPARE(back[0].info.name, a.info.name);
        QCOMPARE(back[0].info.expires, a.info.expires);
        QCOMPARE(back[0].contact, a.contact);
        QCOMPARE(back[0].key, a.key);
        QVERIFY(loadRegistry(dir.filePath(QStringLiteral("nada.json"))).isEmpty());
        const Info i = sample();   // vence 31/05/2027
        QCOMPARE(situation(i, QDate(2027, 1, 1)), QStringLiteral("Válida (150 dias)"));
        QCOMPARE(situation(i, QDate(2027, 5, 26)), QStringLiteral("Vence em 5 dias"));
        QCOMPARE(situation(i, QDate(2027, 5, 30)), QStringLiteral("Vence amanhã"));
        QCOMPARE(situation(i, QDate(2027, 5, 31)), QStringLiteral("Vence hoje"));
        QCOMPARE(situation(i, QDate(2027, 6, 3)), QStringLiteral("Vencida há 3 dias"));
        const QString msg = shareMessage(a);
        QVERIFY(msg.contains(a.key) && msg.contains(QStringLiteral("31/05/2027")) && msg.contains(QStringLiteral("ANVISA")));
    }

    void managerWindow()
    {
        QTemporaryDir dir;
        LicenseManagerWindow w;
        QVERIFY(w.issue().isEmpty());   // sem chave privada
        const QString keyPath = dir.filePath(QStringLiteral("chave.txt"));
        QVERIFY(w.createKeyFile(keyPath));
        QVERIFY(!w.createKeyFile(keyPath));   // não sobrescreve
        const QByteArray pk = w.publicKey();
        QCOMPARE(pk.size(), 32);
        QVERIFY(w.findChild<QLabel*>(QStringLiteral("estadoChave"))->text().contains(QStringLiteral("não é a desta versão")));
        w.setToday(QDate(2027, 1, 10));
        QVERIFY(w.issue().isEmpty());   // falta o nome
        w.setName(QStringLiteral("  Dr.  Fulano de Tal "));
        w.setContact(QStringLiteral("fulano@exemplo.com"));
        w.setValidityDays(90);
        w.setMachine(QStringLiteral("abc"));
        QVERIFY(w.issue().isEmpty());   // computador em formato errado
        w.setMachine(machineId().toLower());
        const QString key = w.issue();
        QVERIFY(!key.isEmpty());
        const Check c = verify(key, pk, QDate(2027, 1, 10), machineId());
        QVERIFY(c.ok());
        QCOMPARE(c.info.name, QStringLiteral("Dr. Fulano de Tal"));
        QCOMPARE(c.info.issued, QDate(2027, 1, 10));
        QCOMPARE(c.info.expires, QDate(2027, 4, 10));
        QCOMPARE(c.info.machine, machineId());
        // data escolhida
        w.setMachine(QString());
        w.setName(QStringLiteral("Outra Pessoa"));
        w.setValidityDays(0);
        w.setExpiry(QDate(2027, 2, 1));
        const QString key2 = w.issue();
        QCOMPARE(verify(key2, pk, QDate(2027, 2, 1), QStringLiteral("2222-2222-2222")).status, Status::Valid);
        QCOMPARE(verify(key2, pk, QDate(2027, 2, 2), QString()).status, Status::Expired);
        w.setExpiry(QDate(2027, 1, 1));
        QVERIFY(w.issue().isEmpty());   // validade no passado
        // registro gravado ao lado da chave e relido ao abrir de novo
        QCOMPARE(w.issued().size(), 2);
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("licencas-emitidas.json"))));
        LicenseManagerWindow w2;
        QVERIFY(w2.openKeyFile(keyPath));
        QCOMPARE(w2.issued().size(), 2);
        QCOMPARE(w2.issued()[0].contact, QStringLiteral("fulano@exemplo.com"));
        auto* table = w2.findChild<QTableWidget*>(QStringLiteral("registro"));
        QCOMPARE(table->rowCount(), 2);
        // renovar: mesmos dados, nova validade a partir do vencimento atual
        w2.setToday(QDate(2027, 3, 1));
        w2.renew(0);
        const QString renewed = w2.issue();
        const Check r = verify(renewed, pk, QDate(2027, 3, 1), machineId());
        QVERIFY(r.ok());
        QCOMPARE(r.info.expires, QDate(2027, 4, 10).addDays(90));
        QCOMPARE(w2.issued().size(), 3);
        w2.removeRow(1);
        QCOMPARE(loadRegistry(w2.registryFile()).size(), 2);
        QVERIFY(!w2.openKeyFile(dir.filePath(QStringLiteral("licencas-emitidas.json"))));   // não é uma chave
    }
};

QTEST_MAIN(LicenseTest)
#include "license_test.moc"
