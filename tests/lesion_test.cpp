// Medição automática de lesões: elipsoide sintético de dimensões conhecidas num parênquima com ruído.
#include <QDialog>
#include <QSpinBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "core/StudyLayout.h"
#include <cmath>
#include "TestDicom.h"
#include "core/DicomUtils.h"
#include "core/LesionMeasure.h"
#include "ui/MainWindow.h"
#include "ui/Measurement.h"
#include "ui/Viewport.h"

namespace {

constexpr int kN = 100;        // pixels por lado (1 mm)
constexpr int kSlices = 40;    // cortes de 2 mm
constexpr double kGap = 2.0;
const Vec3 kCenter(50, 50, 40);
constexpr double kA = 15, kB = 10, kC = 8;   // semieixos (x, y, z) em mm

// Parênquima 110 HU com ruído (DP ~10), lesão hipodensa 40 HU, gordura −100 fora de um círculo de 45 mm,
// e um vaso brilhante (220 HU) passando a 6 mm da lesão
float phantom(int x, int y, int k)
{
    const Vec3 p(x, y, k * kGap);
    const unsigned h = unsigned(x * 73856093u ^ y * 19349663u ^ k * 83492791u);
    const float noise = float(int(h % 41u) - 20) * 0.85f;
    const double ex = (p.x - kCenter.x) / kA, ey = (p.y - kCenter.y) / kB, ez = (p.z - kCenter.z) / kC;
    if (ex * ex + ey * ey + ez * ez <= 1)
        return 40 + noise;
    if (std::hypot(p.x - 50, p.y - 50) > 45)
        return -100 + noise;
    if (std::hypot(p.x - 50, p.y - 66) <= 2.5)
        return 220 + noise;
    return 110 + noise;
}

VolumePtr makeVolume()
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
                img->pixels[size_t(y) * kN + x] = phantom(x, y, k);
        vol->slices.push_back(img);
        vol->origins.push_back(img->position);
        vol->z.push_back(k * kGap);
    }
    return vol;
}

double expectedMl() { return 4.0 / 3.0 * M_PI * kA * kB * kC / 1000; }

} // namespace

class LesionTest : public QObject {
    Q_OBJECT
    VolumePtr m_vol = makeVolume();

private slots:
    // cada teste começa sem a distribuição de quadros gravada por outro
    void init()
    {
        QFile::remove(studylayout::storagePath());
        QSettings().remove(QStringLiteral("ultimoLayout"));
    }

    void longestDiameterHull()
    {
        std::vector<QPointF> pts{{0, 0}, {3, 0}, {1, 1}, {0, 4}, {2, 2}};
        QPointF a, b;
        QCOMPARE(lesion::longestDiameter(pts, 1, 1, &a, &b), 5.0);
        // espaçamento anisotrópico muda qual par é o mais distante
        QVERIFY(std::abs(lesion::longestDiameter(pts, 3, 1, &a, &b) - std::hypot(9, 4)) < 1e-9);
    }

    void ellipsoid()
    {
        lesion::Params p;
        p.seed = Vec3(52.3, 48.7, 40);   // perto do centro, não exatamente nele
        const lesion::Result r = lesion::measure(*m_vol, p);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(!r.touchesLimit);
        QVERIFY2(std::abs(r.volumeMl - expectedMl()) / expectedMl() < 0.08,
                 qPrintable(QStringLiteral("%1 vs %2").arg(r.volumeMl).arg(expectedMl())));
        QVERIFY2(std::abs(r.longMm - 2 * kA) < 1.5, qPrintable(QString::number(r.longMm)));
        QVERIFY2(std::abs(r.shortMm - 2 * kB) < 1.5, qPrintable(QString::number(r.shortMm)));
        QCOMPARE(r.bestSlice, 20);   // corte central (z = 40)
        // eixo longo na horizontal, curto na vertical
        QVERIFY(std::abs(r.longA.y() - r.longB.y()) < 3);
        QVERIFY(std::abs(r.shortA.x() - r.shortB.x()) < 3);
        QVERIFY2(std::abs(r.ccMm - 2 * kC) <= kGap + 0.01, qPrintable(QString::number(r.ccMm)));
        QVERIFY2(std::abs(r.axesMm[0] - 2 * kA) < 2 && std::abs(r.axesMm[1] - 2 * kB) < 2 &&
                     std::abs(r.axesMm[2] - 2 * kC) < kGap + 0.5,
                 qPrintable(QStringLiteral("%1 %2 %3").arg(r.axesMm[0]).arg(r.axesMm[1]).arg(r.axesMm[2])));
        QVERIFY(std::abs(r.axes[0].x) > 0.95 && std::abs(r.axes[2].z) > 0.95);
        QVERIFY2(std::abs(r.meanValue - 40) < 5, qPrintable(QString::number(r.meanValue)));
        QVERIFY2(r.contrast > 50 && r.contrast < 90, qPrintable(QString::number(r.contrast)));
        QVERIFY(!r.outline.empty());
        const QStringList lines = lesion::describe(r, QStringLiteral("HU"));
        QVERIFY(lines.first().startsWith(QStringLiteral("Volume: ")));
        QVERIFY(lines.join(QLatin1Char(' ')).contains(QStringLiteral(" HU")));
    }

    void limitsAndErrors()
    {
        lesion::Params p;
        p.seed = Vec3(500, 50, 40);
        QVERIFY(!lesion::measure(*m_vol, p).ok);
        // diâmetro máximo menor que a lesão: não acha a borda em parte dos raios ou encosta no limite
        p.seed = Vec3(50, 50, 40);
        p.maxDiameterMm = 16;
        const lesion::Result r = lesion::measure(*m_vol, p);
        QVERIFY(!r.ok || r.touchesLimit || r.longMm <= 17);
        // tolerância manual estreita demais para o ruído: lesão fragmentada, volume bem menor
        p.maxDiameterMm = 80;
        p.tolerance = 3;
        const lesion::Result tight = lesion::measure(*m_vol, p);
        QVERIFY(!tight.ok || tight.volumeMl < expectedMl() * 0.8);
    }

    void interfaceWorkflow()
    {
        QStandardPaths::setTestModeEnabled(true);
        dicomutil::registerCodecs();
        QTemporaryDir dir;
        for (int k = 0; k < kSlices; ++k) {
            TestImage t;
            t.instanceNumber = k + 1;
            t.rows = t.cols = kN;
            t.pixelSpacing = "1\\1";
            t.orientation = "1\\0\\0\\0\\1\\0";
            t.position = QByteArray("0\\0\\") + QByteArray::number(k * kGap);
            t.description = "ABDOME";
            t.pixel = [k](int x, int y) { return Uint16(phantom(x, y, k) + 1000); };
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
        v->scrollToPosition(Vec3(0, 0, 36));   // 2 cortes abaixo do centro da lesão
        QTRY_VERIFY(v->currentImage() && std::abs(v->currentImage()->position.z - 36) < 0.1);

        auto* action = w.findChild<QAction*>(QStringLiteral("lesao_automatica"));
        QVERIFY(action && action->isCheckable());
        QCOMPARE(action->shortcut(), QKeySequence(QStringLiteral("Shift+L")));
        action->trigger();
        QVERIFY(w.lesionToolArmed());
        // botão direito cancela
        QTest::mouseClick(v, Qt::RightButton, {}, v->rect().center());
        QTRY_VERIFY(!w.lesionToolArmed());
        QVERIFY(!action->isChecked());

        MeasurementStore::clearAll();
        action->trigger();
        QSignalSpy measured(&w, &MainWindow::lesionMeasured);
        const QPoint pos = v->imageToScreen().map(QPointF(52.3, 48.7)).toPoint();
        QTest::mouseClick(v, Qt::LeftButton, {}, pos);
        QVERIFY(measured.wait(20000));
        QVERIFY2(measured.first().at(0).toBool(), qPrintable(measured.first().at(1).toString()));
        QVERIFY(!w.lesionToolArmed());
        const auto all = MeasurementStore::all();
        QCOMPARE(all.size(), 1);
        const Measurement& m = all.first();
        QCOMPARE(m.type, Tool::Bidimensional);
        QCOMPARE(m.diametersMm.size(), size_t(2));
        QVERIFY(std::abs(m.diametersMm[0] - 2 * kA) < 1.5 && std::abs(m.diametersMm[1] - 2 * kB) < 1.5);
        const QString text = m.summary.join(QLatin1Char(' '));
        QVERIFY2(text.contains(QStringLiteral("Volume: ")) && text.contains(QStringLiteral("Eixos 3D")) &&
                     text.contains(QStringLiteral(" HU")),
                 qPrintable(text));
        QVERIFY(m.context.contains(QStringLiteral("Im 21")));   // corte central
        // o quadro foi para o corte de maior diâmetro e mostra o contorno (laranja)
        QTRY_VERIFY(v->currentImage() && std::abs(v->currentImage()->position.z - 40) < 0.1);
        QTRY_VERIFY([&]() {
            const QImage shot = v->grab().toImage();
            int orange = 0;
            for (int y = 0; y < shot.height(); ++y)
                for (int x = 0; x < shot.width(); ++x) {
                    const QColor c = shot.pixelColor(x, y);
                    orange += c.red() > 200 && c.green() > 100 && c.green() < 190 && c.blue() < 80;
                }
            return orange > 40;
        }());

        // ajuste à mão: arrastar a ponta do eixo longo 8 px para fora; o curto continua perpendicular
        {
            const QTransform t = v->imageToScreen();
            const QPointF a = m.pts[0], b = m.pts[1];
            const QPointF dir = (t.map(b) - t.map(a)) / QLineF(t.map(a), t.map(b)).length();
            const QPoint from = t.map(b).toPoint();
            const QPoint to = (t.map(b) + dir * 30).toPoint();
            int mi = -1, pi = -1;
            QVERIFY(v->handleAt(from, &mi, &pi));
            QCOMPARE(pi, 1);
            QTest::mousePress(v, Qt::LeftButton, {}, from);
            QTest::mouseMove(v, to);
            QTest::mouseRelease(v, Qt::LeftButton, {}, to);
            const Measurement e = MeasurementStore::all().first();
            QCOMPARE(MeasurementStore::all().size(), 1);
            QVERIFY2(e.diametersMm[0] > m.diametersMm[0] + 2, qPrintable(QString::number(e.diametersMm[0])));
            QVERIFY(std::abs(e.diametersMm[1] - m.diametersMm[1]) < 0.01);
            const QPointF l = e.pts[1] - e.pts[0], sh = e.pts[3] - e.pts[2];   // 1 mm por pixel
            QVERIFY(std::abs(QPointF::dotProduct(l, sh)) / (std::hypot(l.x(), l.y()) * std::hypot(sh.x(), sh.y())) < 1e-6);
            QVERIFY(e.extra.contains(QStringLiteral("Eixos ajustados à mão")));
            QVERIFY(e.summary.join(QLatin1Char(' ')).contains(QStringLiteral("Volume: ")));
        }

        // ajuste da segmentação: janela com a borda atual e remedição que troca a medida
        auto* adjust = w.findChild<QAction*>(QStringLiteral("ajustar_lesao"));
        QVERIFY(adjust);
        QCOMPARE(adjust->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+L")));
        adjust->trigger();
        QDialog* dlg = w.lesionAdjustDialog();
        QVERIFY(dlg && dlg->isVisible());
        QCOMPARE(dlg->findChild<QSpinBox*>(QStringLiteral("bordaLesao"))->value(), 50);
        const quint64 oldSeq = MeasurementStore::all().first().seq;
        measured.clear();
        QVERIFY(w.remeasureLastLesion(0.35, 60));
        QVERIFY(measured.wait(20000));
        QVERIFY2(measured.first().at(0).toBool(), qPrintable(measured.first().at(1).toString()));
        const auto again = MeasurementStore::all();
        QCOMPARE(again.size(), 1);
        QVERIFY(again.first().seq != oldSeq);
        QVERIFY(!again.first().extra.contains(QStringLiteral("Eixos ajustados à mão")));
        QVERIFY(std::abs(again.first().diametersMm[0] - 2 * kA) < 2.5);
        // sinal de referência escolhido à mão (ajuste fino): aparece no texto e volta na janela
        auto* autoRef = dlg->findChild<QCheckBox*>(QStringLiteral("referenciaAutomatica"));
        auto* ref = dlg->findChild<QDoubleSpinBox*>(QStringLiteral("referenciaLesao"));
        QVERIFY(autoRef && ref);
        QVERIFY(autoRef->isChecked() && !ref->isEnabled());
        QVERIFY2(std::abs(ref->value() - 1040) < 15, qPrintable(QString::number(ref->value())));   // valor bruto (+1000)
        measured.clear();
        QVERIFY(w.remeasureLastLesion(0.5, 60, 1045));
        QVERIFY(measured.wait(20000));
        QVERIFY2(measured.first().at(0).toBool(), qPrintable(measured.first().at(1).toString()));
        const Measurement manual = MeasurementStore::all().first();
        QCOMPARE(MeasurementStore::all().size(), 1);
        QVERIFY2(manual.summary.join(QLatin1Char(' ')).contains(QStringLiteral("Referência ajustada: 1.045")),
                 qPrintable(manual.summary.join(QLatin1Char('|'))));
        QVERIFY(std::abs(manual.diametersMm[0] - 2 * kA) < 2.5);
        bool isManual = false;
        QCOMPARE(w.lastLesionCenter(&isManual), 1045.0);
        QVERIFY(isManual);
        QVERIFY(!autoRef->isChecked() && ref->isEnabled());
        QCOMPARE(ref->value(), 1045.0);
        dlg->close();
        MeasurementStore::clearAll();
    }

    void referenceValue()
    {
        lesion::Params p;
        p.seed = Vec3(52.3, 48.7, 40);
        const lesion::Result automatic = lesion::measure(*m_vol, p);
        QVERIFY(automatic.ok && !automatic.manualReference);
        QCOMPARE(automatic.center, automatic.measuredCenter);
        // a mesma referência dada à mão reproduz a medida automática
        p.referenceValue = automatic.measuredCenter;
        const lesion::Result same = lesion::measure(*m_vol, p);
        QVERIFY(same.ok && same.manualReference);
        QVERIFY(std::abs(same.volumeMl - automatic.volumeMl) < 1e-9);
        QVERIFY(lesion::describe(same, QStringLiteral("HU")).join(QLatin1Char(' ')).contains(QStringLiteral("Referência ajustada")));
        // referência um pouco abaixo: borda mais justa (lesão não maior)
        p.referenceValue = automatic.measuredCenter - 8;
        const lesion::Result lower = lesion::measure(*m_vol, p);
        QVERIFY(lower.ok);
        QVERIFY(lower.volumeMl <= automatic.volumeMl * 1.02);
        QVERIFY(std::abs(lower.volumeMl - expectedMl()) / expectedMl() < 0.2);
        // referência absurda (osso): sem lesão
        p.referenceValue = 900;
        QVERIFY(!lesion::measure(*m_vol, p).ok);
    }

    void edgeFraction()
    {
        lesion::Params p;
        p.seed = Vec3(50, 50, 40);
        p.edgeFraction = 0.3;
        const lesion::Result tight = lesion::measure(*m_vol, p);
        p.edgeFraction = 0.6;
        const lesion::Result wide = lesion::measure(*m_vol, p);
        QVERIFY(tight.ok && wide.ok);
        QVERIFY(tight.tolerance < wide.tolerance);
        QVERIFY(tight.volumeMl <= wide.volumeMl + 1e-9);
        QVERIFY(std::abs(tight.volumeMl - expectedMl()) / expectedMl() < 0.15);
    }
};

QTEST_MAIN(LesionTest)
#include "lesion_test.moc"
