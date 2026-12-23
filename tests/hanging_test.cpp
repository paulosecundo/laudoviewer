// Testes dos hanging protocols: mamografia (incidências, espelhamento) e comparação com exame anterior.
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QtTest>
#include "core/Settings.h"
#include "core/DerivedImages.h"
#include "core/StudyLayout.h"

#include "TestDicom.h"
#include "core/DicomIndexer.h"
#include "core/HangingProtocol.h"
#include "ui/MainWindow.h"
#include "ui/Viewport.h"

// Mama sintética: tecido (valor alto) encostado no lado indicado, fundo = 50
static std::function<Uint16(int, int)> breastOn(bool tissueLeft)
{
    return [tissueLeft](int x, int) {
        const bool tissue = tissueLeft ? x < 20 : x >= 12;
        return Uint16(tissue ? 2000 : 50);
    };
}

static TestImage mammo(const QByteArray& study, const QByteArray& date, const QByteArray& lat, const QByteArray& view,
                       int instance, const QByteArray& po, bool tissueLeft)
{
    TestImage t;
    t.sopClass = "1.2.840.10008.5.1.4.1.1.1.2";
    t.modality = "MG";
    t.studyUid = study;
    t.seriesUid = study + ".1";
    t.studyDate = date;
    t.patientName = "SOUZA^MARIA";
    t.patientId = "456";
    t.laterality = lat;
    t.viewPosition = view;
    t.instanceNumber = instance;
    t.patientOrientation = po;
    t.pixel = breastOn(tissueLeft);
    return t;
}

static TestImage ctSlice(const QByteArray& study, const QByteArray& date, const QByteArray& frame, int i, double z0)
{
    TestImage t;
    t.studyUid = study;
    t.seriesUid = study + ".2";
    t.frameOfRef = frame;
    t.studyDate = date;
    t.description = "Torax axial";
    t.instanceNumber = i + 1;
    t.orientation = "1\\0\\0\\0\\1\\0";
    t.position = "0\\0\\" + QByteArray::number(z0 - i * 2.0);
    return t;
}

static StudyPtr study(const QString& id, const QString& name, const QString& date, const QStringList& modalities)
{
    auto s = std::make_shared<StudyInfo>();
    s->studyUid = id + date;
    s->patientId = id;
    s->patientName = name;
    s->studyDate = date;
    s->modalities = modalities;
    return s;
}

class HangingTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    QString path(const QString& name) { return m_dir.filePath(name); }

private slots:
    // cada teste começa sem a distribuição de quadros gravada por outro
    void init()
    {
        QFile::remove(studylayout::storagePath());
        QSettings().remove(QStringLiteral("ultimoLayout"));
    }

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true); // banco de exames fora da pasta Documentos real
        dicomutil::registerCodecs();
        QDir().mkpath(path(QStringLiteral("mg")));
        QDir().mkpath(path(QStringLiteral("mg_old")));
        // Atual: RCC repetida (fica a de maior InstanceNumber), LCC sem PatientOrientation,
        // RMLO só identificável pela descrição, LMLO como perfil (ML)
        const QByteArray cur = "1.2.826.0.1.99.10", old = "1.2.826.0.1.99.11";
        QVERIFY(writeTestImage(path("mg/rcc1.dcm"), mammo(cur, "20261201", "R", "CC", 1, "A\\R", true)));
        QVERIFY(writeTestImage(path("mg/rcc5.dcm"), mammo(cur, "20261201", "R", "CC", 5, "A\\R", true)));
        QVERIFY(writeTestImage(path("mg/lcc.dcm"), mammo(cur, "20261201", "L", "CC", 2, "", false)));
        TestImage rmlo = mammo(cur, "20261201", "", "", 3, "", false);
        rmlo.description = "Mamografia R MLO";
        QVERIFY(writeTestImage(path("mg/rmlo.dcm"), rmlo));
        QVERIFY(writeTestImage(path("mg/lmlo.dcm"), mammo(cur, "20261201", "L", "ML", 4, "P\\L", false)));
        // Anterior
        QVERIFY(writeTestImage(path("mg_old/rcc.dcm"), mammo(old, "20251128", "R", "CC", 1, "A\\R", true)));
        QVERIFY(writeTestImage(path("mg_old/lcc.dcm"), mammo(old, "20251128", "L", "CC", 2, "P\\L", false)));

        // TC atual e anterior: mesmo paciente, referências espaciais diferentes
        QDir().mkpath(path(QStringLiteral("ct")));
        QDir().mkpath(path(QStringLiteral("ct_old")));
        for (int i = 0; i < 20; ++i) {
            QVERIFY(writeTestImage(path(QStringLiteral("ct/%1.dcm").arg(i)),
                                   ctSlice("1.2.826.0.1.99.20", "20261203", "1.2.826.0.1.99.20.9", i, 0)));
            QVERIFY(writeTestImage(path(QStringLiteral("ct_old/%1.dcm").arg(i)),
                                   ctSlice("1.2.826.0.1.99.21", "20250101", "1.2.826.0.1.99.21.9", i, 300)));
        }
    }

    void classifyViews()
    {
        using hanging::MammoView;
        QCOMPARE(hanging::classifyView(QStringLiteral("CC")), MammoView::CC);
        QCOMPARE(hanging::classifyView(QStringLiteral("XCCL")), MammoView::CC);
        QCOMPARE(hanging::classifyView(QStringLiteral("mlo")), MammoView::MLO);
        QCOMPARE(hanging::classifyView(QStringLiteral("ML")), MammoView::Lateral);
        QCOMPARE(hanging::classifyView(QStringLiteral("AP")), MammoView::Unknown);
    }

    void mammoSelectionAndFlips()
    {
        const IndexResult r = DicomIndexer::index(DicomIndexer::collectFiles({path("mg")}));
        QCOMPARE(int(r.studies.size()), 1);
        const StudyPtr st = r.studies[0];
        QVERIFY(hanging::isMammoStudy(st));
        const hanging::MammoSet set = hanging::collectMammo(st);
        QVERIFY(set.rcc && set.lcc && set.rmlo && set.lmlo);
        QCOMPARE(set.rcc->ref.instanceNumber, 5);          // repetição: a mais recente
        QCOMPARE(set.rmlo->ref.laterality, QStringLiteral("R")); // pela descrição
        QCOMPARE(set.rmlo->ref.viewPosition, QStringLiteral("MLO"));
        QCOMPARE(set.lmlo->ref.viewPosition, QStringLiteral("ML")); // perfil no lugar da MLO

        // Mama direita: parede torácica deve ficar à direita da imagem (centro da tela)
        const ViewSlot rcc = hanging::mammoSlot(st, set.rcc);
        QVERIFY(rcc.flipH);       // PatientOrientation A\R: parede à esquerda → espelha
        QCOMPARE(rcc.alignH, 1);
        QCOMPARE(rcc.series->images.size(), size_t(1));
        // Mama esquerda sem PatientOrientation: tecido à direita → parede à direita → espelha
        const ViewSlot lcc = hanging::mammoSlot(st, set.lcc);
        QVERIFY(lcc.flipH);
        QCOMPARE(lcc.alignH, -1);
        // Mama direita sem PatientOrientation com tecido à direita: já está certa
        QVERIFY(!hanging::mammoSlot(st, set.rmlo).flipH);
        // Esquerda com P\L: parede à direita → espelha
        QVERIFY(hanging::mammoSlot(st, set.lmlo).flipH);
    }

    void mammoPagesWithPrior()
    {
        const IndexResult r = DicomIndexer::index(DicomIndexer::collectFiles({path("mg"), path("mg_old")}));
        QCOMPARE(int(r.studies.size()), 2);
        const StudyPtr cur = r.studies[0]; // mais recente primeiro
        const StudyPtr prior = hanging::findPrior(cur, r.studies, QStringLiteral("MG"));
        QVERIFY(prior);
        QCOMPARE(prior->studyDate, QStringLiteral("20251128"));
        const auto pages = hanging::mammoPages(cur, prior);
        QCOMPARE(int(pages.size()), 3);
        QCOMPARE(pages[1].views[0].caption, QStringLiteral("ATUAL 01/12/2026"));
        QCOMPARE(pages[1].views[2].caption, QStringLiteral("ANTERIOR 28/11/2025"));
        QVERIFY(pages[1].views[2].series);
        QVERIFY(!pages[2].views[2].series); // anterior sem MLO: viewport vazio
    }

    void findPriorRules()
    {
        const StudyPtr cur = study("1", "A", "20261203", {"CT"});
        const StudyPtr p1 = study("1", "A", "20250101", {"CT"});
        const StudyPtr p2 = study("1", "A", "20260601", {"CT"});
        const StudyPtr mr = study("1", "A", "20261001", {"MR"});
        const StudyPtr other = study("2", "B", "20261101", {"CT"});
        const StudyPtr future = study("1", "A", "20270101", {"CT"});
        const std::vector<StudyPtr> all{cur, p1, p2, mr, other, future};
        QCOMPARE(hanging::findPrior(cur, all, QStringLiteral("CT")), p2);
        QCOMPARE(hanging::findPrior(cur, all), mr);
        QVERIFY(!hanging::findPrior(p1, all, QStringLiteral("CT")));
    }

    // Nome da série embaixo do quadro: abaixo do meio, sem cobrir os textos dos cantos, e liga/desliga pelo menu
    void seriesNameLabel()
    {
        Viewport v;
        v.resize(600, 500);
        auto st = std::make_shared<StudyInfo>();
        st->patientName = QStringLiteral("TESTE");
        auto s = std::make_shared<SeriesInfo>();
        s->seriesNumber = 7;
        s->description = QStringLiteral("AX T1 FS DINAMICO  FASE 2");
        auto img = std::make_shared<LoadedImage>();
        img->width = img->height = 64;
        img->pixels.assign(64 * 64, 100.f);
        ImageRef r;
        r.filePath = derived::add(img);
        s->images.push_back(r);
        st->series.push_back(s);
        v.setSeries(st, s, 0);
        QCOMPARE(v.seriesName(), QStringLiteral("AX T1 FS DINAMICO FASE 2"));
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_NAME");
        if (const QString family = qEnvironmentVariable("LAUDO_TEST_FONT"); !family.isEmpty())
            v.setFont(QFont(family));   // confere com as larguras de letra de outros sistemas
        auto shown = [&](const char* n) {
            const QPixmap px = v.grab();
            if (!shot.isEmpty())
                px.save(shot + QLatin1String(n));
            return v.seriesNameRect();
        };
        const QRect wide = shown("_600.png");
        QVERIFY(wide.top() > 400 && wide.bottom() < 480);
        QVERIFY(std::abs(wide.center().x() - 300) <= 1);
        // em qualquer largura: dentro do quadro e sem cobrir os textos de baixo (a fonte muda entre os sistemas)
        for (int width = 600; width >= 160; width -= 20) {
            v.resize(width, 300);
            const QRect r = shown("_300.png");
            const QFontMetrics fm(v.overlayFont());   // muda com o tamanho do quadro
            QVERIFY2(r.left() >= 0 && r.right() < width && r.top() >= 150, qPrintable(QString::number(width)));
            for (const overlay::PlacedLine& l : v.overlayLines())
                if (l.baseline.y() > 200)
                    QVERIFY2(!r.intersects(QRect(l.baseline.x(), l.baseline.y() - fm.ascent(), fm.horizontalAdvance(l.text), fm.height())),
                             qPrintable(QStringLiteral("%1: %2").arg(width).arg(l.text)));
        }
        // no mais estreito, sobe em relação ao lugar que teria sem os textos dos cantos
        const int raised = v.seriesNameRect().bottom();
        appSettings().showOverlay = false;
        const int rest = shown("_semtextos.png").bottom();
        appSettings().showOverlay = true;
        QVERIFY(raised < rest);
        v.resize(160, 200);   // nome comprido demais: abreviado
        QVERIFY(shown("_160.png").width() <= 160);
        appSettings().showSeriesName = false;
        QVERIFY(shown("_off.png").isEmpty());
        appSettings().showSeriesName = true;
        s->description.clear();
        QCOMPARE(v.seriesName(), QStringLiteral("Série 7"));

        MainWindow w;
        auto* a = w.findChild<QAction*>(QStringLiteral("nome_da_serie"));
        QVERIFY(a && a->isChecked());
        a->trigger();
        QVERIFY(!appSettings().showSeriesName);
        a->trigger();
        QVERIFY(appSettings().showSeriesName);
    }

    void studyRankLabels()
    {
        const StudyPtr cur = study("1", "A", "20261203", {"CT"});
        const StudyPtr sameDay = study("1", "A", "20261203", {"MR"});
        sameDay->studyUid = QStringLiteral("outro-do-dia");
        const StudyPtr p1 = study("1", "A", "20260601", {"CT"});
        const StudyPtr p2 = study("1", "A", "20250101", {"CT"});
        const StudyPtr p2b = study("1", "A", "20250101", {"MR"});
        p2b->studyUid = QStringLiteral("outro-2025");
        const StudyPtr undated = study("1", "A", "", {"CT"});
        const StudyPtr other = study("2", "B", "20201010", {"CT"});
        const std::vector<StudyPtr> all{p2, cur, other, p1, sameDay, p2b, undated};
        QCOMPARE(hanging::studyRank(cur, all), QStringLiteral("ATUAL"));
        QCOMPARE(hanging::studyRank(sameDay, all), QStringLiteral("ATUAL"));
        QCOMPARE(hanging::studyRank(p1, all), QStringLiteral("ANTERIOR 1"));
        QCOMPARE(hanging::studyRank(p2, all), QStringLiteral("ANTERIOR 2"));
        QCOMPARE(hanging::studyRank(p2b, all), QStringLiteral("ANTERIOR 2"));
        QCOMPARE(hanging::studyRank(undated, all), QStringLiteral("ANTERIOR 3"));
        // outro paciente: é o único dele, então é o atual
        QCOMPARE(hanging::studyRank(other, all), QStringLiteral("ATUAL"));
        QCOMPARE(hanging::studyRank(cur, {cur}), QStringLiteral("ATUAL"));
        QVERIFY(hanging::studyRank(nullptr, all).isEmpty());

        QCOMPARE(hanging::rankedCaption(QStringLiteral("ANTERIOR 1"), p1, {}), QStringLiteral("ANTERIOR 1 · 01/06/2026"));
        QCOMPARE(hanging::rankedCaption(QStringLiteral("ANTERIOR 2"), p2, QStringLiteral("ANTERIOR 01/01/2025 (há 1 ano)")),
                 QStringLiteral("ANTERIOR 2 · 01/01/2025 (há 1 ano)"));
        QCOMPARE(hanging::rankedCaption(QStringLiteral("ATUAL"), cur, QStringLiteral("ATUAL 03/12/2026")),
                 QStringLiteral("ATUAL · 03/12/2026"));
        QCOMPARE(hanging::rankedCaption(QStringLiteral("ATUAL"), undated, {}), QStringLiteral("ATUAL"));
        QCOMPARE(hanging::rankedCaption({}, cur, QStringLiteral("x")), QStringLiteral("x"));
        QCOMPARE(hanging::rankedCaption(QStringLiteral("ATUAL"), cur, QStringLiteral("Sem série correspondente no anterior")),
                 QStringLiteral("Sem série correspondente no anterior"));
    }

    void bestMatchPrefersSamePlaneAndName()
    {
        auto mk = [](const char* mod, const char* desc, Vec3 n, int count) {
            auto s = std::make_shared<SeriesInfo>();
            s->modality = QString::fromLatin1(mod);
            s->description = QString::fromLatin1(desc);
            s->hasOrientation = true;
            s->normal = n;
            s->images.resize(count);
            return s;
        };
        const SeriesPtr ax = mk("CT", "Torax pulmao 1mm", {0, 0, 1}, 300);
        auto prior = study("1", "A", "20250101", {"CT", "MR"});
        const SeriesPtr cor = mk("CT", "Torax pulmao 1mm", {0, 1, 0}, 300);
        const SeriesPtr axMed = mk("CT", "Torax mediastino 1mm", {0, 0, 1}, 280);
        const SeriesPtr mrAx = mk("MR", "Torax pulmao 1mm", {0, 0, 1}, 300);
        prior->series = {cor, axMed, mrAx};
        QCOMPARE(hanging::bestMatch(ax, prior), axMed);
        prior->series.push_back(mk("CT", "Torax pulmao 1mm", {0, 0, -1}, 290));
        QCOMPARE(hanging::bestMatch(ax, prior), prior->series.back());
    }

    void compareInInterface()
    {
        MainWindow w;
        w.resize(1200, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({path("ct")});
        QVERIFY(spy.wait(20000));
        const StudyPtr current = w.activeViewport()->study();
        QVERIFY(current);
        QCOMPARE(current->studyDate, QStringLiteral("20261203"));

        // Abrir o anterior depois não troca o que está na tela
        QCOMPARE(w.activeViewport()->displayCaption(), QStringLiteral("ATUAL · 03/12/2026"));
        QSignalSpy spy2(&w, &MainWindow::loadFinished);
        w.loadPaths({path("ct_old")});
        QVERIFY(spy2.wait(20000));
        QCOMPARE(w.activeViewport()->study(), current);
        QCOMPARE(w.activeViewport()->displayCaption(), QStringLiteral("ATUAL · 03/12/2026"));

        QVERIFY(w.compareWithPrior());
        const auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 2);
        QVERIFY(vps[0]->caption().startsWith(QStringLiteral("ATUAL")));
        QVERIFY(vps[1]->caption().startsWith(QStringLiteral("ANTERIOR")));
        QCOMPARE(vps[1]->study()->studyDate, QStringLiteral("20250101"));
        // no topo de cada quadro: ATUAL / ANTERIOR n
        QCOMPARE(vps[0]->displayCaption(), QStringLiteral("ATUAL · 03/12/2026"));
        QVERIFY(vps[1]->displayCaption().startsWith(QStringLiteral("ANTERIOR 1 · 01/01/2025")));
        {
            // sem legenda de protocolo (quadro comum): rótulo e data
            Viewport* v = vps[1];
            const QString keep = v->caption();
            v->setCaption(QString());
            QCOMPARE(v->displayCaption(), QStringLiteral("ANTERIOR 1 · 01/01/2025"));
            // desligado no menu Visualizar: sem rótulo
            QAction* a = w.findChild<QAction*>(QStringLiteral("rotulo_atual_anterior"));
            QVERIFY(a);
            a->setChecked(false);
            QVERIFY(v->displayCaption().isEmpty());
            a->setChecked(true);
            QCOMPARE(v->studyRank(), QStringLiteral("ANTERIOR 1"));
            v->setCaption(keep);
        }

        // Referências espaciais diferentes: sincronismo pelo deslocamento fixado ao comparar
        vps[0]->setIndex(7);
        QCOMPARE(vps[1]->index(), 7);
        vps[1]->setIndex(3);
        QCOMPARE(vps[0]->index(), 3);
    }

    void mammoAutoProtocol()
    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({path("mg"), path("mg_old")});
        QVERIFY(spy.wait(20000));
        QCOMPARE(w.pageCount(), 3);
        QCOMPARE(w.visibleViewports().size(), 4);
        w.showPage(w.pageIndex() + 1);
        QCOMPARE(w.pageIndex(), 1);
        QVERIFY(w.visibleViewports()[2]->caption().startsWith(QStringLiteral("ANTERIOR")));

        const QString shot = qEnvironmentVariable("LAUDO_SHOT_MG");
        if (!shot.isEmpty()) {
            QTest::qWait(300);
            w.grab().save(shot);
        }
    }
};

QTEST_MAIN(HangingTest)
#include "hanging_test.moc"
