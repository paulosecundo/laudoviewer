#include "ImageLoader.h"
#include "EnhancedFrames.h"
#include "Jpeg2000.h"
#include "DicomUtils.h"

#include <algorithm>
#include <cstring>

#include "dcmtk/dcmimage/diregist.h"   // suporte a imagens coloridas (RGB, YBR, paleta)
#include "dcmtk/dcmimgle/dcmimage.h"
#include "dcmtk/dcmimgle/dipixel.h"

using namespace dicomutil;

size_t LoadedImage::byteSize() const
{
    return pixels.size() * sizeof(float) + static_cast<size_t>(color.sizeInBytes()) + sizeof(LoadedImage)
           + size_t(tags ? tags->size() : 0) * 96;
}

template <typename T>
static void convertFrame(const void* data, size_t offset, size_t count, std::vector<float>& out)
{
    const T* src = static_cast<const T*>(data) + offset;
    out.resize(count);
    for (size_t i = 0; i < count; ++i)
        out[i] = static_cast<float>(src[i]);
}

static void computeAutoWindow(LoadedImage& img)
{
    const auto& p = img.pixels;
    if (p.empty())
        return;
    auto mm = std::minmax_element(p.begin(), p.end());
    img.minValue = *mm.first;
    img.maxValue = *mm.second;

    // Percentis 0,5% e 99,5% sobre uma amostra: melhor que min/máx para RX e RM
    std::vector<float> sample;
    const size_t step = std::max<size_t>(1, p.size() / 200000);
    sample.reserve(p.size() / step + 1);
    for (size_t i = 0; i < p.size(); i += step)
        sample.push_back(p[i]);
    const size_t lo = sample.size() * 5 / 1000;
    const size_t hi = std::min(sample.size() - 1, sample.size() * 995 / 1000);
    std::nth_element(sample.begin(), sample.begin() + lo, sample.end());
    float vlo = sample[lo];
    std::nth_element(sample.begin(), sample.begin() + hi, sample.end());
    float vhi = sample[hi];
    if (vhi <= vlo) {
        vlo = img.minValue;
        vhi = img.maxValue;
    }
    img.autoWidth = std::max(1.0, double(vhi - vlo));
    img.autoCenter = (double(vhi) + double(vlo)) / 2.0;
}

static void readMetadata(DcmDataset* ds, LoadedImage& m)
{
    std::vector<double> v;
    const QString modality = getString(ds, DCM_Modality);
    m.photometric = getString(ds, DCM_PhotometricInterpretation);
    m.monochrome1 = m.photometric == QLatin1String("MONOCHROME1");

    double wc, ww;
    if (getDouble(ds, DCM_WindowCenter, wc) && getDouble(ds, DCM_WindowWidth, ww) && ww > 0) {
        m.hasWindow = true;
        m.windowCenter = wc;
        m.windowWidth = ww;
    }

    // Calibração espacial
    if (getDoubles(ds, DCM_PixelSpacing, v) && v.size() >= 2 && v[0] > 0 && v[1] > 0) {
        m.hasSpacing = true;
        m.spacingY = v[0];
        m.spacingX = v[1];
    } else if (getDoubles(ds, DCM_ImagerPixelSpacing, v) && v.size() >= 2 && v[0] > 0 && v[1] > 0) {
        m.hasSpacing = true;
        m.spacingY = v[0];
        m.spacingX = v[1];
        m.spacingNote = QStringLiteral("Calib.: detector");
    } else {
        // Ultrassom: Sequence of Ultrasound Regions (unidade 3 = cm)
        DcmSequenceOfItems* seq = nullptr;
        if (ds->findAndGetSequence(DCM_SequenceOfUltrasoundRegions, seq).good() && seq) {
            for (unsigned long i = 0; i < seq->card(); ++i) {
                DcmItem* it = seq->getItem(i);
                Uint16 ux = 0, uy = 0;
                Float64 dx = 0, dy = 0;
                it->findAndGetUint16(DCM_PhysicalUnitsXDirection, ux);
                it->findAndGetUint16(DCM_PhysicalUnitsYDirection, uy);
                it->findAndGetFloat64(DCM_PhysicalDeltaX, dx);
                it->findAndGetFloat64(DCM_PhysicalDeltaY, dy);
                if (ux == 3 && uy == 3 && dx > 0 && dy > 0) {
                    m.hasSpacing = true;
                    m.spacingX = dx * 10.0;
                    m.spacingY = dy * 10.0;
                    m.spacingNote = QStringLiteral("Calib.: região US");
                    break;
                }
            }
        }
    }

    if (getDoubles(ds, DCM_ImageOrientationPatient, v) && v.size() == 6) {
        m.rowDir = Vec3(v[0], v[1], v[2]).normalized();
        m.colDir = Vec3(v[3], v[4], v[5]).normalized();
        m.hasOrientation = m.rowDir.length() > 0.5;
    }
    if (getDoubles(ds, DCM_ImagePositionPatient, v) && v.size() == 3) {
        m.hasPosition = true;
        m.position = Vec3(v[0], v[1], v[2]);
    }
    m.patientOrientation = getString(ds, DCM_PatientOrientation);
    getDouble(ds, DCM_SliceThickness, m.sliceThickness);
    m.hasSliceLocation = getDouble(ds, DCM_SliceLocation, m.sliceLocation);
    m.laterality = getString(ds, DCM_ImageLaterality);
    if (m.laterality.isEmpty())
        m.laterality = getString(ds, DCM_Laterality);
    m.viewPosition = getString(ds, DCM_ViewPosition);

    if (modality == QLatin1String("CT"))
        m.units = QStringLiteral("HU");
    else if (modality == QLatin1String("PT"))
        m.units = getString(ds, DCM_Units);

    double ft = 0, rate = 0;
    if (getDouble(ds, DCM_FrameTime, ft) && ft > 0)
        m.frameTimeMs = ft;
    else if (getDouble(ds, DCM_CineRate, rate) && rate > 0)
        m.frameTimeMs = 1000.0 / rate;
}

std::shared_ptr<FrameList> ImageLoader::loadFile(const QString& path, QString* error)
{
    auto setError = [&](const QString& e) { if (error) *error = e; };

    DcmFileFormat ff;
    OFCondition cond = ff.loadFile(toOFFilename(path));
    if (cond.bad()) {
        setError(QStringLiteral("Falha ao ler %1: %2").arg(path, QString::fromLatin1(cond.text())));
        return nullptr;
    }
    DcmDataset* ds = ff.getDataset();

    LoadedImage meta;
    readMetadata(ds, meta);
    meta.tags = overlaytags::collect(ds);

    // Enhanced: metadados por quadro (functional groups). O DCMTK aplica no máximo um rescale para todos os
    // quadros, então nesses arquivos a transformação de modalidade é feita aqui, quadro a quadro.
    std::vector<FrameInfo> frameInfo;
    const bool isEnhanced = enhanced::readFrames(ds, frameInfo);
    DcmSequenceOfItems* perFrameGroups = nullptr;
    std::shared_ptr<const overlaytags::TagMap> sharedTags;
    const QString charset = getString(ds, DCM_SpecificCharacterSet);
    if (isEnhanced) {
        DcmSequenceOfItems* shared = nullptr;
        ds->findAndGetSequence(DcmTagKey(0x5200, 0x9230), perFrameGroups);
        if (ds->findAndGetSequence(DcmTagKey(0x5200, 0x9229), shared).good() && shared && shared->card() > 0)
            sharedTags = overlaytags::collectGroup(shared->getItem(0), charset);
    }
    double topSlope = 1, topIntercept = 0;
    const bool topRescale = getDouble(ds, DCM_RescaleSlope, topSlope) | getDouble(ds, DCM_RescaleIntercept, topIntercept);
    if (topSlope == 0)
        topSlope = 1;
    auto applyFrame = [&](LoadedImage& li, unsigned long f) {
        if (!isEnhanced || f >= frameInfo.size())
            return;
        const FrameInfo& fi = frameInfo[f];
        li.frameTags = overlaytags::collectGroup(perFrameGroups && f < perFrameGroups->card() ? perFrameGroups->getItem(f) : nullptr,
                                                 charset, sharedTags.get());
        if (fi.hasPosition) {
            li.hasPosition = true;
            li.position = fi.position;
        }
        if (fi.hasOrientation) {
            li.hasOrientation = true;
            li.rowDir = fi.rowDir;
            li.colDir = fi.colDir;
        }
        if (fi.hasSpacing) {
            li.hasSpacing = true;
            li.spacingX = fi.spacingX;
            li.spacingY = fi.spacingY;
            li.spacingNote.clear();
        }
        if (fi.sliceThickness > 0)
            li.sliceThickness = fi.sliceThickness;
        if (fi.hasWindow) {
            li.hasWindow = true;
            li.windowCenter = fi.windowCenter;
            li.windowWidth = fi.windowWidth;
        }
        // Rescale do quadro; sem ele, o do nível principal
        const double slope = fi.hasRescale ? fi.slope : topRescale ? topSlope : 1;
        const double intercept = fi.hasRescale ? fi.intercept : topRescale ? topIntercept : 0;
        if (!li.isColor && (slope != 1 || intercept != 0)) {
            const float fs = float(slope), fo = float(intercept);
            for (float& p : li.pixels)
                p = p * fs + fo;
        }
    };

    // JPEG 2000: o DCMTK livre não decodifica; os quadros vão para o OpenJPEG
    OFString tsUid;
    ff.getMetaInfo()->findAndGetOFString(DCM_TransferSyntaxUID, tsUid);
    if (j2k::isJpeg2000Syntax(QString::fromLatin1(tsUid.c_str()))) {
        std::vector<QByteArray> streams;
        QString err;
        if (!j2k::extractFrames(ds, std::max(1, getInt(ds, DCM_NumberOfFrames, 1)), streams, &err)) {
            setError(QStringLiteral("%1: %2").arg(err, path));
            return nullptr;
        }
        auto list = std::make_shared<FrameList>();
        for (size_t f = 0; f < streams.size(); ++f) {
            j2k::Frame fr;
            if (!j2k::decode(streams[f], fr, &err)) {
                if (list->empty()) {
                    setError(QStringLiteral("%1: %2").arg(err, path));
                    return nullptr;
                }
                break; // mostra os quadros que decodificaram
            }
            auto li = std::make_shared<LoadedImage>(meta);
            li->width = fr.width;
            li->height = fr.height;
            const size_t n = size_t(fr.width) * fr.height;
            if (fr.components >= 3) {
                li->isColor = true;
                li->color = QImage(fr.width, fr.height, QImage::Format_RGB888);
                const int shift = std::max(0, fr.precision - 8);
                for (int y = 0; y < fr.height; ++y) {
                    uchar* line = li->color.scanLine(y);
                    for (int x = 0; x < fr.width * 3; ++x)
                        line[x] = uchar(std::clamp(fr.data[size_t(y) * fr.width * 3 + size_t(x)] >> shift, 0, 255));
                }
                li->minValue = 0;
                li->maxValue = 255;
                li->autoCenter = 127.5;
                li->autoWidth = 256;
                applyFrame(*li, f);
            } else {
                li->pixels.resize(n);
                for (size_t i = 0; i < n; ++i)
                    li->pixels[i] = float(fr.data[i * size_t(fr.components)]);
                if (isEnhanced) {
                    applyFrame(*li, f);
                } else if (topRescale && (topSlope != 1 || topIntercept != 0)) {
                    for (float& v : li->pixels)
                        v = float(v * topSlope + topIntercept);
                }
                computeAutoWindow(*li);
            }
            list->push_back(li);
        }
        return list;
    }

    unsigned long flags = CIF_AcrNemaCompatibility;
    if (isEnhanced)
        flags |= CIF_IgnoreModalityTransformation;
    DicomImage img(ds, ds->getOriginalXfer(), flags, 0, 0);
    if (img.getStatus() != EIS_Normal) {
        setError(QStringLiteral("Imagem não suportada (%1): %2")
                     .arg(QString::fromLatin1(DicomImage::getString(img.getStatus())), path));
        return nullptr;
    }

    const int w = static_cast<int>(img.getWidth());
    const int h = static_cast<int>(img.getHeight());
    const size_t frameSize = static_cast<size_t>(w) * h;
    const unsigned long frames = std::max<unsigned long>(1, img.getFrameCount());
    meta.width = w;
    meta.height = h;

    auto list = std::make_shared<FrameList>();
    list->reserve(frames);

    if (img.isMonochrome()) {
        const DiPixel* inter = img.getInterData();
        if (!inter || !inter->getData()) {
            setError(QStringLiteral("Sem dados de pixel: %1").arg(path));
            return nullptr;
        }
        const unsigned long available = inter->getCount() / std::max<size_t>(1, frameSize);
        const unsigned long n = std::min(frames, std::max<unsigned long>(1, available));
        for (unsigned long f = 0; f < n; ++f) {
            auto li = std::make_shared<LoadedImage>(meta);
            const size_t off = f * frameSize;
            switch (inter->getRepresentation()) {
            case EPR_Uint8:  convertFrame<Uint8>(inter->getData(), off, frameSize, li->pixels); break;
            case EPR_Sint8:  convertFrame<Sint8>(inter->getData(), off, frameSize, li->pixels); break;
            case EPR_Uint16: convertFrame<Uint16>(inter->getData(), off, frameSize, li->pixels); break;
            case EPR_Sint16: convertFrame<Sint16>(inter->getData(), off, frameSize, li->pixels); break;
            case EPR_Uint32: convertFrame<Uint32>(inter->getData(), off, frameSize, li->pixels); break;
            case EPR_Sint32: convertFrame<Sint32>(inter->getData(), off, frameSize, li->pixels); break;
            }
            applyFrame(*li, f);
            computeAutoWindow(*li);
            list->push_back(li);
        }
    } else {
        for (unsigned long f = 0; f < frames; ++f) {
            const auto* data = static_cast<const uchar*>(img.getOutputData(8, f, 0));
            if (!data)
                break;
            auto li = std::make_shared<LoadedImage>(meta);
            li->isColor = true;
            li->color = QImage(w, h, QImage::Format_RGB888);
            for (int y = 0; y < h; ++y)
                std::memcpy(li->color.scanLine(y), data + static_cast<size_t>(y) * w * 3, static_cast<size_t>(w) * 3);
            li->minValue = 0;
            li->maxValue = 255;
            li->autoCenter = 127.5;
            li->autoWidth = 256;
            applyFrame(*li, f);
            list->push_back(li);
        }
    }
    if (list->empty()) {
        setError(QStringLiteral("Nenhum quadro decodificado: %1").arg(path));
        return nullptr;
    }
    return list;
}
