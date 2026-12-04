#include "ZipArchive.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <memory>
#include <mutex>
#include <vector>
#include <zlib.h>

namespace {

quint16 u16(const uchar* p) { return quint16(p[0] | (p[1] << 8)); }
quint32 u32(const uchar* p) { return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24); }
quint64 u64(const uchar* p) { return quint64(u32(p)) | (quint64(u32(p + 4)) << 32); }

struct Entry {
    QString name;
    quint16 flags = 0, method = 0;
    quint64 compSize = 0, size = 0, localOffset = 0;
};

// Nome dentro do zip → caminho relativo seguro
QString sanitize(const QString& name)
{
    QStringList parts;
    for (QString part : QString(name).replace(QLatin1Char('\\'), QLatin1Char('/')).split(QLatin1Char('/'))) {
        part = part.trimmed();
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            continue;
        for (QChar& c : part)
            if (c.unicode() < 32 || QStringLiteral("<>:\"|?*").contains(c))
                c = QLatin1Char('_');
        while (part.endsWith(QLatin1Char('.')))   // o Windows não aceita nome terminado em ponto
            part.chop(1);
        if (!part.isEmpty())
            parts << part;
    }
    return parts.join(QLatin1Char('/'));
}

bool inflateRaw(const uchar* src, quint64 srcLen, QFile& out, quint64 expected, std::atomic<bool>* cancel)
{
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK)
        return false;
    std::vector<uchar> buf(1 << 18);
    quint64 consumed = 0, written = 0;
    int rc = Z_OK;
    while (rc != Z_STREAM_END) {
        if (cancel && cancel->load())
            break;
        if (zs.avail_in == 0) {
            const quint64 chunk = std::min<quint64>(srcLen - consumed, 1u << 30);
            if (chunk == 0)
                break;
            zs.next_in = const_cast<uchar*>(src + consumed);
            zs.avail_in = uInt(chunk);
            consumed += chunk;
        }
        zs.next_out = buf.data();
        zs.avail_out = uInt(buf.size());
        rc = inflate(&zs, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END)
            break;
        const qint64 n = qint64(buf.size() - zs.avail_out);
        if (n > 0 && out.write(reinterpret_cast<const char*>(buf.data()), n) != n)
            break;
        written += quint64(n);
    }
    inflateEnd(&zs);
    return rc == Z_STREAM_END && written == expected;
}

} // namespace

bool ziparchive::isZip(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = f.read(4);
    return head == QByteArray("PK\x03\x04", 4) || head == QByteArray("PK\x05\x06", 4);
}

ziparchive::Result ziparchive::extract(const QString& zipPath, const QString& destDir, std::atomic<bool>* cancel,
                                      const FileFn& onFile)
{
    Result r;
    QFile f(zipPath);
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = QStringLiteral("Não foi possível abrir %1").arg(QFileInfo(zipPath).fileName());
        return r;
    }
    const quint64 size = quint64(f.size());
    const uchar* data = size > 0 ? f.map(0, qint64(size)) : nullptr;
    const QString corrupt = QStringLiteral("Arquivo zip incompleto ou corrompido: %1").arg(QFileInfo(zipPath).fileName());
    if (!data || size < 22) {
        r.error = corrupt;
        return r;
    }

    // Fim do diretório central (procura de trás para frente; pode haver comentário de até 64 KB)
    qint64 eocd = -1;
    for (qint64 p = qint64(size) - 22; p >= 0 && p >= qint64(size) - 22 - 65535; --p)
        if (u32(data + p) == 0x06054b50) {
            eocd = p;
            break;
        }
    if (eocd < 0) {
        r.error = corrupt;
        return r;
    }
    quint64 count = u16(data + eocd + 10);
    quint64 cdSize = u32(data + eocd + 12), cdOffset = u32(data + eocd + 16);
    // ZIP64: localizador logo antes
    if (eocd >= 20 && u32(data + eocd - 20) == 0x07064b50) {
        const quint64 z64 = u64(data + eocd - 20 + 8);
        if (z64 + 56 <= size && u32(data + z64) == 0x06064b50) {
            count = u64(data + z64 + 32);
            cdSize = u64(data + z64 + 40);
            cdOffset = u64(data + z64 + 48);
        }
    }
    if (cdOffset + cdSize > size) {
        r.error = corrupt;
        return r;
    }

    std::vector<Entry> entries;
    quint64 p = cdOffset;
    for (quint64 i = 0; i < count; ++i) {
        if (p + 46 > size || u32(data + p) != 0x02014b50) {
            r.error = corrupt;
            return r;
        }
        Entry e;
        e.flags = u16(data + p + 8);
        e.method = u16(data + p + 10);
        e.compSize = u32(data + p + 20);
        e.size = u32(data + p + 24);
        const quint16 nameLen = u16(data + p + 28), extraLen = u16(data + p + 30), commentLen = u16(data + p + 32);
        e.localOffset = u32(data + p + 42);
        if (p + 46 + nameLen + extraLen + commentLen > size) {
            r.error = corrupt;
            return r;
        }
        const QByteArray raw(reinterpret_cast<const char*>(data + p + 46), nameLen);
        e.name = (e.flags & 0x800) ? QString::fromUtf8(raw) : QString::fromLatin1(raw);   // bit 11: nome em UTF-8
        // Campo extra ZIP64: só traz os valores que estão em 0xFFFFFFFF, nesta ordem
        const uchar* x = data + p + 46 + nameLen;
        for (quint16 k = 0; k + 4 <= extraLen;) {
            const quint16 id = u16(x + k), len = u16(x + k + 2);
            if (id == 0x0001) {
                int q = k + 4;
                if (e.size == 0xFFFFFFFFu && q + 8 <= k + 4 + len) { e.size = u64(x + q); q += 8; }
                if (e.compSize == 0xFFFFFFFFu && q + 8 <= k + 4 + len) { e.compSize = u64(x + q); q += 8; }
                if (e.localOffset == 0xFFFFFFFFu && q + 8 <= k + 4 + len) { e.localOffset = u64(x + q); }
            }
            k = quint16(k + 4 + len);
        }
        entries.push_back(e);
        p += 46 + nameLen + extraLen + commentLen;
    }

    QDir dest(destDir);
    for (const Entry& e : entries) {
        if (cancel && cancel->load())
            break;
        if (e.name.endsWith(QLatin1Char('/')) || e.name.endsWith(QLatin1Char('\\')))
            continue; // pasta
        const QString rel = sanitize(e.name);
        if (rel.isEmpty())
            continue;
        if ((e.flags & 0x1) || (e.method != 0 && e.method != 8)) {   // criptografado ou outro método
            ++r.skipped;
            continue;
        }
        const quint64 lo = e.localOffset;
        if (lo + 30 > size || u32(data + lo) != 0x04034b50) {
            r.error = corrupt;
            break;
        }
        const quint64 start = lo + 30 + u16(data + lo + 26) + u16(data + lo + 28);
        if (start + e.compSize > size) {
            r.error = corrupt;
            break;
        }
        const QString outPath = dest.filePath(rel);
        if (!QDir().mkpath(QFileInfo(outPath).absolutePath())) {
            r.error = QStringLiteral("Não foi possível criar a pasta temporária");
            break;
        }
        QFile out(outPath);
        if (!out.open(QIODevice::WriteOnly)) {
            r.error = QStringLiteral("Não foi possível gravar %1 (disco cheio?)").arg(rel);
            break;
        }
        bool ok;
        if (e.method == 0)
            ok = e.compSize == e.size
                 && out.write(reinterpret_cast<const char*>(data + start), qint64(e.size)) == qint64(e.size);
        else
            ok = inflateRaw(data + start, e.compSize, out, e.size, cancel);
        out.close();
        if (!ok) {
            out.remove();
            if (cancel && cancel->load())
                break;
            ++r.skipped;   // entrada danificada: segue com as outras
            continue;
        }
        r.files << QFileInfo(outPath).absoluteFilePath();
        if (onFile)
            onFile(r.files.last());
    }
    return r;
}

ziparchive::Result ziparchive::extractToTemp(const QString& zipPath, std::atomic<bool>* cancel, const FileFn& onFile)
{
    // As pastas ficam vivas até o programa fechar (as imagens são lidas sob demanda)
    static std::mutex mutex;
    static std::vector<std::unique_ptr<QTemporaryDir>> dirs;
    auto dir = std::make_unique<QTemporaryDir>(QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                                                   .filePath(QStringLiteral("laudoviewer-zip-XXXXXX")));
    if (!dir->isValid()) {
        Result r;
        r.error = QStringLiteral("Não foi possível criar a pasta temporária para o zip");
        return r;
    }
    Result r = extract(zipPath, dir->path(), cancel, onFile);
    std::lock_guard<std::mutex> lock(mutex);
    dirs.push_back(std::move(dir));
    return r;
}
