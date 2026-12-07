// Protocolos de visualização: regras de escolha (núcleo), gravação, tela de edição e aplicação ao abrir o exame.
#include <QAction>
#include <QMenu>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest>
#include "core/StudyLayout.h"
#include "TestDicom.h"
#include "core/DicomUtils.h"
#include "core/Settings.h"
#include "core/ViewProtocol.h"
#include "ui/MainWindow.h"
#include "ui/ProtocolDialog.h"
#include "ui/Viewport.h"

namespace {

SeriesPtr series(const QString& uid, const QString& desc, const Vec3& normal, int images)
{
    auto s = std::make_shared<SeriesInfo>();
    s->seriesUid = uid;
    s->description = desc;
    s->modality = QStringLiteral("MR");
    s->hasOrientation = normal.length() > 0;
    s->normal = normal;
    s->images.resize(size_t(images));
    return s;
}

StudyInfo brainMr()
{
    StudyInfo st;
    st.studyUid = QStringLiteral("1.2.3");
    st.studyDescription = QStringLiteral("RM DO CRÂNIO");
    st.modalities = {QStringLiteral("MR")};
    const Vec3 ax(0, 0, 1), cor(0, 1, 0), sag(1, 0, 0);
    st.series = {series(QStringLiteral("loc"), QStringLiteral("Localizador T2"), cor, 3),
                 series(QStringLiteral("t2ax"), QStringLiteral("T2 TSE axial"), ax, 25),
                 series(QStringLiteral("t2cor"), QStringLiteral("T2 coronal"), cor, 25),
                 series(QStringLiteral("flair"), QStringLiteral("FLAIR axial"), ax, 25),
                 series(QStringLiteral("dwi"), QStringLiteral("Difusão b1000"), ax, 25),
                 series(QStringLiteral("adc"), QStringLiteral("ADC"), ax, 25),
                 series(QStringLiteral("t1sag"), QStringLiteral("T1 sagital"), sag, 20),
                 series(QStringLiteral("adc:fus"), QStringLiteral("ADC derivado"), ax, 25)};
    return st;
}

QStringList uids(const std::vector<SeriesPtr>& v)
{
    QStringList out;
    for (const SeriesPtr& s : v)
        out << (s ? s->seriesUid : QStringLiteral("-"));
    return out;
}

} // namespace

class ProtocolTest : public QObject {
    Q_OBJECT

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
        dicomutil::registerCodecs();
    }

    void textRules()
    {
        QCOMPARE(protocol::normalize(QStringLiteral("Difusão CRÂNIO")), QStringLiteral("difusao cranio"));
        QVERIFY(protocol::containsAny(QStringLiteral("RM DO CRÂNIO"), QStringLiteral("abdome; cranio")));
        QVERIFY(!protocol::containsAny(QStringLiteral("RM DO CRÂNIO"), QStringLiteral("abdome;torax")));
        QVERIFY(protocol::containsAny(QStringLiteral("qualquer"), QStringLiteral(" ; ")));   // sem termos = serve

        const StudyInfo st = brainMr();
        QCOMPARE(protocol::planeOf(*st.series[1]), QStringLiteral("axial"));
        QCOMPARE(protocol::planeOf(*st.series[2]), QStringLiteral("coronal"));
        QCOMPARE(protocol::planeOf(*st.series[6]), QStringLiteral("sagital"));
        SeriesInfo none;
        QCOMPARE(protocol::planeOf(none), QString());
        none.hasOrientation = true;
        none.normal = Vec3(1, 1, 1).normalized();   // oblíqua demais
        QCOMPARE(protocol::planeOf(none), QString());
    }

    void chooseAndAssign()
    {
        const StudyInfo st = brainMr();
        const auto ex = protocol::examples();
        QCOMPARE(int(ex.size()), 3);
        QCOMPARE(protocol::bestFor(ex, st), 0);   // RM de crânio
        QCOMPARE(protocol::score(ex[1], st), -1);   // TC de abdome: modalidade errada

        // protocolo genérico de RM perde para o específico de crânio
        ViewProtocol generic;
        generic.modality = QStringLiteral("MR");
        std::vector<ViewProtocol> list{generic, ex[0]};
        QCOMPARE(protocol::bestFor(list, st), 1);
        StudyInfo knee = st;
        knee.studyDescription = QStringLiteral("RM JOELHO");
        QCOMPARE(protocol::bestFor(list, knee), 0);
        QCOMPARE(protocol::bestFor({ex[0]}, knee), -1);

        // FLAIR ax, T2 ax (não o localizador nem o coronal), DWI, T1, (SWI ausente → sobra), ADC
        const auto chosen = protocol::assign(ex[0], st);
        QCOMPARE(int(chosen.size()), 6);
        QCOMPARE(uids(chosen), (QStringList{QStringLiteral("flair"), QStringLiteral("t2ax"), QStringLiteral("dwi"),
                                            QStringLiteral("t1sag"), QStringLiteral("t2cor"), QStringLiteral("adc")}));

        // sem completar: o quadro sem série fica vazio; a série derivada (":") nunca entra
        ViewProtocol strict = ex[0];
        strict.fillRest = false;
        const auto s2 = protocol::assign(strict, st);
        QVERIFY(!s2[4]);
        QVERIFY(!uids(s2).contains(QStringLiteral("adc:fus")));

        // termos iguais em dois quadros: cada série é usada uma vez
        ViewProtocol twice;
        twice.rows = 1;
        twice.cols = 2;
        twice.fillRest = false;
        twice.cells = {{QStringLiteral("t2"), QString()}, {QStringLiteral("t2"), QString()}};
        const auto s3 = protocol::assign(twice, st);
        // (a descrição mais parecida com o termo vem primeiro: "T2 coronal" tem só o T2; "T2 TSE axial" tem mais)
        QCOMPARE(uids(s3), (QStringList{QStringLiteral("t2cor"), QStringLiteral("t2ax")}));
    }

    // Protocolo gravado num exame e aplicado em outro do mesmo tipo, com descrições diferentes
    void replicateOnOtherExam()
    {
        QCOMPARE(protocol::keywords(QStringLiteral("AX T2 FSE 4mm")), (QStringList{QStringLiteral("t2"), QStringLiteral("fse")}));
        QCOMPARE(protocol::keywords(QStringLiteral("Sag T1 pós-Gd 3,0 mm")),
                 (QStringList{QStringLiteral("t1"), QStringLiteral("pos"), QStringLiteral("gd")}));
        QCOMPARE(protocol::studyKeywords(QStringLiteral("RM DO CRÂNIO S/ CONTRASTE")), QStringLiteral("cranio"));
        QCOMPARE(protocol::studyKeywords(QStringLiteral("TC DE ABDOME TOTAL COM CONTRASTE")), QStringLiteral("abdome"));
        // palavras que definem a sequência pesam mais: T1 × T2 não se confundem
        QVERIFY(protocol::similarity(QStringLiteral("T2 PROPELLER"), QStringLiteral("AX T2 FSE")) >= 0.5);
        QVERIFY(protocol::similarity(QStringLiteral("AX T1 FSE"), QStringLiteral("AX T2 FSE")) < 0.5);

        // exame em que o protocolo foi criado
        StudyInfo a;
        a.studyDescription = QStringLiteral("RM CRANIO S/ CONTRASTE");
        a.modalities = {QStringLiteral("MR")};
        const Vec3 ax(0, 0, 1), cor(0, 1, 0), sag(1, 0, 0);
        a.series = {series(QStringLiteral("a1"), QStringLiteral("SAG T1 FSE 5mm"), sag, 20),
                    series(QStringLiteral("a2"), QStringLiteral("AX T2 FSE 4mm"), ax, 25),
                    series(QStringLiteral("a3"), QStringLiteral("AX FLAIR 4mm"), ax, 25),
                    series(QStringLiteral("a4"), QStringLiteral("AX T1 FSE 4mm"), ax, 25),
                    series(QStringLiteral("a5"), QStringLiteral("AX T1 FSE POS GD 4mm"), ax, 25)};
        // tela: T1 pós | T2 | FLAIR | T1 pré, e a T2 reconstruída no coronal com MIP de 10 mm e janela própria
        std::vector<protocol::ScreenCell> cells(6);
        cells[0].series = a.series[4];
        cells[1].series = a.series[1];
        cells[2].series = a.series[2];
        cells[3].series = a.series[3];
        cells[4].series = a.series[1];
        cells[4].reconPlane = 1;
        cells[4].reconMode = 1;
        cells[4].reconThickness = 10;
        cells[5].series = a.series[2];
        cells[5].hasWindow = true;
        cells[5].windowCenter = 500;
        cells[5].windowWidth = 1000;
        ViewProtocol p = protocol::fromScreen(QStringLiteral("Crânio"), a, 2, 3, cells);
        QCOMPARE(p.studyTerms, QStringLiteral("cranio"));
        QCOMPARE(p.cells[4].reconPlane, 1);
        QVERIFY(protocol::describeSlot(p.cells[4]).contains(QStringLiteral("reconstrução coronal MIP 10 mm")));
        QVERIFY(protocol::describeSlot(p.cells[5]).contains(QStringLiteral("janela 500/1000")));
        QVERIFY(protocol::describeSlot(p.cells[5]).startsWith(QStringLiteral("mesma série do quadro 3")));
        QVERIFY(protocol::describeExtras(p.cells[0]).isEmpty());
        p.fillRest = false;
        // gravado e lido de novo
        p = protocol::fromJson(protocol::toJson({p})).front();
        QCOMPARE(p.cells[4].reconPlane, 1);
        QCOMPARE(p.cells[4].reconMode, 1);
        QCOMPARE(p.cells[4].reconThickness, 10.0);
        QVERIFY(p.cells[5].hasWindow);
        QCOMPARE(p.cells[5].repeatOf, 2);   // a mesma FLAIR do quadro 3, com outra janela
        QCOMPARE(p.cells[4].repeatOf, -1);
        QCOMPARE(p.cells[5].windowWidth, 1000.0);
        QVERIFY(!p.cells[0].hasWindow);
        QCOMPARE(p.cells[0].reconPlane, -1);

        // outro exame do mesmo tipo: outro aparelho, descrições e ordem diferentes
        StudyInfo b;
        b.studyDescription = QStringLiteral("RESSONÂNCIA MAGNÉTICA DO CRÂNIO");
        b.modalities = {QStringLiteral("MR")};
        b.series = {series(QStringLiteral("b1"), QStringLiteral("Localizer"), cor, 3),
                    series(QStringLiteral("b2"), QStringLiteral("T1 SE TRA"), ax, 24),
                    series(QStringLiteral("b3"), QStringLiteral("T2 TSE TRA"), ax, 24),
                    series(QStringLiteral("b4"), QStringLiteral("T1 SE TRA POS GD"), ax, 24),
                    series(QStringLiteral("b5"), QStringLiteral("FLAIR TRA 5mm"), ax, 24),
                    series(QStringLiteral("b6"), QStringLiteral("T1 SAG"), sag, 20)};
        QVERIFY(protocol::score(p, b) > 20);
        const auto chosen = protocol::assign(p, b);
        QCOMPARE(uids(chosen), (QStringList{QStringLiteral("b4"), QStringLiteral("b3"), QStringLiteral("b5"),
                                            QStringLiteral("b2"), QStringLiteral("b3"), QStringLiteral("b5")}));
        // tipo de exame diferente não pega o protocolo
        StudyInfo c = b;
        c.studyDescription = QStringLiteral("RM DA COLUNA LOMBAR");
        QCOMPARE(protocol::score(p, c), -1);
    }

    void fromScreenAndJson()
    {
        const StudyInfo st = brainMr();
        const ViewProtocol p =
            protocol::fromScreen(QStringLiteral("Meu crânio"), st, 1, 3, {st.series[3], nullptr, st.series[6]});
        QCOMPARE(p.rows, 1);
        QCOMPARE(p.cols, 3);
        QCOMPARE(p.modality, QStringLiteral("MR"));
        QCOMPARE(int(p.cells.size()), 3);
        QCOMPARE(p.cells[0].plane, QStringLiteral("axial"));
        QVERIFY(p.cells[1].seriesTerms.isEmpty());
        QCOMPARE(p.cells[2].plane, QStringLiteral("sagital"));
        const auto chosen = protocol::assign(p, st);
        QCOMPARE(chosen[0]->seriesUid, QStringLiteral("flair"));
        QCOMPARE(chosen[2]->seriesUid, QStringLiteral("t1sag"));

        auto list = protocol::examples();
        list.push_back(p);
        list.back().fillRest = false;
        const auto back = protocol::fromJson(protocol::toJson(list));
        QCOMPARE(int(back.size()), int(list.size()));
        for (size_t i = 0; i < list.size(); ++i) {
            QCOMPARE(back[i].name, list[i].name);
            QCOMPARE(back[i].modality, list[i].modality);
            QCOMPARE(back[i].studyTerms, list[i].studyTerms);
            QCOMPARE(back[i].rows, list[i].rows);
            QCOMPARE(back[i].cols, list[i].cols);
            QCOMPARE(back[i].fillRest, list[i].fillRest);
            QCOMPARE(int(back[i].cells.size()), int(list[i].cells.size()));
            for (size_t c = 0; c < list[i].cells.size(); ++c) {
                QCOMPARE(back[i].cells[c].seriesTerms, list[i].cells[c].seriesTerms);
                QCOMPARE(back[i].cells[c].plane, list[i].cells[c].plane);
            }
        }
        QVERIFY(protocol::fromJson(QStringLiteral("lixo")).empty());
    }

    void dialog()
    {
        const StudyInfo st = brainMr();
        ProtocolDialog dlg(protocol::examples(), [&]() {
            return protocol::fromScreen(QStringLiteral("Da tela"), st, 1, 2, {st.series[1], st.series[5]});
        });
        dlg.show();
        dlg.select(2);
        dlg.setHeader(QStringLiteral("TC tórax"), QStringLiteral("CT"), QStringLiteral("torax;pulmao"));
        dlg.setLayout(2, 2);
        QCOMPARE(dlg.table()->rowCount(), 4);
        dlg.setSlot(3, QStringLiteral("mediastino"), QStringLiteral("coronal"));
        auto list = dlg.protocols();
        QCOMPARE(list[2].name, QStringLiteral("TC tórax"));
        QCOMPARE(list[2].rows * list[2].cols, 4);
        QCOMPARE(int(list[2].cells.size()), 4);
        QCOMPARE(list[2].cells[3].seriesTerms, QStringLiteral("mediastino"));
        QCOMPARE(list[2].cells[3].plane, QStringLiteral("coronal"));

        dlg.addProtocol(protocol::fromScreen(QStringLiteral("Novo"), st, 1, 1, {st.series[1]}));
        QCOMPARE(int(dlg.protocols().size()), 4);
        dlg.select(0);
        dlg.removeCurrent();
        list = dlg.protocols();
        QCOMPARE(int(list.size()), 3);
        QCOMPARE(list[0].name, QStringLiteral("TC de abdome (fases)"));
        QCOMPARE(list.back().name, QStringLiteral("Novo"));
    }

    // Ao abrir um exame com o protocolo automático: layout e séries de cada quadro conforme o protocolo
    void appliedOnLoad()
    {
        QTemporaryDir dir;
        const QByteArray descs[] = {"LOCALIZADOR", "T1 SAGITAL", "T2 AXIAL", "FLAIR AXIAL"};
        for (int s = 0; s < 4; ++s)
            for (int k = 0; k < 3; ++k) {
                TestImage t;
                t.modality = "MR";
                t.sopClass = "1.2.840.10008.5.1.4.1.1.4";
                t.studyDescription = "RM ENCEFALO";
                t.seriesUid = "1.2.826.0.1.99.7." + QByteArray::number(s + 1);
                t.seriesNumber = s + 1;
                t.instanceNumber = k + 1;
                t.description = descs[s];
                t.orientation = s == 1 ? "0\\1\\0\\0\\0\\-1" : "1\\0\\0\\0\\1\\0";
                t.position = s == 1 ? QByteArray::number(k * 5) + "\\0\\0" : "0\\0\\" + QByteArray::number(k * 5);
                QVERIFY(writeTestImage(dir.filePath(QStringLiteral("%1_%2.dcm").arg(s).arg(k)), t));
            }

        const AppSettings saved = appSettings();
        ViewProtocol p;
        p.name = QStringLiteral("Encéfalo simples");
        p.modality = QStringLiteral("MR");
        p.studyTerms = QStringLiteral("encefalo");
        p.rows = 1;
        p.cols = 3;
        p.fillRest = false;
        p.cells = {{QStringLiteral("flair"), QString()}, {QStringLiteral("t2"), QStringLiteral("axial")},
                   {QString(), QStringLiteral("sagital")}};
        appSettings().viewProtocols = {p};
        appSettings().autoViewProtocol = true;

        MainWindow w;
        w.resize(1200, 700);
        w.setLayoutGrid(2, 2);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        QTRY_COMPARE(w.layoutRows(), 1);
        QCOMPARE(w.layoutCols(), 3);
        const auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 3);
        QTRY_VERIFY(vps[0]->series() && vps[1]->series() && vps[2]->series());
        QCOMPARE(vps[0]->series()->description, QStringLiteral("FLAIR AXIAL"));
        QCOMPARE(vps[1]->series()->description, QStringLiteral("T2 AXIAL"));
        QCOMPARE(vps[2]->series()->description, QStringLiteral("T1 SAGITAL"));
        QVERIFY(!w.appliedProtocolStudy().isEmpty());

        // menu "Aplicar protocolo ao exame" lista o protocolo e o marca como sugerido
        auto* auto_ = w.findChild<QAction*>(QStringLiteral("protocolo_automatico"));
        QVERIFY(auto_ && auto_->isCheckable() && auto_->isChecked());
        auto_->trigger();
        QVERIFY(!appSettings().autoViewProtocol);

        // aplicar à mão um protocolo 1×2 que troca a ordem
        ViewProtocol q = p;
        q.name = QStringLiteral("Dupla");
        q.cols = 2;
        q.cells = {{QStringLiteral("t2"), QString()}, {QStringLiteral("flair"), QString()}};
        appSettings().viewProtocols = {p, q};
        QVERIFY(w.applyViewProtocol(1));
        QCOMPARE(w.layoutCols(), 2);
        const auto two = w.visibleViewports();
        QCOMPARE(two[0]->series()->description, QStringLiteral("T2 AXIAL"));
        QCOMPARE(two[1]->series()->description, QStringLiteral("FLAIR AXIAL"));
        QVERIFY(!w.applyViewProtocol(5));

        appSettings() = saved;
    }
};

QTEST_MAIN(ProtocolTest)
#include "protocol_test.moc"
