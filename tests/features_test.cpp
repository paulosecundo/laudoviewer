// Testes da fase 2: bidimensional, volume, painel de medidas, sincronismo de janela/zoom, lupa e configurações.
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QtTest>
#include "core/StudyLayout.h"

#include "TestDicom.h"
#include "core/Settings.h"
#include "ui/MainWindow.h"
#include "ui/MeasurementPanel.h"
#include "ui/SettingsDialog.h"
#include "ui/Viewport.h"

static TestImage slice(const QByteArray& series, const QByteArray& modality, int i)
{
    TestImage t;
    t.seriesUid = series;
    t.modality = modality;
    t.sopClass = modality == "MR" ? "1.2.840.10008.5.1.4.1.1.4" : UID_CTImageStorage;
    t.seriesNumber = modality == "MR" ? 3 : 2;
    t.description = modality == "MR" ? "T2 axial" : "Abdome axial";
    t.frameOfRef = "1.2.826.0.1.99.30.9";
    t.instanceNumber = i + 1;
    t.orientation = "1\\0\\0\\0\\1\\0";
    t.position = "0\\0\\" + QByteArray::number(-i * 2.0);
    t.rows = t.cols = 64;
    t.pixel = [](int x, int y) { return Uint16((x + y) * 10); };
    return t;
}

class FeaturesTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    // Arrasta com o botão esquerdo entre dois pontos da imagem
    static void drag(Viewport* v, const QPointF& a, const QPointF& b)
    {
        const QTransform t = v->imageToScreen();
        const QPoint pa = t.map(a).toPoint(), pb = t.map(b).toPoint();
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, pa);
        QTest::mouseMove(v, (pa + pb) / 2);
        QTest::mouseMove(v, pb);
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, pb);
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
        QStandardPaths::setTestModeEnabled(true); // banco de exames fora da pasta Documentos real
        QCoreApplication::setOrganizationName(QStringLiteral("LaudoViewerTeste"));
        QCoreApplication::setApplicationName(QStringLiteral("features_test"));
        QSettings().clear();
        dicomutil::registerCodecs();
        for (int i = 0; i < 10; ++i) {
            QVERIFY(writeTestImage(m_dir.filePath(QStringLiteral("ct%1.dcm").arg(i)), slice("1.2.826.0.1.99.30.1", "CT", i)));
            QVERIFY(writeTestImage(m_dir.filePath(QStringLiteral("mr%1.dcm").arg(i)), slice("1.2.826.0.1.99.30.2", "MR", i)));
        }
        QVERIFY(writeTestImage(m_dir.filePath(QStringLiteral("ct_b.dcm")), [] {
            TestImage t = slice("1.2.826.0.1.99.30.3", "CT", 0);
            t.seriesNumber = 4;
            t.description = "Abdome coronal";
            t.orientation = "1\\0\\0\\0\\0\\-1";
            return t;
        }()));
    }

    void cleanupTestCase() { QSettings().clear(); }

    void geometryHelpers()
    {
        LoadedImage img;
        img.width = img.height = 100;
        img.hasSpacing = true;
        img.spacingX = 0.5;
        img.spacingY = 1.0; // pixel não quadrado
        // Eixo longo horizontal: o eixo curto deve ser vertical, partindo do início
        const QPointF end = measure::perpendicularEnd(QPointF(0, 0), QPointF(10, 0), QPointF(5, 5), QPointF(9, 15), img);
        QCOMPARE(end.x(), 5.0);
        QCOMPARE(end.y(), 15.0);
        // Eixo longo diagonal em mm: produto escalar (em mm) com o eixo curto = 0
        const QPointF a(0, 0), b(20, 10), s(10, 5);
        const QPointF e = measure::perpendicularEnd(a, b, s, QPointF(4, 30), img);
        const double dot = (b.x() - a.x()) * 0.5 * (e.x() - s.x()) * 0.5 + (b.y() - a.y()) * (e.y() - s.y());
        QVERIFY(std::abs(dot) < 1e-9);
        QVERIFY(std::abs(measure::ellipsoidVolumeMl(10, 20, 30) - M_PI) < 1e-9); // π/6·6000 mm³ = π mL
    }

    void settingsRoundTrip()
    {
        AppSettings a;
        a.cacheMb = 1024;
        a.syncZoomDefault = true;
        a.ctPresets = {{QStringLiteral("Pulmão"), 1600, -550, QStringLiteral("1")},
                       {QStringLiteral("Osso"), 2500, 480, QStringLiteral("2")}};
        a.save();
        const AppSettings b = AppSettings::load();
        QCOMPARE(b.cacheMb, 1024);
        QVERIFY(b.syncZoomDefault);
        QCOMPARE(int(b.ctPresets.size()), 2);
        QCOMPARE(b.ctPresets[1].name, QStringLiteral("Osso"));
        QCOMPARE(b.ctPresets[1].center, 480.0);
        QSettings().clear();
        QCOMPARE(int(AppSettings::load().ctPresets.size()), int(defaultCtPresets().size()));
    }

    void settingsDialog()
    {
        AppSettings a;
        a.cacheMb = 3072;
        a.autoMammoProtocol = false;
        SettingsDialog dlg(a);
        dlg.show();
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_SETTINGS"))
            dlg.grab().save(qEnvironmentVariable("LAUDO_SHOT_SETTINGS"));
        const AppSettings r = dlg.result();
        QCOMPARE(r.cacheMb, 3072);
        QVERIFY(!r.autoMammoProtocol);
        QCOMPARE(int(r.ctPresets.size()), int(a.ctPresets.size()));
        QCOMPARE(r.ctPresets[3].name, a.ctPresets[3].name);
        QCOMPARE(r.ctPresets[3].center, a.ctPresets[3].center);
    }

    void interface()
    {
        appSettings().autoViewProtocol = false;   // este teste confere a distribuição padrão
        MainWindow w;
        w.resize(1400, 800);
        w.setLayoutGrid(1, 3);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));
        const auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 3);
        Viewport* ct = vps[0];
        Viewport* mr = vps[1];
        Viewport* ct2 = vps[2];
        QCOMPARE(ct->series()->modality, QStringLiteral("CT"));
        QCOMPARE(mr->series()->modality, QStringLiteral("MR"));
        QCOMPARE(ct2->series()->modality, QStringLiteral("CT"));

        // --- Janela sincronizada só entre séries da mesma modalidade
        w.setSyncWindow(true);
        const double mrCenter = mr->windowCenter();
        ct->setWindow(55, 333);
        QCOMPARE(ct2->windowCenter(), 55.0);
        QCOMPARE(ct2->windowWidth(), 333.0);
        QCOMPARE(mr->windowCenter(), mrCenter);
        w.setSyncWindow(false);
        ct->setWindow(10, 100);
        QCOMPARE(ct2->windowCenter(), 55.0);

        // --- Zoom sincronizado
        w.setSyncZoom(true);
        ct->setViewState(2.0, QPointF(12, -6));
        QCOMPARE(mr->zoom(), 2.0);
        QCOMPARE(ct2->zoom(), 2.0);
        w.setSyncZoom(false);
        ct->setViewState(1.0, QPointF());
        QCOMPARE(mr->zoom(), 2.0);
        mr->setViewState(1.0, QPointF());
        ct2->setViewState(1.0, QPointF());

        // --- Bidimensional: eixo longo e depois eixo curto (forçado a perpendicular)
        w.setTool(Tool::Bidimensional);
        drag(ct, QPointF(10, 32), QPointF(50, 32));
        drag(ct, QPointF(30, 25), QPointF(36, 45)); // torto de propósito
        const auto list = MeasurementStore::forImage(ct->currentRef()->key());
        QCOMPARE(list.size(), 1);
        const Measurement& bi = list[0];
        QCOMPARE(bi.type, Tool::Bidimensional);
        QCOMPARE(bi.pts.size(), 4);
        QVERIFY(std::abs(bi.pts[3].x() - bi.pts[2].x()) < 0.01); // vertical
        QCOMPARE(int(bi.diametersMm.size()), 2);
        QVERIFY(std::abs(bi.diametersMm[0] - 20.0) < 0.5);       // 40 px × 0,5 mm
        QVERIFY(bi.context.startsWith(QStringLiteral("S2 Im 1")));

        // --- Terceiro diâmetro em outra série → volume no painel
        w.setTool(Tool::Length);
        drag(ct2, QPointF(10, 10), QPointF(10, 40));               // 15 mm
        MeasurementPanel* panel = w.measurementPanel();
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_MEASURES")) {
            ct->setWindow(600, 1200);
            w.grab().save(qEnvironmentVariable("LAUDO_SHOT_MEASURES"));
        }
        const QString vol = panel->volumeText();
        QVERIFY2(vol.contains(QStringLiteral("cm³")), qPrintable(vol));
        const QString report = panel->reportText();
        QVERIFY(report.contains(QStringLiteral("Bidimensional")));
        QVERIFY(report.contains(QStringLiteral("Distância")));
        QVERIFY(report.contains(QStringLiteral("Volume")));

        // --- Lupa: segurar o botão mostra a ampliação; a roda muda o fator
        w.setTool(Tool::Magnifier);
        const QPoint c = ct->rect().center();
        QTest::mouseClick(ct, Qt::LeftButton, Qt::NoModifier, c); // ativa o viewport (muda a borda)
        const QImage before = ct->grab().toImage();
        QTest::mousePress(ct, Qt::LeftButton, Qt::NoModifier, c);
        const QImage during = ct->grab().toImage();
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_FEATURES"))
            w.grab().save(qEnvironmentVariable("LAUDO_SHOT_FEATURES"));
        QVERIFY(before != during);
        const double f = appSettings().magnifierFactor;
        QWheelEvent wheel(QPointF(c), ct->mapToGlobal(QPointF(c)), QPoint(), QPoint(0, 120), Qt::LeftButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(ct, &wheel);
        QVERIFY(appSettings().magnifierFactor > f);
        QCOMPARE(ct->index(), 0); // a roda não rolou cortes durante a lupa
        QTest::mouseRelease(ct, Qt::LeftButton, Qt::NoModifier, c);
        QCOMPARE(ct->grab().toImage(), before);

        // --- Apagar pelo viewport atualiza o painel
        QTest::keyClick(ct, Qt::Key_Delete, Qt::ControlModifier);
        QVERIFY(!panel->reportText().contains(QStringLiteral("Bidimensional")));
    }
};

QTEST_MAIN(FeaturesTest)
#include "features_test.moc"
