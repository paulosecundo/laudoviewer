// Testes da fase 2: bidimensional, volume, painel de medidas, sincronismo de janela/zoom, lupa e configurações.
#include <QTabWidget>
#include <QPushButton>
#include <QCheckBox>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QtTest>
#include "core/DicomIndexer.h"
#include "core/StudyLayout.h"
#include "core/ImageCache.h"

#include "TestDicom.h"
#include "core/Settings.h"
#include "ui/MainWindow.h"
#include "ui/Measurement.h"
#include "ui/MeasurementPanel.h"
#include "ui/GuidedMeasureDialog.h"
#include "core/GuidedMeasure.h"
#include "core/Vertebrae.h"
#include <QComboBox>
#include "core/HeadAlign.h"
#include "core/Mpr.h"
#include "ui/SettingsDialog.h"
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include "core/DisplayOrientation.h"
#include <QTableWidget>
#include <QComboBox>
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


// Crânio sintético (UH) girado por R (colunas = eixos esquerda, posterior, superior do crânio) em torno de c
struct HeadPhantom {
    Vec3 ax, ay, az, c;
    HeadPhantom(double yawDeg, double rollDeg, double pitchDeg, const Vec3& center) : c(center)
    {
        const double k = 3.14159265358979 / 180;
        ax = Vec3(1, 0, 0), ay = Vec3(0, 1, 0), az = Vec3(0, 0, 1);
        auto rot = [](Vec3 v, const Vec3& axis, double a) { return mpr::rotate(v, axis, a); };
        // pitch em torno de x, roll em torno de y, yaw em torno de z (nessa ordem)
        for (Vec3* v : {&ax, &ay, &az})
            *v = rot(rot(rot(*v, Vec3(1, 0, 0), pitchDeg * k), Vec3(0, 1, 0), -rollDeg * k), Vec3(0, 0, 1), yawDeg * k);
    }
    float hu(const Vec3& p) const
    {
        const Vec3 d = p - c;
        const double x = d.dot(ax), y = d.dot(ay), z = d.dot(az);
        auto e = [&](double cx, double cy, double cz, double a, double b, double cc) {
            return std::pow((x - cx) / a, 2) + std::pow((y - cy) / b, 2) + std::pow((z - cz) / cc, 2);
        };
        if (e(8, -5, 10, 5, 20, 10) < 1 || e(-8, -5, 10, 5, 20, 10) < 1)
            return 5;   // ventrículos
        const double b = e(0, 0, 0, 68, 85, 60);
        if (b < 1)
            return 35;
        if (b < 1.21)
            return 1000;   // calota
        if (b < 1.32)
            return 40;     // couro cabeludo
        if (e(0, -75, -55, 40, 25, 25) < 1)
            return 900;    // face
        return -1000;
    }
};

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

    // Movimento do mouse com modificadores (QTest::mouseMove não envia Shift)
    static void moveWith(Viewport* v, const QPoint& pos, Qt::KeyboardModifiers mods)
    {
        QMouseEvent ev(QEvent::MouseMove, QPointF(pos), v->mapToGlobal(QPointF(pos)), Qt::NoButton, Qt::LeftButton, mods);
        QApplication::sendEvent(v, &ev);
    }
    // Arrasto com o botão esquerdo; Shift só durante o movimento (como ao segurar Shift depois de começar)
    static void dragShift(Viewport* v, const QPointF& a, const QPointF& b, bool shift)
    {
        const QTransform t = v->imageToScreen();
        const QPoint pa = t.map(a).toPoint(), pb = t.map(b).toPoint();
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, pa);
        const Qt::KeyboardModifiers mods = shift ? Qt::ShiftModifier : Qt::NoModifier;
        moveWith(v, (pa + pb) / 2, mods);
        moveWith(v, pb, mods);
        QTest::mouseRelease(v, Qt::LeftButton, mods, pb);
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
        DicomNode pacs{QStringLiteral("PACS"), QStringLiteral("PACS"), QStringLiteral("10.0.0.5"), 104, true};
        pacs.transferSyntax = 1;
        a.nodes = {pacs};
        a.save();
        const AppSettings b = AppSettings::load();
        QCOMPARE(int(b.nodes.size()), 1);
        QVERIFY(b.nodes[0].useGet);
        QCOMPARE(b.nodes[0].transferSyntax, 1);
        QCOMPARE(b.cacheMb, 1024);
        QVERIFY(b.syncZoomDefault);
        QCOMPARE(int(b.ctPresets.size()), 2);
        QCOMPARE(b.ctPresets[1].name, QStringLiteral("Osso"));
        QCOMPARE(b.ctPresets[1].center, 480.0);
        QSettings().clear();
        QCOMPARE(int(AppSettings::load().ctPresets.size()), int(defaultCtPresets().size()));
    }

    void overlayTags()
    {
        QTemporaryDir dir;
        TestImage t;
        t.modality = "MR";
        t.sopClass = UID_MRImageStorage;
        t.studyUid = "1.2.826.0.1.99.151";
        t.seriesUid = "1.2.826.0.1.99.151.1";
        t.description = "AX T2 FS";
        t.institution = "CLINICA";
        t.rows = t.cols = 64;
        t.orientation = "1\\0\\0\\0\\1\\0";
        t.position = "0\\0\\0";
        t.extra = [](DcmDataset* ds) {
            ds->putAndInsertString(DCM_RepetitionTime, "4500.0");
            ds->putAndInsertString(DCM_EchoTime, "85.25");
            ds->putAndInsertString(DCM_SeriesTime, "143005.120000");
            ds->putAndInsertString(DCM_SpacingBetweenSlices, "3.30");
            ds->putAndInsertString(DCM_ReferringPhysicianName, "SOLICITANTE^MEDICO");
            ds->putAndInsertString(DCM_SeriesDate, "20261203");
            ds->putAndInsertString(DCM_EchoTrainLength, "18");
        };
        QVERIFY(writeTestImage(dir.filePath(QStringLiteral("a.dcm")), t));
        const auto st = DicomIndexer::index({dir.filePath(QStringLiteral("a.dcm"))}).studies;
        QCOMPARE(int(st.size()), 1);
        const AppSettings saved = appSettings();
        appSettings().overlayTags = overlaytags::defaults();
        appSettings().overlayHidden.clear();
        Viewport v;
        v.resize(700, 600);
        v.setSeries(st[0], st[0]->series[0], 0);
        QTRY_VERIFY(v.currentImage());
        // canto de cada texto: 0 a 3 (superior esquerdo, superior direito, inferior esquerdo, inferior direito); -1 = não está
        auto corner = [&](const QString& text) {
            v.grab();
            for (const overlay::PlacedLine& l : v.overlayLines())
                if (l.text == text)
                    return (l.box.center().y() > v.height() / 2 ? 2 : 0) + (l.box.right() > v.width() * 0.9 ? 1 : 0);
            return -1;
        };
        // padrão pedido
        QCOMPARE(corner(QStringLiteral("TR: 4.500 ms")), 2);
        QCOMPARE(corner(QStringLiteral("TE: 85,25 ms")), 2);
        QCOMPARE(corner(QStringLiteral("Hora da série: 14:30:05")), 1);
        QCOMPARE(corner(QStringLiteral("Espaç. entre cortes: 3,3 mm")), 1);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_TAGS"))
            v.grab().save(qEnvironmentVariable("LAUDO_SHOT_TAGS") + QStringLiteral("_v.png"));

        // configurações: acrescentar pela lista, pelo número e pelo nome; canto, rótulo, ordem e textos do programa
        SettingsDialog dlg(appSettings(), nullptr, v.currentImage());
        dlg.show();
        auto* table = dlg.findChild<QTableWidget*>(QStringLiteral("tagsNaImagem"));
        auto* choice = dlg.findChild<QComboBox*>(QStringLiteral("tagEscolha"));
        auto press = [&](const char* n) { dlg.findChild<QPushButton*>(QLatin1String(n))->click(); };
        QCOMPARE(table->rowCount(), 4);
        QCOMPARE(table->item(0, 3)->text(), QStringLiteral("4.500 ms"));
        choice->setCurrentIndex(choice->findData(0x00080090u));
        press("tagAcrescentar");
        choice->setEditText(QStringLiteral("0018,0091"));
        press("tagAcrescentar");
        choice->setEditText(QStringLiteral("seriesdate"));
        press("tagAcrescentar");
        choice->setEditText(QStringLiteral("(0018,0080)"));   // repetida: só destaca
        press("tagAcrescentar");
        QCOMPARE(table->rowCount(), 7);
        QCOMPARE(table->currentRow(), 0);
        QVERIFY(choice->findText(QStringLiteral("SeriesDescription"), Qt::MatchStartsWith) >= 0);   // as do exame também estão na lista
        press("tagDescer");                          // TR depois do TE
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("RepetitionTime"));
        qobject_cast<QComboBox*>(table->cellWidget(1, 2))->setCurrentIndex(overlaytags::BottomRight);
        table->item(1, 1)->setText(QStringLiteral("Rep"));
        table->setCurrentCell(3, 0);                 // espaçamento
        press("tagRemover");
        dlg.findChild<QCheckBox*>(QStringLiteral("texto_zoom"))->setChecked(false);
        dlg.findChild<QCheckBox*>(QStringLiteral("texto_id"))->setChecked(false);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_TAGS")) {
            for (QTabWidget* tabs : dlg.findChildren<QTabWidget*>())
                tabs->setCurrentWidget(table->parentWidget());
            QTest::qWait(100);
            dlg.grab().save(qEnvironmentVariable("LAUDO_SHOT_TAGS") + QStringLiteral("_d.png"));
        }
        dlg.result().save();
        appSettings() = AppSettings::load();
        QCOMPARE(int(appSettings().overlayTags.size()), 6);
        QCOMPARE(corner(QStringLiteral("Rep: 4.500 ms")), 3);
        QCOMPARE(corner(QStringLiteral("Espaç. entre cortes: 3,3 mm")), -1);
        QCOMPARE(corner(QStringLiteral("ETL: 18")), 1);
        QCOMPARE(corner(QStringLiteral("Data da série: 03/12/2026")), 1);
        QCOMPARE(corner(QStringLiteral("Solicitante: SOLICITANTE MEDICO")), 1);
        QCOMPARE(corner(QStringLiteral("ID: 999")), -1);
        QCOMPARE(corner(QStringLiteral("CLINICA")), 1);
        for (const overlay::PlacedLine& l : v.overlayLines())
            QVERIFY(!l.text.startsWith(QStringLiteral("Zoom")));
        // dados do paciente ocultos: as técnicas ficam, as que identificam pessoas somem
        appSettings().hidePatientData = true;
        QCOMPARE(corner(QStringLiteral("Solicitante: SOLICITANTE MEDICO")), -1);
        QCOMPARE(corner(QStringLiteral("CLINICA")), -1);
        QCOMPARE(corner(QStringLiteral("ETL: 18")), 1);
        appSettings().hidePatientData = false;
        // lista vazia continua vazia ao reabrir; configuração ilegível volta ao padrão
        appSettings().overlayTags.clear();
        appSettings().save();
        QVERIFY(AppSettings::load().overlayTags.empty());
        QCOMPARE(int(overlaytags::fromJson(QStringLiteral("x")).size()), 4);
        press("textosPadrao");
        QVERIFY(dlg.result().overlayTags == overlaytags::defaults() && dlg.result().overlayHidden.isEmpty());
        appSettings() = saved;
        appSettings().save();
    }

    void settingsDialog()
    {
        AppSettings a;
        a.cacheMb = 3072;
        a.autoMammoProtocol = false;
        DicomNode pacs{QStringLiteral("PACS"), QStringLiteral("PACS"), QStringLiteral("10.0.0.5"), 104, true};
        pacs.transferSyntax = 2;
        a.nodes = {pacs};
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
        QCOMPARE(int(r.nodes.size()), 1);
        QCOMPARE(r.nodes[0].transferSyntax, 2);
        // Coluna "Formato": trocar para Explicit VR Little Endian
        auto* table = dlg.findChild<QTableWidget*>(QStringLiteral("tabelaEstacoes"));
        QVERIFY(table);
        auto* fmt = qobject_cast<QComboBox*>(table->cellWidget(0, 5));
        QVERIFY(fmt);
        QCOMPARE(fmt->currentText(), QStringLiteral("Implicit VR Little Endian"));
        fmt->setCurrentIndex(1);
        QCOMPARE(dlg.result().nodes[0].transferSyntax, 1);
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

        // --- Linhas de referência: só a imagem em análise (quadro ativo) aparece nos outros planos
        {
            emit ct->activated(ct);
            QTRY_VERIFY(ct->isActive());
            QCOMPARE(ct2->referenceLineSegments().size(), 1);   // a TC axial ativa no coronal (a RM axial não)
            QCOMPARE(ct->referenceLineSegments().size(), 0);    // o coronal não está ativo
            QCOMPARE(mr->referenceLineSegments().size(), 0);    // mesmo plano da ativa: sem linha
            emit ct2->activated(ct2);
            QTRY_VERIFY(ct2->isActive() && !ct->isActive());
            QCOMPARE(ct->referenceLineSegments().size(), 1);    // agora o coronal ativo nos axiais
            QCOMPARE(mr->referenceLineSegments().size(), 1);
            QCOMPARE(ct2->referenceLineSegments().size(), 0);
            emit ct->activated(ct);
            QTRY_VERIFY(ct->isActive());
        }

        // --- Copiar e colar medidas (Ctrl+C / Ctrl+V)
        {
            MeasurementStore::clearAll();
            emit ct->activated(ct);
            ct->setIndex(3);
            mr->setIndex(3);   // mesmo corte (mesma posição) na RM
            const ImagePtr ci = ct->currentImage();
            ct->addMeasurement(Measurement(Tool::Ellipse, {QPointF(10, 12), QPointF(30, 26)}));
            const auto& srcList = MeasurementStore::forImage(ct->currentRef()->key());
            QCOMPARE(srcList.size(), 1);
            QCOMPARE(MeasurementStore::selected(), srcList[0].seq);   // recém-criada fica selecionada
            QVERIFY(ct->hasSelectedMeasurementHere());
            w.copySelection();
            QVERIFY(MeasurementStore::clipboard());
            {   // a imagem vai junto, para colar em outros programas: nítida, sem borda laranja nem destaque verde
                const QImage im = QGuiApplication::clipboard()->image();
                QVERIFY(!im.isNull());
                const QString shot = qEnvironmentVariable("LAUDO_SHOT_COPY");
                if (!shot.isEmpty())
                    im.save(shot);
                QVERIFY(!QGuiApplication::clipboard()->mimeData()->hasText());   // só imagem: o editor não cola texto
                QVERIFY(im.width() >= ct->width() && im.width() > 1.5 * std::min(ct->width(), 1200));
                QVERIFY(std::abs(double(im.width()) / im.height() - double(ct->width()) / ct->height()) < 0.02);
                QCOMPARE(im.pixelColor(0, im.height() / 5), QColor(Qt::black));   // fora do corte: sem borda
                int green = 0, yellow = 0;
                for (int y = 0; y < im.height(); ++y)
                    for (int x = 0; x < im.width(); ++x) {
                        const QColor c = im.pixelColor(x, y);
                        green += c == QColor(120, 255, 120);
                        yellow += c == QColor(255, 235, 59);
                    }
                QCOMPARE(green, 0);
                QVERIFY(yellow > 50);
            }
            // colar na RM (mesmo referencial, mesmo plano): mesma posição do paciente
            emit mr->activated(mr);
            QVERIFY(w.pasteMeasurement());
            const auto& mrList = MeasurementStore::forImage(mr->currentRef()->key());
            QCOMPARE(mrList.size(), 1);
            QCOMPARE(mrList[0].type, Tool::Ellipse);
            QVERIFY(QLineF(mrList[0].pts[0], QPointF(10, 12)).length() < 1e-6);
            QVERIFY(!mrList[0].summary.isEmpty());
            QCOMPARE(MeasurementStore::selected(), mrList[0].seq);   // a colada fica selecionada
            // outro corte da mesma série: mesma posição em pixels
            emit ct->activated(ct);
            ct->setIndex(5);
            QVERIFY(w.pasteMeasurement());
            QCOMPARE(MeasurementStore::forImage(ct->currentRef()->key()).size(), 1);
            QVERIFY(QLineF(MeasurementStore::forImage(ct->currentRef()->key())[0].pts[1], QPointF(30, 26)).length() < 1e-6);
            // na mesma imagem: deslocada para não sobrepor
            ct->setIndex(3);
            QVERIFY(w.pasteMeasurement());
            const auto& same = MeasurementStore::forImage(ct->currentRef()->key());
            QCOMPARE(same.size(), 2);
            QVERIFY(QLineF(same[1].pts[0], QPointF(18, 20)).length() < 1e-6);
            // no coronal (outro plano): mesmo tamanho em mm
            emit ct2->activated(ct2);
            QVERIFY(w.pasteMeasurement());
            const auto& cor = MeasurementStore::forImage(ct2->currentRef()->key());
            QCOMPARE(cor.size(), 1);
            const ImagePtr co = ct2->currentImage();
            QVERIFY(std::abs(std::abs(cor[0].pts[1].x() - cor[0].pts[0].x()) * co->spacingX - 20 * ci->spacingX) < 1e-6);
            // Ctrl+C sem medida selecionada no quadro: copia a imagem
            MeasurementStore::setSelected(0);
            QVERIFY(!ct2->hasSelectedMeasurementHere());
            w.copySelection();
            QVERIFY(!QGuiApplication::clipboard()->pixmap().isNull());
            // polígono e mão livre também
            ct->addMeasurement(Measurement(Tool::Freehand, {QPointF(5, 5), QPointF(15, 6), QPointF(12, 15)}));
            emit ct->activated(ct);
            w.copySelection();
            QCOMPARE(MeasurementStore::clipboard()->m.type, Tool::Freehand);
            emit mr->activated(mr);
            QVERIFY(w.pasteMeasurement());
            QCOMPARE(MeasurementStore::forImage(mr->currentRef()->key()).last().type, Tool::Freehand);
            QCOMPARE(MeasurementStore::forImage(mr->currentRef()->key()).last().pts.size(), 3);
            MeasurementStore::clearAll();
            emit ct->activated(ct);
            ct->setIndex(0);
            mr->setIndex(0);
        }

        // --- Shift + arrastar = zoom, Ctrl + arrastar = mover (padrão; trocáveis no menu Ferramentas)
        {
            w.setTool(Tool::WindowLevel);
            QCOMPARE(w.modifierTool(Qt::ShiftModifier), Tool::Zoom);
            QCOMPARE(w.modifierTool(Qt::ControlModifier), Tool::Pan);
            ct->setViewState(1.0, QPointF());
            const double wc = ct->windowCenter(), ww = ct->windowWidth();
            const QPoint c = ct->rect().center();
            QTest::qWait(QApplication::doubleClickInterval() + 50);   // não vira duplo clique
            QTest::mousePress(ct, Qt::LeftButton, Qt::ShiftModifier, c);
            QTest::mouseMove(ct, c - QPoint(0, 60));
            QTest::mouseRelease(ct, Qt::LeftButton, Qt::ShiftModifier, c - QPoint(0, 60));
            QVERIFY2(ct->zoom() > 1.2, qPrintable(QString::number(ct->zoom())));
            QCOMPARE(ct->windowCenter(), wc);
            QCOMPARE(ct->windowWidth(), ww);
            const QPointF pan0 = ct->pan();
            QTest::qWait(QApplication::doubleClickInterval() + 50);
            QTest::mousePress(ct, Qt::LeftButton, Qt::ControlModifier, c);
            QTest::mouseMove(ct, c + QPoint(40, 25));
            QTest::mouseRelease(ct, Qt::LeftButton, Qt::ControlModifier, c + QPoint(40, 25));
            QVERIFY(QLineF(ct->pan(), pan0 + QPointF(40, 25)).length() < 1.5);
            QCOMPARE(ct->windowCenter(), wc);
            // trocar: Shift + arrastar volta a ser janela/nível (e fica gravado)
            w.setModifierTool(Qt::ShiftModifier, Tool::WindowLevel);
            QCOMPARE(AppSettings::load().shiftDragTool, int(Tool::WindowLevel));
            auto* shiftWl = w.findChild<QAction*>(QStringLiteral("shift_janela"));
            QVERIFY(shiftWl && shiftWl->isChecked());
            const double z = ct->zoom();
            QTest::qWait(QApplication::doubleClickInterval() + 50);
            QTest::mousePress(ct, Qt::LeftButton, Qt::ShiftModifier, c);
            QTest::mouseMove(ct, c + QPoint(50, 0));
            QTest::mouseRelease(ct, Qt::LeftButton, Qt::ShiftModifier, c + QPoint(50, 0));
            QCOMPARE(ct->zoom(), z);
            QVERIFY(ct->windowWidth() != ww || ct->windowCenter() != wc);
            w.setModifierTool(Qt::ShiftModifier, Tool::Zoom);
            ct->setViewState(1.0, QPointF());
            ct->resetWindow();
        }

        // --- Zoom sincronizado só entre séries do mesmo plano: a RM axial acompanha a TC axial; a TC coronal não
        QCOMPARE(orient::dominantPlane(ct->currentImage()->rowDir, ct->currentImage()->colDir), 0);
        QCOMPARE(orient::dominantPlane(ct2->currentImage()->rowDir, ct2->currentImage()->colDir), 1);
        const double ct2Zoom = ct2->zoom();
        w.setSyncZoom(true);
        ct->setViewState(2.0, QPointF(12, -6));
        QCOMPARE(mr->zoom(), 2.0);
        QCOMPARE(ct2->zoom(), ct2Zoom);
        // zoom no coronal não mexe nos axiais
        ct2->setViewState(1.6, QPointF());
        QCOMPARE(ct->zoom(), 2.0);
        QCOMPARE(mr->zoom(), 2.0);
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

    // Alças de ajuste (elipse e distância) e círculo perfeito com Shift
    void measurementHandles()
    {
        // funções puras, com pixel anisotrópico (0,5 × 1,0 mm)
        LoadedImage img;
        img.hasSpacing = true;
        img.spacingX = 0.5;
        img.spacingY = 1.0;
        const QPointF sq = measure::squareCorner(QPointF(10, 10), QPointF(30, 14), img);   // 10 × 4 mm → 10 × 10
        QCOMPARE(sq, QPointF(30, 20));
        QCOMPARE(measure::squareCorner(QPointF(10, 10), QPointF(4, 2), img), QPointF(-6, 2));  // 3 × 8 mm → 8 × 8 (16 px em x)
        Measurement e;
        e.type = Tool::Ellipse;
        e.pts = {QPointF(10, 10), QPointF(30, 20)};
        auto h = measure::handles(e);
        QCOMPARE(h.size(), 5);
        QCOMPARE(h[1], QPointF(30, 15));
        QCOMPARE(h[4], QPointF(20, 15));
        measure::moveHandle(e, 1, QPointF(40, 15), img);            // borda direita: mais largo
        QCOMPARE(e.pts[1], QPointF(40, 20));
        measure::moveHandle(e, 4, QPointF(30, 25), img);            // centro: move tudo
        QCOMPARE(e.pts[0], QPointF(15, 20));
        QCOMPARE(e.pts[1], QPointF(45, 30));
        measure::moveHandle(e, 3, QPointF(30, 33), img, true);      // Shift: círculo de raio 8 mm em torno do centro
        QCOMPARE(e.pts[0], QPointF(14, 17));
        QCOMPARE(e.pts[1], QPointF(46, 33));
        measure::refresh(e, img);
        QVERIFY2(e.summary.join(' ').contains(QStringLiteral("Ø 16")), qPrintable(e.summary.join(' ')));
        Measurement l;
        l.type = Tool::Length;
        l.pts = {QPointF(0, 0), QPointF(10, 0)};
        QCOMPARE(measure::handles(l).size(), 3);
        measure::moveHandle(l, 2, QPointF(15, 7), img);             // meio: translada
        QCOMPARE(l.pts[0], QPointF(10, 7));
        QCOMPARE(l.pts[1], QPointF(20, 7));

        // na tela
        appSettings().autoViewProtocol = false;
        MainWindow w;
        w.resize(900, 800);
        w.setLayoutGrid(1, 1);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));
        Viewport* v = w.visibleViewports().value(0);
        QVERIFY(v && v->currentRef());
        const QString key = v->currentRef()->key();
        MeasurementStore::forImage(key).clear();

        w.setTool(Tool::Ellipse);
        dragShift(v, QPointF(10, 10), QPointF(30, 18), true);       // Shift: círculo
        auto& list = MeasurementStore::forImage(key);
        QCOMPARE(list.size(), 1);
        QRectF r = QRectF(list[0].pts[0], list[0].pts[1]).normalized();
        QVERIFY2(std::abs(r.width() - r.height()) < 0.01, qPrintable(QStringLiteral("%1 × %2").arg(r.width()).arg(r.height())));
        QVERIFY(std::abs(r.width() - 20) < 0.6);
        QVERIFY(list[0].summary.join(' ').contains(QStringLiteral("Ø")));

        // borda direita sem Shift: fica elipse mais larga
        drag(v, QPointF(r.right(), r.center().y()), QPointF(r.right() + 10, r.center().y()));
        r = QRectF(list[0].pts[0], list[0].pts[1]).normalized();
        QVERIFY(r.width() > r.height() + 8);
        QVERIFY(!list[0].summary.join(' ').contains(QStringLiteral("Ø")));
        // borda de cima com Shift: volta a ser círculo
        dragShift(v, QPointF(r.center().x(), r.top()), QPointF(r.center().x(), r.top() - 4), true);
        r = QRectF(list[0].pts[0], list[0].pts[1]).normalized();
        QVERIFY(std::abs(r.width() - r.height()) < 0.01);
        // centro: move sem mudar o tamanho
        const QSizeF size = r.size();
        const QPointF c0 = r.center();
        drag(v, c0, c0 + QPointF(8, 6));
        r = QRectF(list[0].pts[0], list[0].pts[1]).normalized();
        QVERIFY(std::abs(r.width() - size.width()) < 0.01 && std::abs(r.height() - size.height()) < 0.01);
        QVERIFY(QLineF(r.center(), c0 + QPointF(8, 6)).length() < 1.5);
        QCOMPARE(list.size(), 1);

        // distância: arrastar o meio move a régua inteira
        w.setTool(Tool::Length);
        drag(v, QPointF(10, 55), QPointF(40, 55));
        QCOMPARE(list.size(), 2);
        const double len = QLineF(list[1].pts[0], list[1].pts[1]).length();
        drag(v, QPointF(25, 55), QPointF(25, 45));
        QCOMPARE(list.size(), 2);
        QVERIFY(std::abs(QLineF(list[1].pts[0], list[1].pts[1]).length() - len) < 0.01);
        QVERIFY(std::abs(list[1].pts[0].y() - 45) < 1.5);
        MeasurementStore::forImage(key).clear();
    }

    // ROI à mão livre e rótulo da medida arrastável
    void freehandAndLabel()
    {
        appSettings().autoViewProtocol = false;
        MainWindow w;
        w.resize(900, 800);
        w.setLayoutGrid(1, 1);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));
        Viewport* v = w.visibleViewports().value(0);
        QVERIFY(v && v->currentRef());
        const QString key = v->currentRef()->key();
        auto& list = MeasurementStore::forImage(key);
        list.clear();

        // mão livre: arrastar desenha um contorno fechado (aqui um quadrado de 20 px = 10 mm de lado)
        w.setTool(Tool::Freehand);
        const QTransform t = v->imageToScreen();
        const QVector<QPointF> path = {QPointF(20, 20), QPointF(30, 20), QPointF(40, 20), QPointF(40, 30), QPointF(40, 40),
                                       QPointF(30, 40), QPointF(20, 40), QPointF(20, 30), QPointF(20, 21)};
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, t.map(path[0]).toPoint());
        for (const QPointF& q : path.mid(1))
            moveWith(v, t.map(q).toPoint(), Qt::NoModifier);
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, t.map(path.last()).toPoint());
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].type, Tool::Freehand);
        QVERIFY(list[0].pts.size() >= 8);
        const QString text = list[0].summary.join(' ');
        QVERIFY2(text.contains(QStringLiteral("Área")) && text.contains(QStringLiteral("Média")), qPrintable(text));
        const measure::RoiStats st = measure::roiStats(list[0], *v->currentImage());
        QVERIFY2(std::abs(st.areaMm2 - 100) < 15, qPrintable(QString::number(st.areaMm2)));   // ~10 × 10 mm
        // arrastar o centro move o contorno inteiro
        const QPointF c0 = QPolygonF(list[0].pts).boundingRect().center();
        drag(v, c0, c0 + QPointF(5, 0));
        QVERIFY(std::abs(QPolygonF(list[0].pts).boundingRect().center().x() - c0.x() - 5) < 1);
        // gravado e lido de novo
        const auto back = measure::fromJson(measure::toJson({list[0]}));
        QCOMPARE(back.size(), 1);
        QCOMPARE(back[0].type, Tool::Freehand);

        // rótulo: arrastar o quadro de texto muda só a posição do rótulo
        list.clear();
        w.setTool(Tool::Length);
        drag(v, QPointF(10, 50), QPointF(30, 50));
        QCOMPARE(list.size(), 1);
        const QVector<QPointF> pts = list[0].pts;
        v->repaint();
        const QPoint label = v->imageToScreen().map(pts[1]).toPoint() + QPoint(14, -2);
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, label);
        moveWith(v, label + QPoint(30, 20), Qt::NoModifier);
        moveWith(v, label + QPoint(60, 40), Qt::NoModifier);
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, label + QPoint(60, 40));
        QCOMPARE(list.size(), 1);                // não criou outra medida
        QCOMPARE(list[0].pts, pts);              // a medida não mudou
        QVERIFY2(list[0].labelOffset.x() > 5 && list[0].labelOffset.y() > 3,
                 qPrintable(QStringLiteral("%1 %2").arg(list[0].labelOffset.x()).arg(list[0].labelOffset.y())));
        QCOMPARE(measure::fromJson(measure::toJson({list[0]}))[0].labelOffset, list[0].labelOffset);
        // duplo clique no rótulo: volta ao lugar padrão
        v->repaint();
        QTest::mouseDClick(v, Qt::LeftButton, Qt::NoModifier, label + QPoint(60, 40));
        QVERIFY(list[0].labelOffset.isNull());
        list.clear();
    }

    void guidedFormulas()
    {
        QVERIFY(std::abs(guided::hazlingerVolume(5) - 642.6) < 0.1);
        QVERIFY(std::abs(guided::hazlingerVolume(1) - 67.18) < 0.01);
        QCOMPARE(qRound(guided::nascet(2, 8)), 75);
        QCOMPARE(qRound(guided::ecst(2, 10)), 80);
        QCOMPARE(guided::nascet(9, 8), 0.0);
        QCOMPARE(guided::calyxGroup(90, 100, 0), 2);
        QCOMPARE(guided::calyxGroup(50, 100, 0), 1);
        QCOMPARE(guided::calyxGroup(10, 0, 100), 0);   // polos trocados
        QCOMPARE(guided::ribLabel(false, 7), QStringLiteral("E7"));
        // TA-GT: só conta a distância ao longo da linha condilar (e no plano dela)
        guided::Point a, b, g, t;
        a.world = Vec3(0, 0, 0);
        b.world = Vec3(100, 0, 3);   // linha um pouco fora do plano
        a.normal = b.normal = Vec3(0, 0, 1);
        g.world = Vec3(40, -30, 0);
        t.world = Vec3(58, -10, -40);
        QVERIFY(std::abs(guided::taGtDistance(a, b, g, t) - 18) < 1e-9);

        QVector<guided::Mark> m(1);
        m[0].done = true;
        m[0].a.world = Vec3(0, 0, 0);
        m[0].b.world = Vec3(50, 0, 0);
        m[0].a.normal = Vec3(0, 0, 1);
        guided::Options o;
        o.side = guided::Side::Right;
        const guided::Result r = guided::compute(guided::Kind::PleuralEffusion, m, o);
        QVERIFY2(r.text.contains(QStringLiteral("Derrame pleural direito")) && r.text.contains(QStringLiteral("5,0 cm"))
                     && r.text.contains(QStringLiteral("640 mL")),
                 qPrintable(r.text));
        QVERIFY(r.details.join(' ').contains(QStringLiteral("10.5507/bp.2012.042")));
        // carótida: sem o bulbo (pulado) dá só o NASCET; com o bulbo, os dois
        QVector<guided::Mark> c(3);
        c[0].done = c[1].done = true;
        c[0].b.world = Vec3(1.5, 0, 0);
        c[1].b.world = Vec3(6, 0, 0);
        c[2].skipped = true;
        o.side = guided::Side::Left;
        QString ct = guided::compute(guided::Kind::Carotid, c, o).text;
        QVERIFY2(ct.contains(QStringLiteral("interna esquerda")) && ct.contains(QStringLiteral("75%")) && !ct.contains("ECST")
                     && ct.contains(QStringLiteral("igual ou superior a 70%")),
                 qPrintable(ct));
        c[2].skipped = false;
        c[2].done = true;
        c[2].b.world = Vec3(10, 0, 0);
        ct = guided::compute(guided::Kind::Carotid, c, o).text;
        QVERIFY2(ct.contains(QStringLiteral("85% pelo critério ECST")), qPrintable(ct));
        // cálculo renal com os polos: grupamento pela altura
        QVector<guided::Mark> k(3);
        for (auto& x : k)
            x.done = true;
        k[0].a.world = Vec3(60, 0, -40);
        k[0].b.world = Vec3(66, 0, -40);
        k[0].hasDensity = true;
        k[0].huMean = 950;
        k[0].huMax = 1210;
        k[1].a.world = Vec3(60, 0, 40);
        k[2].a.world = Vec3(60, 0, -60);
        guided::Options ok;
        ok.side = guided::Side::Left;
        const QString kt = guided::compute(guided::Kind::RenalStone, k, ok).text;
        QCOMPARE(kt, QStringLiteral("Cálculo no grupamento calicinal inferior do rim esquerdo, medindo 6,0 mm, com densidade média "
                                    "de 950 UH (máxima de 1.210 UH)."));
    }

    void vertebralHeight()
    {
        QCOMPARE(qRound(guided::heightLoss(15, 25)), 40);
        QCOMPARE(guided::heightLoss(26, 25), 0.0);
        QCOMPARE(guided::genantGrade(19.4), 0);
        QCOMPARE(guided::genantGrade(20), 1);
        QCOMPARE(guided::genantGrade(25), 1);
        QCOMPARE(guided::genantGrade(26), 2);
        QCOMPARE(guided::genantGrade(40), 2);
        QCOMPARE(guided::genantGrade(41), 3);
        auto line = [](double mm) {
            guided::Mark k;
            k.done = true;
            k.a.normal = k.b.normal = Vec3(1, 0, 0);   // sagital
            k.b.world = Vec3(0, 0, mm);
            return k;
        };
        guided::Mark skipped;
        skipped.skipped = true;
        guided::Options o;
        const auto kind = guided::Kind::VertebralHeight;
        QVERIFY(guided::compute(kind, {line(12)}, o).text.isEmpty());                 // sem referência
        QVERIFY(guided::compute(kind, {line(12), skipped, skipped, skipped}, o).text.isEmpty());
        o.level = QStringLiteral("L1");
        guided::Result r = guided::compute(kind, {line(12), line(24), line(26), line(20)}, o);
        QCOMPARE(qRound(r.percent), 52);                                             // média das vizinhas = 25
        QCOMPARE(r.text, QStringLiteral("Redução acentuada da altura do corpo vertebral de L1, de cerca de 52% (menor altura de "
                                        "12,0 mm; referência de 25,0 mm, média das vértebras adjacentes), grau 3 de Genant."));
        QVERIFY(r.details.join(' ').contains(QStringLiteral("(20,0 mm): 40%")));      // e em relação ao muro posterior
        QVERIFY(!r.details.join(' ').contains(QStringLiteral("Atenção")));
        r = guided::compute(kind, {line(18), skipped, line(24)}, o);                  // só a inferior
        QVERIFY2(r.text.contains(QStringLiteral("Redução leve")) && r.text.contains(QStringLiteral("adjacente inferior")), qPrintable(r.text));
        r = guided::compute(kind, {line(14), skipped, skipped, line(20)}, o);         // só o muro posterior
        QVERIFY2(r.text.contains(QStringLiteral("30%")) && r.text.contains(QStringLiteral("altura posterior")), qPrintable(r.text));
        r = guided::compute(kind, {line(23), line(25)}, o);
        QVERIFY2(r.text.contains(QStringLiteral("sem redução significativa")), qPrintable(r.text));
        guided::Mark axial = line(12);
        axial.a.normal = Vec3(0, 0, 1);
        QVERIFY(guided::compute(kind, {axial, line(24)}, o).details.join(' ').contains(QStringLiteral("não no axial")));
    }

    void guidedDialog()
    {
        appSettings().autoViewProtocol = false;
        MainWindow w;
        w.resize(900, 800);
        w.setLayoutGrid(1, 1);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));
        Viewport* v = w.visibleViewports().value(0);
        QVERIFY(v && v->currentRef());
        const QString key = v->currentRef()->key();
        auto& list = MeasurementStore::forImage(key);
        list.clear();

        auto* act = w.findChild<QAction*>(QStringLiteral("guiada_calculo_renal"));
        QVERIFY(act);
        act->trigger();
        GuidedMeasureDialog* d = w.guidedDialog();
        QVERIFY(d && d->isVisible());
        // a linha do cálculo é desenhada pelo gancho, sem criar medida comum
        drag(v, QPointF(10, 30), QPointF(20, 30));
        QCOMPARE(list.size(), 0);
        QCOMPARE(d->marks().size(), 1);
        QVERIFY(std::abs(d->marks()[0].lengthMm() - 5) < 0.6);
        QVERIFY(d->marks()[0].hasDensity);
        QVERIFY(d->resultText().isEmpty());   // faltam os polos (ou pular)
        d->skip();
        d->skip();
        QString text = d->resultText();
        QVERIFY2(text.startsWith(QStringLiteral("Cálculo no rim direito, medindo 5")) && text.contains(QStringLiteral("UH")),
                 qPrintable(text));
        v->repaint();   // desenho do gancho não falha

        // costelas: cada clique é o arco seguinte
        w.findChild<QAction*>(QStringLiteral("guiada_costelas"))->trigger();
        QCOMPARE(d->kind(), guided::Kind::Ribs);
        d->setSide(guided::Side::Left);
        d->setRibStart(3);
        const QTransform t = v->imageToScreen();
        for (int i = 0; i < 3; ++i)
            QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, t.map(QPointF(40, 10 + i * 10)).toPoint());
        QCOMPARE(d->marks().size(), 3);
        QCOMPARE(d->marks()[2].label, QStringLiteral("E5"));
        QVERIFY2(d->resultText().contains(QStringLiteral("à esquerda, 3º ao 5º arco")), qPrintable(d->resultText()));
        d->undo();
        QCOMPARE(d->marks().size(), 2);

        // derrame pleural: 20 px = 10 mm → b = 1 cm → ~67 mL
        w.findChild<QAction*>(QStringLiteral("guiada_derrame_pleural"))->trigger();
        d->setSide(guided::Side::Auto);
        drag(v, QPointF(10, 40), QPointF(30, 40));
        QVERIFY2(d->resultText().contains(QStringLiteral("cerca de 70 mL")), qPrintable(d->resultText()));

        // TA-GT no mesmo corte: linha horizontal, GT e TA a 10 px (5 mm) na direção da linha
        w.findChild<QAction*>(QStringLiteral("guiada_tagt"))->trigger();
        drag(v, QPointF(10, 50), QPointF(50, 50));
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, t.map(QPointF(30, 20)).toPoint());
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, t.map(QPointF(40, 25)).toPoint());
        QVERIFY2(d->resultText().contains(QStringLiteral("(TA-GT) de 5")), qPrintable(d->resultText()));

        // colapso vertebral: 5 mm contra 10 mm → 50%; a vértebra vem do contador ou da lista
        w.findChild<QAction*>(QStringLiteral("guiada_colapso_vertebral"))->trigger();
        QCOMPARE(d->kind(), guided::Kind::VertebralHeight);
        auto* level = d->findChild<QComboBox*>(QStringLiteral("nivelVertebral"));
        QVERIFY(level && level->isVisible());
        drag(v, QPointF(20, 20), QPointF(20, 30));
        QVERIFY(d->resultText().isEmpty());
        drag(v, QPointF(30, 10), QPointF(30, 30));
        QVERIFY2(d->resultText().contains(QStringLiteral("corpo vertebral, de cerca de")), qPrintable(d->resultText()));
        QVERIFY(std::abs(d->result().percent - 50) < 4);
        Vec3 mid;
        QVERIFY(v->worldAt(t.map(QPointF(20, 25)).toPoint(), mid));
        vertebra::addNamed(v->study()->studyUid, mid, QStringLiteral("T12"));
        QVERIFY2(d->resultText().contains(QStringLiteral("corpo vertebral de T12")), qPrintable(d->resultText()));
        d->setLevel(QStringLiteral("L2"));
        QVERIFY(d->resultText().contains(QStringLiteral("corpo vertebral de L2")));
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_VERT");
        if (!shot.isEmpty()) {
            v->grab().save(shot + QStringLiteral("_v.png"));
            d->grab().save(shot + QStringLiteral("_d.png"));
            w.findChild<QAction*>(QStringLiteral("guiada_colapso_vertebral"))->icon().pixmap(96, 96).save(shot + QStringLiteral("_i.png"));
        }
        d->skip();
        d->skip();
        vertebra::clear();
        w.findChild<QAction*>(QStringLiteral("guiada_tagt"))->trigger();
        QVERIFY(!level->isVisible());
        drag(v, QPointF(10, 50), QPointF(50, 50));
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, t.map(QPointF(30, 20)).toPoint());
        QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, t.map(QPointF(40, 25)).toPoint());
        // terminado: o botão esquerdo volta à ferramenta normal
        w.setTool(Tool::Length);
        drag(v, QPointF(10, 10), QPointF(30, 10));
        QCOMPARE(list.size(), 1);
        list.clear();
        d->close();
    }

    void headAlignPhantom()
    {
        const HeadPhantom ph(9, -6, 12, Vec3(6, -8, 15));
        const auto r = headalign::align([&ph](const Vec3& p, bool* in) { *in = true; return ph.hu(p); }, Vec3(-130, -130, -110),
                                        Vec3(130, 130, 130));
        QVERIFY2(r.ok, qPrintable(r.error));
        auto deg = [](const Vec3& a, const Vec3& b) { return std::acos(std::clamp(a.normalized().dot(b.normalized()), -1.0, 1.0)) * 57.2958; };
        QVERIFY2(deg(r.left, ph.ax) < 2, qPrintable(QString::number(deg(r.left, ph.ax))));
        QVERIFY2(deg(r.posterior, ph.ay) < 4, qPrintable(QString::number(deg(r.posterior, ph.ay))));
        QVERIFY(deg(r.superior, ph.az) < 4);
        QVERIFY(std::abs((r.center - ph.c).dot(ph.ax)) < 2);   // o centro está no plano médio
        QVERIFY(r.symmetry > 0.8);
        // sem crânio: erro claro
        const auto bad = headalign::align([](const Vec3&, bool* in) { *in = true; return -1000.f; }, Vec3(-50, -50, -50), Vec3(50, 50, 50));
        QVERIFY(!bad.ok && !bad.error.isEmpty());
    }

    void headAlignUi()
    {
        QTemporaryDir dir;
        const HeadPhantom ph(8, 5, -10, Vec3(0, 0, 0));
        for (int i = 0; i < 50; ++i) {
            TestImage t;
            t.seriesUid = "1.2.826.0.1.99.31.1";
            t.studyUid = "1.2.826.0.1.99.31";
            t.description = "Cranio axial";
            t.frameOfRef = "1.2.826.0.1.99.31.9";
            t.instanceNumber = i + 1;
            t.orientation = "1\\0\\0\\0\\1\\0";
            const double z = 100 - i * 4.0;
            t.position = "-120\\-120\\" + QByteArray::number(z);
            t.pixelSpacing = "2.5\\2.5";
            t.rows = t.cols = 96;
            t.pixel = [&ph, z](int x, int y) { return Uint16(ph.hu(Vec3(-120 + x * 2.5, -120 + y * 2.5, z)) + 1024); };
            t.extra = [](DcmDataset* ds) {
                ds->putAndInsertString(DCM_RescaleIntercept, "-1024");
                ds->putAndInsertString(DCM_RescaleSlope, "1");
            };
            QVERIFY(writeTestImage(dir.filePath(QStringLiteral("h%1.dcm").arg(i)), t));
        }
        appSettings().autoViewProtocol = false;
        appSettings().mprSeparateWindow = true;   // mesmo assim não abre a janela do MPR
        MainWindow w;
        w.resize(1200, 600);
        w.setLayoutGrid(1, 2);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(spy.wait(20000));
        const auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 2);
        const StudyPtr st = w.studies().front();
        const SeriesPtr src = st->series.front();
        vps[1]->setSeries(st, src, 5);
        w.setTool(Tool::WindowLevel);
        w.setSync(false);
        vps[0]->setIndex(20);
        vps[0]->setWindow(35, 90);
        const double z = vps[0]->currentRef()->position.z;
        const int windows = MainWindow::windows().size();
        auto* act = w.findChild<QAction*>(QStringLiteral("alinhar_cranio"));
        QVERIFY(act);
        QSignalSpy done(&w, &MainWindow::headAligned);
        act->trigger();
        QVERIFY(done.wait(30000));
        QVERIFY2(done.at(0).at(0).toBool(), qPrintable(done.at(0).at(1).toString()));
        // no próprio quadro: nem janela nova, nem outro layout, nem outra ferramenta; o quadro ao lado não muda
        QCOMPARE(MainWindow::windows().size(), windows);
        QCOMPARE(w.visibleViewports().size(), 2);
        QCOMPARE(w.activeViewport(), vps[0]);
        QCOMPARE(w.buttonTool(Qt::LeftButton), Tool::WindowLevel);
        QCOMPARE(vps[1]->series(), src);
        QCOMPARE(vps[1]->index(), 5);
        mpr::Spec spec;
        QVERIFY(mpr::parseSeries(vps[0]->series(), &spec));
        QVERIFY(mpr::isOblique(spec.plane));
        Vec3 u, v;
        QVERIFY(mpr::planeAxes(spec.plane, &u, &v));
        // axial alinhado: direita da imagem = esquerda do crânio, baixo = posterior
        QVERIFY2(u.dot(ph.ax) > 0.99, qPrintable(QString::number(u.dot(ph.ax))));
        QVERIFY(v.dot(ph.ay) > 0.98);
        QCOMPARE(vps[0]->windowCenter(), 35.0);
        // mesmo nível: o plano novo cruza o eixo do crânio perto do corte que estava na tela
        const Vec3 n = u.cross(v);
        const Vec3 o = vps[0]->currentRef()->position;
        const double t = (o - ph.c).dot(n);
        QVERIFY2(std::abs((ph.c + n * t).z - z) < 6, qPrintable(QString::number((ph.c + n * t).z) + " / " + QString::number(z)));

        // quadro com o coronal: vira coronal alinhado, com a mesma espessura
        vps[1]->setSeries(st, mpr::makeSeries(spec.volumeId, mpr::Plane::Coronal, mpr::Mode::Average, 5), 40);
        QTest::mouseClick(vps[1], Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        QSignalSpy again(&w, &MainWindow::headAligned);
        act->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(again.count(), 1, 30000);
        QVERIFY(again.at(0).at(0).toBool());
        QVERIFY(mpr::parseSeries(vps[1]->series(), &spec));
        QCOMPARE(spec.thickness, 5.0);
        QVERIFY(mpr::planeAxes(spec.plane, &u, &v));
        QVERIFY(u.dot(ph.ax) > 0.99);
        QVERIFY(v.dot(ph.az) < -0.98);
    }

    // Rolagem sincronizada sem travar: cada quadro pré-carrega a própria série e os que acompanham leem em segundo
    // plano o que ainda não estiver na memória
    void syncScrollDeferred()
    {
        appSettings().autoViewProtocol = false;
        MainWindow w;
        w.resize(1200, 600);
        w.setLayoutGrid(1, 3);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));
        const auto vps = w.visibleViewports();
        Viewport* ct = vps[0];
        Viewport* mr = vps[1];
        QCOMPARE(mr->series()->modality, QStringLiteral("MR"));

        // pré-carregamento por quadro: o pedido de um não cancela o do outro
        ImageCache& cache = ImageCache::instance();
        cache.clear();
        int owners[2];
        cache.prefetch(ct->series(), 0, &owners[0]);
        cache.prefetch(mr->series(), 9, &owners[1]);
        auto allCached = [&](const SeriesPtr& s) {
            for (const ImageRef& r : s->images)
                if (!cache.contains(r.filePath))
                    return false;
            return true;
        };
        QTRY_VERIFY_WITH_TIMEOUT(allCached(ct->series()) && allCached(mr->series()), 10000);
        // um pedido novo do mesmo dono substitui o anterior; cancelar não apaga o que já foi lido
        cache.cancelPrefetch(&owners[0]);
        cache.cancelPrefetch(&owners[1]);
        QVERIFY(cache.peek(ct->series()->images[3]));

        // quadro que acompanha: imagem fora da memória é lida em segundo plano
        w.setSync(true);
        ct->setIndex(0);
        QTRY_VERIFY(!mr->loadPending());
        cache.clear();
        ct->setIndex(7);
        QCOMPARE(ct->index(), 7);
        QCOMPARE(mr->index(), 7);                    // o índice muda na hora
        QTRY_VERIFY_WITH_TIMEOUT(!mr->loadPending(), 10000);
        Vec3 o, n;
        QVERIFY(mr->planeInfo(o, n));
        QVERIFY((o - mr->currentRef()->position).length() < 1e-6);   // e a imagem exibida é a do índice novo
        // vários passos rápidos: termina na última posição
        for (int i = 6; i >= 1; --i) {
            cache.clear();
            ct->setIndex(i);
        }
        QTRY_VERIFY_WITH_TIMEOUT(!mr->loadPending(), 10000);
        QCOMPARE(mr->index(), 1);
        QVERIFY(mr->planeInfo(o, n));
        QVERIFY((o - mr->currentRef()->position).length() < 1e-6);
        w.setSync(false);
    }

    // Trocar quadros arrastando pelo canto superior esquerdo
    void swapPanes()
    {
        appSettings().autoViewProtocol = false;
        MainWindow w;
        w.resize(1200, 600);
        w.setLayoutGrid(1, 3);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));
        w.setSync(false);
        w.setTool(Tool::WindowLevel);
        Viewport *a = w.visibleViewports()[0], *b = w.visibleViewports()[1], *c = w.visibleViewports()[2];
        QTRY_VERIFY(a->currentImage() && b->currentImage());
        a->setIndex(4);
        a->setWindow(77, 333);
        a->setViewState(2.0, QPointF(10, 5));
        const int xa = a->x(), xb = b->x();
        QVERIFY(xa < xb);
        auto move = [](Viewport* v, const QPoint& global, Qt::MouseButtons buttons, Qt::KeyboardModifiers mod = Qt::NoModifier) {
            QMouseEvent e(QEvent::MouseMove, v->mapFromGlobal(QPointF(global)), QPointF(global), Qt::NoButton, buttons, mod);
            QApplication::sendEvent(v, &e);
        };
        auto send = [](Viewport* v, QEvent::Type t, const QPoint& global, Qt::KeyboardModifiers mod = Qt::NoModifier) {
            QMouseEvent e(t, v->mapFromGlobal(QPointF(global)), QPointF(global), Qt::LeftButton,
                          t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, mod);
            QApplication::sendEvent(v, &e);
        };
        // o cursor muda perto do canto e volta ao sair
        const QPoint corner(12, 12);
        QVERIFY(a->inSwapCorner(corner) && !a->inSwapCorner(QPoint(80, 80)) && !a->inSwapCorner(QPoint(a->width() - 5, 5)));
        move(a, a->mapToGlobal(QPoint(150, 150)), Qt::NoButton);
        const QImage normal = a->cursor().pixmap().toImage();
        move(a, a->mapToGlobal(corner), Qt::NoButton);
        QVERIFY(a->cursor().pixmap().toImage() != normal);
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_SWAP");
        if (!shot.isEmpty())
            w.grab().save(shot + QStringLiteral("_canto.png"));
        move(a, a->mapToGlobal(QPoint(150, 150)), Qt::NoButton);
        QCOMPARE(a->cursor().pixmap().toImage(), normal);

        // arrastar até o outro quadro
        const QPoint target = b->mapToGlobal(b->rect().center());
        send(a, QEvent::MouseButtonPress, a->mapToGlobal(corner));
        move(a, target, Qt::LeftButton);
        QVERIFY(a->isSwapping() && b->isSwapTarget() && !c->isSwapTarget());
        if (!shot.isEmpty())
            w.grab().save(shot + QStringLiteral("_arrasto.png"));
        send(a, QEvent::MouseButtonRelease, target);
        QVERIFY(!a->isSwapping() && !b->isSwapTarget());
        QTRY_COMPARE(a->x(), xb);
        QCOMPARE(b->x(), xa);
        QCOMPARE(w.visibleViewports()[0], b);
        QCOMPARE(w.visibleViewports()[1], a);
        QCOMPARE(w.activeViewport(), a);
        QCOMPARE(a->index(), 4);
        QCOMPARE(a->windowCenter(), 77.0);     // o arrasto não mexeu na janela, e tudo foi junto
        QCOMPARE(a->zoom(), 2.0);
        // a ordem nova vale ao mudar a grade
        w.setLayoutGrid(1, 2);
        QCOMPARE(w.visibleViewports()[0], b);
        w.setLayoutGrid(1, 3);
        QTRY_COMPARE(a->x(), xb);

        // Esc desiste; soltar no próprio quadro, clicar sem arrastar e Shift não trocam
        send(a, QEvent::MouseButtonPress, a->mapToGlobal(corner));
        move(a, b->mapToGlobal(b->rect().center()), Qt::LeftButton);
        QTest::keyClick(a, Qt::Key_Escape);
        QVERIFY(!a->isSwapping() && !b->isSwapTarget());
        send(a, QEvent::MouseButtonRelease, b->mapToGlobal(b->rect().center()));
        send(a, QEvent::MouseButtonPress, a->mapToGlobal(corner));
        move(a, a->mapToGlobal(a->rect().center()), Qt::LeftButton);
        send(a, QEvent::MouseButtonRelease, a->mapToGlobal(a->rect().center()));
        send(a, QEvent::MouseButtonPress, a->mapToGlobal(corner));
        send(a, QEvent::MouseButtonRelease, a->mapToGlobal(corner));
        QCOMPARE(w.visibleViewports()[1], a);
        QCOMPARE(a->windowCenter(), 77.0);
        send(a, QEvent::MouseButtonPress, a->mapToGlobal(corner), Qt::ShiftModifier);
        move(a, b->mapToGlobal(b->rect().center()), Qt::LeftButton, Qt::ShiftModifier);
        QVERIFY(!a->isSwapping());
        send(a, QEvent::MouseButtonRelease, b->mapToGlobal(b->rect().center()), Qt::ShiftModifier);
        // fora do canto a ferramenta segue normal
        a->setWindow(77, 333);
        send(a, QEvent::MouseButtonPress, a->mapToGlobal(QPoint(150, 150)));
        move(a, a->mapToGlobal(QPoint(150, 190)), Qt::LeftButton);
        send(a, QEvent::MouseButtonRelease, a->mapToGlobal(QPoint(150, 190)));
        QVERIFY(a->windowCenter() != 77.0);
        QCOMPARE(w.visibleViewports()[1], a);

        // com um quadro vazio e entre janelas (troca o conteúdo)
        a->setWindow(77, 333);
        const QString sa = a->series()->seriesUid;
        MainWindow* w2 = w.openNewWindow();
        QVERIFY(QTest::qWaitForWindowExposed(w2));
        Viewport* o = w2->visibleViewports()[0];
        QTRY_VERIFY(!o->series() || o->currentImage());
        const QString so = o->series() ? o->series()->seriesUid : QString();
        a->setViewState(2.0, QPointF(10, 5));
        QVERIFY(w.swapViewports(a, o));
        QCOMPARE(o->series()->seriesUid, sa);
        QCOMPARE(o->index(), 4);
        QCOMPARE(o->windowCenter(), 77.0);
        QCOMPARE(o->zoom(), 2.0);
        QCOMPARE(a->series() ? a->series()->seriesUid : QString(), so);
        QVERIFY(w.swapViewports(a, o));
        QCOMPARE(a->series()->seriesUid, sa);
        QCOMPARE(a->windowCenter(), 77.0);
        // a rolagem sincronizada continua funcionando depois da troca entre janelas
        w.setSync(true);
        w.resetSyncOffsets();
        a->setIndex(6);
        QCOMPARE(b->index(), 6);
        w.setSync(false);
        w2->close();
        QTRY_COMPARE(MainWindow::windows().size(), 1);
        // um quadro só: não há troca
        w.setLayoutGrid(1, 1);
        QVERIFY(!w.visibleViewports()[0]->inSwapCorner(corner));
        // a disposição trocada é a que fica gravada ao fechar o exame
        w.setLayoutGrid(1, 3);
        const QString uid = a->study()->studyUid, sb = b->series()->seriesUid;
        w.close();
        studylayout::Layout kept;
        QVERIFY(studylayout::load(uid, &kept));
        QCOMPARE(kept.cells[0].seriesUid, sb);
        QCOMPARE(kept.cells[1].seriesUid, sa);
        QFile::remove(studylayout::storagePath());
    }

    // Rolagem sincronizada com a diferença entre os cortes ajustada à mão
    void syncManualOffset()
    {
        appSettings().autoViewProtocol = false;
        MainWindow w;
        w.resize(1200, 600);
        w.setLayoutGrid(1, 3);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));
        const auto vps = w.visibleViewports();
        Viewport *ct = vps[0], *mr = vps[1];
        QTest::mouseClick(ct, Qt::MiddleButton);   // quadro ativo
        w.setSync(true);
        w.resetSyncOffsets();
        ct->setIndex(2);
        QCOMPARE(mr->index(), 2);   // mesmo exame: posição real
        QVERIFY(mr->syncNote().isEmpty());

        // desligar, rolar à mão um quadro e sincronizar a partir dos cortes atuais
        w.setSync(false);
        mr->setIndex(5);
        w.findChild<QAction*>(QStringLiteral("sincronizar_cortes_atuais"))->trigger();
        QCOMPARE(ct->index(), 2);
        QCOMPARE(mr->index(), 5);
        ct->setIndex(4);
        QCOMPARE(mr->index(), 7);
        mr->setIndex(3);            // nos dois sentidos
        QCOMPARE(ct->index(), 0);
        QVERIFY2(mr->syncNote().startsWith(QStringLiteral("Rolagem ajustada à mão · ")), qPrintable(mr->syncNote()));
        QVERIFY(ct->syncNote().isEmpty());
        // trocar de layout e desligar/ligar não perdem o ajuste
        w.setLayoutGrid(1, 2);
        w.setSync(false);
        w.setSync(true);
        ct->setIndex(1);
        QCOMPARE(mr->index(), 4);

        // Alt + roda: só o quadro sob o mouse anda, e a diferença nova vale
        auto wheel = [](Viewport* v, int steps, Qt::KeyboardModifiers mod, bool horizontal) {
            const QPointF c = v->rect().center();
            for (int i = 0; i < std::abs(steps); ++i) {
                const int d = steps > 0 ? -120 : 120;
                QWheelEvent e(c, v->mapToGlobal(c), QPoint(), horizontal ? QPoint(d, 0) : QPoint(0, d), Qt::NoButton, mod,
                              Qt::NoScrollPhase, false);
                QApplication::sendEvent(v, &e);
            }
        };
        wheel(mr, -1, Qt::AltModifier, true);
        QCOMPARE(mr->index(), 3);
        wheel(mr, -1, Qt::AltModifier, false);
        QCOMPARE(mr->index(), 2);
        QCOMPARE(ct->index(), 1);
        wheel(ct, 2, Qt::NoModifier, false);
        QCOMPARE(ct->index(), 3);
        QCOMPARE(mr->index(), 4);
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_SYNC");
        if (!shot.isEmpty()) {
            QTest::qWait(300);
            w.grab().save(shot);
        }
        // voltar à posição real com Alt + roda desfaz o ajuste
        wheel(mr, -1, Qt::AltModifier, false);
        QCOMPARE(mr->index(), 3);
        QVERIFY(mr->syncNote().isEmpty());

        // Ctrl+Alt+K: também vale no mesmo exame
        w.toggleManualAlign();
        mr->setIndex(6);
        w.toggleManualAlign();
        ct->setIndex(4);
        QCOMPARE(mr->index(), 7);
        // zerar: volta à posição do quadro ativo
        w.findChild<QAction*>(QStringLiteral("zerar_ajuste_rolagem"))->trigger();
        QCOMPARE(mr->index(), 4);
        QVERIFY(mr->syncNote().isEmpty());
        // com a sincronização desligada, Alt + roda não guarda nada
        w.setSync(false);
        wheel(mr, 2, Qt::AltModifier, false);
        w.setSync(true);
        ct->setIndex(5);
        QCOMPARE(mr->index(), 5);
        w.setSync(false);
    }
};

QTEST_MAIN(FeaturesTest)
#include "features_test.moc"
