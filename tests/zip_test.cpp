// Testes de exames compactados em .zip: extração (deflate, stored, descritor de dados, nomes perigosos), varredura
// de pastas e abertura pela janela principal.
#include <QDirIterator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include "core/StudyLayout.h"
#include <zlib.h>

#include "TestDicom.h"
#include "core/DicomIndexer.h"
#include "core/ZipArchive.h"
#include "ui/MainWindow.h"
#include "ui/Viewport.h"

namespace {

void le16(QByteArray& b, quint16 v) { b.append(char(v & 0xFF)).append(char(v >> 8)); }
void le32(QByteArray& b, quint32 v) { le16(b, quint16(v & 0xFFFF)); le16(b, quint16(v >> 16)); }

QByteArray deflateRaw(const QByteArray& in)
{
    z_stream zs{};
    deflateInit2(&zs, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    QByteArray out(int(deflateBound(&zs, uLong(in.size()))), '\0');
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.constData()));
    zs.avail_in = uInt(in.size());
    zs.next_out = reinterpret_cast<Bytef*>(out.data());
    zs.avail_out = uInt(out.size());
    deflate(&zs, Z_FINISH);
    out.resize(int(zs.total_out));
    deflateEnd(&zs);
    return out;
}

struct ZipItem {
    QByteArray name, data;
    bool deflate = true;
    bool encrypted = false;
};

// Zip mínimo, como o de portais de laudo: bit 3 (tamanhos no descritor de dados) e bit 11 (nomes UTF-8)
QByteArray makeZip(const std::vector<ZipItem>& items)
{
    QByteArray zip, cd;
    for (const ZipItem& it : items) {
        const QByteArray body = it.deflate ? deflateRaw(it.data) : it.data;
        const quint32 crc = quint32(crc32(0, reinterpret_cast<const Bytef*>(it.data.constData()), uInt(it.data.size())));
        const quint16 flags = quint16(0x0808 | (it.encrypted ? 1 : 0));
        const quint16 method = it.deflate ? 8 : 0;
        const quint32 offset = quint32(zip.size());
        le32(zip, 0x04034b50); le16(zip, 20); le16(zip, flags); le16(zip, method); le32(zip, 0);
        le32(zip, 0); le32(zip, 0); le32(zip, 0);   // crc e tamanhos no descritor
        le16(zip, quint16(it.name.size())); le16(zip, 0);
        zip += it.name;
        zip += body;
        le32(zip, 0x08074b50); le32(zip, crc); le32(zip, quint32(body.size())); le32(zip, quint32(it.data.size()));
        le32(cd, 0x02014b50); le16(cd, 20); le16(cd, 20); le16(cd, flags); le16(cd, method); le32(cd, 0);
        le32(cd, crc); le32(cd, quint32(body.size())); le32(cd, quint32(it.data.size()));
        le16(cd, quint16(it.name.size())); le16(cd, 0); le16(cd, 0); le16(cd, 0); le16(cd, 0); le32(cd, 0);
        le32(cd, offset);
        cd += it.name;
    }
    const quint32 cdOffset = quint32(zip.size());
    zip += cd;
    le32(zip, 0x06054b50); le16(zip, 0); le16(zip, 0); le16(zip, quint16(items.size())); le16(zip, quint16(items.size()));
    le32(zip, quint32(cd.size())); le32(zip, cdOffset); le16(zip, 0);
    return zip;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

} // namespace

class ZipTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    QString m_zip;

private slots:
    // cada teste começa sem a distribuição de quadros gravada por outro
    void init()
    {
        QFile::remove(studylayout::storagePath());
        QSettings().remove(QStringLiteral("ultimoLayout"));
    }

    void initTestCase()
    {
        dicomutil::registerCodecs();
        QVERIFY(m_dir.isValid());
        std::vector<ZipItem> items;
        items.push_back({"DICOM/", {}, true, false});
        for (int i = 0; i < 3; ++i) {
            TestImage t;
            t.instanceNumber = i + 1;
            t.orientation = "1\\0\\0\\0\\1\\0";
            t.position = QByteArray("0\\0\\") + QByteArray::number(-2.0 * i);
            t.description = "AXIAL";
            const QString p = m_dir.filePath(QStringLiteral("img%1.dcm").arg(i));
            QVERIFY(writeTestImage(p, t));
            QFile f(p);
            QVERIFY(f.open(QIODevice::ReadOnly));
            // 1ª deflate, 2ª sem compressão, 3ª com nome que tenta sair da pasta
            const QByteArray name = i == 2 ? QByteArray("DICOM/../../fora.dcm") : QByteArray("DICOM/S1/ação") + QByteArray::number(i);
            items.push_back({name, f.readAll(), i != 1, false});
        }
        items.push_back({"DICOM/secreto.dcm", "xxxx", false, true});   // criptografado: ignorado
        m_zip = m_dir.filePath(QStringLiteral("exame.zip"));
        QVERIFY(writeFile(m_zip, makeZip(items)));
    }

    void extract()
    {
        QVERIFY(ziparchive::isZip(m_zip));
        QVERIFY(!ziparchive::isZip(m_dir.filePath(QStringLiteral("img0.dcm"))));
        QTemporaryDir out;
        const ziparchive::Result r = ziparchive::extract(m_zip, out.path());
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(int(r.files.size()), 3);
        QCOMPARE(r.skipped, 1);
        QVERIFY(QFile::exists(out.filePath(QStringLiteral("DICOM/S1/ação0"))));
        QVERIFY(QFile::exists(out.filePath(QStringLiteral("DICOM/fora.dcm"))));   // ".." removido
        for (const QString& f : r.files)
            QVERIFY(f.startsWith(QDir(out.path()).absolutePath()));
        QFile a(out.filePath(QStringLiteral("DICOM/S1/ação1"))), b(m_dir.filePath(QStringLiteral("img1.dcm")));
        QVERIFY(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
        QCOMPARE(a.readAll(), b.readAll());
    }

    void corrupt()
    {
        QFile f(m_zip);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString cut = m_dir.filePath(QStringLiteral("cortado.zip"));
        QVERIFY(writeFile(cut, f.read(f.size() / 2)));
        QTemporaryDir out;
        const ziparchive::Result r = ziparchive::extract(cut, out.path());
        QVERIFY(!r.error.isEmpty());
        QVERIFY(r.files.isEmpty());
    }

    void indexZip()
    {
        QStringList warnings;
        bool fromZip = false;
        const QStringList files = DicomIndexer::collectFiles({m_zip}, &warnings, &fromZip);
        QCOMPARE(int(files.size()), 3);
        QVERIFY(fromZip);
        QCOMPARE(int(warnings.size()), 1);
        QVERIFY(warnings[0].contains(QStringLiteral("senha")));
        const IndexResult r = DicomIndexer::index(files);
        QCOMPARE(int(r.studies.size()), 1);
        QCOMPARE(int(r.studies[0]->series[0]->images.size()), 3);
        // Zip dentro de uma pasta escolhida também é aberto
        QTemporaryDir folder;
        QVERIFY(QFile::copy(m_zip, folder.filePath(QStringLiteral("EXAME.ZIP"))));
        QCOMPARE(int(DicomIndexer::collectFiles({folder.path()}).size()), 3);
    }

    void openInWindow()
    {
        MainWindow w;
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_zip});
        QVERIFY(loaded.wait(20000));
        QCOMPARE(int(w.studies().size()), 1);
        QTRY_VERIFY(w.activeViewport()->currentImage());
    }
};

QTEST_MAIN(ZipTest)
#include "zip_test.moc"
