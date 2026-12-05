// Gravação de vídeo: GIF animado e AVI (Motion JPEG) próprios; MP4 pelo Media Foundation (Windows) ou ffmpeg.
#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include "core/VideoWriter.h"

namespace {

// quadro k: metade de cima clara, de baixo escura, quadrado vermelho que anda com k
QImage frame(int k, QSize size = QSize(96, 64))
{
    QImage img(size, QImage::Format_RGB32);
    img.fill(QColor(30, 30, 30));
    QPainter p(&img);
    p.fillRect(QRect(0, 0, size.width(), size.height() / 2), QColor(200, 200, 200));
    p.fillRect(QRect(4 + 6 * k, size.height() - 20, 14, 14), QColor(255, 0, 0));
    return img;
}

quint32 le32(const QByteArray& b, int at)
{
    return quint32(uchar(b[at])) | quint32(uchar(b[at + 1])) << 8 | quint32(uchar(b[at + 2])) << 16 |
           quint32(uchar(b[at + 3])) << 24;
}

} // namespace

class VideoTest : public QObject {
    Q_OBJECT
private slots:
    void formats()
    {
        QCOMPARE(video::formatForPath(QStringLiteral("a/b.GIF")), video::Format::Gif);
        QCOMPARE(video::formatForPath(QStringLiteral("x.avi")), video::Format::Avi);
        QCOMPARE(video::formatForPath(QStringLiteral("x.mp4"), video::Format::Gif), video::Format::Mp4);
        QCOMPARE(video::formatForPath(QStringLiteral("x"), video::Format::Gif), video::Format::Gif);
        QCOMPARE(video::extension(video::Format::Avi), QStringLiteral("avi"));
        video::Writer w;
        QString err;
        QVERIFY(!w.open(QStringLiteral("x.gif"), video::Format::Gif, QSize(1, 1), 10, &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(!w.addFrame(frame(0)));
    }

    void gif()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("cine.gif"));
        video::Writer w;
        QVERIFY(w.open(path, video::Format::Gif, QSize(96, 64), 10));
        for (int k = 0; k < 6; ++k)
            QVERIFY(w.addFrame(frame(k)));
        QVERIFY(w.addFrame(frame(0, QSize(192, 64))));   // outro tamanho: reduzido com faixas pretas
        QCOMPARE(w.frameCount(), 7);
        QVERIFY(w.close());
        QImageReader r(path);
        QVERIFY2(r.canRead(), qPrintable(r.errorString()));
        QVERIFY(r.supportsAnimation());
        QCOMPARE(r.imageCount(), 7);
        QCOMPARE(r.nextImageDelay(), 100);
        QImage f0 = r.read();
        QCOMPARE(f0.size(), QSize(96, 64));
        auto near = [](QColor a, QColor b) {
            return std::abs(a.red() - b.red()) <= 3 && std::abs(a.green() - b.green()) <= 3 && std::abs(a.blue() - b.blue()) <= 3;
        };
        QVERIFY(near(f0.pixelColor(50, 10), QColor(200, 200, 200)));
        QVERIFY(near(f0.pixelColor(50, 40), QColor(30, 30, 30)));
        QCOMPARE(f0.pixelColor(10, 50), QColor(255, 0, 0));
        for (int k = 1; k < 6; ++k)
            QVERIFY(!r.read().isNull());
        const QImage last = r.read();   // 192×64 reduzido para 96×32, centrado na vertical
        QVERIFY(near(last.pixelColor(50, 4), QColor(0, 0, 0)));
        QVERIFY(near(last.pixelColor(50, 20), QColor(200, 200, 200)));
    }

    void gifLargeFrame()
    {
        // ruído: força a tabela LZW a se encher e recomeçar várias vezes
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("ruido.gif"));
        QImage img(320, 240, QImage::Format_RGB32);
        quint32 seed = 1;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) {
                seed = seed * 1664525u + 1013904223u;
                const int g = int(seed >> 24);
                img.setPixel(x, y, qRgb(g, g, g));
            }
        video::Writer w;
        QVERIFY(w.open(path, video::Format::Gif, img.size(), 5));
        QVERIFY(w.addFrame(img));
        QVERIFY(w.close());
        const QImage back(path);
        QCOMPARE(back.size(), img.size());
        int maxDiff = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x)
                maxDiff = std::max(maxDiff, std::abs(qGray(back.pixel(x, y)) - qGray(img.pixel(x, y))));
        QVERIFY2(maxDiff <= 2, qPrintable(QString::number(maxDiff)));   // 232 tons de cinza
    }

    void avi()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("cine.avi"));
        video::Writer w;
        QVERIFY(w.open(path, video::Format::Avi, QSize(96, 64), 12.5));
        for (int k = 0; k < 5; ++k)
            QVERIFY(w.addFrame(frame(k)));
        QVERIFY(w.close());
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray b = f.readAll();
        QCOMPARE(b.left(4), QByteArray("RIFF"));
        QCOMPARE(qint64(le32(b, 4)), qint64(b.size() - 8));
        QCOMPARE(b.mid(8, 4), QByteArray("AVI "));
        const int avih = b.indexOf("avih");
        QVERIFY(avih > 0);
        QCOMPARE(le32(b, avih + 8), quint32(80000));    // µs por quadro
        QCOMPARE(le32(b, avih + 8 + 16), quint32(5));   // quadros
        QCOMPARE(le32(b, avih + 8 + 32), quint32(96));
        const int strh = b.indexOf("strh");
        QCOMPARE(le32(b, strh + 8 + 20), quint32(1000));    // escala
        QCOMPARE(le32(b, strh + 8 + 24), quint32(12500));   // taxa → 12,5 quadros/s
        QCOMPARE(le32(b, strh + 8 + 32), quint32(5));
        const int movi = b.indexOf("movi");
        QCOMPARE(qint64(le32(b, movi - 4)), qint64(b.indexOf("idx1") - movi));
        const int idx = b.indexOf("idx1");
        QCOMPARE(le32(b, idx + 4), quint32(5 * 16));
        // primeiro quadro pelo índice: JPEG que abre com a imagem certa
        const quint32 off = le32(b, idx + 8 + 8), size = le32(b, idx + 8 + 12);
        QCOMPARE(b.mid(movi + int(off), 4), QByteArray("00dc"));
        const QImage j = QImage::fromData(b.mid(movi + int(off) + 8, int(size)), "JPG");
        QCOMPARE(j.size(), QSize(96, 64));
        QVERIFY(qGray(j.pixel(50, 10)) > 180 && qGray(j.pixel(50, 40)) < 50);
        QVERIFY(qRed(j.pixel(10, 50)) > 200 && qGreen(j.pixel(10, 50)) < 60);
    }

    void mp4()
    {
        if (!video::mp4Available())
            QSKIP("MP4 indisponível (sem Media Foundation nem ffmpeg)");
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("cine.mp4"));
        video::Writer w;
        QString err;
        QVERIFY2(w.open(path, video::Format::Mp4, QSize(97, 65), 10, &err), qPrintable(err));
        QCOMPARE(w.size(), QSize(96, 64));   // pares
        for (int k = 0; k < 10; ++k)
            QVERIFY(w.addFrame(frame(k)));
        QVERIFY2(w.close(&err), qPrintable(err));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray b = f.readAll();
        QVERIFY(b.size() > 500);
        QCOMPARE(b.mid(4, 4), QByteArray("ftyp"));
        QVERIFY(b.contains("moov") && b.contains("mdat") && b.contains("avc1"));
        // com o ffmpeg disponível, o primeiro quadro decodificado tem a mesma orientação (claro em cima)
        const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        if (ffmpeg.isEmpty())
            return;
        const QString png = dir.filePath(QStringLiteral("q.png"));
        QProcess p;
        p.start(ffmpeg, {QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-i"), path,
                         QStringLiteral("-frames:v"), QStringLiteral("1"), png});
        QVERIFY(p.waitForFinished(30000));
        const QImage q(png);
        QCOMPARE(q.size(), QSize(96, 64));
        QVERIFY2(qGray(q.pixel(50, 10)) > 170 && qGray(q.pixel(50, 40)) < 60,
                 qPrintable(QStringLiteral("%1 %2").arg(qGray(q.pixel(50, 10))).arg(qGray(q.pixel(50, 40)))));
        QVERIFY(qRed(q.pixel(10, 50)) > 150 && qGreen(q.pixel(10, 50)) < 100);
    }
};

QTEST_MAIN(VideoTest)
#include "video_test.moc"
