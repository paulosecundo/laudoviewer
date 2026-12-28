// Laudo: modelos, campos, macros e gravação em PDF e Word.
#include <QFile>
#include <QImage>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QtTest>

#include "core/Report.h"
#include "core/ZipArchive.h"

class ReportTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("LaudoViewerTest"));
        QCoreApplication::setApplicationName(QStringLiteral("report_test"));
        QSettings().clear();
    }
    void cleanupTestCase() { QSettings().clear(); }

    void fields()
    {
        report::Context c;
        c.patientName = QStringLiteral("MARIA DA SILVA");
        c.age = QStringLiteral("61 anos");
        c.sex = QStringLiteral("F");
        c.studyDescription = QStringLiteral("TC ABDOME");
        const QString body = QStringLiteral("Paciente: {paciente}, {idade}, sexo {sexo}.\n{medidas}\nExame: {exame} {x}");
        QString out = report::fill(body, c);
        QCOMPARE(out, QStringLiteral("Paciente: MARIA DA SILVA, 61 anos, sexo feminino.\nExame: TC ABDOME {x}"));
        c.measurements = QStringLiteral("S2 Im 10 — Distância: 12,3 mm\n");
        out = report::fill(body, c);
        QVERIFY(out.contains(QStringLiteral("feminino.\nS2 Im 10 — Distância: 12,3 mm\nExame")));
        QVERIFY(report::fill(QStringLiteral("{hoje}"), c).contains(QLatin1Char('/')));
        QVERIFY(report::fieldNames().contains(QStringLiteral("{medidas}")));
    }

    void htmlHeadings()
    {
        const QString html = report::toHtml(QStringLiteral("TC DE CRÂNIO\n\nTÉCNICA:\nSem contraste.\nCortes finos.\n\n"
                                                           "IMPRESSÃO:\nNormal."));
        QVERIFY(html.startsWith(QStringLiteral("<p align=\"center\"><b>TC DE CRÂNIO</b></p>")));
        QVERIFY(html.contains(QStringLiteral("<p><b>TÉCNICA:</b></p><p>Sem contraste.<br>Cortes finos.</p>")));
        QVERIFY(html.contains(QStringLiteral("<b>IMPRESSÃO:</b>")));
    }

    void templatesAndMacros()
    {
        QVector<report::Template> list = report::loadTemplates();
        QVERIFY(list.size() >= 8);   // padrão na primeira vez
        QCOMPARE(list[report::suggestTemplate(list, QStringLiteral("CT"), QStringLiteral("TC TORAX SEM CONTRASTE"))].name,
                 QStringLiteral("TC de tórax"));
        QCOMPARE(list[report::suggestTemplate(list, QStringLiteral("CT"), QStringLiteral("CRANIO"))].name,
                 QStringLiteral("TC de crânio"));
        QCOMPARE(list[report::suggestTemplate(list, QStringLiteral("MG"), QString())].name, QStringLiteral("Mamografia"));
        QCOMPARE(list[report::suggestTemplate(list, QStringLiteral("DX"), QString())].name, QStringLiteral("RX de tórax"));
        list.resize(1);
        list[0].name = QStringLiteral("Meu modelo");
        report::saveTemplates(list);
        QCOMPARE(report::loadTemplates().size(), 1);
        QCOMPARE(report::loadTemplates()[0].name, QStringLiteral("Meu modelo"));

        QVector<report::Macro> macros = report::loadMacros();
        QVERIFY(!report::expandMacro(macros, QStringLiteral("@normal")).isEmpty());
        QCOMPARE(report::expandMacro(macros, QStringLiteral("@NORMAL")), report::expandMacro(macros, QStringLiteral("normal")));
        QVERIFY(report::expandMacro(macros, QStringLiteral("@naoexiste")).isEmpty());
        macros = {{QStringLiteral("x1"), QStringLiteral("Texto um.")}};
        report::saveMacros(macros);
        QCOMPARE(report::expandMacro(report::loadMacros(), QStringLiteral("@x1")), QStringLiteral("Texto um."));
    }

    void exportFiles()
    {
        QTextDocument doc;
        doc.setHtml(report::toHtml(QStringLiteral("TC DE TÓRAX\n\nANÁLISE:\nNódulo de 8 mm & outro < 3 mm.\n\n"
                                                  "IMPRESSÃO:\nLung-RADS 4A.")));
        QTextCursor cur(&doc);
        cur.movePosition(QTextCursor::End);
        QImage img(120, 80, QImage::Format_RGB32);
        img.fill(Qt::darkGray);
        doc.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("chave://1")), img);
        QTextImageFormat imf;
        imf.setName(QStringLiteral("chave://1"));
        imf.setWidth(240);
        cur.insertBlock();
        cur.insertImage(imf);
        cur.insertBlock();
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        cur.insertText(QStringLiteral("Dr. Fulano"), bold);

        QTemporaryDir dir;
        const QStringList header = {QStringLiteral("Clínica Teste"), QStringLiteral("Paciente: MARIA · 61 anos")};
        const QString footer = QStringLiteral("Gerado pelo Natila Dicom Viewer (sem registro na ANVISA)");
        QString err;
        const QString pdf = dir.filePath(QStringLiteral("laudo.pdf"));
        QVERIFY2(report::writePdf(doc, pdf, header, footer, &err), qPrintable(err));
        QFile f(pdf);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.read(5) == "%PDF-");
        QVERIFY(f.size() > 2000);
        f.close();

        const QString docx = dir.filePath(QStringLiteral("laudo.docx"));
        QVERIFY2(report::writeDocx(doc, docx, header, footer, &err), qPrintable(err));
        QVERIFY(ziparchive::isZip(docx));
        const auto r = ziparchive::extract(docx, dir.filePath(QStringLiteral("x")));
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QFile d(dir.filePath(QStringLiteral("x/word/document.xml")));
        QVERIFY(d.open(QIODevice::ReadOnly));
        const QString xml = QString::fromUtf8(d.readAll());
        QVERIFY(xml.contains(QStringLiteral("Nódulo de 8 mm &amp; outro &lt; 3 mm.")));
        QVERIFY(xml.contains(QStringLiteral("<w:jc w:val=\"center\"/>")));   // título centrado
        QVERIFY(xml.contains(QStringLiteral("r:embed=\"rIdImg1\"")));
        QVERIFY(xml.contains(QStringLiteral("Clínica Teste")));
        QVERIFY(xml.contains(QStringLiteral("<w:b/>")));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("x/word/media/image1.png"))));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("x/[Content_Types].xml"))));
        QFile ft(dir.filePath(QStringLiteral("x/word/footer1.xml")));
        QVERIFY(ft.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(ft.readAll()).contains(QStringLiteral("ANVISA")));
        QVERIFY(!report::writeDocx(doc, dir.filePath(QStringLiteral("nao/existe/laudo.docx")), header, footer, &err));
        if (!qEnvironmentVariableIsEmpty("LV_SAIDA")) {   // conferência manual dos arquivos
            QFile::copy(pdf, qEnvironmentVariable("LV_SAIDA") + QStringLiteral("/laudo.pdf"));
            QFile::copy(docx, qEnvironmentVariable("LV_SAIDA") + QStringLiteral("/laudo.docx"));
        }
    }
};

QTEST_MAIN(ReportTest)
#include "report_test.moc"
