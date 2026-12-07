#include "DicomIndexer.h"
#include "SeriesSplit.h"
#include <QLocale>
#include <QElapsedTimer>
#include "ZipArchive.h"
#include "EnhancedFrames.h"
#include "MrMetadata.h"
#include <map>
#include "DicomUtils.h"

#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <set>

using namespace dicomutil;

QStringList DicomIndexer::collectFiles(const QStringList& paths, QStringList* warnings, bool* fromZip,
                                      std::atomic<bool>* cancel, const std::function<void(const QString&)>& onFile)
{
    QStringList files;
    auto add = [&](const QString& f) {
        files << f;
        if (onFile)
            onFile(f);
    };
    auto addZip = [&](const QString& zip) {
        const ziparchive::Result r = ziparchive::extractToTemp(zip, cancel, onFile);
        const QString name = QFileInfo(zip).fileName();
        if (!r.error.isEmpty() && warnings)
            *warnings << r.error;
        if (r.skipped > 0 && warnings)
            *warnings << QStringLiteral("%1: %2 arquivo(s) não extraído(s) (protegidos por senha, danificados ou com "
                                        "compressão não suportada)").arg(name).arg(r.skipped);
        if (!r.files.isEmpty() && fromZip)
            *fromZip = true;
        files << r.files;
    };
    for (const QString& p : paths) {
        QFileInfo fi(p);
        if (fi.isDir()) {
            QDirIterator it(p, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString f = it.next();
                if (f.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive) && ziparchive::isZip(f))
                    addZip(f);
                else
                    add(f);
            }
        } else if (fi.isFile()) {
            if (ziparchive::isZip(p))
                addZip(fi.absoluteFilePath());
            else
                add(fi.absoluteFilePath());
        }
    }
    return files;
}

static bool readOrientation(DcmItem* ds, Vec3& row, Vec3& col)
{
    std::vector<double> v;
    if (!getDoubles(ds, DCM_ImageOrientationPatient, v) || v.size() != 6)
        return false;
    row = Vec3(v[0], v[1], v[2]).normalized();
    col = Vec3(v[3], v[4], v[5]).normalized();
    return row.length() > 0.5 && col.length() > 0.5;
}

// Alguns equipamentos não preenchem ImageLaterality/ViewPosition: tenta "R CC", "LMLO" etc. na descrição.
static void guessMammoView(const QString& text, ImageRef& ref)
{
    static const QRegularExpression re(QStringLiteral("\\b([RL])\\s*[-_ ]?\\s*(CC|MLO|ML|LM|XCCL|XCCM)\\b"),
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(text);
    if (!m.hasMatch())
        return;
    if (ref.laterality.isEmpty())
        ref.laterality = m.captured(1).toUpper();
    if (ref.viewPosition.isEmpty())
        ref.viewPosition = m.captured(2).toUpper();
}

void DicomIndexer::finalize(std::vector<StudyPtr>& studyOrder)
{
    for (const StudyPtr& st : studyOrder) {
        splitRepeatedPositions(*st);
        for (const SeriesPtr& s : st->series)
            sortSeries(*s);
        std::sort(st->series.begin(), st->series.end(), [](const SeriesPtr& a, const SeriesPtr& b) {
            return a->seriesNumber < b->seriesNumber;
        });
    }
    std::stable_sort(studyOrder.begin(), studyOrder.end(), [](const StudyPtr& a, const StudyPtr& b) {
        return a->studyDate + a->studyTime > b->studyDate + b->studyTime; // mais recente primeiro
    });
}

IndexResult DicomIndexer::index(const QStringList& files, std::atomic<int>* progress, std::atomic<bool>* cancel,
                                const PartialFn& partial, int intervalMs)
{
    int i = 0;
    return index([&](QString* p) {
        if (i >= files.size())
            return false;
        *p = files[i++];
        return true;
    }, progress, cancel, partial, intervalMs);
}

IndexResult DicomIndexer::index(const NextFileFn& next, std::atomic<int>* progress, std::atomic<bool>* cancel,
                                const PartialFn& partial, int intervalMs)
{
    IndexResult result;
    QElapsedTimer sinceSnapshot;
    sinceSnapshot.start();
    QHash<QString, StudyPtr> studies;
    QHash<QString, SeriesPtr> series;
    std::vector<StudyPtr> studyOrder;
    QSet<QString> seenInstances; // evita duplicatas (mesmo exame em CD e pasta, cópias comprimidas)

    QString path;
    while (next(&path)) {
        if (cancel && cancel->load())
            break;
        if (partial && sinceSnapshot.elapsed() >= intervalMs && !studyOrder.empty()) {
            // cópia independente: a leitura continua alterando as originais
            std::vector<StudyPtr> snap;
            for (const StudyPtr& st : studyOrder) {
                auto c = std::make_shared<StudyInfo>(*st);
                for (SeriesPtr& s : c->series)
                    s = std::make_shared<SeriesInfo>(*s);
                snap.push_back(c);
            }
            finalize(snap);
            partial(std::move(snap));
            sinceSnapshot.restart();
        }
        if (progress)
            ++(*progress);
        ++result.filesScanned;

        if (QFileInfo(path).size() < 64)
            continue;

        DcmFileFormat ff;
        // maxReadLength: elementos grandes (pixels) não são carregados na memória
        if (ff.loadFile(toOFFilename(path), EXS_Unknown, EGL_noChange, 4096).bad())
            continue;

        OFString mediaSop;
        ff.getMetaInfo()->findAndGetOFString(DCM_MediaStorageSOPClassUID, mediaSop);
        if (mediaSop == UID_MediaStorageDirectoryStorage)
            continue; // DICOMDIR: os arquivos referenciados são encontrados pela varredura

        DcmDataset* ds = ff.getDataset();
        if (!ds->tagExists(DCM_PixelData))
            continue; // SR, estados de apresentação etc. (suporte futuro)

        const QString sopUid = getString(ds, DCM_SOPInstanceUID);
        if (!sopUid.isEmpty()) {
            if (seenInstances.contains(sopUid))
                continue;
            seenInstances.insert(sopUid);
        }

        const QString cs = getString(ds, DCM_SpecificCharacterSet);
        QString studyUid = getString(ds, DCM_StudyInstanceUID);
        QString seriesUid = getString(ds, DCM_SeriesInstanceUID);
        if (studyUid.isEmpty())
            studyUid = QStringLiteral("SEM-UID-ESTUDO:") + QFileInfo(path).absolutePath();
        if (seriesUid.isEmpty())
            seriesUid = QStringLiteral("SEM-UID-SERIE:") + QFileInfo(path).absolutePath();

        StudyPtr study = studies.value(studyUid);
        if (!study) {
            study = std::make_shared<StudyInfo>();
            study->studyUid = studyUid;
            study->patientName = formatPersonName(getString(ds, DCM_PatientName, cs));
            study->patientId = getString(ds, DCM_PatientID, cs);
            study->patientBirthDate = getString(ds, DCM_PatientBirthDate);
            study->patientSex = getString(ds, DCM_PatientSex);
            study->studyDate = getString(ds, DCM_StudyDate);
            study->studyTime = getString(ds, DCM_StudyTime);
            study->studyDescription = getString(ds, DCM_StudyDescription, cs);
            study->accessionNumber = getString(ds, DCM_AccessionNumber, cs);
            study->institution = getString(ds, DCM_InstitutionName, cs);
            studies.insert(studyUid, study);
            studyOrder.push_back(study);
        }

        auto seriesFor = [&](const QString& uid, const QString& label) {
            SeriesPtr s = series.value(uid);
            if (s)
                return s;
            s = std::make_shared<SeriesInfo>();
            s->seriesUid = uid;
            s->studyUid = studyUid;
            s->modality = getString(ds, DCM_Modality);
            s->description = getString(ds, DCM_SeriesDescription, cs);
            if (!label.isEmpty())
                s->description = s->description.isEmpty() ? label : QStringLiteral("%1 (%2)").arg(s->description, label);
            s->seriesNumber = getInt(ds, DCM_SeriesNumber);
            s->frameOfReferenceUid = getString(ds, DCM_FrameOfReferenceUID);
            s->bodyPart = getString(ds, DCM_BodyPartExamined, cs);
            s->hasOrientation = readOrientation(ds, s->rowDir, s->colDir);
            if (s->hasOrientation)
                s->normal = s->rowDir.cross(s->colDir).normalized();
            series.insert(uid, s);
            study->series.push_back(s);
            if (!s->modality.isEmpty() && !study->modalities.contains(s->modality))
                study->modalities << s->modality;
            return s;
        };

        ImageRef ref;
        ref.filePath = path;
        ref.sopInstanceUid = sopUid;
        ref.instanceNumber = getInt(ds, DCM_InstanceNumber);
        ref.numberOfFrames = std::max(1, getInt(ds, DCM_NumberOfFrames, 1));
        ref.bValue = mrmeta::bValue(ds);
        ref.acquisitionTime = mrmeta::acquisitionSeconds(ds);
        ref.temporalIndex = mrmeta::temporalPosition(ds);
        {
            double te = -1;
            if (getDouble(ds, DCM_EchoTime, te) && te >= 0)
                ref.echoTime = te;
        }
        ref.imageType = getString(ds, DCM_ImageType).toUpper();
        ref.hasOrientation = readOrientation(ds, ref.rowDir, ref.colDir);
        ref.laterality = getString(ds, DCM_ImageLaterality);
        if (ref.laterality.isEmpty())
            ref.laterality = getString(ds, DCM_Laterality);
        ref.viewPosition = getString(ds, DCM_ViewPosition).toUpper();
        ref.patientOrientation = getString(ds, DCM_PatientOrientation).toUpper();
        if (ref.laterality.isEmpty() || ref.viewPosition.isEmpty())
            guessMammoView(getString(ds, DCM_SeriesDescription, cs) + QLatin1Char(' ')
                               + getString(ds, DCM_ImageComments, cs) + QLatin1Char(' ')
                               + getString(ds, DCM_AcquisitionDeviceProcessingDescription, cs),
                           ref);
        std::vector<double> pos;
        if (getDoubles(ds, DCM_ImagePositionPatient, pos) && pos.size() == 3) {
            ref.hasPosition = true;
            ref.position = Vec3(pos[0], pos[1], pos[2]);
        }
        // Enhanced CT/MR: geometria por quadro nos functional groups. Pilhas diferentes no mesmo arquivo (fases
        // dinâmicas, valores de b, ecos, localizadores em outra orientação) viram séries separadas.
        std::vector<FrameInfo> frames;
        if (ref.numberOfFrames > 1 && enhanced::readFrames(ds, frames)) {
            QStringList keys;
            for (const FrameInfo& fi : frames)
                if (!keys.contains(fi.groupKey()))
                    keys << fi.groupKey();
            const int n = std::min<int>(ref.numberOfFrames, int(frames.size()));
            for (int f = 0; f < n; ++f) {
                const FrameInfo& fi = frames[size_t(f)];
                const int g = int(keys.indexOf(fi.groupKey()));
                QString label;
                if (keys.size() > 1) {
                    label = fi.groupLabel();
                    if (label.isEmpty())
                        label = QStringLiteral("pilha %1").arg(g + 1);
                }
                SeriesPtr s = seriesFor(keys.size() > 1 ? QStringLiteral("%1.g%2").arg(seriesUid).arg(g + 1) : seriesUid, label);
                if (!s->hasOrientation && fi.hasOrientation) {
                    s->hasOrientation = true;
                    s->rowDir = fi.rowDir;
                    s->colDir = fi.colDir;
                    s->normal = fi.rowDir.cross(fi.colDir).normalized();
                }
                ImageRef fr = ref;
                fr.frame = f;
                if (fi.bValue >= 0)
                    fr.bValue = fi.bValue;
                if (fi.temporalIndex > 0)
                    fr.temporalIndex = fi.temporalIndex;
                if (fi.echoTime >= 0)
                    fr.echoTime = fi.echoTime;
                if (fi.hasOrientation) {
                    fr.hasOrientation = true;
                    fr.rowDir = fi.rowDir;
                    fr.colDir = fi.colDir;
                }
                if (fi.hasPosition) {
                    fr.hasPosition = true;
                    fr.position = fi.position;
                }
                s->images.push_back(fr);
                ++result.dicomImages;
            }
            continue;
        }
        SeriesPtr s = seriesFor(seriesUid, {});
        for (int f = 0; f < ref.numberOfFrames; ++f) {
            ImageRef fr = ref;
            fr.frame = f;
            s->images.push_back(fr);
            ++result.dicomImages;
        }
    }

    finalize(studyOrder);
    result.studies = studyOrder;
    return result;
}

// Série com várias imagens em cada posição (difusão com vários valores de b, dinâmico numa série só): se todas
// as posições têm o mesmo número de imagens, separa em sub-séries, uma por valor de b ou por fase.
void DicomIndexer::splitRepeatedPositions(StudyInfo& study)
{
    std::vector<SeriesPtr> result;
    for (const SeriesPtr& s : study.series) {
        auto keep = [&]() { result.push_back(s); };
        if (!s->hasOrientation || s->images.size() < 4) {
            keep();
            continue;
        }
        std::map<long long, std::vector<size_t>> byPos;
        bool ok = true;
        for (size_t i = 0; i < s->images.size(); ++i) {
            const ImageRef& r = s->images[i];
            if (!r.hasPosition) {
                ok = false;
                break;
            }
            byPos[std::llround(r.position.dot(s->normal) * 100)].push_back(i);
        }
        const size_t perPos = ok && !byPos.empty() ? byPos.begin()->second.size() : 0;
        for (const auto& kv : byPos)
            ok &= kv.second.size() == perPos;
        if (!ok || perPos < 2 || byPos.size() < 2) {
            keep();
            continue;
        }
        // Em cada posição, ordena por (b, fase, horário, número) e agrupa pela ordem
        std::vector<std::vector<ImageRef>> groups(perPos);
        for (auto& kv : byPos) {
            auto& idx = kv.second;
            std::stable_sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
                const ImageRef &ra = s->images[a], &rb = s->images[b];
                if (ra.bValue != rb.bValue)
                    return ra.bValue < rb.bValue;
                if (ra.temporalIndex != rb.temporalIndex)
                    return ra.temporalIndex < rb.temporalIndex;
                if (ra.acquisitionTime != rb.acquisitionTime)
                    return ra.acquisitionTime < rb.acquisitionTime;
                if (ra.instanceNumber != rb.instanceNumber)
                    return ra.instanceNumber < rb.instanceNumber;
                return ra.frame < rb.frame;
            });
            for (size_t k = 0; k < perPos; ++k)
                groups[k].push_back(s->images[idx[k]]);
        }
        // Rótulos: valor de b se os grupos diferirem nele; senão, tipo de imagem (em fase / fora de fase, água /
        // gordura), TE ou fase
        std::vector<double> bs, tes;
        QStringList types;
        for (const auto& g : groups) {
            bs.push_back(g.front().bValue);
            tes.push_back(g.front().echoTime);
            types << seriessplit::imageTypeLabel(g.front().imageType);
        }
        const bool byB = std::any_of(bs.begin(), bs.end(), [&](double b) { return b != bs.front(); });
        const bool byType = !types.contains(QString()) && QSet<QString>(types.begin(), types.end()).size() == types.size();
        std::set<long long> teKeys;
        for (double t : tes)
            teKeys.insert(t >= 0 ? std::llround(t * 100) : -1);
        const bool byTe = !teKeys.count(-1) && teKeys.size() == tes.size();
        QHash<QString, int> repeats;
        for (size_t k = 0; k < perPos; ++k) {
            auto sub = std::make_shared<SeriesInfo>(*s);
            sub->images = groups[k];
            sub->seriesUid = QStringLiteral("%1.g%2").arg(s->seriesUid).arg(k + 1);
            QString label = byB      ? QStringLiteral("b = %1").arg(groups[k].front().bValue, 0, 'g', 6)
                            : byType ? types[int(k)]
                            : byTe   ? QStringLiteral("TE %1 ms").arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(tes[k], 'g', 4))
                                     : QStringLiteral("fase %1").arg(k + 1);
            const int n = ++repeats[label];
            if (n > 1)
                label += QStringLiteral(" (%1)").arg(n);
            sub->description = s->description.isEmpty() ? label : QStringLiteral("%1 (%2)").arg(s->description, label);
            result.push_back(sub);
        }
    }
    study.series = result;
}

void DicomIndexer::sortSeries(SeriesInfo& s)
{
    auto& imgs = s.images;
    if (imgs.empty())
        return;

    bool allPositions = s.hasOrientation;
    std::set<long long> distinct;
    for (ImageRef& r : imgs) {
        if (!r.hasPosition) {
            allPositions = false;
            break;
        }
        r.sortKey = r.position.dot(s.normal);
        distinct.insert(static_cast<long long>(std::llround(r.sortKey * 1000)));
    }

    if (allPositions && distinct.size() > 1) {
        std::stable_sort(imgs.begin(), imgs.end(), [](const ImageRef& a, const ImageRef& b) {
            if (a.sortKey != b.sortKey)
                return a.sortKey < b.sortKey;
            if (a.instanceNumber != b.instanceNumber)
                return a.instanceNumber < b.instanceNumber;
            return a.frame < b.frame;
        });
        // Mantém o sentido "natural" da aquisição (o de InstanceNumber crescente)
        // (no Enhanced, todos os quadros têm o mesmo InstanceNumber: vale a ordem dos quadros no arquivo)
        const ImageRef& first = imgs.front();
        const ImageRef& last = imgs.back();
        if (first.instanceNumber > last.instanceNumber
            || (first.instanceNumber == last.instanceNumber && first.filePath == last.filePath && first.frame > last.frame))
            std::reverse(imgs.begin(), imgs.end());
    } else {
        std::stable_sort(imgs.begin(), imgs.end(), [](const ImageRef& a, const ImageRef& b) {
            if (a.instanceNumber != b.instanceNumber)
                return a.instanceNumber < b.instanceNumber;
            if (a.filePath != b.filePath)
                return a.filePath < b.filePath;
            return a.frame < b.frame;
        });
    }
}
