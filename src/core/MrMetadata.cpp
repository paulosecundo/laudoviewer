#include "MrMetadata.h"

#include <cmath>
#include <cstring>

using namespace dicomutil;

namespace {

// Confere o criador do bloco privado (gggg,0010) para não ler a tag de outro fabricante
bool creatorIs(DcmItem* ds, Uint16 group, const char* needle)
{
    OFString creator;
    if (ds->findAndGetOFString(DcmTagKey(group, 0x0010), creator).bad())
        return false;
    return QString::fromLatin1(creator.c_str()).contains(QLatin1String(needle), Qt::CaseInsensitive);
}

// Lê um número de uma tag privada, que pode vir com VR conhecida (IS, DS, FL) ou como UN/OB (bytes)
bool privateNumber(DcmItem* ds, const DcmTagKey& tag, bool floatIfBinary, double* out)
{
    DcmElement* el = nullptr;
    if (ds->findAndGetElement(tag, el).bad() || !el)
        return false;
    const DcmEVR vr = el->ident();
    if (vr == EVR_FL) {
        Float32 f = 0;
        if (el->getFloat32(f).bad())
            return false;
        *out = f;
        return true;
    }
    if (vr == EVR_FD) {
        Float64 f = 0;
        if (el->getFloat64(f).bad())
            return false;
        *out = f;
        return true;
    }
    if (vr == EVR_UN || vr == EVR_OB) {
        Uint8* p = nullptr;
        const Uint32 len = el->getLength();
        if (el->getUint8Array(p).bad() || !p || len == 0)
            return false;
        if (floatIfBinary && len == 4) {
            float f;
            std::memcpy(&f, p, 4); // little endian
            *out = f;
            return std::isfinite(f);
        }
        const char* c = reinterpret_cast<const char*>(p);
        int n = 0;
        while (n < int(len) && c[n] != '\0') // pode vir completado com byte nulo
            ++n;
        const QString s = QString::fromLatin1(c, n).section(QLatin1Char('\\'), 0, 0);
        bool ok = false;
        *out = s.trimmed().toDouble(&ok);
        return ok;
    }
    OFString s;
    if (el->getOFString(s, 0).bad())
        return false;
    bool ok = false;
    *out = QString::fromLatin1(s.c_str()).trimmed().toDouble(&ok);
    return ok;
}

} // namespace

double mrmeta::bValue(DcmItem* ds)
{
    if (!ds)
        return -1;
    double b = 0;
    if (getDouble(ds, DcmTagKey(0x0018, 0x9087), b))
        return b;
    DcmSequenceOfItems* seq = nullptr;
    if (ds->findAndGetSequence(DcmTagKey(0x0018, 0x9117), seq).good() && seq && seq->card() > 0
        && getDouble(seq->getItem(0), DcmTagKey(0x0018, 0x9087), b))
        return b;
    if (creatorIs(ds, 0x0019, "SIEMENS") && privateNumber(ds, DcmTagKey(0x0019, 0x100C), false, &b))
        return b;
    if (creatorIs(ds, 0x0043, "GEMS") && privateNumber(ds, DcmTagKey(0x0043, 0x1039), false, &b)) {
        // Algumas versões somam 10^9 ao valor
        while (b >= 1e9)
            b -= 1e9;
        return b;
    }
    if (creatorIs(ds, 0x2001, "Philips") && privateNumber(ds, DcmTagKey(0x2001, 0x1003), true, &b))
        return b;
    return -1;
}

double mrmeta::timeToSeconds(const QString& t)
{
    const QString s = t.trimmed();
    if (s.size() < 4)
        return -1;
    bool ok1 = false, ok2 = false, ok3 = true;
    const int h = s.mid(0, 2).toInt(&ok1);
    const int m = s.mid(2, 2).toInt(&ok2);
    const double sec = s.size() > 4 ? s.mid(4).toDouble(&ok3) : 0;
    if (!ok1 || !ok2 || !ok3)
        return -1;
    return h * 3600.0 + m * 60.0 + sec;
}

double mrmeta::acquisitionSeconds(DcmItem* ds)
{
    double t = timeToSeconds(getString(ds, DCM_AcquisitionTime));
    if (t < 0)
        t = timeToSeconds(getString(ds, DCM_ContentTime));
    return t;
}

int mrmeta::temporalPosition(DcmItem* ds)
{
    return getInt(ds, DcmTagKey(0x0020, 0x0100), 0);
}

bool mrmeta::sameStack(const SeriesInfo& ref, const SeriesInfo& other, std::vector<int>* map)
{
    if (!ref.hasOrientation || !other.hasOrientation || ref.images.size() != other.images.size() || ref.images.empty())
        return false;
    if (std::abs(ref.normal.dot(other.normal)) < 0.999 || std::abs(ref.rowDir.dot(other.rowDir)) < 0.999)
        return false;
    std::vector<int> m(ref.images.size(), -1);
    std::vector<bool> used(other.images.size(), false);
    for (size_t i = 0; i < ref.images.size(); ++i) {
        const ImageRef& a = ref.images[i];
        if (!a.hasPosition)
            return false;
        for (size_t j = 0; j < other.images.size(); ++j) {
            const ImageRef& b = other.images[j];
            if (!used[j] && b.hasPosition && (a.position - b.position).length() < 0.5) {
                m[i] = int(j);
                used[j] = true;
                break;
            }
        }
        if (m[i] < 0)
            return false;
    }
    if (map)
        *map = m;
    return true;
}

double mrmeta::uniformBValue(const SeriesInfo& s)
{
    if (s.images.empty())
        return -1;
    const double b = s.images.front().bValue;
    for (const ImageRef& r : s.images)
        if (std::abs(r.bValue - b) > 0.5)
            return -1;
    return b;
}

double mrmeta::meanAcquisitionTime(const SeriesInfo& s)
{
    double sum = 0;
    int n = 0;
    for (const ImageRef& r : s.images)
        if (r.acquisitionTime >= 0) {
            sum += r.acquisitionTime;
            ++n;
        }
    return n ? sum / n : -1;
}
