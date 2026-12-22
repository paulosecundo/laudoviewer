// Testes de RM: metadados de difusão e dinâmico, separação de séries, mapa ADC e curvas de realce.
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "core/StudyLayout.h"
#include <QSignalSpy>
#include <cmath>

#include "TestDicom.h"
#include "core/DicomIndexer.h"
#include "core/Diffusion.h"
#include "core/ImageCache.h"
#include "core/MrMetadata.h"
#include "core/Perfusion.h"
#include "core/SeriesSplit.h"
#include "core/Subtraction.h"
#include "ui/SubtractionDialog.h"
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QLabel>
#include "core/Render.h"
#include "ui/EnhancementCurveDialog.h"
#include "ui/Measurement.h"
#include <QTableWidget>
#include "core/Settings.h"
#include "ui/MainWindow.h"
#include "ui/Viewport.h"

// Difusão sintética: S0 = 1000; metade esquerda (x < 16) com ADC 0,8 × 10⁻³ mm²/s, direita com 2,0 × 10⁻³;
// as 4 primeiras linhas são fundo (S0 = 10).
static double adcAt(int x) { return x < 16 ? 0.8e-3 : 2.0e-3; }
static Uint16 dwi(int x, int y, double b)
{
    const double s0 = y < 4 ? 10 : 1000;
    return Uint16(std::lround(s0 * std::exp(-b * adcAt(x))));
}

// Dinâmico sintético: lesão (quadrado x 8–15, y 8–15) com washout; tecido (x 20–27) com realce persistente
static const int kLesion[5] = {100, 250, 300, 270, 240};
static const int kTissue[5] = {100, 130, 150, 170, 190};
static Uint16 dce(int x, int y, int phase)
{
    if (y >= 8 && y <= 15 && x >= 8 && x <= 15)
        return Uint16(kLesion[phase]);
    if (y >= 8 && y <= 15 && x >= 20 && x <= 27)
        return Uint16(kTissue[phase]);
    return 50;
}

class MrTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    std::vector<StudyPtr> m_dwi;

    // separate = true: uma série por fase (números de série fora de ordem; vale o horário).
    // false: uma série só, com Temporal Position Identifier.
    bool writeDce(const QString& sub, bool separate)
    {
        QDir().mkpath(m_dir.filePath(sub));
        int inst = 0;
        for (int ph = 0; ph < 5; ++ph)
            for (int k = 0; k < 3; ++k) {
                TestImage t;
                t.sopClass = UID_MRImageStorage;
                t.modality = "MR";
                t.studyUid = separate ? "1.2.826.0.1.99.91" : "1.2.826.0.1.99.92";
                t.seriesUid = separate ? QByteArray("1.2.826.0.1.99.91.") + QByteArray::number(ph + 1) : QByteArray("1.2.826.0.1.99.92.1");
                t.seriesNumber = separate ? 20 - ph : 7;
                t.frameOfRef = "1.2.826.0.1.99.91.9";
                t.description = separate ? QByteArray("DYN fase ") + QByteArray::number(ph + 1) : QByteArray("DYN");
                t.instanceNumber = ++inst;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = QByteArray("0\\0\\") + QByteArray::number(-4.0 * k);
                t.pixelSpacing = "1\\1";
                t.pixel = [ph](int x, int y) { return dce(x, y, ph); };
                const QByteArray time = QByteArray::number(1000 + ph) + "00"; // 10:00:00, 10:01:00...
                t.extra = [time, ph, separate](DcmDataset* ds) {
                    ds->putAndInsertString(DCM_AcquisitionTime, time.constData());
                    if (!separate)
                        ds->putAndInsertString(DcmTagKey(0x0020, 0x0100), QByteArray::number(ph + 1).constData());
                };
                if (!writeTestImage(m_dir.filePath(QStringLiteral("%1/%2.dcm").arg(sub).arg(inst)), t))
                    return false;
            }
        return true;
    }

    // Uma série clássica com b 0, 500 e 1000 intercalados em cada uma das 6 posições
    bool writeDwi(const QString& sub)
    {
        QDir().mkpath(m_dir.filePath(sub));
        int inst = 0;
        for (int k = 0; k < 6; ++k)
            for (double b : {0.0, 500.0, 1000.0}) {
                TestImage t;
                t.sopClass = UID_MRImageStorage;
                t.modality = "MR";
                t.studyUid = "1.2.826.0.1.99.90";
                t.seriesUid = "1.2.826.0.1.99.90.1";
                t.frameOfRef = "1.2.826.0.1.99.90.9";
                t.description = "DWI";
                t.instanceNumber = ++inst;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = QByteArray("0\\0\\") + QByteArray::number(-5.0 * k);
                t.pixelSpacing = "1\\1";
                t.pixel = [b](int x, int y) { return dwi(x, y, b); };
                t.extra = [b](DcmDataset* ds) {
                    ds->putAndInsertString(DcmTagKey(0x0018, 0x9087), QByteArray::number(b).constData());
                };
                if (!writeTestImage(m_dir.filePath(QStringLiteral("%1/%2.dcm").arg(sub).arg(inst)), t))
                    return false;
            }
        return true;
    }

    // Em fase / fora de fase na mesma série: 6 posições, a última sem a fora de fase (contagem desigual: a separação
    // automática da indexação não age)
    bool writeInOut(const QString& sub, bool uneven)
    {
        QDir().mkpath(m_dir.filePath(sub));
        int inst = 0;
        for (int k = 0; k < 6; ++k)
            for (int out = 0; out < 2; ++out) {
                if (uneven && k == 5 && out == 1)
                    continue;
                TestImage t;
                t.sopClass = UID_MRImageStorage;
                t.modality = "MR";
                t.studyUid = uneven ? "1.2.826.0.1.99.91" : "1.2.826.0.1.99.92";
                t.seriesUid = uneven ? "1.2.826.0.1.99.91.1" : "1.2.826.0.1.99.92.1";
                t.frameOfRef = "1.2.826.0.1.99.91.9";
                t.description = "T1 DUAL";
                t.instanceNumber = ++inst;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = QByteArray("0\\0\\") + QByteArray::number(-5.0 * k);
                t.pixelSpacing = "1\\1";
                t.pixel = [out](int, int) { return Uint16(out ? 300 : 900); };
                t.extra = [out](DcmDataset* ds) {
                    ds->putAndInsertString(DCM_ImageType, out ? "ORIGINAL\\PRIMARY\\M\\OUT_PHASE" : "ORIGINAL\\PRIMARY\\M\\IN_PHASE");
                    ds->putAndInsertString(DCM_EchoTime, out ? "2.3" : "4.6");
                };
                if (!writeTestImage(m_dir.filePath(QStringLiteral("%1/%2.dcm").arg(sub).arg(inst)), t))
                    return false;
            }
        return true;
    }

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
        QCoreApplication::setApplicationName(QStringLiteral("mr_test"));
        appSettings().databaseEnabled = false;
        appSettings().autoFetchPrior = false;
        dicomutil::registerCodecs();
        QVERIFY(writeDwi(QStringLiteral("dwi")));
        m_dwi = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.filePath(QStringLiteral("dwi"))})).studies;
        QCOMPARE(int(m_dwi.size()), 1);
        QVERIFY(writeDce(QStringLiteral("dce"), true));
        QVERIFY(writeDce(QStringLiteral("dce1"), false));
        QVERIFY(writeInOut(QStringLiteral("inout"), true));
        QVERIFY(writeInOut(QStringLiteral("inout2"), false));
    }

    void bValueTags()
    {
        DcmDataset std1;
        std1.putAndInsertString(DcmTagKey(0x0018, 0x9087), "800");
        QCOMPARE(mrmeta::bValue(&std1), 800.0);
        DcmDataset siemens;
        siemens.putAndInsertString(DcmTag(0x0019, 0x0010, EVR_LO), "SIEMENS MR HEADER");
        siemens.putAndInsertString(DcmTag(0x0019, 0x100C, EVR_IS), "1000");
        QCOMPARE(mrmeta::bValue(&siemens), 1000.0);
        DcmDataset ge;
        ge.putAndInsertString(DcmTag(0x0043, 0x0010, EVR_LO), "GEMS_PARM_01");
        ge.putAndInsertString(DcmTag(0x0043, 0x1039, EVR_IS), "1000001500\\8\\0\\0");
        QCOMPARE(mrmeta::bValue(&ge), 1500.0);
        DcmDataset philips;
        philips.putAndInsertString(DcmTag(0x2001, 0x0010, EVR_LO), "Philips Imaging DD 001");
        philips.putAndInsertFloat32(DcmTag(0x2001, 0x1003, EVR_FL), 750.0f);
        QCOMPARE(mrmeta::bValue(&philips), 750.0);
        // Privada como UN (transferência implícita sem dicionário): texto
        DcmDataset un;
        un.putAndInsertString(DcmTag(0x0019, 0x0010, EVR_LO), "SIEMENS MR HEADER");
        const char raw[] = "50 ";
        auto* unEl = new DcmOtherByteOtherWord(DcmTag(0x0019, 0x100C, EVR_UN));
        unEl->putUint8Array(reinterpret_cast<const Uint8*>(raw), 4);
        un.insert(unEl);
        QCOMPARE(mrmeta::bValue(&un), 50.0);
        // Tag de outro fabricante no mesmo endereço não é confundida
        DcmDataset other;
        other.putAndInsertString(DcmTag(0x0019, 0x0010, EVR_LO), "OUTRO");
        other.putAndInsertString(DcmTag(0x0019, 0x100C, EVR_IS), "1000");
        QCOMPARE(mrmeta::bValue(&other), -1.0);
        QCOMPARE(mrmeta::timeToSeconds(QStringLiteral("101530.5")), 10 * 3600 + 15 * 60 + 30.5);
        QCOMPARE(mrmeta::timeToSeconds(QString()), -1.0);
    }

    void splitsDiffusionSeries()
    {
        const StudyPtr st = m_dwi[0];
        QCOMPARE(int(st->series.size()), 3);
        const char* labels[] = {"DWI (b = 0)", "DWI (b = 500)", "DWI (b = 1000)"};
        for (int i = 0; i < 3; ++i) {
            const SeriesPtr s = st->series[size_t(i)];
            QCOMPARE(s->description, QString::fromLatin1(labels[i]));
            QCOMPARE(int(s->images.size()), 6);
            QCOMPARE(mrmeta::uniformBValue(*s), i * 500.0);
        }
        QVERIFY(mrmeta::sameStack(*st->series[0], *st->series[2]));
    }

    void adcMap()
    {
        const StudyPtr st = m_dwi[0];
        const auto set = diffusion::findBSeries(*st, st->series[2]);
        QCOMPARE(int(set.size()), 3);
        QCOMPARE(set.front().b, 0.0);
        QString err;
        std::atomic<int> progress{0};
        const SeriesPtr adc = diffusion::computeAdc(set, &err, &progress);
        QVERIFY2(adc, qPrintable(err));
        QCOMPARE(progress.load(), 6);
        QCOMPARE(int(adc->images.size()), 6);
        QVERIFY(adc->description.startsWith(QStringLiteral("Mapa ADC (b 0/500/1000) — DWI")));
        const ImagePtr img = ImageCache::instance().get(adc->images[2], &err);
        QVERIFY2(img, qPrintable(err));
        QCOMPARE(img->units, diffusion::adcUnits());
        QCOMPARE(img->position.z, adc->images[2].position.z);
        QVERIFY(std::abs(img->valueAt(5, 20) - 800) < 5);
        QVERIFY(std::abs(img->valueAt(25, 20) - 2000) < 5);
        QCOMPARE(img->valueAt(5, 1), 0.0f);                       // fundo mascarado
        QVERIFY(img->hasWindow);
        // Só dois valores de b também funciona; um só, não
        QVERIFY(diffusion::computeAdc({set[0], set[2]}, &err));
        QVERIFY(!diffusion::computeAdc({set[1]}, &err));
        QVERIFY(err.contains(QStringLiteral("dois valores de b")));
        QVERIFY(diffusion::findBSeries(*st, nullptr).empty());
    }

    void curveAnalysis()
    {
        using perfusion::CurvePoint;
        auto curve = [](std::initializer_list<double> v, double dt) {
            std::vector<CurvePoint> c;
            int i = 0;
            for (double m : v)
                c.push_back({dt < 0 ? -1.0 : dt * i++, m});
            return c;
        };
        perfusion::Analysis a = perfusion::analyze(curve({100, 250, 300, 270, 240}, 60));
        QCOMPARE(a.type, perfusion::CurveType::Washout);
        QCOMPARE(a.earlyIndex, 2);                          // pico dentro dos 2 min
        QCOMPARE(a.initialPct, 200.0);
        QCOMPARE(a.lateChangePct, -20.0);
        QCOMPARE(a.initialRate(), QStringLiteral("rápido"));
        QVERIFY(a.summary().contains(QStringLiteral("tipo III (washout)")));
        QVERIFY(a.summary().contains(QStringLiteral("+200%")));
        a = perfusion::analyze(curve({100, 130, 150, 170, 190}, 60));
        QCOMPARE(a.type, perfusion::CurveType::Persistent);
        QCOMPARE(a.initialRate(), QStringLiteral("médio"));
        a = perfusion::analyze(curve({100, 200, 205, 200}, 90));     // só a 2ª fase está nos 2 min
        QCOMPARE(a.earlyIndex, 1);
        QCOMPARE(a.type, perfusion::CurveType::Plateau);
        a = perfusion::analyze(curve({100, 120, 140}, -1));          // sem tempos
        QCOMPARE(a.type, perfusion::CurveType::Persistent);
        QCOMPARE(perfusion::analyze(curve({100, 200}, 60)).type, perfusion::CurveType::Unknown);
        QCOMPARE(perfusion::analyze(curve({0, 200, 300}, 60)).type, perfusion::CurveType::Unknown);
    }

    void dynamicPhases()
    {
        auto studies = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.filePath(QStringLiteral("dce"))})).studies;
        QCOMPARE(int(studies.size()), 1);
        const StudyPtr st = studies[0];
        QCOMPARE(int(st->series.size()), 5);
        const auto phases = perfusion::findPhases(*st, st->series[2]);
        QCOMPARE(int(phases.size()), 5);
        for (int i = 0; i < 5; ++i) {
            QCOMPARE(phases[size_t(i)].series->description, QStringLiteral("DYN fase %1").arg(i + 1)); // pelo horário
            QCOMPARE(phases[size_t(i)].time, 36000.0 + 60 * i);
        }
        // Série única com Temporal Position Identifier: separada em fases
        studies = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.filePath(QStringLiteral("dce1"))})).studies;
        const StudyPtr one = studies[0];
        QCOMPARE(int(one->series.size()), 5);
        QCOMPARE(one->series[3]->description, QStringLiteral("DYN (fase 4)"));
        QCOMPARE(int(one->series[3]->images.size()), 3);
        QCOMPARE(int(perfusion::findPhases(*one, one->series[0]).size()), 5);
        // Difusão não entra como fase
        QVERIFY(perfusion::findPhases(*m_dwi[0], m_dwi[0]->series[0]).empty());
    }

    void curveInterface()
    {
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("dce"))});
        QVERIFY(loaded.wait(20000));
        qRegisterMetaType<EnhancementCurveDialog*>();
        QSignalSpy ready(&w, &MainWindow::curveReady);
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        // Sem ROI: mensagem
        w.showEnhancementCurve();
        QCOMPARE(ready.count(), 1);
        QVERIFY(!ready.at(0).at(0).value<EnhancementCurveDialog*>());
        QVERIFY(ready.at(0).at(1).toString().contains(QStringLiteral("elipse")));
        QVERIFY(ready.at(0).at(1).toString().contains(QStringLiteral("mão livre")));
        // Elipse na lesão
        v->addMeasurement(Measurement(Tool::Ellipse, {QPointF(9, 9), QPointF(14.5, 14.5)}));
        w.showEnhancementCurve();
        QCOMPARE(ready.count(), 2);
        auto* dlg = ready.at(1).at(0).value<EnhancementCurveDialog*>();
        QVERIFY2(dlg, qPrintable(ready.at(1).at(1).toString()));
        QCOMPARE(dlg->analysis().type, perfusion::CurveType::Washout);
        QCOMPARE(dlg->table()->rowCount(), 5);
        QCOMPARE(dlg->table()->item(2, 1)->text(), QStringLiteral("120 s"));
        QCOMPARE(dlg->table()->item(2, 3)->text(), QStringLiteral("200%"));
        QVERIFY(dlg->reportText().contains(QStringLiteral("tipo III")));
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_CURVA"))
            dlg->grab().save(qEnvironmentVariable("LAUDO_SHOT_CURVA"));
        dlg->close();

        // ROI à mão livre no tecido (realce persistente): recém-desenhada, fica selecionada e é a usada
        v->addMeasurement(Measurement(Tool::Freehand, {QPointF(21, 9), QPointF(26, 9.5), QPointF(26.5, 14), QPointF(23, 15),
                                                       QPointF(21, 13)}));
        w.showEnhancementCurve();
        QCOMPARE(ready.count(), 3);
        dlg = ready.at(2).at(0).value<EnhancementCurveDialog*>();
        QVERIFY2(dlg, qPrintable(ready.at(2).at(1).toString()));
        QCOMPARE(dlg->analysis().type, perfusion::CurveType::Persistent);
        dlg->close();
        // Polígono fechado na lesão: lavagem (tipo III)
        v->addMeasurement(Measurement(Tool::Polygon, {QPointF(9, 9), QPointF(14, 9), QPointF(14, 14), QPointF(9, 14)}));
        w.showEnhancementCurve();
        dlg = ready.at(3).at(0).value<EnhancementCurveDialog*>();
        QVERIFY2(dlg, qPrintable(ready.at(3).at(1).toString()));
        QCOMPARE(dlg->analysis().type, perfusion::CurveType::Washout);
        dlg->close();
        // Selecionar de novo a mão livre (clique nela com a ferramenta janela): a curva volta a ser a do tecido
        const auto& rois = MeasurementStore::forImage(v->currentRef()->key());
        QCOMPARE(rois.size(), 3);
        w.setTool(Tool::WindowLevel);
        const QPoint inFreehand = v->imageToScreen().map(QPointF(23.5, 12)).toPoint();
        QTest::mouseClick(v, Qt::LeftButton, {}, inFreehand);
        QCOMPARE(MeasurementStore::selected(), rois[1].seq);
        w.showEnhancementCurve();
        dlg = ready.at(4).at(0).value<EnhancementCurveDialog*>();
        QVERIFY(dlg);
        QCOMPARE(dlg->analysis().type, perfusion::CurveType::Persistent);
        dlg->close();
    }

    void adcInterface()
    {
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("dwi"))});
        QVERIFY(loaded.wait(20000));
        QSignalSpy ready(&w, &MainWindow::adcReady);
        w.openAdc();
        QVERIFY(ready.count() > 0 || ready.wait(20000));
        QVERIFY2(ready.at(0).at(0).toBool(), qPrintable(ready.at(0).at(1).toString()));
        Viewport* v = w.activeViewport();
        QVERIFY(v->series()->seriesUid.startsWith(QStringLiteral("adc:")));
        QCOMPARE(int(w.studies()[0]->series.size()), 4);
        QTRY_VERIFY(v->currentImage());
        QCOMPARE(v->currentImage()->units, diffusion::adcUnits());
        // Repetir não duplica o mapa na lista
        w.openAdc();
        QTRY_COMPARE(ready.count(), 2);
        QVERIFY(ready.at(1).at(0).toBool());
        QCOMPARE(int(w.studies()[0]->series.size()), 4);
    }
    void dceSubtractionAndMaps()
    {
        auto studies = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.filePath(QStringLiteral("dce1"))})).studies;
        const StudyPtr st = studies[0];
        const auto phases = perfusion::findPhases(*st, st->series[0]);
        QCOMPARE(int(phases.size()), 5);

        // Subtração: fases 2 a 5 menos a 1
        QString err;
        const auto subs = perfusion::subtractions(phases, &err);
        QVERIFY2(subs.size() == 4, qPrintable(err));
        QCOMPARE(subs[1]->description, QStringLiteral("SUB fase 3 − fase 1 — DYN"));
        QCOMPARE(perfusion::derivedSourceUid(subs[1]->seriesUid), phases.front().series->seriesUid);
        const ImagePtr s3 = ImageCache::instance().get(subs[1]->images[1], &err);
        QVERIFY2(s3, qPrintable(err));
        QCOMPARE(s3->valueAt(10, 10), 200.f);   // lesão 300 − 100
        QCOMPARE(s3->valueAt(22, 10), 50.f);    // tecido 150 − 100
        QCOMPARE(s3->valueAt(2, 2), 0.f);       // fundo
        // Subtrações não viram fases
        StudyInfo withSubs = *st;
        withSubs.series.insert(withSubs.series.end(), subs.begin(), subs.end());
        QCOMPARE(int(perfusion::findPhases(withSubs, st->series[0]).size()), 5);

        // Mapas
        const auto maps = perfusion::parametricMaps(phases, &err);
        QVERIFY2(maps.size() == 4, qPrintable(err));
        QVERIFY(maps[0]->seriesUid.startsWith(QStringLiteral("dce-pico:")));
        QVERIFY(maps[3]->seriesUid.startsWith(QStringLiteral("dce-tipo:")));
        QCOMPARE(int(maps[3]->images.size()), 3);
        auto img = [&](int k) { return ImageCache::instance().get(maps[size_t(k)]->images[0], &err); };
        const ImagePtr peak = img(0), washIn = img(1), washOut = img(2), type = img(3);
        QVERIFY(peak && washIn && washOut && type);
        QCOMPARE(peak->valueAt(10, 10), 200.f);
        QCOMPARE(washIn->valueAt(10, 10), 200.f);   // fase de 120 s
        QCOMPARE(washOut->valueAt(10, 10), -20.f);  // 300 → 240
        QCOMPARE(type->valueAt(10, 10), 3.f);       // washout
        QCOMPARE(peak->valueAt(22, 10), 90.f);
        QCOMPARE(type->valueAt(22, 10), 1.f);       // persistente
        QVERIFY(std::isnan(peak->valueAt(2, 2)));   // sem realce: sem valor
        QVERIFY(std::isnan(type->valueAt(2, 2)));
        QCOMPARE(type->colormap, Colormap::CurveType);
        QVERIFY(type->underlay);

        // Renderização: lesão vermelha, tecido azul, fundo em cinza (anatomia)
        const QImage r = render::applyWindow(*type, type->windowCenter, type->windowWidth, false);
        QCOMPARE(r.pixel(10, 10), render::colormapColor(Colormap::CurveType, 3));
        QCOMPARE(r.pixel(22, 10), render::colormapColor(Colormap::CurveType, 1));
        const QColor bg = r.pixelColor(2, 2);
        QVERIFY(bg.red() == bg.green() && bg.green() == bg.blue());
        const QImage hot = render::applyWindow(*peak, 100, 200, false);
        const QColor lesion = hot.pixelColor(10, 10);
        QVERIFY(lesion.red() == 255 && lesion.blue() == 255);   // topo da janela: branco

        // ROI no mapa ignora os pixels sem valor
        const measure::RoiStats rs = measure::roiStats(Measurement(Tool::Rectangle, {QPointF(0, 8), QPointF(16, 16)}), *peak);
        QCOMPARE(rs.count, 64);
        QCOMPARE(rs.mean, 200.0);
    }

    // Pré e pós com o mesmo desenho; no 2º corte o pós está 3 mm à direita e 2 mm abaixo, com uma lesão que realça
    static double anatomy(double x, double y) { return 300 + 120 * std::sin(x * 0.5) + 90 * std::cos(y * 0.4) + 60 * std::sin((x + y) * 0.23); }
    bool writeMoved(const QString& sub)
    {
        QDir().mkpath(m_dir.filePath(sub));
        for (int ph = 0; ph < 2; ++ph)
            for (int k = 0; k < 4; ++k) {
                TestImage t;
                t.sopClass = UID_MRImageStorage;
                t.modality = "MR";
                t.studyUid = "1.2.826.0.1.99.95";
                t.seriesUid = "1.2.826.0.1.99.95." + QByteArray::number(ph + 1);
                t.seriesNumber = ph + 1;
                t.frameOfRef = "1.2.826.0.1.99.95.9";
                t.description = QByteArray("DIN fase ") + QByteArray::number(ph);
                t.instanceNumber = k + 1;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = QByteArray("0\\0\\") + QByteArray::number(-4.0 * k);
                t.pixelSpacing = "1\\1";
                t.pixel = [ph, k](int x, int y) {
                    const bool moved = ph == 1 && k == 1;
                    const double v = moved ? anatomy(x - 3, y - 2) : anatomy(x, y);
                    const bool lesion = ph == 1 && x >= 14 && x < 18 && y >= 14 && y < 18;
                    return Uint16(std::lround(v + (lesion ? 200 : 0)));
                };
                if (!writeTestImage(m_dir.filePath(QStringLiteral("%1/%2_%3.dcm").arg(sub).arg(ph).arg(k)), t))
                    return false;
            }
        return true;
    }

    void manualSubtractionCore()
    {
        // Giro: um ponto brilhante à direita do centro vai para baixo com +90°; deslocamento em mm com pixel de 2 mm
        LoadedImage pre;
        pre.width = pre.height = 21;
        pre.hasSpacing = pre.hasOrientation = pre.hasPosition = true;
        pre.spacingX = pre.spacingY = 2;
        pre.rowDir = Vec3(1, 0, 0);
        pre.colDir = Vec3(0, 1, 0);
        pre.pixels.assign(21 * 21, 0.f);
        LoadedImage post = pre;
        pre.pixels[10 * 21 + 15] = 100;
        auto at = [](const LoadedImage& i, int x, int y) { return i.valueAt(x, y); };
        double r = 0;
        auto d = subtraction::subtract(pre, post, {}, &r);
        QVERIFY(d);
        QCOMPARE(at(*d, 15, 10), -100.f);
        QVERIFY(std::abs(r - 100.0 / 441) < 1e-6);
        d = subtraction::subtract(pre, post, {4, -6, 0});
        QCOMPARE(at(*d, 17, 7), -100.f);
        d = subtraction::subtract(pre, post, {0, 0, 90});
        QVERIFY(std::abs(at(*d, 10, 15) + 100) < 0.01);
        // Matriz diferente no pré (o dobro de pixels, mesmo campo): reamostra pela posição no paciente
        LoadedImage fine = pre;
        fine.width = fine.height = 41;
        fine.spacingX = fine.spacingY = 1;
        fine.pixels.assign(41 * 41, 50.f);
        post.pixels.assign(21 * 21, 80.f);
        d = subtraction::subtract(fine, post, {});
        QCOMPARE(at(*d, 3, 9), 30.f);
        QCOMPARE(at(*d, 20, 20), 30.f);
        // o que sai do pré-contraste fica em zero
        d = subtraction::subtract(fine, post, {10, 0, 0});
        QCOMPARE(at(*d, 2, 9), 0.f);
        QCOMPARE(at(*d, 8, 9), 30.f);
        LoadedImage noPos = post;
        noPos.hasPosition = false;
        QVERIFY(!subtraction::subtract(pre, noPos, {}));

        // Sem movimento, igual à subtração automática
        const auto studies = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.filePath(QStringLiteral("dce"))})).studies;
        const auto phases = perfusion::findPhases(*studies[0], studies[0]->series[0]);
        const auto autoSub = perfusion::subtractions(phases);
        QString err;
        const auto m = subtraction::Manual::create(phases[0].series, phases[2].series, &err);
        QVERIFY2(m, qPrintable(err));
        QCOMPARE(m->count(), 3);
        for (int i = 0; i < 3; ++i) {
            const ImagePtr a = ImageCache::instance().get(autoSub[1]->images[size_t(i)]), b = ImageCache::instance().get(m->series()->images[size_t(i)]);
            QVERIFY(a && b && a->pixels == b->pixels);
        }
        QCOMPARE(m->series()->description, QStringLiteral("SUB manual: DYN fase 3 − DYN fase 1"));
        QCOMPARE(perfusion::derivedSourceUid(m->series()->seriesUid), phases[0].series->seriesUid);
        QVERIFY(!subtraction::Manual::create(phases[0].series, phases[0].series, &err) && !err.isEmpty());
    }

    void manualSubtractionUi()
    {
        QVERIFY(writeMoved(QStringLiteral("movido")));
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("movido"))});
        QVERIFY(loaded.wait(20000));
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        w.findChild<QAction*>(QStringLiteral("subtracao_manual"))->trigger();
        SubtractionDialog* d = w.subtractionDialog();
        QVERIFY(d && d->isVisible());
        const QString pre = QStringLiteral("1.2.826.0.1.99.95.1"), post = QStringLiteral("1.2.826.0.1.99.95.2");
        // sugestão: fase 1 menos fase 0
        QCOMPARE(d->findChild<QComboBox*>(QStringLiteral("subtracaoPos"))->currentData().toString(), post);
        QCOMPARE(d->findChild<QComboBox*>(QStringLiteral("subtracaoPre"))->currentData().toString(), pre);
        QSignalSpy done(d, &SubtractionDialog::calculated);
        d->calculate();
        QTRY_COMPARE(done.count(), 1);
        QVERIFY2(done.at(0).at(0).toBool(), qPrintable(done.at(0).at(1).toString()));
        const auto m = d->current();
        QVERIFY(m && v->series() == m->series());
        QCOMPARE(int(w.studies()[0]->series.size()), 3);
        // corte com movimento (ordem dos cortes: pela posição)
        int bad = 0;
        for (int i = 0; i < m->count(); ++i)
            if (m->originalResidual(i) > m->originalResidual(bad))
                bad = i;
        QVERIFY(m->originalResidual(bad) > 10 && m->originalResidual((bad + 1) % 4) < 0.01);
        v->setIndex(bad);
        QCOMPARE(d->slice(), bad);
        const QString key = v->currentRef()->key();
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_SUB");
        auto grab = [&](const char* n) {
            if (!shot.isEmpty())
                v->grab().save(shot + QLatin1String(n)), d->grab().save(shot + QStringLiteral("_d") + QLatin1String(n));
        };
        grab("_antes.png");
        // arrastar na imagem: 3 mm à direita e 2 mm para baixo, com a imagem espelhada na tela
        v->flipHorizontal();
        auto drag = [&](const QPointF& a, const QPointF& b, Qt::KeyboardModifiers mod) {
            const QTransform t = v->imageToScreen();
            QTest::mousePress(v, Qt::LeftButton, mod, t.map(a).toPoint());
            for (int i = 1; i <= 4; ++i) {
                const QPointF p = t.map(a + (b - a) * i / 4.0);
                QMouseEvent mv(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::NoButton, Qt::LeftButton, mod);
                QApplication::sendEvent(v, &mv);
            }
            QTest::mouseRelease(v, Qt::LeftButton, mod, t.map(b).toPoint());
        };
        drag(QPointF(10, 10), QPointF(13, 12), Qt::NoModifier);
        QVERIFY2(std::abs(m->shift(bad).dx - 3) < 0.15 && std::abs(m->shift(bad).dy - 2) < 0.15,
                 qPrintable(QStringLiteral("%1 %2").arg(m->shift(bad).dx).arg(m->shift(bad).dy)));
        v->flipHorizontal();
        // valores exatos nos campos: o resíduo some, a lesão fica com o realce verdadeiro
        auto* dx = d->findChild<QDoubleSpinBox*>(QStringLiteral("subtracaoX"));
        auto* dy = d->findChild<QDoubleSpinBox*>(QStringLiteral("subtracaoY"));
        dx->setValue(0);
        dy->setValue(0);
        dx->setValue(3);
        dy->setValue(2);
        QVERIFY2(m->residual(bad) < 1.0, qPrintable(QString::number(m->residual(bad))));
        QCOMPARE(v->currentRef()->key(), key);   // a mesma imagem, refeita no lugar
        QVERIFY(std::abs(v->currentImage()->valueAt(15, 15) - 200) < 2);
        QVERIFY(std::abs(v->currentImage()->valueAt(25, 9)) < 2);
        QVERIFY(m->shift((bad + 1) % 4).isNull());   // só neste corte
        QCOMPARE(m->correctedCount(), 1);
        QVERIFY(m->series()->description.endsWith(QStringLiteral("(movimento corrigido)")));
        grab("_depois.png");
        // com a imagem espelhada ou girada na tela, os campos seguem a tela
        v->flipHorizontal();
        v->setIndex((bad + 1) % 4);
        v->setIndex(bad);
        QCOMPARE(dx->value(), -3.0);
        QCOMPARE(dy->value(), 2.0);
        dx->setValue(-3.4);
        QVERIFY(std::abs(m->shift(bad).dx - 3.4) < 1e-6 && std::abs(m->shift(bad).dy - 2) < 1e-6);
        dx->setValue(-3);
        v->flipHorizontal();
        v->rotate(90);
        v->setIndex((bad + 1) % 4);
        v->setIndex(bad);
        QCOMPARE(dx->value(), -2.0);   // baixo da imagem = esquerda da tela
        QCOMPARE(dy->value(), 3.0);
        v->rotate(-90);
        v->setIndex((bad + 1) % 4);
        v->setIndex(bad);
        QCOMPARE(dx->value(), 3.0);
        // ROI na subtração acompanha o ajuste
        v->addMeasurement(Measurement(Tool::Rectangle, {QPointF(14, 14), QPointF(18, 18)}));
        const QStringList before = MeasurementStore::forImage(key).last().summary;
        dx->setValue(0);
        QVERIFY(MeasurementStore::forImage(key).last().summary != before);
        dx->setValue(3);
        QCOMPARE(MeasurementStore::forImage(key).last().summary, before);
        MeasurementStore::clearAll();
        // todos os cortes: soma ao que cada um já tem
        d->setScope(SubtractionDialog::AllSlices);
        dx->setValue(4);
        d->flush();
        QCOMPARE(m->shift(bad).dx, 4.0);
        QCOMPARE(m->shift((bad + 1) % 4).dx, 1.0);
        QVERIFY(!m->isDirty((bad + 1) % 4) && m->residual((bad + 1) % 4) > 1);
        dx->setValue(3);
        d->flush();
        QVERIFY(m->shift((bad + 1) % 4).isNull());
        QVERIFY(m->residual((bad + 1) % 4) < 0.01);
        // giro com Ctrl + arrastar; Shift + arrastar não ajusta
        d->setScope(SubtractionDialog::ThisSlice);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        drag(QPointF(28, 16), QPointF(28, 18), Qt::ControlModifier);
        QVERIFY2(m->shift(bad).angle > 5 && m->shift(bad).angle < 13, qPrintable(QString::number(m->shift(bad).angle)));
        const double angle = m->shift(bad).angle;
        drag(QPointF(10, 10), QPointF(14, 12), Qt::ShiftModifier);
        QCOMPARE(m->shift(bad).angle, angle);
        QCOMPARE(m->shift(bad).dx, 3.0);
        // calcular de novo a mesma dupla retoma os ajustes, sem duplicar na lista
        d->calculate();
        QCOMPARE(d->current(), m);
        QCOMPARE(int(w.studies()[0]->series.size()), 3);
        d->close();
        QTRY_VERIFY(!w.subtractionDialog());
        // fechado: o botão esquerdo volta à ferramenta normal
        w.setTool(Tool::Length);
        drag(QPointF(5, 5), QPointF(15, 5), Qt::NoModifier);
        QCOMPARE(m->shift(bad).dx, 3.0);
        MeasurementStore::clearAll();
        w.setTool(Tool::WindowLevel);
        // reabrir com a subtração no quadro retoma o ajuste
        w.openManualSubtraction();
        QCOMPARE(w.subtractionDialog()->current(), m);
        w.subtractionDialog()->close();
    }

    // Paciente que andou 6 mm (um corte e meio) no sentido dos cortes entre o pré e o pós
    void manualSubtractionBetweenSlices()
    {
        const QString sub = QStringLiteral("entrecortes");
        QDir().mkpath(m_dir.filePath(sub));
        auto volume = [](double x, double y, double k) { return anatomy(x, y) + 40 * k * (1 + 0.5 * std::sin(x * 0.7)); };   // linear em k
        for (int ph = 0; ph < 2; ++ph)
            for (int k = 0; k < 8; ++k) {
                TestImage t;
                t.sopClass = UID_MRImageStorage;
                t.modality = "MR";
                t.studyUid = "1.2.826.0.1.99.96";
                t.seriesUid = "1.2.826.0.1.99.96." + QByteArray::number(ph + 1);
                t.seriesNumber = ph + 1;
                t.frameOfRef = "1.2.826.0.1.99.96.9";
                t.description = QByteArray("DIN fase ") + QByteArray::number(ph);
                t.instanceNumber = k + 1;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = QByteArray("0\\0\\") + QByteArray::number(-4.0 * k);
                t.pixelSpacing = "1\\1";
                t.pixel = [&volume, ph, k](int x, int y) {
                    const bool lesion = ph == 1 && x >= 14 && x < 18 && y >= 14 && y < 18;
                    return Uint16(std::lround(volume(x, y, ph ? k - 1.5 : k) + 100 + (lesion ? 200 : 0)));
                };
                QVERIFY(writeTestImage(m_dir.filePath(QStringLiteral("%1/%2_%3.dcm").arg(sub).arg(ph).arg(k)), t));
            }
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(sub)});
        QVERIFY(loaded.wait(20000));
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        w.openManualSubtraction();
        SubtractionDialog* d = w.subtractionDialog();
        QSignalSpy done(d, &SubtractionDialog::calculated);
        d->calculate();
        QTRY_COMPARE(done.count(), 1);
        const auto m = d->current();
        QVERIFY(m);
        QCOMPARE(m->sliceGap(), 4.0);
        // a anatomia andou para k maior: +6 se a série está nessa ordem, −6 na inversa
        const auto& im = m->series()->images;
        const double move = im.front().position.z > im.back().position.z ? 6 : -6;
        const int first = move > 0 ? 0 : 7, step = move > 0 ? 1 : -1;   // cortes na ordem de k
        const int at = first + 4 * step;
        v->setIndex(at);
        QVERIFY(m->residual(at) > 20);
        QCOMPARE(m->preSlice(at), at + 1.0);
        auto* dz = d->findChild<QDoubleSpinBox*>(QStringLiteral("subtracaoZ"));
        QCOMPARE(dz->singleStep(), 1.0);
        d->setScope(SubtractionDialog::AllSlices);
        dz->setValue(move);
        d->flush();
        QCOMPARE(m->shift(at).dz, move);
        QCOMPARE(m->preSlice(at), at + 1 - 1.5 * step);
        for (int k = 2; k < 8; ++k)
            QVERIFY2(m->residual(first + k * step) < 1, qPrintable(QStringLiteral("%1: %2").arg(k).arg(m->residual(first + k * step))));
        QVERIFY(std::abs(v->currentImage()->valueAt(15, 15) - 200) < 2 && std::abs(v->currentImage()->valueAt(25, 9)) < 2);
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_SUBZ");
        if (!shot.isEmpty())
            d->grab().save(shot);
        // primeiro corte: não há pré-contraste um corte e meio antes; fica vazio e a janela avisa
        QCOMPARE(m->preSlice(first), -1.0);
        v->setIndex(first);
        QCOMPARE(v->currentImage()->minValue, 0.f);
        QCOMPARE(v->currentImage()->maxValue, 0.f);
        QVERIFY(d->findChild<QLabel*>(QStringLiteral("subtracaoCorte"))->text().contains(QStringLiteral("não chega até aqui")));
        // combina com o ajuste no plano; Alt + arrastar 60 pixels para cima = um corte
        v->setIndex(at);
        d->setScope(SubtractionDialog::ThisSlice);
        d->findChild<QDoubleSpinBox*>(QStringLiteral("subtracaoX"))->setValue(1);
        QCOMPARE(m->shift(at).dz, move);
        QVERIFY(m->residual(at) > 1);
        const QPoint c = v->rect().center();
        QTest::mousePress(v, Qt::LeftButton, Qt::AltModifier, c);
        QTest::mouseRelease(v, Qt::LeftButton, Qt::AltModifier, c - QPoint(0, 60));
        QVERIFY(std::abs(m->shift(at).dz - move - 4) < 0.01);
        QCOMPARE(m->shift(at).dx, 1.0);
        QCOMPARE(m->shift(at + step).dz, move);
        d->close();
    }

    void dceInterface()
    {
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("dce"))});
        QVERIFY(loaded.wait(20000));
        QSignalSpy ready(&w, &MainWindow::dceSeriesReady);
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        w.openSubtraction();
        QTRY_COMPARE(ready.count(), 1);
        QCOMPARE(ready.at(0).at(0).toInt(), 4);
        QCOMPARE(int(w.studies()[0]->series.size()), 9);
        QVERIFY(v->series()->seriesUid.startsWith(QStringLiteral("sub2:")));
        // A partir da subtração, os mapas usam as fases de origem
        w.openDceMaps();
        QTRY_COMPARE(ready.count(), 2);
        QCOMPARE(ready.at(1).at(0).toInt(), 4);
        QCOMPARE(int(w.studies()[0]->series.size()), 13);
        QVERIFY(v->series()->seriesUid.startsWith(QStringLiteral("dce-tipo:")));
        QVERIFY2(v->series()->description.endsWith(QStringLiteral("— DYN")), qPrintable(v->series()->description));
        QTRY_VERIFY(v->currentImage());
        QCOMPARE(v->currentImage()->colormap, Colormap::CurveType);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_DCE"))
            w.grab().save(qEnvironmentVariable("LAUDO_SHOT_DCE"));
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_DCE_PICO")) {
            const auto& list = w.studies()[0]->series;
            v->setSeries(w.studies()[0], list[list.size() - 4], 1);
            QTRY_VERIFY(v->currentImage() && v->currentImage()->colormap == Colormap::Hot);
            w.grab().save(qEnvironmentVariable("LAUDO_SHOT_DCE_PICO"));
        }
        // Repetir substitui em vez de duplicar
        w.openDceMaps();
        QTRY_COMPARE(ready.count(), 3);
        QCOMPARE(int(w.studies()[0]->series.size()), 13);
    }

    void dceNeedsPhases()
    {
        MainWindow w;
        w.resize(800, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("dwi"))});
        QVERIFY(loaded.wait(20000));
        QTRY_VERIFY(w.activeViewport()->currentImage());
        QSignalSpy ready(&w, &MainWindow::dceSeriesReady);
        w.openDceMaps();
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready.at(0).at(0).toInt(), 0);
        QVERIFY(ready.at(0).at(1).toString().contains(QStringLiteral("fases")));
    }

    // Separar sequências agrupadas: critérios e sub-séries
    void splitCriteria()
    {
        using seriessplit::Criterion;
        auto img = [](double z, int inst) {
            ImageRef r;
            r.filePath = QStringLiteral("x%1.dcm").arg(inst);
            r.instanceNumber = inst;
            r.hasPosition = true;
            r.position = Vec3(0, 0, z);
            r.hasOrientation = true;
            r.rowDir = Vec3(1, 0, 0);
            r.colDir = Vec3(0, 1, 0);
            return r;
        };
        auto base = []() {
            SeriesInfo s;
            s.seriesUid = QStringLiteral("9.9");
            s.description = QStringLiteral("Série");
            s.hasOrientation = true;
            s.rowDir = Vec3(1, 0, 0);
            s.colDir = Vec3(0, 1, 0);
            s.normal = Vec3(0, 0, 1);
            return s;
        };
        // série comum: nada a separar
        SeriesInfo plain = base();
        for (int k = 0; k < 10; ++k)
            plain.images.push_back(img(-k, k + 1));
        QVERIFY(seriessplit::available(plain).isEmpty());
        QVERIFY(seriessplit::split(plain).empty());

        // em fase / fora de fase com contagem desigual: tipo de imagem, TE e repetição separam; o automático usa o tipo
        SeriesInfo dual = base();
        int inst = 0;
        for (int k = 0; k < 6; ++k)
            for (int out = 0; out < 2; ++out) {
                if (k == 5 && out == 1)
                    continue;
                ImageRef r = img(-5.0 * k, ++inst);
                r.imageType = out ? QStringLiteral("ORIGINAL\\PRIMARY\\M\\OUT_PHASE") : QStringLiteral("ORIGINAL\\PRIMARY\\M\\IN_PHASE");
                r.echoTime = out ? 2.3 : 4.6;
                dual.images.push_back(r);
            }
        QCOMPARE(seriessplit::available(dual),
                 (QVector<Criterion>{Criterion::ImageType, Criterion::EchoTime, Criterion::Repetition}));
        Criterion used = Criterion::Auto;
        auto subs = seriessplit::split(dual, Criterion::Auto, &used);
        QCOMPARE(used, Criterion::ImageType);
        QCOMPARE(int(subs.size()), 2);
        QStringList names;
        for (const SeriesPtr& x : subs)
            names << x->description;
        QVERIFY(names.contains(QStringLiteral("Série (em fase)")));
        QVERIFY(names.contains(QStringLiteral("Série (fora de fase)")));
        QVERIFY(subs[0]->seriesUid.startsWith(QStringLiteral("9.9.st")));
        QVERIFY(!subs[0]->seriesUid.contains(QLatin1Char(':')));
        QCOMPARE(int(subs[0]->images.size() + subs[1]->images.size()), 11);
        const auto byTe = seriessplit::split(dual, Criterion::EchoTime);
        QCOMPARE(byTe[0]->description, QStringLiteral("Série (TE 2,3 ms)"));   // ordem crescente de TE
        QCOMPARE(byTe[1]->description, QStringLiteral("Série (TE 4,6 ms)"));
        // ordenadas por posição
        for (const SeriesPtr& x : subs)
            for (size_t i = 1; i < x->images.size(); ++i)
                QVERIFY(x->images[i].position.z != x->images[i - 1].position.z);

        // localizador em 3 planos
        SeriesInfo loc = base();
        const Vec3 dirs[3][2] = {{Vec3(1, 0, 0), Vec3(0, 1, 0)}, {Vec3(1, 0, 0), Vec3(0, 0, -1)}, {Vec3(0, 1, 0), Vec3(0, 0, -1)}};
        for (int p = 0; p < 3; ++p)
            for (int k = 0; k < 3; ++k) {
                ImageRef r = img(0, p * 3 + k + 1);
                r.rowDir = dirs[2 - p][0];
                r.colDir = dirs[2 - p][1];
                r.position = Vec3(k, k, k);
                loc.images.push_back(r);
            }
        subs = seriessplit::split(loc, Criterion::Auto, &used);
        QCOMPARE(used, Criterion::Orientation);
        QCOMPARE(int(subs.size()), 3);
        QCOMPARE(subs[0]->description, QStringLiteral("Série (axial)"));
        QCOMPARE(subs[1]->description, QStringLiteral("Série (coronal)"));
        QCOMPARE(subs[2]->description, QStringLiteral("Série (sagital)"));
        QVERIFY(std::abs(subs[2]->normal.x) > 0.99);   // orientação do próprio grupo

        // dinâmico sem fase marcada: n-ésima imagem de cada posição pelo horário
        SeriesInfo dyn = base();
        inst = 0;
        for (int t = 0; t < 4; ++t)
            for (int k = 0; k < 3; ++k) {
                ImageRef r = img(-k, ++inst);
                r.acquisitionTime = 3600 + t * 30 + k * 0.1;
                dyn.images.push_back(r);
            }
        subs = seriessplit::split(dyn, Criterion::Auto, &used);
        QCOMPARE(used, Criterion::Repetition);
        QCOMPARE(int(subs.size()), 4);
        QCOMPARE(subs[3]->description, QStringLiteral("Série (repetição 4)"));
        for (const ImageRef& r : subs[3]->images)
            QVERIFY(r.acquisitionTime >= 3690);

        // difusão: valor de b
        SeriesInfo dwi = base();
        inst = 0;
        for (int k = 0; k < 4; ++k)
            for (double b : {0.0, 1000.0}) {
                ImageRef r = img(-k, ++inst);
                r.bValue = b;
                dwi.images.push_back(r);
            }
        subs = seriessplit::split(dwi, Criterion::Auto, &used);
        QCOMPARE(used, Criterion::BValue);
        QCOMPARE(subs[1]->description, QStringLiteral("Série (b = 1000)"));
        QVERIFY(subs[1]->seriesUid.endsWith(QStringLiteral(".sb2")));

        QCOMPARE(seriessplit::imageTypeLabel(QStringLiteral("DERIVED\\PRIMARY\\DIXON\\WATER")), QStringLiteral("água"));
        QCOMPARE(seriessplit::imageTypeLabel(QStringLiteral("ORIGINAL\\PRIMARY")), QString());
    }

    // Indexação: TE e tipo de imagem lidos; com contagem igual, a separação automática usa "em fase"/"fora de fase"
    void inOutIndexing()
    {
        const auto studies = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.filePath(QStringLiteral("inout2"))})).studies;
        QCOMPARE(int(studies.size()), 1);
        QStringList names;
        for (const SeriesPtr& s : studies[0]->series)
            names << s->description;
        QVERIFY2(names.contains(QStringLiteral("T1 DUAL (em fase)")), qPrintable(names.join(QStringLiteral(" | "))));
        QVERIFY(names.contains(QStringLiteral("T1 DUAL (fora de fase)")));
        const ImageRef& r = studies[0]->series[0]->images[0];
        QVERIFY(r.echoTime > 0);
        QVERIFY(r.imageType.contains(QStringLiteral("PHASE")));
        QVERIFY(r.hasOrientation);
    }

    // Ctrl+F5: separa a série do quadro ativo e acrescenta as sequências ao layout aberto
    void splitInterface()
    {
        appSettings().autoViewProtocol = false;
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("inout"))});
        QVERIFY(loaded.wait(20000));
        w.chooseLayout(1, 1);
        const StudyPtr st = w.studies()[0];
        QCOMPARE(int(st->series.size()), 1);   // contagem desigual: continua junta
        auto* action = w.findChild<QAction*>(QStringLiteral("separar_sequencias"));
        QVERIFY(action);
        QCOMPARE(action->shortcut(), QKeySequence(QStringLiteral("Ctrl+F5")));
        action->trigger();
        QCOMPARE(int(st->series.size()), 3);   // original + 2 na lista, logo depois dela
        QCOMPARE(st->series[1]->description, QStringLiteral("T1 DUAL (em fase)"));
        auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 4);               // 1 + 2 quadros → grade 2 × 2
        QCOMPARE(vps[0]->series(), st->series[0]);   // a original fica onde estava
        QCOMPARE(vps[1]->series(), st->series[1]);
        QCOMPARE(vps[2]->series(), st->series[2]);
        QVERIFY(!vps[3]->series());
        // de novo: reaproveita as mesmas séries (não duplica a lista) e usa o quadro vazio primeiro
        QCOMPARE(w.separateSequences(), 2);
        QCOMPARE(int(st->series.size()), 3);
        vps = w.visibleViewports();
        QCOMPARE(vps[3]->series(), st->series[1]);
        QCOMPARE(int(vps.size()), 6);          // 4 + 1 quadro → 2 × 3
        // critério escolhido: TE
        QCOMPARE(w.separateSequences(int(seriessplit::Criterion::EchoTime)), 2);
        QCOMPARE(int(st->series.size()), 5);
        // série sem sequências agrupadas: nada muda
        QTest::mouseClick(vps[1], Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        const int count = int(w.visibleViewports().size());
        QCOMPARE(w.separateSequences(), 0);
        QCOMPARE(int(w.visibleViewports().size()), count);
    }
};

QTEST_MAIN(MrTest)
#include "mr_test.moc"
