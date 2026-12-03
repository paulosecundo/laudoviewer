// Testes da reconstrução multiplanar (MPR) e das projeções espessas (MIP, MinIP, média).
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "TestDicom.h"
#include "core/DicomIndexer.h"
#include "core/ImageCache.h"
#include "core/Mpr.h"
#include "core/Settings.h"
#include "ui/MainWindow.h"
#include "ui/Viewport.h"
#include <QSignalSpy>

// Volume de teste (mm, LPS): fundo 100, esfera de raio 6 com valor 500 centrada em (15, 15, -10),
// ponto claro (2000) em (5, 5, -3) e ponto escuro (0) em (25, 5, -3).
static int phantom(double x, double y, double z)
{
    const double dx = x - 15, dy = y - 15, dz = z + 10;
    if (dx * dx + dy * dy + dz * dz <= 36)
        return 500;
    if (std::abs(x - 5) < 0.6 && std::abs(y - 5) < 0.6 && std::abs(z + 3) < 0.6)
        return 2000;
    if (std::abs(x - 25) < 0.6 && std::abs(y - 5) < 0.6 && std::abs(z + 3) < 0.6)
        return 0;
    return 100;
}

class MprTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    SeriesPtr m_series, m_tilted;

    SeriesPtr writeSeries(const QString& sub, const QByteArray& uid, double tiltPerMm, bool skipOne)
    {
        QDir().mkpath(m_dir.filePath(sub));
        int n = 0;
        for (int k = 0; k < 20; ++k) {
            if (skipOne && k == 12)
                continue; // espaçamento irregular
            const double z = -k;
            const double shiftY = tiltPerMm * std::abs(z); // gantry inclinado: origem desloca no plano
            TestImage t;
            t.seriesUid = uid;
            t.studyUid = "1.2.826.0.1.99.50";
            t.frameOfRef = "1.2.826.0.1.99.50.9";
            t.description = "Abdome axial";
            t.instanceNumber = k + 1;
            t.orientation = "1\\0\\0\\0\\1\\0";
            t.position = QByteArray("0\\") + QByteArray::number(shiftY) + "\\" + QByteArray::number(z);
            t.pixelSpacing = "1\\1";
            t.rows = t.cols = 32;
            t.pixel = [z, shiftY](int x, int y) { return Uint16(phantom(x, y + shiftY, z)); };
            if (!writeTestImage(m_dir.filePath(QStringLiteral("%1/%2.dcm").arg(sub).arg(k)), t))
                return nullptr;
            ++n;
        }
        const auto studies = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.filePath(sub)})).studies;
        return studies.empty() ? nullptr : studies[0]->series[0];
    }

    static ImagePtr image(const SeriesPtr& s, int k)
    {
        QString err;
        ImagePtr img = ImageCache::instance().get(s->images[size_t(k)], &err);
        if (!img)
            qWarning() << err;
        return img;
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("LaudoViewerTeste"));
        QCoreApplication::setApplicationName(QStringLiteral("mpr_test"));
        appSettings().databaseEnabled = false;
        appSettings().autoFetchPrior = false;
        dicomutil::registerCodecs();
        m_series = writeSeries(QStringLiteral("reta"), "1.2.826.0.1.99.50.1", 0, true);
        m_tilted = writeSeries(QStringLiteral("inclinada"), "1.2.826.0.1.99.50.2", 0.3, false);
        QVERIFY(m_series && m_tilted);
        QCOMPARE(int(m_series->images.size()), 19);
    }

    void buildVolume()
    {
        QString err;
        std::atomic<int> progress{0};
        const VolumePtr vol = mpr::buildVolume(m_series, &err, &progress);
        QVERIFY2(vol, qPrintable(err));
        QCOMPARE(progress.load(), 19);
        QCOMPARE(vol->nx, 32);
        QCOMPARE(int(vol->slices.size()), 19);
        QCOMPARE(vol->sliceGap, 1.0);       // mediana, apesar do corte faltando
        QVERIFY(!vol->tilted);
        QCOMPARE(vol->background, 0.0f);
        bool inside = false;
        QCOMPARE(vol->sample(Vec3(15, 15, -10), &inside), 500.0f);
        QVERIFY(inside);
        // Interpolação no corte que falta (z = -12): entre -11 e -13
        QCOMPARE(vol->sample(Vec3(15, 15, -12), &inside), 500.0f);
        QCOMPARE(vol->sample(Vec3(0, 0, -12), &inside), 100.0f);
        vol->sample(Vec3(15, 15, -30), &inside);
        QVERIFY(!inside);
        vol->sample(Vec3(40, 15, -10), &inside);
        QVERIFY(!inside);
    }

    void orthogonalPlanes()
    {
        const int id = mpr::registerVolume(mpr::buildVolume(m_series));
        // Plano original fino: idêntico às imagens adquiridas
        const SeriesPtr orig = mpr::makeSeries(id, mpr::Plane::Original, mpr::Mode::Average, 0);
        QCOMPARE(int(orig->images.size()), 20); // inclui a posição do corte faltante (interpolado)
        const ImagePtr o3 = image(orig, 3);
        const ImagePtr src3 = image(m_series, 3);
        QVERIFY(o3 && src3);
        QCOMPARE(o3->width, src3->width);
        QCOMPARE(o3->pixels, src3->pixels);

        // Coronal: x para a direita, cabeça em cima, avança de anterior para posterior
        const SeriesPtr cor = mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Average, 0);
        QCOMPARE(int(cor->images.size()), 32);
        QCOMPARE(cor->frameOfReferenceUid, m_series->frameOfReferenceUid);
        QVERIFY(cor->description.contains(QStringLiteral("coronal")));
        const ImagePtr c = image(cor, 15);
        QVERIFY(c);
        QCOMPARE(c->width, 32);
        QCOMPARE(c->height, 20);
        QCOMPARE(c->position.y, 15.0);
        QCOMPARE(c->colDir.z, -1.0);
        QCOMPARE(c->valueAt(15, 10), 500.0f);     // centro da esfera (z = -10 → linha 10)
        QCOMPARE(c->valueAt(2, 2), 100.0f);
        // Diâmetro da esfera no coronal: 13 pixels de 1 mm (raio 6, inclusive)
        int run = 0;
        for (int x = 0; x < c->width; ++x)
            run += c->valueAt(x, 10) >= 499.0f;
        QCOMPARE(run, 13);
        int vertical = 0; // e na vertical (eixo z, 1 mm por linha, com o corte faltante interpolado)
        for (int y = 0; y < c->height; ++y)
            vertical += c->valueAt(15, y) >= 499.0f;
        QCOMPARE(vertical, 13);

        // Sagital: começa à direita do paciente (x menor) e avança para a esquerda
        const SeriesPtr sag = mpr::makeSeries(id, mpr::Plane::Sagittal, mpr::Mode::Average, 0);
        QVERIFY(sag->images.front().position.x < sag->images.back().position.x);
        QCOMPARE(image(sag, 15)->valueAt(15, 10), 500.0f);
        // Axial reconstruído: da cabeça para os pés
        const SeriesPtr ax = mpr::makeSeries(id, mpr::Plane::Axial, mpr::Mode::Average, 0);
        QVERIFY(ax->images.front().position.z > ax->images.back().position.z);

        mpr::Spec spec;
        QVERIFY(mpr::parseSeries(cor, &spec));
        QCOMPARE(spec.volumeId, id);
        QCOMPARE(spec.plane, mpr::Plane::Coronal);
        QVERIFY(!mpr::parseSeries(m_series, &spec));
        mpr::releaseVolume(id);
    }

    void thickSlabs()
    {
        const int id = mpr::registerVolume(mpr::buildVolume(m_series));
        // Coronal em y = 9: os pontos (y = 5) ficam 4 mm fora do plano
        const SeriesPtr thin = mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Average, 0);
        const ImagePtr t = image(thin, 9);
        QCOMPARE(t->valueAt(5, 3), 100.0f);
        const SeriesPtr mip = mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Mip, 10);
        QVERIFY(mip->description.startsWith(QStringLiteral("MIP 10 mm")));
        const ImagePtr m = image(mip, 9);
        QVERIFY2(m->valueAt(5, 3) > 1500.0f, qPrintable(QString::number(m->valueAt(5, 3))));
        QCOMPARE(m->sliceThickness, 10.0);
        const ImagePtr mn = image(mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::MinIp, 10), 9);
        QVERIFY(mn->valueAt(25, 3) < 50.0f);
        QCOMPARE(mn->valueAt(15, 15), 100.0f);
        // Média: valor intermediário
        const ImagePtr avg = image(mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Average, 10), 9);
        QVERIFY(avg->valueAt(5, 3) > 100.0f && avg->valueAt(5, 3) < 1500.0f);
        // Fina, longe dos pontos: nenhum efeito
        QCOMPARE(image(mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Mip, 4), 15)->valueAt(5, 3), 100.0f);
        mpr::releaseVolume(id);
        // Volume liberado: erro em vez de travar
        QString err;
        QVERIFY(!mpr::render(QStringLiteral("mpr:%1:1:0:0.0:3").arg(id), &err));
        QVERIFY(!err.isEmpty());
    }

    void gantryTilt()
    {
        QString err;
        const VolumePtr vol = mpr::buildVolume(m_tilted, &err);
        QVERIFY2(vol, qPrintable(err));
        QVERIFY(vol->tilted);
        bool inside = false;
        QCOMPARE(vol->sample(Vec3(15, 15, -10), &inside), 500.0f); // esfera no lugar certo
        const int id = mpr::registerVolume(vol);
        const SeriesPtr sag = mpr::makeSeries(id, mpr::Plane::Sagittal, mpr::Mode::Average, 0);
        // Encontra o corte sagital em x = 15 e confere o centro da esfera (y = 15, z = -10)
        int k = -1;
        for (int i = 0; i < int(sag->images.size()); ++i)
            if (std::abs(sag->images[size_t(i)].position.x - 15) < 0.01)
                k = i;
        QVERIFY(k >= 0);
        const ImagePtr s = image(sag, k);
        const int col = int(std::lround(15 - s->position.y));
        const int row = int(std::lround(s->position.z + 10));
        QCOMPARE(s->valueAt(col, row), 500.0f);
        mpr::releaseVolume(id);
    }

    void rejectsInvalidSeries()
    {
        QString err;
        QVERIFY(!mpr::buildVolume(nullptr, &err));
        // Cortes repetidos na mesma posição (duas fases misturadas)
        auto dup = std::make_shared<SeriesInfo>(*m_series);
        dup->images.push_back(m_series->images[3]);
        dup->images.back().filePath = m_dir.filePath(QStringLiteral("reta/3.dcm")); // mesmo arquivo, outra entrada
        QVERIFY(!mpr::buildVolume(dup, &err));
        QVERIFY2(err.contains(QStringLiteral("repetidos")), qPrintable(err));
        // Série sem orientação (RX)
        auto rx = std::make_shared<SeriesInfo>(*m_series);
        rx->hasOrientation = false;
        QVERIFY(!mpr::buildVolume(rx, &err));
    }

    void interface()
    {
        MainWindow w;
        w.resize(1500, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("reta"))});
        QVERIFY(loaded.wait(20000));
        QVERIFY(w.activeViewport() && w.activeViewport()->series());

        // MIP no plano original (série adquirida)
        QSignalSpy ready(&w, &MainWindow::mprReady);
        w.setSlab(int(mpr::Mode::Mip), 5);
        QVERIFY(ready.wait(20000));
        QVERIFY(ready.at(0).at(0).toBool());
        mpr::Spec spec;
        QVERIFY(mpr::parseSeries(w.activeViewport()->series(), &spec));
        QCOMPARE(spec.plane, mpr::Plane::Original);
        QCOMPARE(spec.mode, mpr::Mode::Mip);
        QCOMPARE(spec.thickness, 5.0);

        // MPR em 3 planos
        w.openMpr();
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 20000);
        const auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 3);
        const mpr::Plane expected[] = {mpr::Plane::Axial, mpr::Plane::Coronal, mpr::Plane::Sagittal};
        for (int i = 0; i < 3; ++i) {
            QVERIFY(mpr::parseSeries(vps[i]->series(), &spec));
            QCOMPARE(spec.plane, expected[i]);
            QCOMPARE(spec.thickness, 0.0);
            QVERIFY(vps[i]->currentImage());
        }
        // As reconstruções aparecem na lista de séries do estudo
        QCOMPARE(int(w.studies()[0]->series.size()), 4);

        // Cruz: clique no centro da esfera no axial leva coronal (y) e sagital (x) até ela
        Viewport* ax = vps[0];
        ax->scrollToPosition(Vec3(15, 15, -10));
        QCOMPARE(ax->currentRef()->position.z, -10.0);
        w.setTool(Tool::Crosshair);
        const QPointF target(15 - ax->currentImage()->position.x, 15 - ax->currentImage()->position.y);
        QTest::mouseClick(ax, Qt::LeftButton, Qt::NoModifier, ax->imageToScreen().map(target).toPoint());
        QVERIFY(std::abs(vps[1]->currentRef()->position.y - 15) <= 1.0);
        QVERIFY(std::abs(vps[2]->currentRef()->position.x - 15) <= 1.0);
        QCOMPARE(ax->currentRef()->position.z, -10.0); // o próprio plano não muda
        // O pixel no centro do coronal mostra a esfera
        const ImagePtr cor = vps[1]->currentImage();
        const int row = int(std::lround(cor->position.z + 10));
        const int col = int(std::lround(15 - cor->position.x));
        QCOMPARE(cor->valueAt(col, row), 500.0f);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_MPR")) {
            for (Viewport* v : vps)
                v->setWindow(300, 800);
            w.grab().save(qEnvironmentVariable("LAUDO_SHOT_MPR"));
        }

        // MIP no coronal, mantendo a posição; ] aumenta a espessura
        QTest::mouseClick(vps[1], Qt::LeftButton, Qt::NoModifier, vps[1]->rect().center());
        QCOMPARE(w.activeViewport(), vps[1]);
        const double y = vps[1]->currentRef()->position.y;
        w.setSlab(int(mpr::Mode::Mip), 10);
        QVERIFY(mpr::parseSeries(vps[1]->series(), &spec));
        QCOMPARE(spec.mode, mpr::Mode::Mip);
        QCOMPARE(std::abs(vps[1]->currentRef()->position.y - y) < 1.01, true);
        w.stepSlabThickness(+1);
        QVERIFY(mpr::parseSeries(vps[1]->series(), &spec));
        QCOMPARE(spec.thickness, 15.0);
        QCOMPARE(spec.mode, mpr::Mode::Mip);
        w.stepSlabThickness(-1);
        w.stepSlabThickness(-1);
        QVERIFY(mpr::parseSeries(vps[1]->series(), &spec));
        QCOMPARE(spec.thickness, 8.0);
        // Série que não é volume (RX): mensagem, sem travar
        QCOMPARE(int(w.studies().size()), 1);
    }
};

QTEST_MAIN(MprTest)
#include "mpr_test.moc"
