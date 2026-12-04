// Medição automática de lesões: elipsoide sintético de dimensões conhecidas num parênquima com ruído.
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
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
        MeasurementStore::clearAll();
    }
};

QTEST_MAIN(LesionTest)
#include "lesion_test.moc"
