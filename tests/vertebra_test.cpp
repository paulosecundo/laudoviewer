// Contador de vértebras: sequência, rótulos por estudo, nível no corte axial e uso pela interface.
#include <QAction>
#include <QClipboard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "core/StudyLayout.h"
#include "TestDicom.h"
#include "core/DicomUtils.h"
#include "core/Settings.h"
#include "core/Vertebrae.h"
#include "ui/MainWindow.h"
#include "ui/Viewport.h"

class VertebraTest : public QObject {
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

    void sequenceRules()
    {
        const QStringList& s = vertebra::sequence();
        QCOMPARE(s.size(), 25);
        QCOMPARE(s.first(), QStringLiteral("C1"));
        QCOMPARE(s.last(), QStringLiteral("S1"));
        QCOMPARE(vertebra::next(QStringLiteral("C7"), +1), QStringLiteral("T1"));
        QCOMPARE(vertebra::next(QStringLiteral("t12"), +1), QStringLiteral("L1"));
        QCOMPARE(vertebra::next(QStringLiteral("L1"), -1), QStringLiteral("T12"));
        QCOMPARE(vertebra::next(QStringLiteral("S1"), +1), QString());
        QCOMPARE(vertebra::next(QStringLiteral("C1"), -1), QString());
        QCOMPARE(vertebra::indexOf(QStringLiteral("X9")), -1);
    }

    void labelsPerStudy()
    {
        vertebra::clear();
        const QString a = QStringLiteral("1.1"), b = QStringLiteral("2.2");
        // subindo a partir de L5 (lombar na RM: conta-se do sacro para cima)
        QCOMPARE(vertebra::add(a, Vec3(0, 0, 0), QStringLiteral("L5"), -1).name, QStringLiteral("L5"));
        QCOMPARE(vertebra::add(a, Vec3(0, 0, 30), QStringLiteral("L5"), -1).name, QStringLiteral("L4"));
        QCOMPARE(vertebra::add(a, Vec3(0, 0, 60), QStringLiteral("L5"), -1).name, QStringLiteral("L3"));
        // outro estudo começa de novo
        QCOMPARE(vertebra::add(b, Vec3(0, 0, 0), QStringLiteral("C2"), +1).name, QStringLiteral("C2"));
        QCOMPARE(int(vertebra::forStudy(a).size()), 3);
        // nome repetido substitui
        vertebra::addNamed(a, Vec3(0, 0, 33), QStringLiteral("l4"));
        QCOMPARE(int(vertebra::forStudy(a).size()), 3);
        // nível pela altura
        const auto la = vertebra::forStudy(a);
        QCOMPARE(vertebra::levelAt(la, Vec3(50, 20, 40)), QStringLiteral("L4"));
        QCOMPARE(vertebra::levelAt(la, Vec3(0, 0, 50)), QStringLiteral("L3"));
        QCOMPARE(vertebra::levelAt(la, Vec3(0, 0, 200)), QString());
        QCOMPARE(vertebra::summary(la), QStringLiteral("Vértebras marcadas (3): L3, L4, L5"));
        // remover
        QVERIFY(!vertebra::removeNear(a, Vec3(0, 0, 100), 15));
        QVERIFY(vertebra::removeNear(a, Vec3(0, 0, 58), 15));
        vertebra::removeLast(a);   // L4 (o último marcado)
        QCOMPARE(int(vertebra::forStudy(a).size()), 1);
        QCOMPARE(vertebra::forStudy(a).front().name, QStringLiteral("L5"));
        vertebra::clear(a);
        QVERIFY(vertebra::forStudy(a).empty());
        QCOMPARE(int(vertebra::forStudy(b).size()), 1);
        vertebra::clear();
    }

    void interface()
    {
        QTemporaryDir dir;
        for (int k = 0; k < 30; ++k) {
            TestImage t;
            t.instanceNumber = k + 1;
            t.rows = t.cols = 64;
            t.pixelSpacing = "1\\1";
            t.orientation = "1\\0\\0\\0\\1\\0";
            t.position = QByteArray("0\\0\\") + QByteArray::number(k * 4);
            t.description = "COLUNA";
            t.pixel = [](int x, int y) { return Uint16(std::hypot(x - 32, y - 32) < 10 ? 1700 : 1040); };
            QVERIFY(writeTestImage(dir.filePath(QStringLiteral("%1.dcm").arg(k)), t));
        }
        const AppSettings saved = appSettings();
        appSettings().vertebraAsk = false;
        appSettings().vertebraStart = QStringLiteral("T12");
        appSettings().vertebraDirection = 1;
        vertebra::clear();

        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());

        auto* tool = w.findChild<QAction*>(QStringLiteral("ferramenta_vertebras"));
        QVERIFY(tool);
        QCOMPARE(tool->shortcut(), QKeySequence(QStringLiteral("Shift+V")));
        tool->trigger();
        const QPoint center = v->imageToScreen().map(QPointF(32, 32)).toPoint();
        const int zs[] = {20, 52, 84};
        for (int z : zs) {
            v->scrollToPosition(Vec3(0, 0, z));
            QTRY_VERIFY(std::abs(v->currentImage()->position.z - z) < 0.1);
            QTest::mouseClick(v, Qt::LeftButton, {}, center);
        }
        const QString uid = v->study()->studyUid;
        auto labels = vertebra::forStudy(uid);
        QCOMPARE(int(labels.size()), 3);
        QCOMPARE(labels[0].name, QStringLiteral("T12"));
        QCOMPARE(labels[1].name, QStringLiteral("L1"));
        QCOMPARE(labels[2].name, QStringLiteral("L2"));
        QVERIFY(std::abs(labels[1].pos.z - 52) < 0.1);
        QVERIFY(std::abs(labels[1].pos.x - 32) < 1.5);
        QCOMPARE(MeasurementStore::all().size(), 0);   // não é medida

        // corte axial: rótulo no corte e "Nível" do corte (amarelo no alto, ao centro)
        v->scrollToPosition(Vec3(0, 0, 52));
        QTRY_VERIFY(std::abs(v->currentImage()->position.z - 52) < 0.1);
        auto yellowAt = [&](const QRect& r) {
            const QImage shot = v->grab().toImage();
            int n = 0;
            for (int y = r.top(); y <= r.bottom(); ++y)
                for (int x = r.left(); x <= r.right(); ++x) {
                    const QColor c = shot.pixelColor(x * shot.width() / v->width(), y * shot.height() / v->height());
                    n += c.red() > 200 && c.green() > 160 && c.blue() < 100;
                }
            return n;
        };
        QVERIFY(yellowAt(QRect(v->width() / 2 - 40, 4, 80, 22)) > 10);
        QVERIFY(yellowAt(QRect(center.x() - 6, center.y() - 6, 12, 12)) > 4);   // ponto do rótulo (no próprio corte)

        // Ctrl+clique apaga o mais próximo; copiar a contagem
        QTest::mouseClick(v, Qt::LeftButton, Qt::ControlModifier, center);
        QCOMPARE(int(vertebra::forStudy(uid).size()), 2);
        w.findChild<QAction*>(QStringLiteral("vertebra_copiar"))->trigger();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("Vértebras marcadas (2): T12, L2"));
        // escolha manual do nome e desfazer/limpar
        QCOMPARE(w.labelVertebraAt(v, Vec3(32, 32, 52), QStringLiteral("L1")), QStringLiteral("L1"));
        w.findChild<QAction*>(QStringLiteral("vertebra_desfazer"))->trigger();
        QCOMPARE(int(vertebra::forStudy(uid).size()), 2);
        w.findChild<QAction*>(QStringLiteral("vertebra_limpar"))->trigger();
        QVERIFY(vertebra::forStudy(uid).empty());

        appSettings() = saved;
    }
};

QTEST_MAIN(VertebraTest)
#include "vertebra_test.moc"
