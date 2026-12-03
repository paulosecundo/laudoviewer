#include "DicomUtils.h"

#include <QDate>
#include <QFile>

#include "dcmtk/dcmdata/dcrledrg.h"
#include "dcmtk/dcmjpeg/djdecode.h"
#include "dcmtk/dcmjpls/djdecode.h"

namespace dicomutil {

void registerCodecs()
{
    DJDecoderRegistration::registerCodecs();     // JPEG baseline / lossless
    DJLSDecoderRegistration::registerCodecs();   // JPEG-LS
    DcmRLEDecoderRegistration::registerCodecs(); // RLE
}

void cleanupCodecs()
{
    DJDecoderRegistration::cleanup();
    DJLSDecoderRegistration::cleanup();
    DcmRLEDecoderRegistration::cleanup();
}

OFFilename toOFFilename(const QString& path)
{
#if defined(_WIN32) && defined(WIDE_CHAR_FILE_IO_FUNCTIONS)
    return OFFilename(reinterpret_cast<const wchar_t*>(path.utf16()), OFTrue);
#else
    return OFFilename(QFile::encodeName(path).constData(), OFTrue);
#endif
}

QString getString(DcmItem* item, const DcmTagKey& tag, const QString& charset)
{
    if (!item)
        return {};
    OFString value;
    if (item->findAndGetOFStringArray(tag, value).bad())
        return {};
    QString s;
    // ISO_IR 192 = UTF-8. Equipamentos no Brasil normalmente usam ISO_IR 100 (Latin-1).
    if (charset.contains(QLatin1String("192")))
        s = QString::fromUtf8(value.c_str());
    else
        s = QString::fromLatin1(value.c_str());
    return s.trimmed();
}

bool getDoubles(DcmItem* item, const DcmTagKey& tag, std::vector<double>& out)
{
    out.clear();
    OFString value;
    if (!item || item->findAndGetOFStringArray(tag, value).bad())
        return false;
    const QStringList parts = QString::fromLatin1(value.c_str()).split(QLatin1Char('\\'));
    for (const QString& p : parts) {
        bool ok = false;
        double d = p.trimmed().toDouble(&ok);
        if (!ok)
            return false;
        out.push_back(d);
    }
    return !out.empty();
}

bool getDouble(DcmItem* item, const DcmTagKey& tag, double& out)
{
    std::vector<double> v;
    if (!getDoubles(item, tag, v))
        return false;
    out = v[0];
    return true;
}

int getInt(DcmItem* item, const DcmTagKey& tag, int fallback)
{
    double d;
    return getDouble(item, tag, d) ? static_cast<int>(d) : fallback;
}

QString formatDate(const QString& d)
{
    if (d.size() < 8)
        return d;
    return d.mid(6, 2) + QLatin1Char('/') + d.mid(4, 2) + QLatin1Char('/') + d.left(4);
}

QString formatTime(const QString& t)
{
    if (t.size() < 4)
        return t;
    return t.left(2) + QLatin1Char(':') + t.mid(2, 2);
}

QString formatPersonName(const QString& pn)
{
    QString s = pn;
    s.replace(QLatin1Char('^'), QLatin1Char(' '));
    return s.simplified();
}

QString formatAge(const QString& birthDate, const QString& studyDate)
{
    QDate b = QDate::fromString(birthDate.left(8), QStringLiteral("yyyyMMdd"));
    QDate s = QDate::fromString(studyDate.left(8), QStringLiteral("yyyyMMdd"));
    if (!b.isValid() || !s.isValid())
        return {};
    int years = s.year() - b.year();
    if (s.month() < b.month() || (s.month() == b.month() && s.day() < b.day()))
        --years;
    if (years >= 2)
        return QStringLiteral("%1 anos").arg(years);
    int months = (s.year() - b.year()) * 12 + s.month() - b.month() - (s.day() < b.day() ? 1 : 0);
    if (months >= 1)
        return QStringLiteral("%1 meses").arg(months);
    return QStringLiteral("%1 dias").arg(b.daysTo(s));
}

} // namespace dicomutil
