// Volumetria hepática: segmentação de um "fígado" sintético de volume conhecido ligado a um "baço" por uma ponte fina.
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "core/StudyLayout.h"
#include <cmath>
#include <functional>
#include "TestDicom.h"
#include "core/LiverVolumetry.h"
#include "core/OrganVolumetry.h"
#include <QComboBox>
#include "ui/LiverVolumetryDialog.h"
#include "ui/MainWindow.h"
#include "ui/Measurement.h"
#include "ui/Viewport.h"

namespace {

constexpr int kN = 100;        // pixels por lado (1 mm)
constexpr int kSlices = 60;    // cortes de 2 mm
constexpr double kGap = 2.0;
const Vec3 kLiver(38, 50, 60), kSpleen(80, 50, 60);
constexpr double kLiverR = 24, kSpleenR = 12;

// Densidade sintética no ponto (mm): gordura -100, fígado/baço 110, vaso 230 dentro do fígado, ponte de 3 mm
float phantom(const Vec3& p)
{
    auto in = [&](const Vec3& c, double r) { return (p - c).length() <= r; };
    if (in(kLiver, kLiverR)) {
        const double dy = p.y - kLiver.y, dz = p.z - kLiver.z;
        if (std::abs(p.x - kLiver.x) < 15 && dy * dy + dz * dz <= 9)   // vaso horizontal de 3 mm de raio
            return 230;
        return 110;
    }
    if (in(kSpleen, kSpleenR))
        return 110;
    const double dy = p.y - 50, dz = p.z - 60;
    if (p.x > kLiver.x && p.x < kSpleen.x && dy * dy + dz * dz <= 2.25)   // ponte de 1,5 mm de raio
        return 110;
    return -100;
}

VolumePtr makeVolume(const std::function<float(const Vec3&)>& f = phantom)
{
    auto vol = std::make_shared<Volume>();
    vol->nx = vol->ny = kN;
    vol->sx = vol->sy = 1;
    vol->row = Vec3(1, 0, 0);
    vol->col = Vec3(0, 1, 0);
    vol->normal = Vec3(0, 0, 1);
    vol->sliceGap = kGap;
    vol->background = -1000;
    for (int k = 0; k < kSlices; ++k) {
        auto img = std::make_shared<LoadedImage>();
        img->width = img->height = kN;
        img->hasSpacing = img->hasOrientation = img->hasPosition = true;
        img->rowDir = vol->row;
        img->colDir = vol->col;
        img->position = Vec3(0, 0, k * kGap);
        img->pixels.resize(size_t(kN) * kN);
        for (int y = 0; y < kN; ++y)
            for (int x = 0; x < kN; ++x)
                img->pixels[size_t(y) * kN + x] = f(Vec3(x, y, k * kGap));
        vol->slices.push_back(img);
        vol->origins.push_back(img->position);
        vol->z.push_back(k * kGap);
    }
    return vol;
}

double sphereMl(double r) { return 4.0 / 3.0 * M_PI * r * r * r / 1000; }

} // namespace

class LiverTest : public QObject {
    Q_OBJECT
    VolumePtr m_vol = makeVolume();

private slots:
    // cada teste começa sem a distribuição de quadros gravada por outro
    void init()
    {
        QFile::remove(studylayout::storagePath());
        QSettings().remove(QStringLiteral("ultimoLayout"));
    }

    void suggestRange()
    {
        double lo = 0, hi = 0, mean = 0;
        QVERIFY(liver::suggestRange(*m_vol, Vec3(30, 40, 60), &lo, &hi, &mean));
        QCOMPARE(mean, 110.0);
        QVERIFY(lo <= 65 && lo > 0);
        QVERIFY(hi >= 155 && hi < 220);   // não inclui o vaso (230)
        QVERIFY(!liver::suggestRange(*m_vol, Vec3(30, 40, 500), &lo, &hi));
    }

    void separatesNeighbourAndFillsVessels()
    {
        liver::Params p;
        p.seed = Vec3(30, 40, 60);
        p.lo = 60;
        p.hi = 180;
        p.separationMm = 4;
        QString err;
        std::atomic<int> progress{0};
        auto seg = liver::segment(m_vol, p, &err, &progress);
        QVERIFY2(seg, qPrintable(err));
        QCOMPARE(progress.load(), 100);
        const double expected = sphereMl(kLiverR);   // ~57,9 mL (vaso incluído pelo preenchimento)
        QVERIFY2(std::abs(seg->volumeMl() - expected) / expected < 0.05,
                 qPrintable(QString("volume %1, esperado %2").arg(seg->volumeMl()).arg(expected)));
        // baço não incluído
        const int ks = 30;
        QCOMPARE(int(seg->mask[ks][50 * kN + 80]), 0);
        // vaso incluído
        QCOMPARE(int(seg->mask[ks][50 * kN + 38]), 1);
        QVERIFY(std::abs(seg->meanValue() - 110) < 15);
        QVERIFY(std::abs(seg->heightMm() - 2 * kLiverR) <= 2 * kGap);
        QCOMPARE(seg->sliceFor(*m_vol->slices[ks]), ks);

        // sem separação, a ponte junta o baço
        p.separationMm = 0;
        auto joined = liver::segment(m_vol, p, &err);
        QVERIFY(joined);
        QVERIFY(joined->volumeMl() > expected + sphereMl(kSpleenR) * 0.8);
        QCOMPARE(int(joined->mask[ks][50 * kN + 80]), 1);

        // sem preenchimento, o vaso fica de fora
        p.separationMm = 4;
        p.fillVessels = false;
        auto noFill = liver::segment(m_vol, p, &err);
        QVERIFY(noFill);
        QCOMPARE(int(noFill->mask[ks][50 * kN + 38]), 0);
        QVERIFY(noFill->volumeMl() < seg->volumeMl());
    }

    void sliceLimitsAndErrors()
    {
        liver::Params p;
        p.seed = Vec3(30, 40, 60);
        p.lo = 60;
        p.hi = 180;
        p.firstSlice = 30;
        p.lastSlice = 59;
        QString err;
        auto half = liver::segment(m_vol, p, &err);
        QVERIFY2(half, qPrintable(err));
        QCOMPARE(half->firstSlice(), 30);
        QVERIFY(std::abs(half->volumeMl() - sphereMl(kLiverR) / 2) < sphereMl(kLiverR) * 0.06);

        p.firstSlice = p.lastSlice = -1;
        p.seed = Vec3(5, 5, 60);   // gordura
        QVERIFY(!liver::segment(m_vol, p, &err));
        QVERIFY(err.contains("fora da faixa"));
        p.seed = Vec3(30, 40, 900);
        QVERIFY(!liver::segment(m_vol, p, &err));
        QVERIFY(!liver::segment(nullptr, p, &err));
    }

    void brushAndPlane()
    {
        liver::Params p;
        p.seed = Vec3(30, 40, 60);
        p.lo = 60;
        p.hi = 180;
        auto seg = liver::segment(m_vol, p);
        QVERIFY(seg);
        const double before = seg->volumeMl();
        const int v0 = seg->version;
        // apaga um disco de 5 mm no centro do corte 30
        const int erased = liver::paint(*seg, 30, QPointF(30, 40), 5, false);
        QVERIFY(erased > 60);
        QVERIFY(seg->version > v0);
        QVERIFY(std::abs((before - seg->volumeMl()) - erased * kGap / 1000) < 1e-9);
        // inclui de volta
        QCOMPARE(liver::paint(*seg, 30, QPointF(30, 40), 5, true), erased);
        QVERIFY(std::abs(seg->volumeMl() - before) < 1e-9);

        // alcance acima/abaixo: z cresce para a cabeça; 4 mm acima e 2 mm abaixo = cortes 29..32
        QCOMPARE(liver::sliceRange(*seg, 30, 0, 0), std::make_pair(30, 30));
        QCOMPARE(liver::sliceRange(*seg, 30, 4, 2), std::make_pair(29, 32));
        QCOMPARE(liver::sliceRange(*seg, 1, 0, 50), std::make_pair(0, 1));
        const int many = liver::paintRange(*seg, 30, QPointF(30, 40), 5, false, 4, 2);
        QCOMPARE(many, erased * 4);   // mesmo disco (todo dentro do fígado) em 4 cortes
        QCOMPARE(liver::paint(*seg, 33, QPointF(30, 40), 5, false), erased);   // corte 33 estava intacto
        QCOMPARE(liver::paintRange(*seg, 30, QPointF(30, 40), 5, true, 6, 2), erased * 5);
        QVERIFY(std::abs(seg->volumeMl() - before) < 1e-9);

        // plano sagital pelo centro: metades iguais
        const auto s = liver::splitByPlane(*seg, kLiver, Vec3(1, 0, 0));
        QVERIFY(std::abs(s.volumeA + s.volumeB - before) < 1e-6);
        QVERIFY(std::abs(s.volumeA - s.volumeB) / before < 0.06);
        // plano deslocado 12 mm: calota esférica de altura h = 12 → π h² (3R - h) / 3
        const double h = 12;
        const double cap = M_PI * h * h * (3 * kLiverR - h) / 3 / 1000;
        const auto c = liver::splitByPlane(*seg, kLiver + Vec3(kLiverR - h, 0, 0), Vec3(1, 0, 0));
        QVERIFY2(std::abs(c.volumeA - cap) / cap < 0.1, qPrintable(QString::number(c.volumeA)));
    }

    void keySlicesAndCavalieri()
    {
        liver::Params p;
        p.seed = Vec3(30, 40, 60);
        p.lo = 60;
        p.hi = 180;
        auto seg = liver::segment(m_vol, p);
        QVERIFY(seg);
        const double full = seg->volumeMl();
        const auto keys = liver::keySlices(*seg, 10);
        QVERIFY(keys.size() >= 4 && keys.size() <= 6);   // fígado de ~48 mm, cortes a cada 10 mm
        for (size_t i = 1; i < keys.size(); ++i)
            QCOMPARE(keys[i] - keys[i - 1], 5);            // 10 mm com cortes de 2 mm
        const double cav = liver::cavalieriMl(*seg, keys, 10);
        QVERIFY2(std::abs(cav - full) / full < 0.06, qPrintable(QString("%1 x %2").arg(cav).arg(full)));
        // corte intermediário estragado é refeito pela interpolação entre as chaves
        const int mid = keys[1] + 2;
        std::fill(seg->mask[mid].begin(), seg->mask[mid].end(), uint8_t(0));
        const int v0 = seg->version;
        liver::interpolateBetweenKeys(*seg, keys);
        QVERIFY(seg->version > v0);
        QVERIFY2(std::abs(seg->volumeMl() - full) / full < 0.07, qPrintable(QString("%1 x %2").arg(seg->volumeMl()).arg(full)));
        QVERIFY(liver::areaMm2(*seg, mid) > 0.9 * liver::areaMm2(*seg, keys[1]));
        // apagar metade de um corte-chave reduz os vizinhos interpolados, de forma gradual
        const int k = keys[2];
        const double before = liver::areaMm2(*seg, k + 1);
        for (int y = 0; y < kN; ++y)
            for (int x = 0; x < kLiver.x; ++x)
                seg->mask[k][size_t(y) * kN + x] = 0;
        liver::interpolateBetweenKeys(*seg, keys, 2, 2);
        const double after1 = liver::areaMm2(*seg, k + 1), after4 = liver::areaMm2(*seg, k + 4);
        QVERIFY(after1 < before * 0.8);
        QVERIFY(after4 > after1);   // mais longe do corte editado, mais parecido com a chave seguinte
    }

    void labelsOnImages()
    {
        liver::Params p;
        p.seed = Vec3(30, 40, 60);
        p.lo = 60;
        p.hi = 180;
        auto seg = liver::segment(m_vol, p);
        QVERIFY(seg);
        // corte original
        auto lab = liver::labelsForImage(*seg, *m_vol->slices[30]);
        QCOMPARE(int(lab.size()), kN * kN);
        QCOMPARE(int(lab[50 * kN + 38]), 1);
        QCOMPARE(int(lab[50 * kN + 80]), 0);
        // com plano sagital no centro: pixels à esquerda do paciente (+x) = 1, à direita = 2
        liver::Plane plane{true, kLiver, Vec3(1, 0, 0)};
        lab = liver::labelsForImage(*seg, *m_vol->slices[30], plane);
        QCOMPARE(int(lab[50 * kN + 50]), 1);
        QCOMPARE(int(lab[50 * kN + 25]), 2);
        QCOMPARE(liver::sideName(Vec3(1, 0, 0.2)), QString("esquerdo"));
        QCOMPARE(liver::sideName(Vec3(0, -1, 0)), QString("anterior"));
        // reconstrução coronal (plano y = 50) com 1 mm por pixel: o fígado aparece como um círculo
        LoadedImage cor;
        cor.width = kN;
        cor.height = 120;
        cor.hasPosition = cor.hasOrientation = true;
        cor.rowDir = Vec3(1, 0, 0);
        cor.colDir = Vec3(0, 0, -1);
        cor.position = Vec3(0, 50, 119);
        lab = liver::labelsForImage(*seg, cor);
        QCOMPARE(int(lab.size()), kN * 120);
        auto at = [&](double x, double z) { return int(lab[size_t(std::lround(119 - z)) * kN + size_t(x)]); };
        QCOMPARE(at(38, 60), 1);
        QCOMPARE(at(38, 60 + kLiverR + 4), 0);
        QCOMPARE(at(80, 60), 0);   // baço
        QVERIFY(liver::labelsForImage(*seg, LoadedImage()).empty());
    }

    void dialogWorkflow()
    {
        QStandardPaths::setTestModeEnabled(true);
        dicomutil::registerCodecs();
        QTemporaryDir dir;
        // a mesma geometria em DICOM (valores + 1000: sem rescale, o valor bruto é a densidade)
        for (int k = 0; k < kSlices; ++k) {
            TestImage t;
            t.instanceNumber = kSlices - k;
            t.rows = t.cols = kN;
            t.pixelSpacing = "1\\1";
            t.orientation = "1\\0\\0\\0\\1\\0";
            t.position = QByteArray("0\\0\\") + QByteArray::number(k * kGap);
            t.description = "ABDOME PORTAL";
            t.pixel = [k](int x, int y) { return Uint16(phantom(Vec3(x, y, k * kGap)) + 1000); };
            t.extra = [](DcmDataset* ds) {
                ds->putAndInsertString(DCM_PatientWeight, "70");
                ds->putAndInsertString(DCM_PatientSize, "1.70");
            };
            QVERIFY(writeTestImage(dir.filePath(QStringLiteral("%1.dcm").arg(k)), t));
        }
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        v->scrollToPosition(Vec3(0, 0, 60));
        QTRY_VERIFY(v->currentImage() && std::abs(v->currentImage()->position.z - 60) < 0.1);

        w.openLiverVolumetry();
        LiverVolumetryDialog* dlg = w.liverDialog();
        QVERIFY(dlg && dlg->isVisible());
        QVERIFY(dlg->reportText().isEmpty());
        dlg->setMode(LiverVolumetryDialog::Mode::PickSeed);
        const QPoint seedPos = v->imageToScreen().map(QPointF(30.5, 40.5)).toPoint();
        QTest::mouseClick(v, Qt::LeftButton, {}, seedPos);
        QTRY_VERIFY_WITH_TIMEOUT(dlg->segmentation() != nullptr, 20000);
        QCOMPARE(dlg->mode(), LiverVolumetryDialog::Mode::Navigate);
        QVERIFY(dlg->rangeLow() > 1040 && dlg->rangeHigh() < 1200);   // faixa sugerida pela vizinhança
        const double expected = sphereMl(kLiverR);
        const double vol0 = dlg->segmentation()->volumeMl();
        QVERIFY2(std::abs(vol0 - expected) / expected < 0.05, qPrintable(QString::number(vol0)));
        const QString report = dlg->reportText();
        QVERIFY2(report.contains(QStringLiteral("1,82 m²")), qPrintable(report));   // peso e altura do DICOM
        QVERIFY(report.contains(QStringLiteral("volume total")));

        // máscara desenhada sobre a imagem (verde)
        QTRY_VERIFY([&]() {
            const QImage shot = v->grab().toImage();
            const QColor c = shot.pixelColor(v->imageToScreen().map(QPointF(45.5, 58.5)).toPoint());
            return c.green() > c.red() + 30;
        }());

        // pincel: apaga e desfaz
        dlg->setMode(LiverVolumetryDialog::Mode::BrushErase);
        QVERIFY(dlg->brushAt(*v, seedPos, false, true));
        const double erased = dlg->segmentation()->volumeMl();
        QVERIFY(erased < vol0 - 0.05);
        dlg->undo();
        QVERIFY(std::abs(dlg->segmentation()->volumeMl() - vol0) < 1e-9);
        // com alcance de 6 mm acima e abaixo o mesmo toque apaga em 7 cortes; desfazer volta tudo
        dlg->setBrushDepth(6, 6);
        QVERIFY(dlg->brushAt(*v, seedPos, false, true));
        const double erasedRange = vol0 - dlg->segmentation()->volumeMl();
        QVERIFY2(std::abs(erasedRange - 7 * (vol0 - erased)) < 0.02,
                 qPrintable(QStringLiteral("%1 vs %2").arg(erasedRange).arg(7 * (vol0 - erased))));
        dlg->undo();
        QVERIFY(std::abs(dlg->segmentation()->volumeMl() - vol0) < 1e-9);
        dlg->setBrushDepth(0, 0);
        // arrastar com o mouse no modo pincel apaga sem criar medida
        const int before = MeasurementStore::all().size();
        QTest::mousePress(v, Qt::LeftButton, {}, seedPos);
        QTest::mouseMove(v, seedPos + QPoint(6, 0));
        QTest::mouseRelease(v, Qt::LeftButton, {}, seedPos + QPoint(6, 0));
        QVERIFY(dlg->segmentation()->volumeMl() < vol0 - 0.05);
        QCOMPARE(MeasurementStore::all().size(), before);
        dlg->undo();
        dlg->setMode(LiverVolumetryDialog::Mode::Navigate);

        // desfazer cálculo: corrige com o pincel, recalcula com outra faixa e volta à segmentação corrigida
        auto* undoCompute = dlg->findChild<QPushButton*>(QStringLiteral("desfazerCalculo"));
        QVERIFY(undoCompute && !undoCompute->isEnabled() && !dlg->canUndoCompute());
        QVERIFY(dlg->brushAt(*v, seedPos, false, true));
        const auto corrected = dlg->segmentation();
        const double correctedMl = corrected->volumeMl();
        auto* lo = dlg->findChild<QSpinBox*>(QStringLiteral("densidadeMin"));
        QVERIFY(lo);
        const int lo0 = lo->value();
        lo->setValue(lo0 - 5);
        QSignalSpy computedSpy(dlg, &LiverVolumetryDialog::computed);
        dlg->compute();
        QVERIFY(computedSpy.wait(20000));
        QVERIFY(dlg->segmentation() != corrected);
        QVERIFY(std::abs(dlg->segmentation()->volumeMl() - vol0) / vol0 < 0.05);
        QVERIFY(undoCompute->isEnabled() && dlg->canUndoCompute());
        QVERIFY(dlg->undoCompute());
        QCOMPARE(dlg->segmentation(), corrected);
        QVERIFY(std::abs(dlg->segmentation()->volumeMl() - correctedMl) < 1e-9);
        QCOMPARE(lo->value(), lo0);   // parâmetros de então
        QVERIFY(!undoCompute->isEnabled() && !dlg->undoCompute());
        dlg->undo();   // o desfazer do pincel continua valendo na segmentação restaurada
        QVERIFY(std::abs(dlg->segmentation()->volumeMl() - vol0) < 1e-9);

        // plano de ressecção pela linha de distância (vertical, passando pelo centro do fígado)
        QVERIFY(!dlg->setPlaneFromLastLine());
        v->addMeasurement(Measurement(Tool::Length, {QPointF(38.5, 10.5), QPointF(38.5, 90.5)}));
        QVERIFY(dlg->setPlaneFromLastLine());
        const QString withPlane = dlg->reportText();
        QVERIFY2(withPlane.contains(QStringLiteral("Lado esquerdo do plano")), qPrintable(withPlane));
        QVERIFY(withPlane.contains(QStringLiteral("Fígado remanescente futuro (lado esquerdo)")));
        QVERIFY(withPlane.contains(QStringLiteral("do volume hepático padrão")));
        // metades com cores diferentes (laranja à esquerda do paciente = direita da imagem)
        QTRY_VERIFY([&]() {
            const QImage shot = v->grab().toImage();
            const QColor a = shot.pixelColor(v->imageToScreen().map(QPointF(50.5, 58.5)).toPoint());
            const QColor b = shot.pixelColor(v->imageToScreen().map(QPointF(26.5, 58.5)).toPoint());
            return a.red() > a.blue() + 30 && b.blue() > b.red() + 30;
        }());
        dlg->setRemnantSideA(false);
        QVERIFY(dlg->reportText().contains(QStringLiteral("(lado direito)")));

        // ajuste por cortes-chave a cada 10 mm: navegação, pincel só nas chaves, interpolação e Cavalieri
        dlg->clearPlane();
        dlg->setKeyMode(true, 10);
        QVERIFY(dlg->keyMode());
        const std::vector<int> keys = dlg->keySlices();
        QVERIFY2(keys.size() >= 4 && keys.size() <= 6, qPrintable(QString::number(keys.size())));
        QCOMPARE(keys[1] - keys[0], 5);   // 10 mm / 2 mm
        QVERIFY2(std::abs(dlg->cavalieriMl() - expected) / expected < 0.08, qPrintable(QString::number(dlg->cavalieriMl())));
        QVERIFY(dlg->reportText().contains(QStringLiteral("cortes-chave a cada 10 mm")));
        auto curSlice = [&]() { return dlg->segmentation()->sliceFor(*v->currentImage()); };
        QTRY_VERIFY(std::find(keys.begin(), keys.end(), curSlice()) != keys.end());
        const int k0 = curSlice();
        QVERIFY(dlg->goToKey(+1));
        QTRY_VERIFY(curSlice() > k0 && std::find(keys.begin(), keys.end(), curSlice()) != keys.end());
        // fora de uma chave o pincel é recusado
        const int keyNow = curSlice();
        v->scrollToPosition(dlg->segmentation()->world(keyNow + 1, 50, 50));
        QTRY_VERIFY(curSlice() == keyNow + 1);
        QVERIFY(!dlg->brushAt(*v, seedPos, false, true));
        QVERIFY(dlg->goToKey(-1));
        QTRY_VERIFY(curSlice() == keyNow);
        while (curSlice() > 30 && dlg->goToKey(-1))   // volta para uma chave no meio do fígado
            QTest::qWait(1);
        QTRY_VERIFY(curSlice() <= 30 && curSlice() >= 25);
        // apagar na chave muda também os cortes interpolados vizinhos; desfazer restaura tudo
        auto sliceCount = [&](int k) {
            const auto& m = dlg->segmentation()->mask[k];
            return std::count_if(m.begin(), m.end(), [](uint8_t b) { return b != 0; });
        };
        const int mid = curSlice() + 2;
        const auto nb0 = sliceCount(mid);
        dlg->setBrushRadius(15);
        QVERIFY(dlg->brushAt(*v, v->imageToScreen().map(QPointF(38.5, 50.5)).toPoint(), false, true));
        QVERIFY2(sliceCount(mid) < nb0, qPrintable(QStringLiteral("%1 %2").arg(nb0).arg(sliceCount(mid))));
        dlg->undo();
        QCOMPARE(sliceCount(mid), nb0);
        dlg->setKeyMode(false);
        QVERIFY(dlg->keySlices().empty());

        // baço: outro órgão na mesma janela, sem perder o fígado
        const double liverMl = dlg->segmentation()->volumeMl();
        auto* organBox = dlg->findChild<QComboBox*>(QStringLiteral("orgao"));
        QVERIFY(organBox);
        organBox->setCurrentIndex(int(organ::Kind::Spleen));
        QCOMPARE(dlg->organ(), organ::Kind::Spleen);
        QVERIFY(!dlg->segmentation());
        dlg->setMode(LiverVolumetryDialog::Mode::PickSeed);
        QTest::mouseClick(v, Qt::LeftButton, {}, v->imageToScreen().map(QPointF(80.5, 50.5)).toPoint());
        QTRY_VERIFY_WITH_TIMEOUT(dlg->segmentation() != nullptr, 20000);
        const double spleenMl = dlg->segmentation()->volumeMl();
        QVERIFY2(std::abs(spleenMl - sphereMl(kSpleenR)) / sphereMl(kSpleenR) < 0.12, qPrintable(QString::number(spleenMl)));
        const QString both = dlg->reportText();
        QVERIFY2(both.contains(QStringLiteral("Volumetria hepática")) && both.contains(QStringLiteral("Baço (TC)")) &&
                     both.contains(QStringLiteral("Índice esplênico")),
                 qPrintable(both));
        // baço em roxo, fígado (outro órgão) ainda desenhado em verde
        QTRY_VERIFY([&]() {
            const QImage shot = v->grab().toImage();
            const QColor s = shot.pixelColor(v->imageToScreen().map(QPointF(80.5, 50.5)).toPoint());
            return s.blue() > s.green() + 20 && s.red() > s.green();
        }());
        organBox->setCurrentIndex(int(organ::Kind::Liver));
        QVERIFY(dlg->segmentation());
        QVERIFY(std::abs(dlg->segmentation()->volumeMl() - liverMl) < 1e-9);
        QVERIFY(std::abs(dlg->segmentationFor(organ::Kind::Spleen)->volumeMl() - spleenMl) < 1e-9);

        dlg->close();
        QTRY_VERIFY(!w.liverDialog());
        MeasurementStore::clearAll();
    }

    // eixos principais de um elipsoide girado no plano axial, índice esplênico e textos dos rins
    void organDimensions()
    {
        const double a = 30, b = 15, c = 10, ang = 30 * M_PI / 180;
        const Vec3 center(50, 50, 60);
        auto vol = makeVolume([&](const Vec3& p) {
            const Vec3 q = p - center;
            const double u = q.x * std::cos(ang) + q.y * std::sin(ang), w = -q.x * std::sin(ang) + q.y * std::cos(ang);
            return (u * u) / (a * a) + (w * w) / (b * b) + (q.z * q.z) / (c * c) <= 1 ? 120.f : -100.f;
        });
        liver::Params p;
        p.seed = center;
        p.lo = 60;
        p.hi = 200;
        p.separationMm = 0;
        auto seg = liver::segment(vol, p);
        QVERIFY(seg);
        const double expected = 4.0 / 3.0 * M_PI * a * b * c / 1000;
        QVERIFY(std::abs(seg->volumeMl() - expected) / expected < 0.06);
        const organ::Dimensions d = organ::dimensions(*seg);
        QVERIFY(d.valid);
        QVERIFY2(std::abs(d.lengthMm - 2 * a) < 3 && std::abs(d.widthMm - 2 * b) < 3 && std::abs(d.thicknessMm - 2 * c) < 3,
                 qPrintable(QStringLiteral("%1 %2 %3").arg(d.lengthMm).arg(d.widthMm).arg(d.thicknessMm)));
        const double idx = organ::splenicIndex(d);
        QVERIFY(std::abs(idx - 6 * 3 * 2) < 6);
        QVERIFY(std::abs(organ::spleenVolumeFromIndex(100) - 88) < 1e-9);
        QVERIFY(!organ::spleenEnlarged(seg->volumeMl(), d));
        organ::Dimensions big{true, 140, 80, 50};
        QVERIFY(organ::spleenEnlarged(200, big));
        QVERIFY(organ::spleenEnlarged(400, organ::Dimensions{true, 100, 60, 40}));
        const QString spleen = organ::reportText(organ::Kind::Spleen, *seg);
        QVERIFY2(spleen.startsWith(QStringLiteral("Baço (TC): volume")) && spleen.contains(QStringLiteral("limites habituais")),
                 qPrintable(spleen));
        const QString kidney = organ::reportText(organ::Kind::KidneyLeft, *seg);
        QVERIFY(kidney.startsWith(QStringLiteral("Rim esquerdo (TC)")) && !kidney.contains(QStringLiteral("esplênico")));
        QCOMPARE(organ::kidneySplitText(150, 0), QString());
        QCOMPARE(organ::kidneySplitText(150, 50),
                 QStringLiteral("Volume renal total 200 mL; relativo: direito 75,0%, esquerdo 25,0%."));
        QVERIFY(!organ::defaults(organ::Kind::KidneyRight).fillVessels);
    }

    void bodySize()
    {
        QVERIFY(std::abs(liver::bodySurfaceArea(70, 170) - 1.8181) < 1e-3);
        QVERIFY(std::abs(liver::standardLiverVolume(1.8181) - 1509.7) < 1);
        QCOMPARE(liver::bodySurfaceArea(0, 170), 0.0);
    }
};

QTEST_MAIN(LiverTest)
#include "liver_test.moc"
