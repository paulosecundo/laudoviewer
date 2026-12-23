// Testes do Enhanced CT/MR: multiframe com geometria por quadro nos functional groups.
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "core/DicomIndexer.h"
#include "core/DicomUtils.h"
#include "core/EnhancedFrames.h"
#include "core/ImageCache.h"
#include "core/Mpr.h"
#include "core/Settings.h"

// Esfera de raio 4 mm centrada em (10, 10, -6); fundo 0 HU. Fase 1: esfera 300 HU; fase 2: 600 HU.
static int hu(double x, double y, double z, int phase)
{
    const double dx = x - 10, dy = y - 10, dz = z + 6;
    return dx * dx + dy * dy + dz * dz <= 16 ? (phase == 1 ? 300 : 600) : 0;
}

static void putIn(DcmItem* parent, const DcmTagKey& seq, const DcmTagKey& tag, const char* value)
{
    DcmItem* it = nullptr;
    parent->findOrCreateSequenceItem(seq, it, 0);
    it->putAndInsertString(tag, value);
}

// Enhanced CT com 2 fases × 12 cortes de 1 mm (pixel 0,8 mm, 25 × 25). Quadros gravados intercalados por fase
// (como alguns tomógrafos), e cada fase da cabeça para os pés.
static bool writeEnhancedCt(const QString& path)
{
    const int n = 12, size = 25;
    const double ps = 0.8;
    DcmFileFormat ff;
    DcmDataset* ds = ff.getDataset();
    char uid[100];
    ds->putAndInsertString(DCM_SOPClassUID, UID_EnhancedCTImageStorage);
    ds->putAndInsertString(DCM_SOPInstanceUID, dcmGenerateUniqueIdentifier(uid, SITE_INSTANCE_UID_ROOT));
    ds->putAndInsertString(DCM_StudyInstanceUID, "1.2.826.0.1.99.70");
    ds->putAndInsertString(DCM_SeriesInstanceUID, "1.2.826.0.1.99.70.1");
    ds->putAndInsertString(DCM_FrameOfReferenceUID, "1.2.826.0.1.99.70.9");
    ds->putAndInsertString(DCM_Modality, "CT");
    ds->putAndInsertString(DCM_PatientName, "ENHANCED^TESTE");
    ds->putAndInsertString(DCM_PatientID, "777");
    ds->putAndInsertString(DCM_StudyDate, "20261203");
    ds->putAndInsertString(DCM_SeriesDescription, "Abdome dinamico");
    ds->putAndInsertString(DCM_SeriesNumber, "3");
    ds->putAndInsertString(DCM_InstanceNumber, "1");
    ds->putAndInsertString(DCM_NumberOfFrames, QByteArray::number(2 * n).constData());
    ds->putAndInsertUint16(DCM_Rows, size);
    ds->putAndInsertUint16(DCM_Columns, size);
    ds->putAndInsertUint16(DCM_SamplesPerPixel, 1);
    ds->putAndInsertString(DCM_PhotometricInterpretation, "MONOCHROME2");
    ds->putAndInsertUint16(DCM_BitsAllocated, 16);
    ds->putAndInsertUint16(DCM_BitsStored, 12);
    ds->putAndInsertUint16(DCM_HighBit, 11);
    ds->putAndInsertUint16(DCM_PixelRepresentation, 0);

    DcmItem* shared = nullptr;
    ds->findOrCreateSequenceItem(DcmTagKey(0x5200, 0x9229), shared, 0);
    DcmItem* pm = nullptr;
    shared->findOrCreateSequenceItem(DcmTagKey(0x0028, 0x9110), pm, 0);
    pm->putAndInsertString(DCM_PixelSpacing, "0.8\\0.8");
    pm->putAndInsertString(DCM_SliceThickness, "1");
    putIn(shared, DcmTagKey(0x0020, 0x9116), DCM_ImageOrientationPatient, "1\\0\\0\\0\\1\\0");
    DcmItem* pvt = nullptr;
    shared->findOrCreateSequenceItem(DcmTagKey(0x0028, 0x9145), pvt, 0);
    pvt->putAndInsertString(DCM_RescaleIntercept, "-1024");
    pvt->putAndInsertString(DCM_RescaleSlope, "1");
    pvt->putAndInsertString(DCM_RescaleType, "HU");
    pm->putAndInsertString(DCM_SpacingBetweenSlices, "1");
    DcmItem* timing = nullptr;   // como numa RM Enhanced
    shared->findOrCreateSequenceItem(DcmTagKey(0x0018, 0x9112), timing, 0);
    timing->putAndInsertString(DCM_RepetitionTime, "4.5");

    std::vector<Uint16> px;
    px.reserve(size_t(2 * n) * size * size);
    for (int k = 0; k < n; ++k) {
        for (int phase = 1; phase <= 2; ++phase) {
            const double z = -k;
            DcmItem* fr = nullptr;
            ds->findOrCreateSequenceItem(DcmTagKey(0x5200, 0x9230), fr, -2);
            const QByteArray pos = QByteArray("0\\0\\") + QByteArray::number(z);
            putIn(fr, DcmTagKey(0x0020, 0x9113), DCM_ImagePositionPatient, pos.constData());
            DcmItem* fc = nullptr;
            fr->findOrCreateSequenceItem(DcmTagKey(0x0020, 0x9111), fc, 0);
            fc->putAndInsertString(DcmTagKey(0x0020, 0x9128), QByteArray::number(phase).constData());
            fc->putAndInsertString(DcmTagKey(0x0020, 0x9056), "1");
            DcmItem* voi = nullptr;
            fr->findOrCreateSequenceItem(DcmTagKey(0x0028, 0x9132), voi, 0);
            voi->putAndInsertString(DCM_WindowCenter, phase == 1 ? "40" : "100");
            voi->putAndInsertString(DCM_WindowWidth, "400");
            // Fase 2: rescale próprio por quadro (substitui o compartilhado): HU = 2 × valor − 2048
            if (phase == 2) {
                DcmItem* own = nullptr;
                fr->findOrCreateSequenceItem(DcmTagKey(0x0028, 0x9145), own, 0);
                own->putAndInsertString(DCM_RescaleIntercept, "-2048");
                own->putAndInsertString(DCM_RescaleSlope, "2");
            }
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x) {
                    const int v = hu(x * ps, y * ps, z, phase);
                    px.push_back(Uint16(phase == 1 ? v + 1024 : (v + 2048) / 2));
                }
        }
    }
    ds->putAndInsertUint16Array(DCM_PixelData, px.data(), unsigned(px.size()));
    return ff.saveFile(dicomutil::toOFFilename(path), EXS_LittleEndianExplicit).good();
}

class EnhancedTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    std::vector<StudyPtr> m_studies;

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        appSettings().databaseEnabled = false;
        dicomutil::registerCodecs();
        QVERIFY(writeEnhancedCt(m_dir.filePath(QStringLiteral("enhanced.dcm"))));
        m_studies = DicomIndexer::index(DicomIndexer::collectFiles({m_dir.path()})).studies;
        QCOMPARE(int(m_studies.size()), 1);
    }

    void readFrames()
    {
        DcmFileFormat ff;
        QVERIFY(ff.loadFile(dicomutil::toOFFilename(m_dir.filePath(QStringLiteral("enhanced.dcm")))).good());
        std::vector<FrameInfo> frames;
        QVERIFY(enhanced::readFrames(ff.getDataset(), frames));
        QCOMPARE(int(frames.size()), 24);
        const FrameInfo& f3 = frames[3]; // corte 1, fase 2
        QVERIFY(f3.hasPosition && f3.hasOrientation && f3.hasSpacing && f3.hasRescale && f3.hasWindow);
        QCOMPARE(f3.position.z, -1.0);
        QCOMPARE(f3.spacingX, 0.8);
        QCOMPARE(f3.intercept, -2048.0);
        QCOMPARE(f3.slope, 2.0);
        QCOMPARE(frames[2].intercept, -1024.0);
        QCOMPARE(f3.temporalIndex, 2);
        QCOMPARE(f3.windowCenter, 100.0);
        QCOMPARE(f3.groupLabel(), QStringLiteral("fase 2"));
        QVERIFY(frames[2].groupKey() != f3.groupKey());
        QCOMPARE(frames[1].groupKey(), f3.groupKey());
        // Arquivo comum (sem functional groups)
        DcmDataset plain;
        QVERIFY(!enhanced::readFrames(&plain, frames));
    }

    // TAGS dos cantos: no Enhanced ficam nos grupos (comuns ou de cada quadro), e o TE tem outra TAG
    void overlayTagsFromGroups()
    {
        const auto frames = ImageLoader::loadFile(m_dir.filePath(QStringLiteral("enhanced.dcm")));
        QVERIFY(frames && frames->size() == 24);
        const LoadedImage& img = *(*frames)[3];
        auto line = [&](quint32 k) { return overlaytags::line(overlaytags::make(k), img, false, false); };
        QCOMPARE(line(0x00180080), QStringLiteral("TR: 4,5 ms"));
        QVERIFY(line(0x00180081).isEmpty());
        DcmItem group;
        DcmItem* echo = nullptr;
        group.findOrCreateSequenceItem(DcmTagKey(0x0018, 0x9114), echo, 0);
        echo->putAndInsertFloat64(DcmTagKey(0x0018, 0x9082), 2.25);
        LoadedImage mr;
        mr.frameTags = overlaytags::collectGroup(&group, QString());
        QCOMPARE(overlaytags::line(overlaytags::make(0x00180081), mr, false, false), QStringLiteral("TE: 2,25 ms"));
        QCOMPARE(line(0x00180088), QStringLiteral("Espaç. entre cortes: 1 mm"));
        QVERIFY(line(0x00209128).endsWith(QStringLiteral(": 2")));   // fase: varia por quadro
        QVERIFY(overlaytags::line(overlaytags::make(0x00209128), *(*frames)[2], false, false).endsWith(QStringLiteral(": 1")));
        QVERIFY(line(0x00080031).isEmpty());   // sem hora da série no arquivo
    }

    void splitsPhasesIntoSeries()
    {
        const StudyPtr st = m_studies[0];
        QCOMPARE(int(st->series.size()), 2);
        for (int p = 0; p < 2; ++p) {
            const SeriesPtr s = st->series[size_t(p)];
            QCOMPARE(int(s->images.size()), 12);
            QVERIFY(s->hasOrientation);
            QCOMPARE(s->normal.z, 1.0);
            QVERIFY(s->description.endsWith(QStringLiteral("(fase %1)").arg(p + 1)));
            // Ordem dos quadros no arquivo: da cabeça para os pés
            QCOMPARE(s->images.front().position.z, 0.0);
            QCOMPARE(s->images.back().position.z, -11.0);
            for (size_t i = 1; i < s->images.size(); ++i)
                QVERIFY(s->images[i].position.z < s->images[i - 1].position.z);
        }
    }

    void loadsFrameGeometryAndRescale()
    {
        const SeriesPtr s = m_studies[0]->series[1]; // fase 2
        QString err;
        const ImageRef& ref = s->images[6];           // z = -6, centro da esfera
        const ImagePtr img = ImageCache::instance().get(ref, &err);
        QVERIFY2(img, qPrintable(err));
        QCOMPARE(img->position.z, -6.0);
        QVERIFY(img->hasOrientation && img->hasSpacing);
        QCOMPARE(img->spacingX, 0.8);
        QCOMPARE(img->sliceThickness, 1.0);
        QVERIFY(img->hasWindow);
        QCOMPARE(img->windowCenter, 100.0);
        QCOMPARE(img->valueAt(12, 12), 600.0f);       // (9,6; 9,6) mm: dentro da esfera, em HU
        QCOMPARE(img->valueAt(0, 0), 0.0f);           // fundo 0 HU (rescale do próprio quadro)
        const ImagePtr p1 = ImageCache::instance().get(m_studies[0]->series[0]->images[6], &err);
        QVERIFY(p1);
        QCOMPARE(p1->valueAt(12, 12), 300.0f);        // fase 1: rescale compartilhado
        QCOMPARE(p1->valueAt(0, 0), 0.0f);
        QCOMPARE(img->units, QStringLiteral("HU"));
    }

    void mprFromEnhanced()
    {
        const SeriesPtr s = m_studies[0]->series[0];
        QString err;
        const VolumePtr vol = mpr::buildVolume(s, &err);
        QVERIFY2(vol, qPrintable(err));
        QCOMPARE(vol->sliceGap, 1.0);
        bool inside = false;
        QCOMPARE(vol->sample(Vec3(10, 10, -6), &inside), 300.0f);
        QVERIFY(inside);
        const int id = mpr::registerVolume(vol);
        const SeriesPtr cor = mpr::makeSeries(id, mpr::Plane::Coronal, mpr::Mode::Average, 0);
        int k = 0; // corte coronal em y = 10
        for (size_t i = 0; i < cor->images.size(); ++i)
            if (std::abs(cor->images[i].position.y - 10) < std::abs(cor->images[size_t(k)].position.y - 10))
                k = int(i);
        const ImagePtr c = ImageCache::instance().get(cor->images[size_t(k)], &err);
        QVERIFY2(c, qPrintable(err));
        const Vec3 d = Vec3(10, 10, -6) - c->position;
        QCOMPARE(c->valueAt(int(std::lround(d.dot(c->rowDir) / c->spacingX)), int(std::lround(d.dot(c->colDir) / c->spacingY))),
                 300.0f);
        mpr::releaseVolume(id);
    }
};

QTEST_MAIN(EnhancedTest)
#include "enhanced_test.moc"
