// Testes da fase 3: banco local, importação, anonimização, servidor de recebimento e consulta/baixar do PACS.
// A parte de PACS usa o dcmqrscp e o storescu do DCMTK quando estão instalados (senão é pulada).
#include <QProcess>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTableWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "core/StudyLayout.h"
#include <QSqlQuery>
#include <QSqlDatabase>

#include "TestDicom.h"
#include "core/Anonymizer.h"
#include "core/DicomIndexer.h"
#include "core/DicomNetwork.h"
#include "core/MediaExporter.h"
#include "core/Settings.h"
#include "core/StudyDatabase.h"
#include "ui/MainWindow.h"
#include "ui/StudyBrowser.h"
#include "ui/Viewport.h"

static const QByteArray kStudyA = "1.2.826.0.1.99.40.1";
static const QByteArray kStudyB = "1.2.826.0.1.99.40.2";
static const QByteArray kStudyC = "1.2.826.0.1.99.40.3"; // anterior do paciente do estudo A

// Mini-PACS do DCMTK (dcmqrscp) com os arquivos de teste carregados
class TestPacs {
public:
    QProcess process;
    DicomNode node;
    QString error;

    bool start(const QString& dir, int port, int destPort, const QStringList& files,
               const QStringList& extraArgs = {})
    {
        QDir().mkpath(dir + QStringLiteral("/db"));
        const QString cfg = dir + QStringLiteral("/dcmqrscp.cfg");
        QFile f(cfg);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        f.write(QStringLiteral("NetworkTCPPort = %1\nMaxPDUSize = 16384\nMaxAssociations = 16\n"
                               "HostTable BEGIN\nlaudo = (LAUDOTESTE, 127.0.0.1, %2)\nHostTable END\n"
                               "VendorTable BEGIN\nVendorTable END\n"
                               "AETable BEGIN\nPACSTESTE %3/db RW (100, 1024mb) ANY\nAETable END\n")
                    .arg(port).arg(destPort).arg(dir).toUtf8());
        f.close();
        process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process.start(QStringLiteral("dcmqrscp"), extraArgs + QStringList{QStringLiteral("-c"), cfg});
        if (!process.waitForStarted())
            return false;
        node = {QStringLiteral("PACS do teste"), QStringLiteral("PACSTESTE"), QStringLiteral("127.0.0.1"), port, false};
        bool up = false;
        for (int i = 0; i < 50 && !up; ++i) {
            up = dicomnet::echo(QStringLiteral("LAUDOTESTE"), node, &error, 2);
            if (!up)
                QTest::qWait(100);
        }
        if (!up)
            return false;
        const QStringList store{QStringLiteral("-aet"), QStringLiteral("CARGA"), QStringLiteral("-aec"),
                                QStringLiteral("PACSTESTE"), QStringLiteral("127.0.0.1"), QString::number(port)};
        return QProcess::execute(QStringLiteral("storescu"), store + files) == 0;
    }
    ~TestPacs()
    {
        process.kill();
        process.waitForFinished();
    }
};

class LibraryTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_tmp;
    QString m_src;       // arquivos de origem
    QStringList m_filesA, m_filesB, m_filesC;
    int m_basePort = 0;

    static TestImage img(const QByteArray& study, const QByteArray& series, const QByteArray& modality, int i)
    {
        TestImage t;
        t.studyUid = study;
        t.seriesUid = series;
        t.modality = modality;
        t.sopClass = modality == "MR" ? "1.2.840.10008.5.1.4.1.1.4"
                     : modality == "MG" ? "1.2.840.10008.5.1.4.1.1.1.2"
                                        : UID_CTImageStorage;
        t.instanceNumber = i + 1;
        if (study == kStudyA) {
            t.charset = "ISO_IR 192";
            t.patientName = "SILVA^JOSÉ";
            t.patientId = "123";
            t.studyDate = "20261110";
            t.birthDate = "19700315";
            t.studyDescription = "TC E RM DE CRÂNIO";
            t.accession = "AC777";
            t.institution = "HOSPITAL TESTE";
            t.seriesNumber = modality == "MR" ? 3 : 2;
        } else {
            t.patientName = "SOUZA^MARIA";
            t.patientId = "456";
            t.studyDate = "20250105";
            t.studyDescription = "MAMOGRAFIA";
            t.seriesNumber = 1;
        }
        return t;
    }

    static bool hasTool(const char* name) { return !QStandardPaths::findExecutable(QString::fromLatin1(name)).isEmpty(); }

private slots:
    // cada teste começa sem a distribuição de quadros gravada por outro
    void init()
    {
        QFile::remove(studylayout::storagePath());
        QSettings().remove(QStringLiteral("ultimoLayout"));
    }

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("LaudoViewerTeste"));
        QCoreApplication::setApplicationName(QStringLiteral("library_test"));
        dicomutil::registerCodecs();
        m_src = m_tmp.filePath(QStringLiteral("origem"));
        QDir().mkpath(m_src);
        auto write = [this](const TestImage& t, QStringList& list) {
            const QString p = QDir(m_src).filePath(QStringLiteral("f%1.dcm").arg(m_filesA.size() + m_filesB.size()));
            QVERIFY(writeTestImage(p, t));
            list << p;
        };
        for (int i = 0; i < 3; ++i)
            write(img(kStudyA, "1.2.826.0.1.99.40.1.1", "CT", i), m_filesA);
        for (int i = 0; i < 2; ++i)
            write(img(kStudyA, "1.2.826.0.1.99.40.1.2", "MR", i), m_filesA);
        for (int i = 0; i < 2; ++i)
            write(img(kStudyB, "1.2.826.0.1.99.40.2.1", "MG", i), m_filesB);
        QDir().mkpath(m_tmp.filePath(QStringLiteral("anterior")));
        for (int i = 0; i < 3; ++i) {
            TestImage t = img(kStudyA, "1.2.826.0.1.99.40.3.1", "CT", i);
            t.studyUid = kStudyC;
            t.studyDate = "20251110";
            t.studyDescription = "TC DE CRÂNIO (ANTERIOR)";
            const QString p = m_tmp.filePath(QStringLiteral("anterior/c%1.dcm").arg(i));
            QVERIFY(writeTestImage(p, t));
            m_filesC << p;
        }
        QFile junk(QDir(m_src).filePath(QStringLiteral("leiame.txt")));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write(QByteArray(200, 'x'));
        m_basePort = 21000 + int(QCoreApplication::applicationPid() % 20000);
    }

    void normalize()
    {
        QCOMPARE(StudyDatabase::normalizeText(QStringLiteral("José  da Conceição")), QStringLiteral("JOSE DA CONCEICAO"));
    }

    void importAndSearch()
    {
        const QString lib = m_tmp.filePath(QStringLiteral("biblioteca1"));
        {
            StudyDatabase db(lib);
            QString err;
            QVERIFY2(db.open(&err), qPrintable(err));
            const QStringList files = DicomIndexer::collectFiles({m_src});
            std::atomic<int> progress{0};
            const ImportResult r = db.importFiles(files, true, &progress);
            QCOMPARE(r.imported, 7);
            QCOMPARE(r.failed, 0);
            QCOMPARE(r.studyUids.size(), 2);
            QCOMPARE(progress.load(), files.size());

            // Busca por nome sem acento e minúsculas, ID, período, modalidade e texto
            StudyQuery q;
            q.patientName = QStringLiteral("jose silva");
            QCOMPARE(int(db.search(q).size()), 0); // ordem das partes importa (sobrenome primeiro no DICOM)
            q.patientName = QStringLiteral("silva josé");
            auto rows = db.search(q);
            QCOMPARE(int(rows.size()), 1);
            QCOMPARE(rows[0].patientName, QStringLiteral("SILVA JOSÉ"));
            QCOMPARE(rows[0].modalities, QStringLiteral("CT/MR"));
            QCOMPARE(rows[0].numImages, 5);
            QCOMPARE(rows[0].numSeries, 2);
            QCOMPARE(rows[0].description, QStringLiteral("TC E RM DE CRÂNIO"));
            q = {};
            q.patientId = QStringLiteral("456");
            QCOMPARE(db.search(q).at(0).studyUid, QString::fromLatin1(kStudyB));
            q = {};
            q.from = QDate(2026, 1, 1);
            QCOMPARE(int(db.search(q).size()), 1);
            q.from = QDate(2024, 1, 1);
            q.to = QDate(2025, 12, 31);
            QCOMPARE(db.search(q).at(0).patientId, QStringLiteral("456"));
            q = {};
            q.modality = QStringLiteral("MR");
            QCOMPARE(int(db.search(q).size()), 1);
            q.modality = QStringLiteral("M"); // não pode casar parte da sigla
            QCOMPARE(int(db.search(q).size()), 0);
            q = {};
            q.text = QStringLiteral("AC777");
            QCOMPARE(int(db.search(q).size()), 1);
            QCOMPARE(int(db.search({}).size()), 2);
            QCOMPARE(db.search({}).at(0).studyUid, QString::fromLatin1(kStudyA)); // mais recente primeiro

            // Arquivos copiados para PACIENTE/DATA_hash/Snnnn/
            const QStringList stored = db.studyFiles(QString::fromLatin1(kStudyA));
            QCOMPARE(stored.size(), 5);
            for (const QString& f : stored) {
                QVERIFY(QFile::exists(f));
                QVERIFY(f.startsWith(lib));
                QVERIFY(f.contains(QStringLiteral("/123/20261110_")));
            }
            // Reimportar não duplica
            const ImportResult again = db.importFiles(files, true);
            QCOMPARE(again.imported, 0);
            QCOMPARE(again.skipped, 7);
        }
        // Persistência: abre de novo
        StudyDatabase db(lib);
        QVERIFY(db.open());
        QCOMPARE(int(db.search({}).size()), 2);
        const QStringList stored = db.studyFiles(QString::fromLatin1(kStudyA));
        // O indexador abre a cópia normalmente
        const auto studies = DicomIndexer::index(stored).studies;
        QCOMPARE(int(studies.size()), 1);
        QCOMPARE(int(studies[0]->series.size()), 2);
        // Apagar remove registros, arquivos e pastas vazias
        QVERIFY(db.deleteStudy(QString::fromLatin1(kStudyA), true));
        QCOMPARE(int(db.search({}).size()), 1);
        for (const QString& f : stored)
            QVERIFY(!QFile::exists(f));
        QVERIFY(!QDir(lib + QStringLiteral("/123")).exists());
        QCOMPARE(db.instanceCount(QString::fromLatin1(kStudyA)), 0);
    }

    void importByReference()
    {
        const QString lib = m_tmp.filePath(QStringLiteral("biblioteca2"));
        StudyDatabase db(lib);
        QVERIFY(db.open());
        const ImportResult r = db.importFiles(m_filesB, false);
        QCOMPARE(r.imported, 2);
        const QStringList files = db.studyFiles(QString::fromLatin1(kStudyB));
        QCOMPARE(QSet<QString>(files.begin(), files.end()), QSet<QString>(m_filesB.begin(), m_filesB.end()));
        // Apagar do banco não apaga arquivos que estão fora da biblioteca
        QVERIFY(db.deleteStudy(QString::fromLatin1(kStudyB), true));
        for (const QString& f : m_filesB)
            QVERIFY(QFile::exists(f));
    }

    void cleanupOldStudies()
    {
        const QString lib = m_tmp.filePath(QStringLiteral("biblioteca_limpeza"));
        StudyDatabase db(lib);
        QVERIFY(db.open());
        const ImportResult r = db.importFiles(DicomIndexer::collectFiles({m_src}), true);
        QCOMPARE(r.studyUids.size(), 2);
        const QString oldUid = r.studyUids.first(), newUid = r.studyUids.last();
        const QStringList oldFiles = db.studyFiles(oldUid);
        QVERIFY(!oldFiles.isEmpty());
        // nada tem mais de 30 dias ainda
        QCOMPARE(db.deleteOlderThan(30, {}), 0);
        QCOMPARE(db.deleteOlderThan(0, {}), 0);   // 0 = nunca
        {   // envelhece um dos exames
            QSqlDatabase c = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("envelhecer"));
            c.setDatabaseName(db.databasePath());
            QVERIFY(c.open());
            QSqlQuery q(c);
            QVERIFY(q.exec(QStringLiteral("UPDATE studies SET added_at='2020-01-01T08:00:00' WHERE study_uid='%1'").arg(oldUid)));
            c.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("envelhecer"));
        QCOMPARE(db.studiesAddedBefore(QDateTime::currentDateTime().addDays(-30)), QStringList{oldUid});
        // exame aberto na tela fica
        QCOMPARE(db.deleteOlderThan(30, {oldUid}), 0);
        QCOMPARE(db.deleteOlderThan(30, {}), 1);
        QVERIFY(db.study(oldUid).studyUid.isEmpty());
        QVERIFY(!db.study(newUid).studyUid.isEmpty());
        for (const QString& f : oldFiles)
            QVERIFY(!QFile::exists(f));
    }

    void anonymizer()
    {
        const QString out = m_tmp.filePath(QStringLiteral("anonimo"));
        anonymize::Options opt;
        opt.patientName = QStringLiteral("CASO^AULA");
        opt.patientId = QStringLiteral("CASO1");
        const anonymize::Result r = anonymize::anonymizeFiles(m_filesA, out, opt);
        QCOMPARE(r.written, 5);
        QCOMPARE(r.failed, 0);
        const QStringList files = DicomIndexer::collectFiles({out});
        QCOMPARE(files.size(), 5);
        QSet<QString> studyUids;
        for (const QString& f : files) {
            DcmFileFormat ff;
            QVERIFY(ff.loadFile(dicomutil::toOFFilename(f)).good());
            DcmDataset* ds = ff.getDataset();
            QCOMPARE(dicomutil::getString(ds, DCM_PatientName), QStringLiteral("CASO^AULA"));
            QCOMPARE(dicomutil::getString(ds, DCM_PatientID), QStringLiteral("CASO1"));
            QVERIFY(!ds->tagExists(DCM_PatientBirthDate));
            QVERIFY(!ds->tagExists(DCM_InstitutionName));
            QCOMPARE(dicomutil::getString(ds, DCM_AccessionNumber), QString());
            QCOMPARE(dicomutil::getString(ds, DCM_PatientAge), QStringLiteral("056Y"));
            QCOMPARE(dicomutil::getString(ds, DCM_StudyDate), QStringLiteral("20261110"));
            QCOMPARE(dicomutil::getString(ds, DCM_PatientIdentityRemoved), QStringLiteral("YES"));
            const QString study = dicomutil::getString(ds, DCM_StudyInstanceUID);
            QVERIFY(study != QString::fromLatin1(kStudyA));
            studyUids.insert(study);
            OFString metaSop;
            ff.getMetaInfo()->findAndGetOFString(DCM_MediaStorageSOPInstanceUID, metaSop);
            QCOMPARE(QString::fromLatin1(metaSop.c_str()), dicomutil::getString(ds, DCM_SOPInstanceUID));
        }
        QCOMPARE(studyUids.size(), 1); // UIDs novos, mas consistentes
        const auto studies = DicomIndexer::index(files).studies;
        QCOMPARE(int(studies.size()), 1);
        QCOMPARE(int(studies[0]->series.size()), 2);
    }

    void moveDiagnosisTexts()
    {
        dicomnet::ReceiverStats a, b;
        b.associations = 1;
        b.storeFailures = 3;
        b.lastStoreError = QStringLiteral("disco cheio");
        QVERIFY(dicomnet::moveDiagnosis(a, b, QStringLiteral("AE"), 104).contains(QStringLiteral("3 não puderam ser gravadas neste computador (disco cheio)")));
        b.storeFailures = 0;
        QVERIFY(dicomnet::moveDiagnosis(a, b, QStringLiteral("AE"), 104).contains(QStringLiteral("não enviou imagens")));
        b.stored = 4;
        QVERIFY(dicomnet::moveDiagnosis(a, b, QStringLiteral("AE"), 104).isEmpty());
        QVERIFY(dicomnet::moveDiagnosis(a, a, QStringLiteral("AE"), 104).contains(QStringLiteral("a porta 104")));
    }

    void storeServer()
    {
        const QString lib = m_tmp.filePath(QStringLiteral("recebidos"));
        StudyDatabase db(lib);
        QVERIFY(db.open());
        StoreServer server(&db);
        QString err;
        const int port = m_basePort;
        QVERIFY2(server.startServer(QStringLiteral("LAUDOTESTE"), port, &err), qPrintable(err));
        QVERIFY(server.isListening());

        // Porta ocupada: o segundo servidor recusa com mensagem
        StoreServer other(&db);
        QVERIFY(!other.startServer(QStringLiteral("OUTRO"), port, &err));
        QVERIFY(err.contains(QString::number(port)));

        DicomNode self{QStringLiteral("eu"), QStringLiteral("LAUDOTESTE"), QStringLiteral("127.0.0.1"), port, false};
        QVERIFY2(dicomnet::echo(QStringLiteral("TESTE"), self, &err), qPrintable(err));
        QCOMPARE(server.stats().associations, 1);   // a conexão do eco foi contada

        if (!hasTool("storescu"))
            QSKIP("storescu (DCMTK) não instalado");
        QSignalSpy done(&server, &StoreServer::associationFinished);
        QStringList args{QStringLiteral("-aet"), QStringLiteral("MODALIDADE"), QStringLiteral("-aec"),
                         QStringLiteral("LAUDOTESTE"), QStringLiteral("127.0.0.1"), QString::number(port)};
        QCOMPARE(QProcess::execute(QStringLiteral("storescu"), args + m_filesA), 0);
        QVERIFY(done.count() > 0 || done.wait(10000));
        QCOMPARE(done.at(0).at(1).toInt(), 5);
        QCOMPARE(done.at(0).at(2).toString(), QStringLiteral("MODALIDADE"));
        const StudyRow row = db.study(QString::fromLatin1(kStudyA));
        QCOMPARE(row.numImages, 5);
        QCOMPARE(row.patientName, QStringLiteral("SILVA JOSÉ"));
        QCOMPARE(row.source, QStringLiteral("rede: MODALIDADE"));
        for (const QString& f : db.studyFiles(row.studyUid))
            QVERIFY(QFile::exists(f));
        server.stopServer();
        QVERIFY(!server.isListening());
    }

    void pacsQueryRetrieve()
    {
        if (!hasTool("dcmqrscp") || !hasTool("storescu"))
            QSKIP("dcmqrscp/storescu (DCMTK) não instalados");
        const int myPort = m_basePort + 2;
        TestPacs pacs;
        QVERIFY2(pacs.start(m_tmp.filePath(QStringLiteral("pacs")), m_basePort + 1, myPort, m_filesA + m_filesB),
                 qPrintable(pacs.error));
        const DicomNode node = pacs.node;
        QString err;

        // --- Consulta
        StudyQuery q;
        q.patientName = QStringLiteral("silva josé");
        auto rows = dicomnet::findStudies(QStringLiteral("LAUDOTESTE"), node, q, &err);
        QVERIFY2(rows.size() == 1, qPrintable(err));
        QCOMPARE(rows[0].studyUid, QString::fromLatin1(kStudyA));
        QCOMPARE(rows[0].patientName, QStringLiteral("SILVA JOSÉ"));
        QCOMPARE(rows[0].studyDate, QStringLiteral("20261110"));
        QCOMPARE(rows[0].source, QStringLiteral("PACS do teste"));
        q = {};
        q.from = QDate(2025, 1, 1);
        q.to = QDate(2025, 1, 31);
        rows = dicomnet::findStudies(QStringLiteral("LAUDOTESTE"), node, q, &err);
        QCOMPARE(int(rows.size()), 1);
        QCOMPARE(rows[0].patientId, QStringLiteral("456"));
        rows = dicomnet::findStudies(QStringLiteral("LAUDOTESTE"), node, {}, &err);
        QCOMPARE(int(rows.size()), 2);
        QCOMPARE(rows[0].studyUid, QString::fromLatin1(kStudyA)); // mais recente primeiro

        // --- Baixar com C-MOVE (o PACS envia para o nosso servidor)
        {
            StudyDatabase db(m_tmp.filePath(QStringLiteral("move")));
            QVERIFY(db.open());
            StoreServer server(&db);
            QVERIFY2(server.startServer(QStringLiteral("LAUDOTESTE"), myPort, &err), qPrintable(err));
            dicomnet::RetrieveProgress progress;
            QVERIFY2(dicomnet::retrieveStudy(QStringLiteral("LAUDOTESTE"), node, QString::fromLatin1(kStudyA), &db,
                                             &progress, &err),
                     qPrintable(err));
            QCOMPARE(progress.completed.load(), 5);
            QCOMPARE(progress.failed.load(), 0);
            QCOMPARE(db.instanceCount(QString::fromLatin1(kStudyA)), 5);
            server.stopServer();

            // Destino desconhecido pelo PACS: mensagem explicativa
            QVERIFY(!dicomnet::retrieveStudy(QStringLiteral("DESCONHECIDO"), node, QString::fromLatin1(kStudyB), &db,
                                             nullptr, &err));
            QVERIFY2(err.contains(QStringLiteral("DESCONHECIDO")), qPrintable(err));

            // Estação cadastrada no PACS, mas nada escutando na porta (firewall, IP ou porta errados):
            // as imagens falham e a mensagem explica a conexão de volta
            const dicomnet::ReceiverStats before = server.stats();
            QVERIFY(!dicomnet::retrieveStudy(QStringLiteral("LAUDOTESTE"), node, QString::fromLatin1(kStudyB), &db,
                                             nullptr, &err));
            QVERIFY2(err.contains(QStringLiteral("conexão de volta")) && err.contains(QStringLiteral("2 falha(s)")),
                     qPrintable(err));
            qInfo().noquote() << err;
            const QString why = dicomnet::moveDiagnosis(before, server.stats(), QStringLiteral("LAUDOTESTE"), myPort);
            QVERIFY2(why.startsWith(QStringLiteral("O PACS não conseguiu se conectar a este computador")) &&
                         why.contains(QString::number(myPort)),
                     qPrintable(why));
        }

        // --- Baixar com C-GET (mesma conexão, sem servidor)
        {
            StudyDatabase db(m_tmp.filePath(QStringLiteral("get")));
            QVERIFY(db.open());
            DicomNode getNode = node;
            getNode.useGet = true;
            dicomnet::RetrieveProgress progress;
            QVERIFY2(dicomnet::retrieveStudy(QStringLiteral("QUALQUER"), getNode, QString::fromLatin1(kStudyB), &db,
                                             &progress, &err),
                     qPrintable(err));
            QCOMPARE(db.instanceCount(QString::fromLatin1(kStudyB)), 2);
            QCOMPARE(db.study(QString::fromLatin1(kStudyB)).source, QStringLiteral("PACS do teste"));
            const auto studies = DicomIndexer::index(db.studyFiles(QString::fromLatin1(kStudyB))).studies;
            QCOMPARE(int(studies.size()), 1);
        }

        // Estação desligada: erro sem travar
        DicomNode off{QStringLiteral("x"), QStringLiteral("X"), QStringLiteral("127.0.0.1"), m_basePort + 3, false};
        QVERIFY(!dicomnet::echo(QStringLiteral("LAUDOTESTE"), off, &err, 2));
        QVERIFY(!err.isEmpty());
    }

    // PACS que escolhe a compressão JPEG quando o pedido a oferece, mas guarda as imagens sem compressão e não
    // converte (comum na vida real): só a negociação com formatos separados por contexto recebe as imagens.
    void retrieveTransferSyntaxes()
    {
        if (!hasTool("dcmqrscp") || !hasTool("storescu"))
            QSKIP("dcmqrscp/storescu (DCMTK) não instalados");
        TestPacs pacs;
        QVERIFY2(pacs.start(m_tmp.filePath(QStringLiteral("pacs_sintaxe")), m_basePort + 10, m_basePort + 11, m_filesA,
                            {QStringLiteral("+xs"), QStringLiteral("-xt")}),
                 qPrintable(pacs.error));
        QCOMPARE(dicomnet::transferSyntaxNames().size(), 4);
        for (int mode : {0, 1, 2}) {
            StudyDatabase db(m_tmp.filePath(QStringLiteral("sintaxe%1").arg(mode)));
            QVERIFY(db.open());
            DicomNode n = pacs.node;
            n.useGet = true;
            n.transferSyntax = mode;
            dicomnet::RetrieveProgress progress;
            QString err;
            QVERIFY2(dicomnet::retrieveStudy(QStringLiteral("QUALQUER"), n, QString::fromLatin1(kStudyA), &db, &progress,
                                             &err),
                     qPrintable(QStringLiteral("modo %1: %2").arg(mode).arg(err)));
            QCOMPARE(db.instanceCount(QString::fromLatin1(kStudyA)), 5);
        }
        // C-MOVE: o PACS oferece JPEG-LS e sem compressão no mesmo contexto; o recebimento escolhe sem compressão
        {
            StudyDatabase db(m_tmp.filePath(QStringLiteral("sintaxe_move")));
            QVERIFY(db.open());
            StoreServer server(&db);
            QString err;
            QVERIFY2(server.startServer(QStringLiteral("LAUDOTESTE"), m_basePort + 11, &err), qPrintable(err));
            QVERIFY2(dicomnet::retrieveStudy(QStringLiteral("LAUDOTESTE"), pacs.node, QString::fromLatin1(kStudyA), &db,
                                             nullptr, &err),
                     qPrintable(err));
            QCOMPARE(db.instanceCount(QString::fromLatin1(kStudyA)), 5);
            server.stopServer();
        }
        // Só JPEG sem perda: o PACS não converte, as imagens falham e a mensagem aponta o formato
        StudyDatabase db(m_tmp.filePath(QStringLiteral("sintaxe3")));
        QVERIFY(db.open());
        DicomNode n = pacs.node;
        n.useGet = true;
        n.transferSyntax = 3;
        QString err;
        QVERIFY(!dicomnet::retrieveStudy(QStringLiteral("QUALQUER"), n, QString::fromLatin1(kStudyA), &db, nullptr, &err));
        QVERIFY2(err.contains(QStringLiteral("Formato")) && err.contains(QStringLiteral("C-GET")), qPrintable(err));
        qInfo().noquote() << err;
    }

    void sendToPacs()
    {
        if (!hasTool("dcmqrscp") || !hasTool("storescu"))
            QSKIP("dcmqrscp/storescu (DCMTK) não instalados");
        TestPacs pacs;
        QVERIFY2(pacs.start(m_tmp.filePath(QStringLiteral("pacs_envio")), m_basePort + 6, m_basePort + 7, m_filesB),
                 qPrintable(pacs.error));
        dicomnet::RetrieveProgress progress;
        QString err;
        QVERIFY2(dicomnet::sendFiles(QStringLiteral("LAUDOTESTE"), pacs.node, m_filesA, &progress, &err), qPrintable(err));
        QCOMPARE(progress.completed.load(), 5);
        QCOMPARE(progress.failed.load(), 0);
        StudyQuery q;
        q.patientId = QStringLiteral("123");
        const auto rows = dicomnet::findStudies(QStringLiteral("LAUDOTESTE"), pacs.node, q, &err);
        QCOMPARE(int(rows.size()), 1);
        QCOMPARE(rows[0].studyUid, QString::fromLatin1(kStudyA));
        // Destino desligado
        DicomNode off{QStringLiteral("x"), QStringLiteral("X"), QStringLiteral("127.0.0.1"), m_basePort + 3, false};
        QVERIFY(!dicomnet::sendFiles(QStringLiteral("LAUDOTESTE"), off, m_filesB, nullptr, &err));
        QVERIFY(!err.isEmpty());
    }

    void mediaExport()
    {
        const QString out = m_tmp.filePath(QStringLiteral("cd"));
        const QString fakeViewer = m_tmp.filePath(QStringLiteral("visualizador"));
        QDir().mkpath(fakeViewer + QStringLiteral("/platforms"));
        for (const char* f : {"LaudoViewer.exe", "Qt6Core.dll", "platforms/qwindows.dll", "lixo.pdb"}) {
            QFile file(fakeViewer + QLatin1Char('/') + QLatin1String(f));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        }
        media::Options opt;
        opt.viewerDir = fakeViewer;
        std::atomic<int> progress{0};
        const media::Result r = media::exportFiles(m_filesA + m_filesB + m_filesA, out, opt, &progress);
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join(QLatin1Char('\n'))));
        QCOMPARE(r.files, 7); // duplicatas ignoradas
        QVERIFY(QFile::exists(r.dicomDir));
        QVERIFY(QFile::exists(out + QStringLiteral("/LaudoViewer/LaudoViewer.exe")));
        QVERIFY(QFile::exists(out + QStringLiteral("/LaudoViewer/platforms/qwindows.dll")));
        QVERIFY(!QFile::exists(out + QStringLiteral("/LaudoViewer/lixo.pdb")));
        QVERIFY(QFile::exists(out + QStringLiteral("/ABRIR EXAMES.bat")));

        // Nomes PS3.10: maiúsculas e dígitos, até 8 caracteres
        const QRegularExpression valid(QStringLiteral("^[A-Z0-9_]{1,8}$"));
        const QStringList files = DicomIndexer::collectFiles({out + QStringLiteral("/DICOM")});
        QCOMPARE(files.size(), 7);
        for (const QString& f : files)
            for (const QString& part : QDir(out).relativeFilePath(f).split(QLatin1Char('/')))
                QVERIFY2(valid.match(part).hasMatch(), qPrintable(part));

        // DICOMDIR com 7 registros IMAGE
        DcmFileFormat dd;
        QVERIFY(dd.loadFile(dicomutil::toOFFilename(r.dicomDir)).good());
        DcmSequenceOfItems* seq = nullptr;
        QVERIFY(dd.getDataset()->findAndGetSequence(DCM_DirectoryRecordSequence, seq).good());
        int images = 0, patients = 0;
        for (unsigned long i = 0; i < seq->card(); ++i) {
            const QString type = dicomutil::getString(seq->getItem(i), DCM_DirectoryRecordType);
            images += type == QLatin1String("IMAGE");
            patients += type == QLatin1String("PATIENT");
        }
        QCOMPARE(images, 7);
        QCOMPARE(patients, 2);
        // Abrir o "CD" pela raiz funciona como qualquer CD
        const auto studies = DicomIndexer::index(DicomIndexer::collectFiles({out})).studies;
        QCOMPARE(int(studies.size()), 2);

        // Não sobrescreve um disco que já tem exames
        const media::Result again = media::exportFiles(m_filesB, out, {});
        QVERIFY(again.dicomDir.isEmpty());
        QVERIFY(!again.errors.isEmpty());
    }

    void priorFetch()
    {
        if (!hasTool("dcmqrscp") || !hasTool("storescu"))
            QSKIP("dcmqrscp/storescu (DCMTK) não instalados");
        AppSettings& cfg = appSettings();
        cfg.libraryDir = m_tmp.filePath(QStringLiteral("biblioteca_anterior"));
        cfg.localAeTitle = QStringLiteral("LAUDOTESTE");
        cfg.localPort = m_basePort + 9;
        cfg.serverAutoStart = false;
        cfg.autoFetchPrior = true;
        TestPacs pacs;
        QVERIFY2(pacs.start(m_tmp.filePath(QStringLiteral("pacs_anterior")), m_basePort + 8, cfg.localPort,
                            m_filesA + m_filesC),
                 qPrintable(pacs.error));
        cfg.nodes = {pacs.node};

        MainWindow w;
        w.resize(1200, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QCOMPARE(w.studyDatabase()->importFiles(m_filesA, true).imported, 5);
        QSignalSpy fetched(&w, &MainWindow::priorFetchFinished);
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths(w.studyDatabase()->studyFiles(QString::fromLatin1(kStudyA)));
        QVERIFY(fetched.wait(30000));
        QCOMPARE(fetched.at(0).at(0).toString(), QString::fromLatin1(kStudyC));
        QVERIFY2(fetched.at(0).at(1).toString().contains(QStringLiteral("10/11/2025")),
                 qPrintable(fetched.at(0).at(1).toString()));
        QCOMPARE(w.studyDatabase()->instanceCount(QString::fromLatin1(kStudyC)), 3);
        // O anterior é aberto em segundo plano (sem trocar a tela) e K compara
        QTRY_COMPARE_WITH_TIMEOUT(int(w.studies().size()), 2, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(loaded.count() >= 2, 20000);
        QCOMPARE(w.visibleViewports().first()->series()->images.size(), qsizetype(3));
        QVERIFY(w.compareWithPrior());
        QTest::qWait(300);
        QCOMPARE(fetched.count(), 1); // não procura o anterior do anterior
        cfg.autoFetchPrior = false;
    }

    void browserInterface()
    {
        AppSettings& cfg = appSettings();
        cfg.libraryDir = m_tmp.filePath(QStringLiteral("biblioteca_ui"));
        cfg.localAeTitle = QStringLiteral("LAUDOTESTE");
        cfg.localPort = m_basePort + 5;
        cfg.importCopy = true;
        cfg.serverAutoStart = false;
        cfg.autoMammoProtocol = false;
        cfg.autoFetchPrior = false;
        TestPacs pacs;
        const bool havePacs = hasTool("dcmqrscp") && hasTool("storescu");
        if (havePacs) {
            QVERIFY2(pacs.start(m_tmp.filePath(QStringLiteral("pacs_ui")), m_basePort + 4, cfg.localPort, m_filesA),
                     qPrintable(pacs.error));
            cfg.nodes = {pacs.node};
        }

        MainWindow w;
        w.resize(1400, 850);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(w.studyDatabase());
        QCOMPARE(w.studyDatabase()->libraryDir(), QDir(cfg.libraryDir).absolutePath());
        StudyBrowser* b = w.openStudyBrowser(0);
        QVERIFY(b);

        // Importar a pasta de origem (copiando)
        QSignalSpy imported(b, &StudyBrowser::importFinished);
        b->importPaths({m_src}, true);
        QVERIFY(imported.wait(20000));
        QCOMPARE(imported.at(0).at(0).toInt(), 7);
        QCOMPARE(b->localTable()->rowCount(), 2);
        QCOMPARE(b->localTable()->item(0, 0)->text(), QStringLiteral("SILVA JOSÉ")); // mais recente primeiro
        QCOMPARE(b->localTable()->item(0, 3)->text(), QStringLiteral("10/11/2026"));
        b->setNameFilter(QStringLiteral("souza"));
        QCOMPARE(b->localTable()->rowCount(), 1);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_DB")) {
            b->setNameFilter({});
            b->grab().save(qEnvironmentVariable("LAUDO_SHOT_DB"));
            b->setNameFilter(QStringLiteral("souza"));
        }

        // Abrir pelo banco
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        b->localTable()->selectRow(0);
        emit b->localTable()->cellDoubleClicked(0, 0);
        QVERIFY(loaded.wait(20000));
        QCOMPARE(int(w.studies().size()), 1);
        QCOMPARE(w.studies()[0]->patientId, QStringLiteral("456"));

        if (!havePacs)
            QSKIP("dcmqrscp/storescu (DCMTK) não instalados: parte do PACS pulada");

        // Apaga o estudo A do banco e baixa de novo pelo PACS (C-MOVE liga o recebimento sozinho)
        QVERIFY(w.studyDatabase()->deleteStudy(QString::fromLatin1(kStudyA), true));
        b->setNameFilter({});
        b->setPeriod(0);
        b->selectTab(1);
        QSignalSpy queried(b, &StudyBrowser::queryFinished);
        b->queryRemote();
        QVERIFY(queried.wait(20000));
        QCOMPARE(queried.at(0).at(0).toInt(), 0); // sem filtro: só exames de hoje
        b->setPeriod(5);
        QSignalSpy queried2(b, &StudyBrowser::queryFinished);
        b->queryRemote();
        QVERIFY(queried2.wait(20000));
        QCOMPARE(b->remoteTable()->rowCount(), 1);
        QCOMPARE(b->remoteTable()->item(0, 9)->text(), QStringLiteral("—"));
        QVERIFY(!w.storeServer()->isListening());
        b->remoteTable()->selectRow(0);
        QSignalSpy retrieved(b, &StudyBrowser::retrieveFinished);
        QSignalSpy loaded2(&w, &MainWindow::loadFinished);
        b->retrieveSelected(true);
        QVERIFY(retrieved.wait(30000));
        QVERIFY2(retrieved.at(0).at(1).toBool(), qPrintable(retrieved.at(0).at(2).toString()));
        QVERIFY(w.storeServer()->isListening());
        QCOMPARE(b->remoteTable()->item(0, 9)->text(), QStringLiteral("Sim (5)"));
        QVERIFY(loaded2.wait(20000));
        bool found = false;
        for (const StudyPtr& st : w.studies())
            found |= st->studyUid == QString::fromLatin1(kStudyA);
        QVERIFY(found);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_PACS"))
            b->grab().save(qEnvironmentVariable("LAUDO_SHOT_PACS"));
    }
};

QTEST_MAIN(LibraryTest)
#include "library_test.moc"
