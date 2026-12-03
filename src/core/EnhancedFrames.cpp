#include "EnhancedFrames.h"
#include <QLocale>
#include <QStringList>

using namespace dicomutil;

// Tags numéricas: os nomes mudam entre versões do DCMTK
static const DcmTagKey kSharedGroups(0x5200, 0x9229);
static const DcmTagKey kPerFrameGroups(0x5200, 0x9230);
static const DcmTagKey kPlanePosition(0x0020, 0x9113);
static const DcmTagKey kPlaneOrientation(0x0020, 0x9116);
static const DcmTagKey kPixelMeasures(0x0028, 0x9110);
static const DcmTagKey kValueTransformation(0x0028, 0x9145);
static const DcmTagKey kFrameVoiLut(0x0028, 0x9132);
static const DcmTagKey kFrameContent(0x0020, 0x9111);
static const DcmTagKey kTemporalPositionIndex(0x0020, 0x9128);
static const DcmTagKey kStackId(0x0020, 0x9056);
static const DcmTagKey kMrDiffusion(0x0018, 0x9117);
static const DcmTagKey kDiffusionBValue(0x0018, 0x9087);
static const DcmTagKey kMrEcho(0x0018, 0x9114);
static const DcmTagKey kEffectiveEchoTime(0x0018, 0x9082);

static DcmItem* firstItem(DcmItem* parent, const DcmTagKey& seq)
{
    DcmSequenceOfItems* s = nullptr;
    if (!parent || parent->findAndGetSequence(seq, s).bad() || !s || s->card() == 0)
        return nullptr;
    return s->getItem(0);
}

// Aplica os macros presentes em um item de functional group (o que não existir fica como está)
static void applyGroup(DcmItem* group, FrameInfo& f)
{
    if (!group)
        return;
    std::vector<double> v;
    double d = 0;
    if (DcmItem* it = firstItem(group, kPlanePosition); it && getDoubles(it, DCM_ImagePositionPatient, v) && v.size() == 3) {
        f.hasPosition = true;
        f.position = Vec3(v[0], v[1], v[2]);
    }
    if (DcmItem* it = firstItem(group, kPlaneOrientation);
        it && getDoubles(it, DCM_ImageOrientationPatient, v) && v.size() == 6) {
        f.rowDir = Vec3(v[0], v[1], v[2]).normalized();
        f.colDir = Vec3(v[3], v[4], v[5]).normalized();
        f.hasOrientation = f.rowDir.length() > 0.5 && f.colDir.length() > 0.5;
    }
    if (DcmItem* it = firstItem(group, kPixelMeasures)) {
        if (getDoubles(it, DCM_PixelSpacing, v) && v.size() >= 2 && v[0] > 0 && v[1] > 0) {
            f.hasSpacing = true;
            f.spacingY = v[0];
            f.spacingX = v[1];
        }
        if (getDouble(it, DCM_SliceThickness, d))
            f.sliceThickness = d;
    }
    if (DcmItem* it = firstItem(group, kValueTransformation)) {
        double slope = 1, intercept = 0;
        const bool hasS = getDouble(it, DCM_RescaleSlope, slope);
        const bool hasI = getDouble(it, DCM_RescaleIntercept, intercept);
        if (hasS || hasI) {
            f.hasRescale = true;
            f.slope = hasS && slope != 0 ? slope : 1;
            f.intercept = intercept;
        }
    }
    if (DcmItem* it = firstItem(group, kFrameVoiLut)) {
        double c = 0, w = 0;
        if (getDouble(it, DCM_WindowCenter, c) && getDouble(it, DCM_WindowWidth, w) && w > 0) {
            f.hasWindow = true;
            f.windowCenter = c;
            f.windowWidth = w;
        }
    }
    if (DcmItem* it = firstItem(group, kFrameContent)) {
        f.temporalIndex = getInt(it, kTemporalPositionIndex, f.temporalIndex);
        const QString stack = getString(it, kStackId);
        if (!stack.isEmpty())
            f.stackId = stack;
    }
    if (DcmItem* it = firstItem(group, kMrDiffusion); it && getDouble(it, kDiffusionBValue, d))
        f.bValue = d;
    if (DcmItem* it = firstItem(group, kMrEcho); it && getDouble(it, kEffectiveEchoTime, d))
        f.echoTime = d;
}

bool enhanced::readFrames(DcmItem* ds, std::vector<FrameInfo>& frames)
{
    frames.clear();
    DcmSequenceOfItems* perFrame = nullptr;
    if (!ds || ds->findAndGetSequence(kPerFrameGroups, perFrame).bad() || !perFrame || perFrame->card() == 0)
        return false;
    FrameInfo shared;
    applyGroup(firstItem(ds, kSharedGroups), shared);
    frames.reserve(perFrame->card());
    for (unsigned long i = 0; i < perFrame->card(); ++i) {
        FrameInfo f = shared;
        applyGroup(perFrame->getItem(i), f);
        frames.push_back(f);
    }
    return true;
}

QString FrameInfo::groupKey() const
{
    QString key;
    if (hasOrientation)
        key = QStringLiteral("%1,%2,%3,%4,%5,%6")
                  .arg(rowDir.x, 0, 'f', 3).arg(rowDir.y, 0, 'f', 3).arg(rowDir.z, 0, 'f', 3)
                  .arg(colDir.x, 0, 'f', 3).arg(colDir.y, 0, 'f', 3).arg(colDir.z, 0, 'f', 3);
    return key + QStringLiteral("|%1|%2|%3|%4").arg(temporalIndex).arg(stackId).arg(bValue).arg(echoTime);
}

QString FrameInfo::groupLabel() const
{
    QStringList parts;
    if (temporalIndex > 0)
        parts << QStringLiteral("fase %1").arg(temporalIndex);
    if (bValue >= 0)
        parts << QStringLiteral("b = %1").arg(bValue, 0, 'g', 6);
    if (echoTime >= 0)
        parts << QStringLiteral("TE %1 ms").arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(echoTime, 'g', 4));
    if (!stackId.isEmpty() && parts.isEmpty())
        parts << QStringLiteral("pilha %1").arg(stackId);
    return parts.join(QStringLiteral(", "));
}
