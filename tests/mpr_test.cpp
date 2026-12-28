// Testes da reconstrução multiplanar (MPR) e das projeções espessas (MIP, MinIP, média).
#include <QClipboard>
#include <QApplication>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QAction>
#include <QtTest>
#include "core/StudyLayout.h"

#include "TestDicom.h"
#include "core/DicomIndexer.h"
#include "core/ImageCache.h"
#include "core/Mpr.h"
#include "core/DisplayOrientation.h"
#include "core/ProfileAlign.h"
#include "core/HangingProtocol.h"
#include "core/VolumeRender.h"
#include "core/GpuVolumeRender.h"
#include "ui/Volume3DWindow.h"
#include <QPointer>
#include <QPushButton>
#include <QImageReader>
#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QSlider>
#include <QToolButton>
#include "core/Settings.h"
#include "ui/MainWindow.h"
#include "ui/Viewport.h"
#include <QSignalSpy>
#include <QElapsedTimer>
#include "core/CurvedMpr.h"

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

    // Pixel (coluna, linha) de um ponto do paciente na imagem
    static QPointF pixelOf(const ImagePtr& img, const Vec3& p)
    {
        const Vec3 d = p - img->position;
        return QPointF(d.dot(img->rowDir) / img->spacingX, d.dot(img->colDir) / img->spacingY);
    }
    // Corte da série cujo plano passa mais perto do ponto
    static int sliceThrough(const SeriesPtr& s, const Vec3& p)
    {
        int best = 0;
        double bestD = 1e18;
        for (size_t k = 0; k < s->images.size(); ++k) {
            const double d = std::abs((p - s->images[k].position).dot(s->normal));
            if (d < bestD) {
                bestD = d;
                best = int(k);
            }
        }
        return best;
    }

private slots:
    void anatomicalAlignment()
    {
        // perfil do corpo com uma "saliência" em z = -100; o anterior tem a mesma anatomia 30 mm acima
        auto body = [](double z) { return 40 + 0.15 * (z + 200) + 25 * std::exp(-std::pow((z + 100) / 20, 2)); };
        align::Profile cur, pri;
        for (int i = 0; i < 40; ++i) {
            const double z = -195 + 5.0 * i;
            cur.pos.push_back(z);
            cur.body.push_back(body(z));
        }
        for (int i = 0; i < 60; ++i) {   // outro espaçamento (3 mm) e outra extensão
            const double p = -170 + 3.0 * i;
            pri.pos.push_back(p);
            pri.body.push_back(body(p - 30));
        }
        const align::Shift s = align::bestShift(cur, pri);
        QVERIFY(s.ok);
        QVERIFY2(std::abs(s.mm - 30) <= 2, qPrintable(QString::number(s.mm)));
        QVERIFY(s.score > 0.9);
        // perfil plano não tem como alinhar
        align::Profile flat = cur;
        std::fill(flat.body.begin(), flat.body.end(), 50.0);
        QVERIFY(!align::bestShift(flat, pri).ok);
        // intervalo entre exames
        QCOMPARE(hanging::intervalText(QStringLiteral("20261120"), QStringLiteral("20261205")), QStringLiteral("há 15 dias"));
        QCOMPARE(hanging::intervalText(QStringLiteral("20260905"), QStringLiteral("20261205")), QStringLiteral("há 3 meses"));
        QCOMPARE(hanging::intervalText(QStringLiteral("20251001"), QStringLiteral("20261205")), QStringLiteral("há 1 ano e 2 meses"));
        QCOMPARE(hanging::intervalText(QStringLiteral("20241205"), QStringLiteral("20261205")), QStringLiteral("há 2 anos"));
        QVERIFY(hanging::intervalText(QStringLiteral("x"), QStringLiteral("20261205")).isEmpty());
    }

    // cada teste começa sem a distribuição de quadros gravada por outro
    void init()
    {
        QFile::remove(studylayout::storagePath());
        QSettings().remove(QStringLiteral("ultimoLayout"));
    }

    void displayOrientation()
    {
        using orient::Transform;
        auto check = [](Vec3 row, Vec3 col, Vec3 wantRight, Vec3 wantDown) {
            const Transform t = orient::standardDisplay(row, col);
            const Vec3 r = orient::screenToPatient(row, col, t, 1, 0), d = orient::screenToPatient(row, col, t, 0, 1);
            return r.dot(wantRight) > 0.9 && d.dot(wantDown) > 0.9;
        };
        const Vec3 L(1, 0, 0), P(0, 1, 0), H(0, 0, 1);
        // já padrão: identidade
        QVERIFY(orient::standardDisplay(L, P).isIdentity());
        // plano principal para a sincronização do zoom
        QCOMPARE(orient::dominantPlane(L, P), 0);
        QCOMPARE(orient::dominantPlane(L, -H), 1);
        QCOMPARE(orient::dominantPlane(P, -H), 2);
        const Vec3 tilted = (P * std::cos(0.5) - H * std::sin(0.5));   // axial inclinado ~29°
        QCOMPARE(orient::dominantPlane(L, tilted), 0);
        QVERIFY(orient::samePlane(true, L, P, true, -L, tilted));
        QVERIFY(!orient::samePlane(true, L, P, true, L, -H));
        QVERIFY(orient::samePlane(false, {}, {}, false, {}, {}));      // radiografias
        QVERIFY(!orient::samePlane(true, L, P, false, {}, {}));
        QVERIFY(orient::standardDisplay(L, -H).isIdentity());
        QVERIFY(orient::standardDisplay(P, -H).isIdentity());
        // axiais em todas as 8 combinações de giro/espelho
        for (Vec3 row : {L, -L, P, -P})
            for (Vec3 col : {L, -L, P, -P})
                if (std::abs(row.dot(col)) < 0.5)
                    QVERIFY(check(row, col, L, P));
        // coronal e sagital deitados
        QVERIFY(check(-H, L, L, -H));
        QVERIFY(check(H, P, P, -H));
        QVERIFY(check(-P, H, P, -H));
        // giro de 90° simples (sem espelho) quando basta
        const Transform t = orient::standardDisplay(P, -L);
        QCOMPARE(t.flipH || t.flipV, false);
        // oblíquo leve: vai para o axial
        QVERIFY(check(Vec3(0.2, 0.98, 0).normalized(), Vec3(0.98, -0.2, 0).normalized(), L, P));
        // orientação inválida
        QVERIFY(orient::standardDisplay(Vec3(), Vec3()).isIdentity());
    }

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

    void obliquePlanes()
    {
        const double deg = 3.14159265358979 / 180;
        // Rodrigues: x girado 90° em torno de z vira y
        const Vec3 r = mpr::rotate(Vec3(1, 0, 0), Vec3(0, 0, 1), 90 * deg);
        QVERIFY(std::abs(r.x) < 1e-12 && std::abs(r.y - 1) < 1e-12);

        const int id = mpr::registerVolume(mpr::buildVolume(m_series));
        // Coronal girado 30° em torno do eixo z (como girar a linha do coronal no axial)
        const Vec3 axis(0, 0, 1);
        const Vec3 u = mpr::rotate(Vec3(1, 0, 0), axis, 30 * deg), v = mpr::rotate(Vec3(0, 0, -1), axis, 30 * deg);
        const mpr::Plane plane = mpr::registerPlane(u, v);
        QVERIFY(mpr::isOblique(plane));
        QCOMPARE(mpr::registerPlane(u, v), plane);                  // mesmo plano, mesmo identificador
        QVERIFY(mpr::registerPlane(u, v, true) != plane);           // sentido de avanço invertido
        QCOMPARE(mpr::planeName(plane), QStringLiteral("oblíquo"));
        Vec3 pu, pv, step;
        QVERIFY(mpr::planeAxes(plane, &pu, &pv, &step));
        QVERIFY(std::abs(step.dot(u.cross(v)) - 1) < 1e-9);
        QVERIFY(mpr::planeAxes(mpr::Plane::Axial, &pu, &pv, &step));
        QCOMPARE(step.z, -1.0);

        const SeriesPtr obl = mpr::makeSeries(id, plane, mpr::Mode::Average, 0);
        QVERIFY(obl && obl->description.contains(QStringLiteral("oblíquo")));
        QVERIFY(std::abs(obl->rowDir.dot(u) - 1) < 1e-9);
        const Vec3 center(15, 15, -10);
        const ImagePtr img = image(obl, sliceThrough(obl, center));
        QVERIFY(img);
        QVERIFY(std::abs((center - img->position).dot(obl->normal)) <= 0.51);
        const QPointF c = pixelOf(img, center);
        const int ci = int(std::lround(c.x())), cj = int(std::lround(c.y()));
        QVERIFY(img->valueAt(ci, cj) > 480.0f);
        // A esfera continua com ~13 mm de diâmetro no plano oblíquo (pixels de 1 mm)
        int run = 0;
        for (int x = 0; x < img->width; ++x)
            run += img->valueAt(x, cj) >= 300.0f;
        QVERIFY2(run >= 12 && run <= 14, qPrintable(QString::number(run)));
        // Ponto claro (5, 5, -3) aparece na fatia oblíqua que passa por ele, na posição certa
        const Vec3 bright(5, 5, -3);
        const ImagePtr img2 = image(obl, sliceThrough(obl, bright));
        const QPointF b = pixelOf(img2, bright);
        QVERIFY(img2->valueAt(int(std::lround(b.x())), int(std::lround(b.y()))) > 400.0f);
        mpr::releaseVolume(id);
    }

    // vídeo de uma volta do 3D: quadros diferentes entre si e câmera de volta à posição inicial
    void rotationVideo()
    {
        const VolumePtr vol = mpr::buildVolume(m_series);
        QVERIFY(vol);
        Volume3DWindow win(vr::buildGrid(*vol, 48), QStringLiteral("teste"));
        win.resize(400, 320);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        QTRY_VERIFY(!win.canvas()->lastImage().isNull());
        win.canvas()->setView(vr::View::Right);
        const vr::Camera before = win.canvas()->camera();
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("volta.gif"));
        QString err;
        QVERIFY2(win.exportRotation(path, video::Format::Gif, 12, 12, &err), qPrintable(err));
        QImageReader r(path);
        QCOMPARE(r.imageCount(), 12);
        QImage f0 = r.read();
        QImage f3;
        for (int i = 0; i < 3; ++i)
            f3 = r.read();
        QVERIFY(!f0.isNull() && f0 != f3);   // girou
        const vr::Camera after = win.canvas()->camera();
        QCOMPARE(QByteArray(reinterpret_cast<const char*>(&after), sizeof after),
                 QByteArray(reinterpret_cast<const char*>(&before), sizeof before));
        QVERIFY(win.findChild<QPushButton*>(QStringLiteral("video3d")));
    }

    // GPU (OpenGL): mesma imagem que a CPU; sem OpenGL 3.3, a janela 3D usa a CPU sem erro
    void gpuRendering()
    {
        const VolumePtr vol = mpr::buildVolume(m_series);
        QVERIFY(vol);
        const GridPtr grid = vr::buildGrid(*vol, 64);
        Volume3DWindow win(grid, QStringLiteral("teste"));
        win.resize(500, 400);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        QTRY_VERIFY(!win.canvas()->lastImage().isNull());
        if (!vr::gpu::available()) {
            QVERIFY(!vr::gpu::lastError().isEmpty());
            QVERIFY(!win.canvas()->usedGpu());
            QVERIFY(win.canvas()->backend().startsWith(QStringLiteral("CPU")));
            QSKIP(qPrintable(QStringLiteral("GPU indisponível: ") + vr::gpu::lastError()));
        }
        qInfo() << "GPU:" << vr::gpu::rendererName();
        QVERIFY(win.canvas()->usedGpu());
        QVERIFY(win.canvas()->backend().startsWith(QStringLiteral("GPU")));
        const int w = 160, h = 120;
        for (int preset : {0, int(vr::presets().size()) - 1}) {   // TC osso/tecidos e MIP
            const vr::Preset& p = vr::presets()[size_t(preset)];
            for (vr::View view : {vr::View::Anterior, vr::View::Right}) {
                const vr::Camera cam = vr::standardView(view, *grid, w, h);
                vr::RenderOptions o;
                o.cropMax = Vec3(1, 0.8, 1);
                o.widthScale = view == vr::View::Right ? 1.7 : 1;   // janelamento também igual na GPU
                o.shift = view == vr::View::Right ? -40 : 0;
                const QImage cpu = vr::render(*grid, cam, p, w, h, o);
                const QImage gpu = vr::gpu::render(grid, cam, p, w, h, o);
                QVERIFY(!gpu.isNull());
                QCOMPARE(gpu.size(), cpu.size());
                double diff = 0, energy = 0;
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) {
                        const QRgb a = cpu.pixel(x, y), b = gpu.pixel(x, y);
                        diff += std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b));
                        energy += qRed(a) + qGreen(a) + qBlue(a);
                    }
                QVERIFY(energy > 0);
                QVERIFY2(diff / (3.0 * w * h) < 4.0, qPrintable(QString::number(diff / (3.0 * w * h))));
            }
        }
        // configuração desligada: volta para a CPU
        appSettings().useGpu = false;
        win.canvas()->setPreset(0);
        QVERIFY(!win.canvas()->usedGpu());
        appSettings().useGpu = true;
    }

    void volumeRendering()
    {
        const VolumePtr vol = mpr::buildVolume(m_series);
        QVERIFY(vol);
        std::atomic<int> progress{0};
        const GridPtr grid = vr::buildGrid(*vol, 64, &progress);
        QVERIFY(grid);
        QCOMPARE(grid->spacing, 1.0);
        QCOMPARE(grid->nx, 32);
        QCOMPARE(grid->nz, 20);
        QCOMPARE(progress.load(), 20);
        QVERIFY(std::abs(grid->valueAt(Vec3(15, 15, -10)) - 500) < 1);
        QVERIFY(std::abs(grid->valueAt(Vec3(2, 25, -15)) - 100) < 1);
        QVERIFY(std::abs(grid->low - 100) < 2);          // percentil 1: fundo
        QVERIFY(std::abs(grid->high - 500) < 2);         // percentil 99,5: esfera
        // Grade limitada: maxDim menor aumenta o voxel
        QVERIFY(vr::buildGrid(*vol, 16)->spacing > 2);

        // Projeção de um ponto do paciente na tela
        auto project = [](const vr::Camera& c, const Vec3& p, int w, int h) {
            const Vec3 d = p - c.center;
            return QPoint(int(std::floor(w / 2.0 + d.dot(c.right) / c.mmPerPixel)),
                          int(std::floor(h / 2.0 - d.dot(c.up) / c.mmPerPixel)));
        };
        const int W = 96, H = 96;
        int mip = -1, bone = -1;
        for (int i = 0; i < int(vr::presets().size()); ++i) {
            if (vr::presets()[size_t(i)].mip)
                mip = i;
            if (vr::presets()[size_t(i)].name == QStringLiteral("Ossos"))
                bone = i;
        }
        QVERIFY(mip >= 0 && bone >= 0);
        QCOMPARE(vr::defaultPreset(QStringLiteral("CT")), bone);
        const Vec3 bright(5, 5, -3), sphere(15, 15, -10);
        for (vr::View v : {vr::View::Anterior, vr::View::Posterior, vr::View::Right, vr::View::Superior}) {
            const vr::Camera cam = vr::standardView(v, *grid, W, H);
            QVERIFY(std::abs(cam.dir().length() - 1) < 1e-9);
            const QImage img = vr::render(*grid, cam, vr::presets()[size_t(mip)], W, H);
            QCOMPARE(img.size(), QSize(W, H));
            const QPoint s = project(cam, sphere, W, H);
            QCOMPARE(qGray(img.pixel(s)), 255);                         // esfera na MIP
            QCOMPARE(qGray(img.pixel(1, 1)), 0);                         // fora do volume
            {
                const QPoint b = project(cam, bright, W, H);
                int best = 0;                                           // o ponto claro (1 voxel) ± 1 pixel
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        best = std::max(best, qGray(img.pixel(std::clamp(b.x() + dx, 0, W - 1), std::clamp(b.y() + dy, 0, H - 1))));
                QCOMPARE(best, 255);
            }
        }
        // Anterior × posterior: o ponto claro (lado esquerdo do paciente: x pequeno = direita) troca de lado
        const vr::Camera ant = vr::standardView(vr::View::Anterior, *grid, W, H);
        const vr::Camera post = vr::standardView(vr::View::Posterior, *grid, W, H);
        QVERIFY(project(ant, bright, W, H).x() < W / 2);
        QVERIFY(project(post, bright, W, H).x() > W / 2);

        // Ossos (> 120 HU): a esfera (500) aparece, o fundo (100) é transparente
        const QImage b = vr::render(*grid, ant, vr::presets()[size_t(bone)], W, H);
        QVERIFY(qGray(b.pixel(project(ant, sphere, W, H))) > 80);
        QCOMPARE(qGray(b.pixel(project(ant, Vec3(27, 15, -17), W, H))), 0);
        // Deslocar o limiar para 50 HU passa a mostrar o fundo (100)
        const QImage b2 = vr::render(*grid, ant, vr::presets()[size_t(bone)], W, H, -80);
        QVERIFY(qGray(b2.pixel(project(ant, Vec3(27, 15, -17), W, H))) > 40);
        // Resolução reduzida (interação) devolve o mesmo tamanho
        QCOMPARE(vr::render(*grid, ant, vr::presets()[size_t(bone)], W, H, 0, 3).size(), QSize(W, H));

        // Caixa de recorte: cortando x > 9 mm some a esfera (x = 15), o ponto claro (x = 5) fica
        vr::RenderOptions crop;
        crop.cropMax = Vec3(0.3, 1, 1);
        const QImage cropped = vr::render(*grid, ant, vr::presets()[size_t(mip)], W, H, crop);
        QCOMPARE(qGray(cropped.pixel(project(ant, sphere, W, H))), 0);
        {
            const QPoint b = project(ant, bright, W, H);
            int best = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    best = std::max(best, qGray(cropped.pixel(b.x() + dx, b.y() + dy)));
            QCOMPARE(best, 255);
        }
        // Corte frontal (vista anterior olha para +y): plano atrás da esfera (y > 22,5) a remove
        double dmin = 0, dmax = 0;
        vr::depthRange(*grid, ant, &dmin, &dmax);
        QVERIFY(std::abs(dmin + 15.5) < 1e-9 && std::abs(dmax - 15.5) < 1e-9);
        vr::RenderOptions clip;
        clip.clip = true;
        clip.clipDepth = 7;
        QCOMPARE(qGray(vr::render(*grid, ant, vr::presets()[size_t(mip)], W, H, clip).pixel(project(ant, sphere, W, H))), 0);
        clip.clipDepth = -15;
        QCOMPARE(qGray(vr::render(*grid, ant, vr::presets()[size_t(mip)], W, H, clip).pixel(project(ant, sphere, W, H))), 255);

        // Rotação mantém a base ortonormal; 90° em torno do eixo vertical leva a anterior para a lateral
        vr::Camera c = ant;
        c.rotate(3.14159265358979 / 2, 0);
        QVERIFY(std::abs(c.right.dot(c.up)) < 1e-9);
        QVERIFY(std::abs(std::abs(c.dir().x) - 1) < 1e-9);
        c.rotate(0.3, 0.4);
        c.roll(0.2);
        QVERIFY(std::abs(c.right.dot(c.up)) < 1e-9 && std::abs(c.up.length() - 1) < 1e-9);
    }

    void removeTable()
    {
        // Grade de TC: corpo (disco de 40 HU, raio 10) e mesa (faixa de 200 HU) separados por ar
        VolumeGrid g;
        g.nx = g.ny = 40;
        g.nz = 3;
        g.vmin = -1024;
        g.vmax = 3071;
        g.modality = QStringLiteral("CT");
        g.data.assign(size_t(40 * 40 * 3), uint16_t(std::lround(g.toQ(-1000))));
        for (int z = 0; z < 3; ++z)
            for (int y = 0; y < 40; ++y)
                for (int x = 0; x < 40; ++x) {
                    uint16_t& v = g.data[(size_t(z) * 40 + y) * 40 + x];
                    if ((x - 20) * (x - 20) + (y - 15) * (y - 15) <= 100)
                        v = uint16_t(std::lround(g.toQ(40)));
                    else if (y >= 33 && y <= 35)
                        v = uint16_t(std::lround(g.toQ(200)));
                }
        const GridPtr clean = vr::removeTable(g);
        auto hu = [](const VolumeGrid& gr, int x, int y, int z) { return gr.toValue(gr.data[(size_t(z) * 40 + y) * 40 + x]); };
        QVERIFY(std::abs(hu(*clean, 20, 15, 1) - 40) < 1);       // corpo intacto
        QVERIFY(std::abs(hu(*clean, 20, 25, 1) - 40) < 1);       // borda do corpo
        QVERIFY(hu(*clean, 20, 34, 1) < -990);                   // mesa removida
        QVERIFY(hu(*clean, 5, 34, 2) < -990);
        QVERIFY(std::abs(hu(g, 20, 34, 1) - 200) < 1);           // a grade original não muda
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

    // Rolar uma espessura: só o corte que entra é calculado (cortes finos em cache) e o resultado é igual à
    // combinação dos cortes finos
    void curvedMpr()
    {
        // tubo brilhante (raio 3 mm) em semicírculo de raio 40 mm no plano axial z = 30, sobre fundo 0
        const int n = 60, w = 128;
        const double sp = 1.0, R = 40, cx = 64, cy = 64, cz = 30;
        auto vol = std::make_shared<Volume>();
        vol->nx = vol->ny = w;
        vol->sx = vol->sy = sp;
        vol->row = Vec3(1, 0, 0);
        vol->col = Vec3(0, 1, 0);
        vol->normal = Vec3(0, 0, 1);
        vol->sliceGap = 1;
        auto src = std::make_shared<SeriesInfo>();
        src->description = QStringLiteral("tubo");
        for (int k = 0; k < n; ++k) {
            auto img = std::make_shared<LoadedImage>();
            img->width = img->height = w;
            img->pixels.assign(size_t(w) * w, 0.f);
            for (int y = 0; y < w; ++y)
                for (int x = 0; x < w; ++x) {
                    const double r = std::hypot(x - cx, y - cy);
                    const double dz = k - cz, dr = r - R;
                    if (y <= cy && std::hypot(dr, dz) <= 3)   // metade de cima do anel
                        img->pixels[size_t(y) * w + x] = 1000.f;
                }
            vol->slices.push_back(img);
            vol->origins.push_back(Vec3(0, 0, k));
            vol->z.push_back(k);
            ImageRef r;
            r.position = Vec3(0, 0, k);
            src->images.push_back(r);
        }
        vol->source = src;
        const int id = mpr::registerVolume(vol);
        // trajeto clicado no plano axial (poucos pontos ao longo do semicírculo)
        std::vector<Vec3> ctrl;
        for (int a = 0; a <= 12; ++a) {
            const double t = M_PI + a * M_PI / 12;   // 180° → 360° (y <= cy)
            ctrl.push_back(Vec3(cx + R * std::cos(t), cy + R * std::sin(t), cz));
        }
        QCOMPARE(cpr::registerCurve(id, {Vec3(0, 0, 0)}, Vec3(0, 0, 1)), -1);   // um ponto só
        const int cid = cpr::registerCurve(id, ctrl, Vec3(0, 0, 1), 20, 18);
        QVERIFY(cid > 0);
        const auto c = cpr::curve(cid);
        QVERIFY(std::abs(c->lengthMm - M_PI * R) < 2.0);   // polilinha de 12 lados ≈ semicírculo
        const SeriesPtr s = cpr::makeSeries(cid);
        QVERIFY(s);
        QCOMPARE(int(s->images.size()), 18);
        QVERIFY(s->description.startsWith(QStringLiteral("MPR curvo")));
        for (int k : {0, 9}) {   // 0° (no plano do desenho) e 90° (perpendicular): o tubo fica reto no centro
            auto f = cpr::render(s->images[size_t(k)].filePath);
            QVERIFY(f && !f->empty());
            const LoadedImage& im = *f->front();
            QCOMPARE(im.width, 41);
            QVERIFY(std::abs(im.height - int(c->points.size())) == 0);
            QCOMPARE(im.spacingX, c->step);
            int bright = 0, edge = 0;
            for (int y = 2; y < im.height - 2; ++y) {
                bright += im.valueAt(im.width / 2, y) > 500;
                edge += im.valueAt(2, y) > 500 || im.valueAt(im.width - 3, y) > 500;
            }
            QVERIFY2(bright >= (im.height - 4) * 9 / 10, qPrintable(QStringLiteral("ângulo %1: %2 de %3").arg(k).arg(bright).arg(im.height - 4)));
            QCOMPARE(edge, 0);
            QVERIFY(im.spacingNote.contains(QStringLiteral("%1°").arg(k * 10)));
            if (!qEnvironmentVariableIsEmpty("LV_CAPTURA") && k == 0) {   // conferência visual
                QImage q(im.width, im.height, QImage::Format_Grayscale8);
                for (int y = 0; y < im.height; ++y)
                    for (int x = 0; x < im.width; ++x)
                        q.setPixel(x, y, qRgb(0, 0, 0) | (im.valueAt(x, y) > 500 ? 0xffffff : 0x202020));
                q.scaled(im.width * 4, im.height * 2).save(qEnvironmentVariable("LV_CAPTURA"));
            }
        }
        QVERIFY(cpr::isVirtualPath(s->images[0].filePath));
        mpr::releaseVolume(id);   // libera também os trajetos
        QVERIFY(!cpr::curve(cid));
        QVERIFY(!cpr::render(s->images[0].filePath));
    }

    void slabScrollSpeed()
    {
        const int n = 160, w = 256;
        auto vol = std::make_shared<Volume>();
        vol->nx = vol->ny = w;
        vol->sx = vol->sy = 0.7;
        vol->row = Vec3(1, 0, 0);
        vol->col = Vec3(0, 1, 0);
        vol->normal = Vec3(0, 0, 1);
        vol->sliceGap = 1;
        auto src = std::make_shared<SeriesInfo>();
        src->description = QStringLiteral("sintética");
        for (int k = 0; k < n; ++k) {
            auto img = std::make_shared<LoadedImage>();
            img->width = img->height = w;
            img->pixels.resize(size_t(w) * w);
            for (int y = 0; y < w; ++y)
                for (int x = 0; x < w; ++x)
                    img->pixels[size_t(y) * w + x] = float((x * 7 + y * 13 + k * 29) % 997);
            vol->slices.push_back(img);
            vol->origins.push_back(Vec3(0, 0, k));
            vol->z.push_back(k);
            ImageRef r;
            r.position = Vec3(0, 0, k);
            src->images.push_back(r);
        }
        vol->source = src;
        const int id = mpr::registerVolume(vol);
        mpr::clearSliceCache();
        const SeriesPtr mip = mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Mip, 15);
        const SeriesPtr thin = mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Average, 0);
        QElapsedTimer t;
        t.start();
        QVERIFY(mpr::render(mip->images[100].filePath));
        const qint64 first = t.nsecsElapsed();
        t.restart();
        for (int k = 101; k < 121; ++k)
            QVERIFY(mpr::render(mip->images[size_t(k)].filePath));
        const qint64 perStep = t.nsecsElapsed() / 20;
        qInfo("MIP 15 mm coronal %dx%d: primeira imagem %.1f ms, cada passo da rolagem %.1f ms", w, n, first / 1e6,
              perStep / 1e6);
        QVERIFY2(perStep * 3 < first, "rolar deveria custar bem menos que a primeira imagem");
        QVERIFY(mpr::sliceCacheCount() > 20);
        // igual ao máximo dos cortes finos da espessura (15 mm / 0,7 mm: k-10 … k+10)
        auto m = mpr::render(mip->images[110].filePath)->front();
        std::vector<ImagePtr> thins;
        for (int s = 100; s <= 120; ++s)
            thins.push_back(mpr::render(thin->images[size_t(s)].filePath)->front());
        for (int y : {3, 60, 150})
            for (int x : {0, 77, 200}) {
                float best = -1e9f;
                for (const ImagePtr& ti : thins)
                    best = std::max(best, ti->valueAt(x, y));
                QCOMPARE(m->valueAt(x, y), best);
            }
        mpr::releaseVolume(id);
        QCOMPARE(mpr::sliceCacheCount(), size_t(0));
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

    // MPR numa janela própria: a janela principal fica como estava; um segundo MPR reaproveita a janela
    // Tela salva como protocolo (reconstrução coronal MIP e janela) e reaplicada
    void protocolFromScreen()
    {
        appSettings().autoViewProtocol = false;
        auto& protos = appSettings().viewProtocols;   // sem sobra de uma execução anterior (pediria para substituir)
        protos.erase(std::remove_if(protos.begin(), protos.end(),
                                    [](const ViewProtocol& p) { return p.name == QStringLiteral("Abdome com coronal"); }),
                     protos.end());
        struct Cleanup {
            size_t size;
            ~Cleanup()
            {
                appSettings().autoViewProtocol = false;
                appSettings().viewProtocols.resize(std::min(size, appSettings().viewProtocols.size()));
                appSettings().save();
                MainWindow::s_saveProtocolHook = nullptr;
            }
        } cleanup{protos.size()};
        MainWindow w;
        w.resize(1000, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("reta"))});
        QVERIFY(loaded.wait(20000));
        w.chooseLayout(1, 2);
        auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 2);
        const SeriesPtr original = vps[0]->series();
        QVERIFY(original);
        vps[1]->setSeries(vps[0]->study(), original);
        vps[0]->setWindow(40, 400);
        QTest::mouseClick(vps[1], Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        QCOMPARE(w.activeViewport(), vps[1]);
        QSignalSpy ready(&w, &MainWindow::mprReady);
        w.setReconPlane(int(mpr::Plane::Coronal));
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);
        w.setSlab(int(mpr::Mode::Mip), 10);
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 20000);

        bool previewOk = false, windowDefault = false;
        MainWindow::s_saveProtocolHook = [&](QDialog& dlg) {
            dlg.findChild<QLineEdit*>(QStringLiteral("nomeLayout"))->setText(QStringLiteral("Abdome com coronal"));
            dlg.findChild<QLineEdit*>(QStringLiteral("termosEstudo"))->setText(QStringLiteral("abdome"));
            windowDefault = dlg.findChild<QCheckBox*>(QStringLiteral("guardarJanela"))->isChecked();   // TC: ligado
            const QString t = dlg.findChild<QLabel*>(QStringLiteral("resumoQuadros"))->text();
            previewOk = t.contains(QStringLiteral("reconstrução coronal MIP 10 mm")) && t.contains(QStringLiteral("janela 40/400"));
            return true;
        };
        const size_t before = appSettings().viewProtocols.size();
        w.saveLayoutDialog();
        MainWindow::s_saveProtocolHook = nullptr;
        QVERIFY(windowDefault);
        QVERIFY(previewOk);
        QCOMPARE(appSettings().viewProtocols.size(), before + 1);
        const int idx = int(before);
        const ViewProtocol p = appSettings().viewProtocols[size_t(idx)];
        QCOMPARE(p.rows * p.cols, 2);
        QCOMPARE(p.cells[0].seriesTerms, QStringLiteral("Abdome axial"));
        QCOMPARE(p.studyTerms, QStringLiteral("abdome"));
        QCOMPARE(p.modality, QStringLiteral("CT"));
        QVERIFY(p.cells[0].hasWindow);
        QCOMPARE(p.cells[0].windowWidth, 400.0);
        QCOMPARE(p.cells[1].reconPlane, int(mpr::Plane::Coronal));
        QCOMPARE(p.cells[1].reconMode, int(mpr::Mode::Mip));
        QCOMPARE(p.cells[1].reconThickness, 10.0);
        QCOMPARE(p.cells[1].repeatOf, -1);

        // outra distribuição e de novo o protocolo: grade, série, janela e reconstrução voltam
        w.chooseLayout(1, 1);
        w.visibleViewports()[0]->setWindow(300, 1500);
        QVERIFY(w.applyViewProtocol(idx));
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 3, 20000);
        vps = w.visibleViewports();
        QCOMPARE(vps.size(), 2);
        QCOMPARE(vps[0]->series(), original);
        QCOMPARE(vps[0]->windowCenter(), 40.0);
        QCOMPARE(vps[0]->windowWidth(), 400.0);
        mpr::Spec spec;
        QVERIFY(mpr::parseSeries(vps[1]->series(), &spec));
        QCOMPARE(spec.plane, mpr::Plane::Coronal);
        QCOMPARE(spec.mode, mpr::Mode::Mip);
        QCOMPARE(spec.thickness, 10.0);

        // exame do mesmo tipo aberto depois (série única): o protocolo é aplicado sozinho por ter reconstrução
        appSettings().autoViewProtocol = true;
        studylayout::remove(QStringLiteral("1.2.826.0.1.99.50"));
        {
            MainWindow w2;
            w2.resize(1000, 500);
            w2.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w2));
            QSignalSpy ready2(&w2, &MainWindow::mprReady);
            QSignalSpy loaded2(&w2, &MainWindow::loadFinished);
            w2.loadPaths({m_dir.filePath(QStringLiteral("reta"))});
            QVERIFY(loaded2.wait(20000));
            QTRY_VERIFY_WITH_TIMEOUT(ready2.count() >= 1, 20000);
            const auto v2 = w2.visibleViewports();
            QCOMPARE(v2.size(), 2);
            QVERIFY(mpr::parseSeries(v2[1]->series(), &spec));
            QCOMPARE(spec.plane, mpr::Plane::Coronal);
        }
    }

    void separateWindow()
    {
        appSettings().mprSeparateWindow = true;
        MainWindow w;
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("reta"))});
        QVERIFY(loaded.wait(20000));
        const SeriesPtr original = w.activeViewport()->series();
        const int rows = w.layoutRows(), cols = w.layoutCols();
        QSignalSpy ready(&w, &MainWindow::mprReady);
        w.openMpr();
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 20000);
        QVERIFY(ready.at(0).at(0).toBool());
        QPointer<MainWindow> m = w.mprWindow();
        QVERIFY(m && m->isVisible() && m->isMprWindow());
        QVERIFY(m->windowTitle().startsWith(QStringLiteral("Natila Dicom Viewer — MPR")));
        const auto vps = m->visibleViewports();
        QCOMPARE(vps.size(), 3);
        mpr::Spec spec;
        for (Viewport* v : vps)
            QVERIFY(mpr::parseSeries(v->series(), &spec));
        // Shift+X oculta e mostra as linhas de referência e os eixos (cruz) do MPR
        QAction* lines = m->findChild<QAction*>(QStringLiteral("linhas_referencia"));
        QVERIFY(lines && lines->isChecked());
        QCOMPARE(lines->shortcut(), QKeySequence(QStringLiteral("Shift+X")));
        Vec3 cross;
        QVERIFY(vps[0]->crosshair(&cross));
        QTest::qWait(50);
        const QImage withLines = vps[0]->grab().toImage();
        lines->trigger();
        for (Viewport* v : vps)
            QVERIFY(!v->showReferenceLines());
        QVERIFY(vps[0]->grab().toImage() != withLines);
        lines->trigger();
        QVERIFY(vps[0]->showReferenceLines());
        QCOMPARE(vps[0]->grab().toImage(), withLines);
        // a principal continua com a série original e a mesma grade
        QCOMPARE(w.activeViewport()->series(), original);
        QCOMPARE(w.layoutRows() * w.layoutCols(), rows * cols);
        // de novo: a mesma janela; dentro da janela do MPR, refaz nela mesma
        w.openMpr();
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 20000);
        QCOMPARE(w.mprWindow(), m.data());
        m->openMpr();
        QTRY_VERIFY(!m->mprWindow());
        QCOMPARE(m->visibleViewports().size(), 3);
        m->close();
        QTRY_VERIFY(!m);
        QVERIFY(!w.mprWindow());
    }

    void interface()
    {
        const double deg = 3.14159265358979 / 180;
        appSettings().mprSeparateWindow = false;   // aqui o MPR no próprio quadro
        struct Restore {
            ~Restore() { appSettings().mprSeparateWindow = true; }
        } restore;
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

        // MPR oblíquo: Ctrl+arrastar com a cruz no axial gira coronal e sagital em torno da cruz
        w.setSlab(int(mpr::Mode::Average), 0);
        w.setTool(Tool::Crosshair);
        const Vec3 sphere(15, 15, -10);
        QTest::mouseClick(ax, Qt::LeftButton, Qt::NoModifier, ax->imageToScreen().map(target).toPoint());
        Vec3 cross;
        QVERIFY(ax->crosshair(&cross));
        const QPoint c0 = ax->imageToScreen().map(pixelOf(ax->currentImage(), cross)).toPoint();
        // Arrasta de 3 horas para 4h30 (45° no sentido horário da tela = de u para v)
        QTest::mousePress(ax, Qt::LeftButton, Qt::ControlModifier, c0 + QPoint(80, 0));
        QTest::mouseMove(ax, c0 + QPoint(80, 40));
        QTest::mouseMove(ax, c0 + QPoint(80, 80));
        QTest::mouseRelease(ax, Qt::LeftButton, Qt::ControlModifier, c0 + QPoint(80, 80));
        for (int i = 1; i < 3; ++i) {
            QVERIFY(mpr::parseSeries(vps[i]->series(), &spec));
            QVERIFY(mpr::isOblique(spec.plane));
            // girou ~45° em torno do eixo z (normal do axial); o eixo z continua no plano
            const SeriesPtr s = vps[i]->series();
            QVERIFY(std::abs(s->normal.z) < 1e-6);
            const Vec3 before = i == 1 ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
            const double angle = std::acos(std::min(1.0, std::abs(s->normal.dot(before)))) / deg;
            QVERIFY2(std::abs(angle - 45) < 3, qPrintable(QString::number(angle)));
            // ainda passa pela cruz, que está no centro da esfera
            const ImagePtr img = vps[i]->currentImage();
            QVERIFY(std::abs((cross - img->position).dot(s->normal)) <= 0.51);
            const QPointF p = pixelOf(img, sphere);
            QVERIFY(img->valueAt(int(std::lround(p.x())), int(std::lround(p.y()))) > 480.0f);
        }
        QCOMPARE(mpr::parseSeries(ax->series(), &spec) && spec.plane == mpr::Plane::Axial, true);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_OBLIQUO")) {
            for (Viewport* v : vps)
                v->setWindow(300, 800);
            w.grab().save(qEnvironmentVariable("LAUDO_SHOT_OBLIQUO"));
        }
        // Restaurar planos
        w.resetMprPlanes();
        for (int i = 0; i < 3; ++i) {
            QVERIFY(mpr::parseSeries(vps[i]->series(), &spec));
            QCOMPARE(spec.plane, expected[i]);
        }

        // MPR oblíquo em 3 planos: arrastar a linha de referência pela alça (sem Ctrl) gira os outros planos
        {
            auto* action = w.findChild<QAction*>(QStringLiteral("mpr_obliquo"));
            QVERIFY(action);
            QCOMPARE(action->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+M")));
            w.setTool(Tool::Crosshair);
            const QVector<QPointF> handles = ax->rotationHandles();
            QCOMPARE(handles.size(), 4);   // duas linhas (coronal e sagital), uma alça em cada ponta
            Vec3 cr;
            QVERIFY(ax->crosshair(&cr));
            const QPointF c = ax->imageToScreen().map(pixelOf(ax->currentImage(), cr));
            // alça mais à direita (linha horizontal): arrasta descendo, ~30° no sentido horário
            QPointF h = handles[0];
            for (const QPointF& q : handles)
                if (q.x() > h.x())
                    h = q;
            QVERIFY(ax->overReferenceLine(h.toPoint()));
            QVERIFY(!ax->overReferenceLine(c.toPoint()));   // centro: mover a cruz
            const double r = QLineF(c, h).length();
            const QPointF end = c + QPointF(r * std::cos(30 * deg), r * std::sin(30 * deg));
            QTest::mousePress(ax, Qt::LeftButton, Qt::NoModifier, h.toPoint());
            QTest::mouseMove(ax, (c + QPointF(r * std::cos(15 * deg), r * std::sin(15 * deg))).toPoint());
            QTest::mouseMove(ax, end.toPoint());
            QTest::mouseRelease(ax, Qt::LeftButton, Qt::NoModifier, end.toPoint());
            Vec3 after;
            QVERIFY(ax->crosshair(&after));
            QVERIFY((after - cr).length() < 1e-6);   // a cruz não andou
            for (int i = 1; i < 3; ++i) {
                QVERIFY(mpr::parseSeries(vps[i]->series(), &spec));
                QVERIFY(mpr::isOblique(spec.plane));
                const SeriesPtr se = vps[i]->series();
                const Vec3 before = i == 1 ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
                const double angle = std::acos(std::min(1.0, std::abs(se->normal.dot(before)))) / deg;
                QVERIFY2(std::abs(angle - 30) < 3, qPrintable(QString::number(angle)));
            }
            w.resetMprPlanes();
        }

        // Volume 3D da série (a partir de um plano do MPR usa a série de origem)
        qRegisterMetaType<Volume3DWindow*>();
        QSignalSpy vr3d(&w, &MainWindow::volume3DReady);
        w.open3D();
        QTRY_COMPARE_WITH_TIMEOUT(vr3d.count(), 1, 20000);
        auto* win = vr3d.at(0).at(0).value<Volume3DWindow*>();
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(win));
        Volume3DCanvas* canvas = win->canvas();
        QTRY_VERIFY(!canvas->lastImage().isNull());
        QCOMPARE(win->presetBox()->currentText(), QStringLiteral("Ossos"));
        const Vec3 right0 = canvas->camera().right;
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center());
        QTest::mouseMove(canvas, canvas->rect().center() + QPoint(60, 0));
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center() + QPoint(60, 0));
        QVERIFY(canvas->camera().right.dot(right0) < 0.99);             // girou
        QTest::mousePress(canvas, Qt::LeftButton, Qt::ShiftModifier, canvas->rect().center());
        QTest::mouseMove(canvas, canvas->rect().center() + QPoint(0, 30));
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::ShiftModifier, canvas->rect().center() + QPoint(0, 30));
        QVERIFY(canvas->shift() > 0);                                    // limiar deslocado
        QCOMPARE(win->levelSlider()->value(), int(std::lround(canvas->shift())));   // controle acompanha
        // Janela: arrastar para a direita alarga; os controles mudam a imagem (CPU e GPU usam a mesma tabela)
        win->windowTool()->setChecked(true);
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center());
        QTest::mouseMove(canvas, canvas->rect().center() + QPoint(50, 0));
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center() + QPoint(50, 0));
        QVERIFY(canvas->widthScale() > 1.4);
        QVERIFY(win->widthSlider()->value() > 140);
        win->windowTool()->setChecked(false);
        const QImage before = canvas->renderFull();
        win->widthSlider()->setValue(300);
        QVERIFY(std::abs(canvas->widthScale() - 3.0) < 1e-9);
        QVERIFY(canvas->renderFull() != before);
        win->levelSlider()->setValue(-200);
        QCOMPARE(canvas->shift(), -200.0);
        canvas->setWidthScale(1);
        canvas->setShift(0);
        QCOMPARE(win->widthSlider()->value(), 100);
        QCOMPARE(win->levelSlider()->value(), 0);
        // Girar: rotação contínua até desligar
        const Vec3 dir0 = canvas->camera().right;
        win->spinTool()->setChecked(true);
        QVERIFY(canvas->spinning());
        QTRY_VERIFY((canvas->camera().right - dir0).length() > 0.05);
        win->spinTool()->setChecked(false);
        QVERIFY(!canvas->spinning());
        const Vec3 dir1 = canvas->camera().right;
        QTest::qWait(150);
        QVERIFY((canvas->camera().right - dir1).length() < 1e-9);
        // Recorte pela interface
        QVERIFY(win->removeTableBox()->isEnabled());              // TC
        win->removeTableBox()->setChecked(true);
        win->clipBox()->setChecked(true);
        QVERIFY(win->clipSlider()->isEnabled());
        QVERIFY(canvas->options().clip);
        win->cropSlider(0, 1)->setValue(40);
        QVERIFY(std::abs(canvas->options().cropMax.x - 0.4) < 1e-9);
        win->clipBox()->setChecked(false);
        win->removeTableBox()->setChecked(false);
        win->cropSlider(0, 1)->setValue(100);
        win->presetBox()->setCurrentText(QStringLiteral("MIP"));
        QCOMPARE(canvas->shift(), 0.0);
        // Vista pela direita (atalho 3): o atalho só funciona com a janela ativa, o que nem sempre acontece sem tela
        win->activateWindow();
        if (QTest::qWaitForWindowActive(win, 2000))
            QTest::keyClick(win, Qt::Key_3);
        else
            canvas->setView(vr::View::Right);
        QVERIFY(std::abs(canvas->camera().dir().x - 1) < 1e-9);
        const QString png = m_dir.filePath(QStringLiteral("3d.png"));
        QVERIFY(win->saveImage(png));
        QApplication::clipboard()->clear();
        win->findChild<QPushButton*>(QStringLiteral("copiar3d"))->click();
        QVERIFY(!QApplication::clipboard()->image().isNull());
        QVERIFY(QImage(png).width() == canvas->width());
        win->close();

        // Série que não é volume (RX): mensagem, sem travar
        QCOMPARE(int(w.studies().size()), 1);
    }
};

QTEST_MAIN(MprTest)
#include "mpr_test.moc"
