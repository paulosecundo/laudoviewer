// Teste de fumaça: gera uma TC sintética, indexa, decodifica, mede e exercita a interface.
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QtTest>
#include "core/StudyLayout.h"

#include "core/DicomIndexer.h"
#include "core/DicomUtils.h"
#include "core/ImageCache.h"
#include "ui/MainWindow.h"
#include "ui/Measurement.h"
#include "ui/Viewport.h"

#include "dcmtk/dcmdata/dcrleerg.h"
#include "dcmtk/dcmjpeg/djencode.h"
#include "dcmtk/dcmjpeg/djrploss.h"
#include "dcmtk/dcmjpls/djencode.h"

static const int N = 64;

// Fantoma: fundo -1000 HU, cilindro de 40 HU (raio 20 px), "osso" de 700 HU no centro (raio 4 px)
static void writeSlice(const QString& path, const QString& seriesUid, int seriesNumber, bool coronal, int index,
                       const char* studyUid)
{
    DcmFileFormat ff;
    DcmDataset* ds = ff.getDataset();
    char uid[100];
    ds->putAndInsertString(DCM_SOPClassUID, UID_CTImageStorage);
    ds->putAndInsertString(DCM_SOPInstanceUID, dcmGenerateUniqueIdentifier(uid, SITE_INSTANCE_UID_ROOT));
    ds->putAndInsertString(DCM_StudyInstanceUID, studyUid);
    ds->putAndInsertString(DCM_SeriesInstanceUID, seriesUid.toLatin1().constData());
    ds->putAndInsertString(DCM_FrameOfReferenceUID, "1.2.3.4.5.6.7.8.9");
    ds->putAndInsertString(DCM_SpecificCharacterSet, "ISO_IR 100");
    ds->putAndInsertString(DCM_PatientName, "TESTE^JO\xC3""O"); // bytes UTF-8 lidos como Latin-1 só no teste
    ds->putAndInsertString(DCM_PatientID, "123");
    ds->putAndInsertString(DCM_Modality, "CT");
    ds->putAndInsertString(DCM_StudyDate, "20261203");
    ds->putAndInsertString(DCM_SeriesDescription, coronal ? "Coronal" : "Axial");
    ds->putAndInsertString(DCM_SeriesNumber, QByteArray::number(seriesNumber).constData());
    // InstanceNumber invertido em relação à posição para testar a ordenação
    ds->putAndInsertString(DCM_InstanceNumber, QByteArray::number(N - index).constData());
    ds->putAndInsertString(DCM_PixelSpacing, "0.5\\0.5");
    ds->putAndInsertString(DCM_SliceThickness, "0.5");
    if (coronal) {
        ds->putAndInsertString(DCM_ImageOrientationPatient, "1\\0\\0\\0\\0\\-1");
        ds->putAndInsertString(DCM_ImagePositionPatient,
                               QByteArray("0\\" + QByteArray::number(index * 0.5) + "\\32").constData());
    } else {
        ds->putAndInsertString(DCM_ImageOrientationPatient, "1\\0\\0\\0\\1\\0");
        ds->putAndInsertString(DCM_ImagePositionPatient,
                               QByteArray("0\\0\\" + QByteArray::number(index * 0.5)).constData());
    }
    ds->putAndInsertString(DCM_RescaleIntercept, "-1024");
    ds->putAndInsertString(DCM_RescaleSlope, "1");
    ds->putAndInsertString(DCM_WindowCenter, "40");
    ds->putAndInsertString(DCM_WindowWidth, "400");
    ds->putAndInsertUint16(DCM_Rows, N);
    ds->putAndInsertUint16(DCM_Columns, N);
    ds->putAndInsertUint16(DCM_SamplesPerPixel, 1);
    ds->putAndInsertString(DCM_PhotometricInterpretation, "MONOCHROME2");
    ds->putAndInsertUint16(DCM_BitsAllocated, 16);
    ds->putAndInsertUint16(DCM_BitsStored, 12);
    ds->putAndInsertUint16(DCM_HighBit, 11);
    ds->putAndInsertUint16(DCM_PixelRepresentation, 0);
    std::vector<Uint16> px(N * N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const double r = std::hypot(x + 0.5 - N / 2.0, y + 0.5 - N / 2.0);
            const int hu = r < 4 ? 700 : (r < 20 ? 40 : -1000);
            px[y * N + x] = Uint16(hu + 1024);
        }
    ds->putAndInsertUint16Array(DCM_PixelData, px.data(), N * N);
    QVERIFY(ff.saveFile(dicomutil::toOFFilename(path), EXS_LittleEndianExplicit).good());
}

class UiSmoke : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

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
        QVERIFY(m_dir.isValid());
        const char* study = "1.2.3.4.5.6.7.8.100";
        for (int i = 0; i < N; ++i) {
            writeSlice(m_dir.filePath(QStringLiteral("ax_%1.dcm").arg(i)), QStringLiteral("1.2.3.4.5.6.7.8.1"), 2, false, i, study);
            writeSlice(m_dir.filePath(QStringLiteral("cor_%1.dcm").arg(i)), QStringLiteral("1.2.3.4.5.6.7.8.2"), 3, true, i, study);
        }
    }

    void indexAndSort()
    {
        const IndexResult r = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.path()}));
        QCOMPARE(int(r.studies.size()), 1);
        QCOMPARE(int(r.studies[0]->series.size()), 2);
        const SeriesPtr ax = r.studies[0]->series[0];
        QCOMPARE(ax->description, QStringLiteral("Axial"));
        QCOMPARE(int(ax->images.size()), N);
        // Sentido da aquisição preservado: InstanceNumber crescente
        QCOMPARE(ax->images.front().instanceNumber, 1);
        QCOMPARE(ax->images.back().instanceNumber, N);
        QVERIFY(ax->images.front().position.z > ax->images.back().position.z);
    }

    void decodeAndMeasure()
    {
        ImagePtr img = ImageCache::instance().get({m_dir.filePath(QStringLiteral("ax_0.dcm"))});
        QVERIFY(img);
        QCOMPARE(img->width, N);
        QCOMPARE(img->valueAt(0, 0), -1000.f);
        QCOMPARE(img->valueAt(N / 2, N / 2), 700.f);
        QCOMPARE(img->units, QStringLiteral("HU"));

        Measurement roi{Tool::Ellipse, {QPointF(N / 2 - 12, N / 2 - 12), QPointF(N / 2 - 6, N / 2 - 6)}};
        // ROI pequena dentro do cilindro, fora do osso
        roi.pts = {QPointF(22, 30), QPointF(26, 34)};
        const auto st = measure::roiStats(roi, *img);
        QVERIFY(st.count > 0);
        QCOMPARE(st.mean, 40.0);
        QCOMPARE(st.sd, 0.0);

        QCOMPARE(measure::lengthMm(QPointF(0, 0), QPointF(10, 0), *img), 5.0);   // 0,5 mm/pixel
        QCOMPARE(measure::angleDeg(QPointF(10, 0), QPointF(0, 0), QPointF(0, 10), *img), 90.0);
        QCOMPARE(measure::cobbDeg(QPointF(0, 0), QPointF(10, 0), QPointF(0, 0), QPointF(10, 10), *img), 45.0);
    }

    void compressedTransferSyntaxes()
    {
        DJEncoderRegistration::registerCodecs();
        DJLSEncoderRegistration::registerCodecs();
        DcmRLEEncoderRegistration::registerCodecs();
        const QString src = m_dir.filePath(QStringLiteral("ax_10.dcm"));
        ImagePtr ref = ImageLoader::loadFile(src)->front();
        const E_TransferSyntax syntaxes[] = {EXS_JPEGProcess14SV1, EXS_JPEGLSLossless, EXS_RLELossless};
        for (E_TransferSyntax xs : syntaxes) {
            DcmFileFormat ff;
            QVERIFY(ff.loadFile(dicomutil::toOFFilename(src)).good());
            QVERIFY(ff.getDataset()->chooseRepresentation(xs, nullptr).good());
            const QString out = m_dir.filePath(QStringLiteral("codec_%1.bin").arg(int(xs)));
            QVERIFY(ff.saveFile(dicomutil::toOFFilename(out), xs).good());
            QString err;
            auto frames = ImageLoader::loadFile(out, &err);
            QVERIFY2(frames, qPrintable(err));
            QVERIFY(frames->front()->pixels == ref->pixels); // compressão sem perdas: idêntico
            QFile::remove(out);
        }
        DJEncoderRegistration::cleanup();
        DJLSEncoderRegistration::cleanup();
        DcmRLEEncoderRegistration::cleanup();
    }

    void userInterface()
    {
        MainWindow w;
        w.resize(1400, 800);
        w.setLayoutGrid(1, 2);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy spy(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(spy.wait(20000));

        const auto vps = w.visibleViewports();
        QCOMPARE(vps.size(), 2);
        Viewport* ax = vps[0];
        Viewport* cor = vps[1];
        QVERIFY(ax->currentImage());
        QVERIFY(cor->currentImage());
        QVERIFY(w.studies()[0]->patientName.startsWith(QStringLiteral("TESTE")));

        // Sincronismo: os dois planos são ortogonais, então rolar o axial não muda o coronal
        const int corIndex = cor->index();
        QTest::keyClick(ax, Qt::Key_End);
        QCOMPARE(ax->index(), N - 1);
        QCOMPARE(cor->index(), corIndex);

        // Ferramenta de distância: arrastar pelo diâmetro do cilindro
        w.setTool(Tool::Length);
        const QTransform t = ax->imageToScreen();
        const QPoint a = t.map(QPointF(12, 32)).toPoint();
        const QPoint b = t.map(QPointF(52, 32)).toPoint();
        QTest::mousePress(ax, Qt::LeftButton, Qt::NoModifier, a);
        QTest::mouseMove(ax, (a + b) / 2);
        QTest::mouseMove(ax, b);
        QTest::mouseRelease(ax, Qt::LeftButton, Qt::NoModifier, b);
        auto& list = MeasurementStore::forImage(ax->currentRef()->key());
        QCOMPARE(list.size(), 1);
        const QStringList label = measure::describe(list[0], *ax->currentImage());
        QVERIFY2(std::abs(QLocale(QLocale::Portuguese, QLocale::Brazil).toDouble(label.value(0).section(QLatin1Char(' '), 0, 0)) - 20) < 0.6,
                 qPrintable(label.value(0))); // ~20 mm (arredondamento da tela)

        // Ângulo por três cliques
        w.setTool(Tool::Angle);
        for (const QPointF& ip : {QPointF(20, 20), QPointF(32, 32), QPointF(44, 20)})
            QTest::mouseClick(ax, Qt::LeftButton, Qt::NoModifier, t.map(ip).toPoint());
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[1].type, Tool::Angle);

        // ROI elíptica
        w.setTool(Tool::Ellipse);
        // (começa fora das pontas do ângulo: arrastar uma ponta ajusta a medida em vez de criar outra)
        const QPoint e0 = t.map(QPointF(24, 26)).toPoint(), e1 = t.map(QPointF(46, 46)).toPoint();
        QTest::mousePress(ax, Qt::LeftButton, Qt::NoModifier, e0);
        QTest::mouseMove(ax, e1);
        QTest::mouseRelease(ax, Qt::LeftButton, Qt::NoModifier, e1);
        QCOMPARE(list.size(), 3);

        // Janela/nível por tecla de preset (pulmão)
        QTest::keyClick(cor, Qt::Key_4);

        const QString shot = qEnvironmentVariable("LAUDO_SHOT");
        if (!shot.isEmpty()) {
            QTest::qWait(300);
            w.grab().save(shot);
        }

        // Apagar medida sob o cursor
        QCursor::setPos(ax->mapToGlobal(t.map(QPointF(32, 32)).toPoint()));
        QTest::keyClick(ax, Qt::Key_Delete);
        QCOMPARE(list.size(), 2);
    }
};

QTEST_MAIN(UiSmoke)
#include "ui_smoke.moc"
