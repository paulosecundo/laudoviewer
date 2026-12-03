// Testes do JPEG 2000: decodificação (OpenJPEG), quadros encapsulados e recebimento pela rede.
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <QSignalSpy>

#include "core/DicomIndexer.h"
#include "core/DicomNetwork.h"
#include "core/DicomUtils.h"
#include "core/ImageCache.h"
#include "core/ImageLoader.h"
#include "core/Jpeg2000.h"
#include "core/Settings.h"
#include "core/StudyDatabase.h"

#include "dcmtk/dcmdata/dcpixel.h"
#include "dcmtk/dcmdata/dcpixseq.h"
#include "dcmtk/dcmdata/dcpxitem.h"

struct J2kFile {
    int width = 40, height = 30, frames = 1, components = 1, bits = 16;
    bool isSigned = true;
    QByteArray intercept;        // RescaleIntercept (vazio = sem)
    Uint32 fragmentSize = 0;     // 0 = um fragmento por quadro
    bool offsetTable = true;
    std::function<int(int x, int y, int f, int c)> value;
};

// Grava um DICOM com Pixel Data encapsulado em JPEG 2000 sem perda
static bool writeJ2k(const QString& path, const J2kFile& t)
{
    DcmFileFormat ff;
    DcmDataset* ds = ff.getDataset();
    char uid[100];
    ds->putAndInsertString(DCM_SOPClassUID, t.components == 3 ? UID_SecondaryCaptureImageStorage : UID_CTImageStorage);
    ds->putAndInsertString(DCM_SOPInstanceUID, dcmGenerateUniqueIdentifier(uid, SITE_INSTANCE_UID_ROOT));
    ds->putAndInsertString(DCM_StudyInstanceUID, "1.2.826.0.1.99.80");
    ds->putAndInsertString(DCM_SeriesInstanceUID, dcmGenerateUniqueIdentifier(uid, SITE_SERIES_UID_ROOT));
    ds->putAndInsertString(DCM_Modality, t.components == 3 ? "OT" : "CT");
    ds->putAndInsertString(DCM_PatientName, "J2K^TESTE");
    ds->putAndInsertString(DCM_PatientID, "2000");
    ds->putAndInsertString(DCM_StudyDate, "20261203");
    ds->putAndInsertString(DCM_InstanceNumber, "1");
    if (t.frames > 1)
        ds->putAndInsertString(DCM_NumberOfFrames, QByteArray::number(t.frames).constData());
    ds->putAndInsertUint16(DCM_Rows, Uint16(t.height));
    ds->putAndInsertUint16(DCM_Columns, Uint16(t.width));
    ds->putAndInsertUint16(DCM_SamplesPerPixel, Uint16(t.components));
    ds->putAndInsertString(DCM_PhotometricInterpretation, t.components == 3 ? "RGB" : "MONOCHROME2");
    if (t.components == 3)
        ds->putAndInsertUint16(DCM_PlanarConfiguration, 0);
    ds->putAndInsertUint16(DCM_BitsAllocated, Uint16(t.bits));
    ds->putAndInsertUint16(DCM_BitsStored, Uint16(t.bits));
    ds->putAndInsertUint16(DCM_HighBit, Uint16(t.bits - 1));
    ds->putAndInsertUint16(DCM_PixelRepresentation, t.isSigned ? 1 : 0);
    if (!t.intercept.isEmpty()) {
        ds->putAndInsertString(DCM_RescaleIntercept, t.intercept.constData());
        ds->putAndInsertString(DCM_RescaleSlope, "1");
    }
    auto* seq = new DcmPixelSequence(DCM_PixelSequenceTag);
    auto* offsets = new DcmPixelItem(DCM_PixelItemTag);
    seq->insert(offsets);
    OFList<Uint32> offsetList;
    for (int f = 0; f < t.frames; ++f) {
        std::vector<int32_t> s(size_t(t.width) * t.height * size_t(t.components));
        for (int y = 0; y < t.height; ++y)
            for (int x = 0; x < t.width; ++x)
                for (int c = 0; c < t.components; ++c)
                    s[(size_t(y) * t.width + x) * size_t(t.components) + size_t(c)] = t.value(x, y, f, c);
        QByteArray cs = j2k::encodeLossless(s, t.width, t.height, t.components, t.bits, t.isSigned);
        if (cs.isEmpty())
            return false;
        if (seq->storeCompressedFrame(offsetList, reinterpret_cast<Uint8*>(cs.data()), Uint32(cs.size()), t.fragmentSize).bad())
            return false;
    }
    if (t.offsetTable && t.frames > 1)
        offsets->createOffsetTable(offsetList);
    auto* pd = new DcmPixelData(DCM_PixelData);
    pd->putOriginalRepresentation(EXS_JPEG2000LosslessOnly, nullptr, seq);
    ds->insert(pd);
    return ff.saveFile(dicomutil::toOFFilename(path), EXS_JPEG2000LosslessOnly).good();
}

static int ctValue(int x, int y, int f)
{
    return (x * 37 + y * 101 + f * 211) % 3024 - 1024; // de -1024 a 1999, com sinal
}

class Jpeg2000Test : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    QString path(const char* name) const { return m_dir.filePath(QString::fromLatin1(name)); }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        appSettings().databaseEnabled = false;
        dicomutil::registerCodecs();
    }

    void syntaxes()
    {
        QVERIFY(j2k::isJpeg2000Syntax(QStringLiteral("1.2.840.10008.1.2.4.90")));
        QVERIFY(j2k::isJpeg2000Syntax(QStringLiteral("1.2.840.10008.1.2.4.91")));
        QVERIFY(!j2k::isJpeg2000Syntax(QStringLiteral(UID_JPEGLSLosslessTransferSyntax)));
        const QStringList net = dicomnet::acceptedTransferSyntaxes();
        QVERIFY(net.contains(QStringLiteral("1.2.840.10008.1.2.4.90")));
        QVERIFY(net.contains(QStringLiteral("1.2.840.10008.1.2.4.91")));
        // sem perda antes de sem compressão; com perda por último
        QVERIFY(net.indexOf(QStringLiteral("1.2.840.10008.1.2.4.90")) < net.indexOf(QStringLiteral(UID_LittleEndianExplicitTransferSyntax)));
        QVERIFY(net.indexOf(QStringLiteral("1.2.840.10008.1.2.4.91")) > net.indexOf(QStringLiteral(UID_JPEGProcess1TransferSyntax)));
    }

    void codecRoundTrip()
    {
        std::vector<int32_t> s(64 * 48);
        for (size_t i = 0; i < s.size(); ++i)
            s[i] = int32_t(i * 7 % 4096) - 2048;
        const QByteArray cs = j2k::encodeLossless(s, 64, 48, 1, 16, true);
        QVERIFY(cs.size() > 16);
        j2k::Frame fr;
        QString err;
        QVERIFY2(j2k::decode(cs, fr, &err), qPrintable(err));
        QCOMPARE(fr.width, 64);
        QCOMPARE(fr.height, 48);
        QCOMPARE(fr.components, 1);
        QVERIFY(fr.isSigned);
        QCOMPARE(fr.data, s);
        QVERIFY(!j2k::decode(QByteArray(100, 'x'), fr, &err));
        QVERIFY(err.contains(QStringLiteral("JPEG 2000")));
    }

    void ctSigned()
    {
        J2kFile t;
        t.value = [](int x, int y, int, int) { return ctValue(x, y, 0); };
        QVERIFY(writeJ2k(path("ct.dcm"), t));
        QString err;
        const auto frames = ImageLoader::loadFile(path("ct.dcm"), &err);
        QVERIFY2(frames, qPrintable(err));
        QCOMPARE(int(frames->size()), 1);
        const ImagePtr img = frames->front();
        QCOMPARE(img->width, 40);
        QCOMPARE(img->height, 30);
        for (int y = 0; y < 30; y += 7)
            for (int x = 0; x < 40; x += 3)
                QCOMPARE(img->valueAt(x, y), float(ctValue(x, y, 0)));
        QCOMPARE(img->units, QStringLiteral("HU"));
        // O indexador encontra o arquivo normalmente
        const auto studies = DicomIndexer::index({path("ct.dcm")}).studies;
        QCOMPARE(int(studies.size()), 1);
    }

    void unsignedWithRescale()
    {
        J2kFile t;
        t.isSigned = false;
        t.bits = 12;
        t.intercept = "-1024";
        t.value = [](int x, int y, int, int) { return ctValue(x, y, 0) + 1024; };
        QVERIFY(writeJ2k(path("ct12.dcm"), t));
        QString err;
        const auto frames = ImageLoader::loadFile(path("ct12.dcm"), &err);
        QVERIFY2(frames, qPrintable(err));
        QCOMPARE(frames->front()->valueAt(5, 9), float(ctValue(5, 9, 0)));   // rescale aplicado
    }

    void multiframeFragments_data()
    {
        QTest::addColumn<bool>("offsetTable");
        QTest::addColumn<int>("fragment");
        QTest::newRow("um fragmento por quadro") << true << 0;
        QTest::newRow("fragmentado, com tabela de offsets") << true << 256;
        QTest::newRow("fragmentado, sem tabela") << false << 256;
    }

    void multiframeFragments()
    {
        QFETCH(bool, offsetTable);
        QFETCH(int, fragment);
        J2kFile t;
        t.frames = 4;
        t.fragmentSize = Uint32(fragment);
        t.offsetTable = offsetTable;
        t.value = [](int x, int y, int f, int) { return ctValue(x, y, f); };
        const QString p = m_dir.filePath(QStringLiteral("multi_%1_%2.dcm").arg(offsetTable).arg(fragment));
        QVERIFY(writeJ2k(p, t));
        QString err;
        const auto frames = ImageLoader::loadFile(p, &err);
        QVERIFY2(frames, qPrintable(err));
        QCOMPARE(int(frames->size()), 4);
        for (int f = 0; f < 4; ++f)
            for (int x = 0; x < 40; x += 13)
                QCOMPARE((*frames)[size_t(f)]->valueAt(x, 11), float(ctValue(x, 11, f)));
    }

    void color()
    {
        J2kFile t;
        t.components = 3;
        t.bits = 8;
        t.isSigned = false;
        t.value = [](int x, int y, int, int c) { return c == 0 ? x * 6 : c == 1 ? y * 8 : 200; };
        QVERIFY(writeJ2k(path("cor.dcm"), t));
        QString err;
        const auto frames = ImageLoader::loadFile(path("cor.dcm"), &err);
        QVERIFY2(frames, qPrintable(err));
        const ImagePtr img = frames->front();
        QVERIFY(img->isColor);
        QCOMPARE(img->color.pixel(10, 5), qRgb(60, 40, 200));
        QCOMPARE(img->color.pixel(39, 29), qRgb(234, 232, 200));
    }

    void receiveOverNetwork()
    {
        // O servidor aceita JPEG 2000 e guarda como chegou; a imagem abre da biblioteca
        StudyDatabase db(m_dir.filePath(QStringLiteral("biblioteca")));
        QVERIFY(db.open());
        StoreServer server(&db);
        QString err;
        const int port = 23000 + int(QCoreApplication::applicationPid() % 20000);
        QVERIFY2(server.startServer(QStringLiteral("LAUDOJ2K"), port, &err), qPrintable(err));
        DicomNode self{QStringLiteral("eu"), QStringLiteral("LAUDOJ2K"), QStringLiteral("127.0.0.1"), port, false};
        QSignalSpy done(&server, &StoreServer::associationFinished);
        QVERIFY2(dicomnet::sendFiles(QStringLiteral("ENVIO"), self, {path("ct.dcm")}, nullptr, &err), qPrintable(err));
        QVERIFY(done.count() > 0 || done.wait(10000));
        const QStringList files = db.studyFiles(QStringLiteral("1.2.826.0.1.99.80"));
        QCOMPARE(files.size(), 1);
        DcmFileFormat ff;
        QVERIFY(ff.loadFile(dicomutil::toOFFilename(files.first())).good());
        OFString ts;
        ff.getMetaInfo()->findAndGetOFString(DCM_TransferSyntaxUID, ts);
        QCOMPARE(QString::fromLatin1(ts.c_str()), QStringLiteral("1.2.840.10008.1.2.4.90"));  // sem recomprimir
        const auto frames = ImageLoader::loadFile(files.first(), &err);
        QVERIFY2(frames, qPrintable(err));
        QCOMPARE(frames->front()->valueAt(3, 4), float(ctValue(3, 4, 0)));
        server.stopServer();
    }
};

QTEST_MAIN(Jpeg2000Test)
#include "jpeg2000_test.moc"
