#include "VideoWriter.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#endif

namespace video {

struct Writer::Backend {
    virtual ~Backend() = default;
    virtual bool open(const QString& path, QSize size, double fps, QString* error) = 0;
    virtual bool add(const QImage& rgb32) = 0;   // já no tamanho do vídeo, Format_RGB32
    virtual bool close(QString* error) = 0;
};

namespace {

// ---------------------------------------------------------------- GIF animado

class GifBackend : public Writer::Backend {
public:
    bool open(const QString& path, QSize size, double fps, QString* error) override
    {
        m_file.setFileName(path);
        if (!m_file.open(QIODevice::WriteOnly)) {
            if (error)
                *error = QStringLiteral("Não foi possível criar %1").arg(path);
            return false;
        }
        m_size = size;
        m_delay = std::clamp(int(std::lround(100.0 / std::max(0.1, fps))), 2, 65535);   // centésimos de segundo
        buildPalette();
        QByteArray h("GIF89a");
        put16(h, size.width());
        put16(h, size.height());
        h.append(char(0xF7));   // paleta global de 256 cores
        h.append(char(0));
        h.append(char(0));
        for (QRgb c : m_palette) {
            h.append(char(qRed(c)));
            h.append(char(qGreen(c)));
            h.append(char(qBlue(c)));
        }
        // repetir sem parar
        h.append("\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00", 19);
        return m_file.write(h) == h.size();
    }

    bool add(const QImage& img) override
    {
        const int w = m_size.width(), h = m_size.height();
        std::vector<uint8_t> idx(size_t(w) * h);
        for (int y = 0; y < h; ++y) {
            const auto* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            for (int x = 0; x < w; ++x)
                idx[size_t(y) * w + x] = index(line[x]);
        }
        QByteArray f;
        f.append("\x21\xF9\x04\x00", 4);   // controle do quadro: atraso
        put16(f, m_delay);
        f.append(char(0));
        f.append(char(0));
        f.append(char(0x2C));
        put16(f, 0);
        put16(f, 0);
        put16(f, w);
        put16(f, h);
        f.append(char(0));
        f.append(char(8));   // tamanho mínimo do código LZW
        const QByteArray data = lzw(idx);
        for (int i = 0; i < data.size(); i += 255) {
            const int n = std::min(255, int(data.size()) - i);
            f.append(char(n));
            f.append(data.constData() + i, n);
        }
        f.append(char(0));
        return m_file.write(f) == f.size();
    }

    bool close(QString* error) override
    {
        const bool ok = m_file.write("\x3B", 1) == 1 && m_file.flush();
        m_file.close();
        if (!ok && error)
            *error = QStringLiteral("Falha ao gravar o GIF");
        return ok;
    }

private:
    static void put16(QByteArray& b, int v)
    {
        b.append(char(v & 0xFF));
        b.append(char((v >> 8) & 0xFF));
    }

    void buildPalette()
    {
        m_palette.clear();
        for (int i = 0; i < 232; ++i) {
            const int g = int(std::lround(i * 255.0 / 231));
            m_palette.push_back(qRgb(g, g, g));
        }
        for (int r = 0; r < 3; ++r)
            for (int g = 0; g < 3; ++g)
                for (int b = 0; b < 3; ++b)
                    if (!(r == g && g == b))
                        m_palette.push_back(qRgb(r * 127 + (r == 2), g * 127 + (g == 2), b * 127 + (b == 2)));
        // cores com 5 bits por canal → índice mais próximo entre as 24 cores
        m_colorLut.assign(32768, 0);
        for (int i = 0; i < 32768; ++i) {
            const int r = ((i >> 10) & 31) * 255 / 31, g = ((i >> 5) & 31) * 255 / 31, b = (i & 31) * 255 / 31;
            int best = 232, bestD = 1 << 30;
            for (int k = 232; k < 256; ++k) {
                const QRgb c = m_palette[size_t(k)];
                const int d = (qRed(c) - r) * (qRed(c) - r) + (qGreen(c) - g) * (qGreen(c) - g) + (qBlue(c) - b) * (qBlue(c) - b);
                if (d < bestD) {
                    bestD = d;
                    best = k;
                }
            }
            m_colorLut[size_t(i)] = uint8_t(best);
        }
    }

    uint8_t index(QRgb c) const
    {
        const int r = qRed(c), g = qGreen(c), b = qBlue(c);
        const int mx = std::max({r, g, b}), mn = std::min({r, g, b});
        if (mx - mn < 24) {   // quase cinza: 232 tons
            const int lum = (r * 299 + g * 587 + b * 114) / 1000;
            return uint8_t(std::lround(lum * 231.0 / 255));
        }
        return m_colorLut[size_t(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3))];
    }

    // LZW de código variável (o mesmo esquema do gif.h, de domínio público)
    static QByteArray lzw(const std::vector<uint8_t>& px)
    {
        QByteArray out;
        uint32_t bitBuf = 0;
        int bitCount = 0;
        auto write = [&](uint32_t code, int size) {
            bitBuf |= code << bitCount;
            bitCount += size;
            while (bitCount >= 8) {
                out.append(char(bitBuf & 0xFF));
                bitBuf >>= 8;
                bitCount -= 8;
            }
        };
        constexpr int minCode = 8;
        constexpr uint32_t clearCode = 1u << minCode;
        std::vector<int16_t> next(size_t(4096) * 256, -1);   // [código][byte] → código
        std::vector<int> used;
        used.reserve(4096);
        int codeSize = minCode + 1;
        uint32_t maxCode = clearCode + 1;
        write(clearCode, codeSize);
        if (px.empty()) {
            write(clearCode + 1, codeSize);
            if (bitCount > 0)
                out.append(char(bitBuf & 0xFF));
            return out;
        }
        int cur = px[0];
        for (size_t i = 1; i < px.size(); ++i) {
            const uint8_t v = px[i];
            const size_t slot = size_t(cur) * 256 + v;
            if (next[slot] >= 0) {
                cur = next[slot];
                continue;
            }
            write(uint32_t(cur), codeSize);
            ++maxCode;
            next[slot] = int16_t(maxCode);
            used.push_back(int(slot));
            if (maxCode >= (1u << codeSize))
                ++codeSize;
            if (maxCode == 4095) {
                write(clearCode, codeSize);
                for (int s : used)
                    next[size_t(s)] = -1;
                used.clear();
                codeSize = minCode + 1;
                maxCode = clearCode + 1;
            }
            cur = v;
        }
        write(uint32_t(cur), codeSize);
        write(clearCode, codeSize);
        write(clearCode + 1, minCode + 1);
        if (bitCount > 0)
            out.append(char(bitBuf & 0xFF));
        return out;
    }

    QFile m_file;
    QSize m_size;
    int m_delay = 10;
    std::vector<QRgb> m_palette;
    std::vector<uint8_t> m_colorLut;
};

// ---------------------------------------------------------------- AVI (Motion JPEG)

class AviBackend : public Writer::Backend {
public:
    bool open(const QString& path, QSize size, double fps, QString* error) override
    {
        m_file.setFileName(path);
        if (!m_file.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
            if (error)
                *error = QStringLiteral("Não foi possível criar %1").arg(path);
            return false;
        }
        m_size = size;
        m_fps = std::max(0.1, fps);
        writeHeader(0, 0);
        m_moviStart = m_file.pos() - 4;   // posição do "movi" (as posições do índice contam daqui)
        return true;
    }

    bool add(const QImage& img) override
    {
        QByteArray jpeg;
        QBuffer buf(&jpeg);
        buf.open(QIODevice::WriteOnly);
        if (!img.convertToFormat(QImage::Format_RGB888).save(&buf, "JPG", 92))
            return false;
        const qint64 offset = m_file.pos() - m_moviStart;
        QByteArray chunk("00dc");
        put32(chunk, uint32_t(jpeg.size()));
        chunk.append(jpeg);
        if (jpeg.size() % 2)
            chunk.append(char(0));
        if (m_file.write(chunk) != chunk.size())
            return false;
        m_index.push_back({uint32_t(offset), uint32_t(jpeg.size())});
        m_maxFrame = std::max<uint32_t>(m_maxFrame, uint32_t(jpeg.size()));
        return true;
    }

    bool close(QString* error) override
    {
        const qint64 moviEnd = m_file.pos();
        QByteArray idx("idx1");
        put32(idx, uint32_t(m_index.size() * 16));
        for (const auto& e : m_index) {
            idx.append("00dc");
            put32(idx, 0x10);   // quadro-chave
            put32(idx, e.first);
            put32(idx, e.second);
        }
        bool ok = m_file.write(idx) == idx.size();
        const qint64 end = m_file.pos();
        // volta ao início para completar tamanhos e contagens
        ok = ok && m_file.seek(0);
        writeHeader(uint32_t(end - 8), uint32_t(moviEnd - m_moviStart));
        ok = ok && m_file.flush();
        m_file.close();
        if (!ok && error)
            *error = QStringLiteral("Falha ao gravar o AVI");
        return ok;
    }

private:
    static void put32(QByteArray& b, uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            b.append(char((v >> (8 * i)) & 0xFF));
    }
    static void put16(QByteArray& b, uint16_t v)
    {
        b.append(char(v & 0xFF));
        b.append(char(v >> 8));
    }

    // Cabeçalho completo até "movi" (riffSize/moviSize = 0 na primeira gravação)
    void writeHeader(uint32_t riffSize, uint32_t moviSize)
    {
        const uint32_t frames = uint32_t(m_index.size());
        const uint32_t w = uint32_t(m_size.width()), h = uint32_t(m_size.height());
        const uint32_t rate = uint32_t(std::lround(m_fps * 1000)), scale = 1000;
        QByteArray avih;
        put32(avih, uint32_t(std::lround(1e6 / m_fps)));
        put32(avih, uint32_t(m_maxFrame * m_fps));
        put32(avih, 0);
        put32(avih, 0x10);   // AVIF_HASINDEX
        put32(avih, frames);
        put32(avih, 0);
        put32(avih, 1);
        put32(avih, m_maxFrame);
        put32(avih, w);
        put32(avih, h);
        for (int i = 0; i < 4; ++i)
            put32(avih, 0);
        QByteArray strh("vidsMJPG");
        put32(strh, 0);
        put16(strh, 0);
        put16(strh, 0);
        put32(strh, 0);
        put32(strh, scale);
        put32(strh, rate);
        put32(strh, 0);
        put32(strh, frames);
        put32(strh, m_maxFrame);
        put32(strh, 0xFFFFFFFF);
        put32(strh, 0);
        put16(strh, 0);
        put16(strh, 0);
        put16(strh, uint16_t(w));
        put16(strh, uint16_t(h));
        QByteArray strf;
        put32(strf, 40);
        put32(strf, w);
        put32(strf, h);
        put16(strf, 1);
        put16(strf, 24);
        strf.append("MJPG");
        put32(strf, w * h * 3);
        for (int i = 0; i < 4; ++i)
            put32(strf, 0);
        auto chunk = [](const char* id, const QByteArray& data) {
            QByteArray c(id);
            put32(c, uint32_t(data.size()));
            c.append(data);
            return c;
        };
        QByteArray strl("strl");
        strl.append(chunk("strh", strh));
        strl.append(chunk("strf", strf));
        QByteArray hdrl("hdrl");
        hdrl.append(chunk("avih", avih));
        hdrl.append(chunk("LIST", strl));
        QByteArray head("RIFF");
        put32(head, riffSize);
        head.append("AVI ");
        head.append(chunk("LIST", hdrl));
        head.append("LIST");
        put32(head, moviSize);
        head.append("movi");
        m_file.write(head);
    }

    QFile m_file;
    QSize m_size;
    double m_fps = 10;
    qint64 m_moviStart = 0;
    uint32_t m_maxFrame = 0;
    std::vector<std::pair<uint32_t, uint32_t>> m_index;
};

// ---------------------------------------------------------------- MP4 pelo ffmpeg instalado

QString ffmpegPath()
{
    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

class FfmpegBackend : public Writer::Backend {
public:
    bool open(const QString& path, QSize size, double fps, QString* error) override
    {
        const QString exe = ffmpegPath();
        if (exe.isEmpty()) {
            if (error)
                *error = QStringLiteral("MP4 indisponível: ffmpeg não encontrado. Use GIF ou AVI.");
            return false;
        }
        m_size = size;
        const QStringList args = {QStringLiteral("-y"), QStringLiteral("-loglevel"), QStringLiteral("error"),
                                  QStringLiteral("-f"), QStringLiteral("rawvideo"), QStringLiteral("-pix_fmt"),
                                  QStringLiteral("bgra"), QStringLiteral("-s"),
                                  QStringLiteral("%1x%2").arg(size.width()).arg(size.height()), QStringLiteral("-r"),
                                  QString::number(fps, 'f', 3), QStringLiteral("-i"), QStringLiteral("-"),
                                  QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-pix_fmt"),
                                  QStringLiteral("yuv420p"), QStringLiteral("-crf"), QStringLiteral("18"),
                                  QStringLiteral("-movflags"), QStringLiteral("+faststart"), path};
        m_proc.start(exe, args);
        if (!m_proc.waitForStarted(10000)) {
            if (error)
                *error = QStringLiteral("Não foi possível iniciar o ffmpeg");
            return false;
        }
        return true;
    }

    bool add(const QImage& img) override
    {
        for (int y = 0; y < m_size.height(); ++y) {
            const char* line = reinterpret_cast<const char*>(img.constScanLine(y));
            if (m_proc.write(line, qint64(m_size.width()) * 4) < 0)
                return false;
        }
        while (m_proc.bytesToWrite() > (8 << 20))   // não acumula muito na memória
            if (!m_proc.waitForBytesWritten(30000))
                return false;
        return true;
    }

    bool close(QString* error) override
    {
        m_proc.waitForBytesWritten(60000);
        m_proc.closeWriteChannel();
        if (!m_proc.waitForFinished(120000) || m_proc.exitCode() != 0) {
            if (error)
                *error = QStringLiteral("Falha do ffmpeg: %1").arg(QString::fromLocal8Bit(m_proc.readAllStandardError()).trimmed());
            return false;
        }
        return true;
    }

private:
    QProcess m_proc;
    QSize m_size;
};

#ifdef _WIN32
// ---------------------------------------------------------------- MP4 pelo Media Foundation (Windows)

template <class T> void release(T*& p)
{
    if (p) {
        p->Release();
        p = nullptr;
    }
}

class MfBackend : public Writer::Backend {
public:
    ~MfBackend() override { shutdown(); }

    bool open(const QString& path, QSize size, double fps, QString* error) override
    {
        auto fail = [&](const char* step, HRESULT hr) {
            if (error)
                *error = QStringLiteral("Media Foundation (%1): erro 0x%2")
                             .arg(QLatin1String(step))
                             .arg(qulonglong(uint32_t(hr)), 8, 16, QLatin1Char('0'));
            shutdown();
            return false;
        };
        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        m_com = co == S_OK || co == S_FALSE;
        HRESULT hr = MFStartup(MF_VERSION);
        if (FAILED(hr))
            return fail("MFStartup", hr);
        m_started = true;
        m_w = size.width();
        m_h = size.height();
        const UINT32 num = UINT32(std::lround(fps * 1000)), den = 1000;
        m_duration = LONGLONG(10000000.0 * den / num);
        IMFAttributes* attrs = nullptr;
        MFCreateAttributes(&attrs, 1);
        if (attrs)
            attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        const std::wstring wpath = path.toStdWString();
        hr = MFCreateSinkWriterFromURL(wpath.c_str(), nullptr, attrs, &m_writer);
        release(attrs);
        if (FAILED(hr))
            return fail("criar arquivo", hr);
        const UINT32 bitrate = UINT32(std::clamp(double(m_w) * m_h * fps * 0.35, 2e6, 40e6));
        IMFMediaType* out = nullptr;
        hr = MFCreateMediaType(&out);
        if (SUCCEEDED(hr)) hr = out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        if (SUCCEEDED(hr)) hr = out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        if (SUCCEEDED(hr)) hr = out->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
        if (SUCCEEDED(hr)) hr = out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        if (SUCCEEDED(hr)) hr = MFSetAttributeSize(out, MF_MT_FRAME_SIZE, UINT32(m_w), UINT32(m_h));
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(out, MF_MT_FRAME_RATE, num, den);
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(out, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (SUCCEEDED(hr)) hr = m_writer->AddStream(out, &m_stream);
        release(out);
        if (FAILED(hr))
            return fail("H.264", hr);
        // entrada em NV12 (sempre de cima para baixo; o próprio codificador usa esse formato)
        IMFMediaType* in = nullptr;
        hr = MFCreateMediaType(&in);
        if (SUCCEEDED(hr)) hr = in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        if (SUCCEEDED(hr)) hr = in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        if (SUCCEEDED(hr)) hr = in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        if (SUCCEEDED(hr)) hr = MFSetAttributeSize(in, MF_MT_FRAME_SIZE, UINT32(m_w), UINT32(m_h));
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(in, MF_MT_FRAME_RATE, num, den);
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(in, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (SUCCEEDED(hr)) hr = m_writer->SetInputMediaType(m_stream, in, nullptr);
        release(in);
        if (FAILED(hr))
            return fail("formato de entrada", hr);
        hr = m_writer->BeginWriting();
        if (FAILED(hr))
            return fail("iniciar", hr);
        return true;
    }

    bool add(const QImage& img) override
    {
        const DWORD bytes = DWORD(m_w) * m_h * 3 / 2;
        IMFMediaBuffer* buf = nullptr;
        if (FAILED(MFCreateMemoryBuffer(bytes, &buf)))
            return false;
        BYTE* dst = nullptr;
        if (FAILED(buf->Lock(&dst, nullptr, nullptr))) {
            release(buf);
            return false;
        }
        // RGB → YCbCr BT.601, faixa limitada; croma pela média de 2×2
        BYTE* uv = dst + size_t(m_w) * m_h;
        for (int y = 0; y < m_h; ++y) {
            const auto* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            BYTE* yrow = dst + size_t(y) * m_w;
            for (int x = 0; x < m_w; ++x) {
                const int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
                yrow[x] = BYTE((66 * r + 129 * g + 25 * b + 128) / 256 + 16);
            }
        }
        for (int y = 0; y < m_h; y += 2) {
            const auto* l0 = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            const auto* l1 = reinterpret_cast<const QRgb*>(img.constScanLine(y + 1));
            BYTE* row = uv + size_t(y / 2) * m_w;
            for (int x = 0; x < m_w; x += 2) {
                int r = 0, g = 0, b = 0;
                for (QRgb c : {l0[x], l0[x + 1], l1[x], l1[x + 1]}) {
                    r += qRed(c);
                    g += qGreen(c);
                    b += qBlue(c);
                }
                r /= 4;
                g /= 4;
                b /= 4;
                row[x] = BYTE(std::clamp((-38 * r - 74 * g + 112 * b + 128) / 256 + 128, 0, 255));
                row[x + 1] = BYTE(std::clamp((112 * r - 94 * g - 18 * b + 128) / 256 + 128, 0, 255));
            }
        }
        buf->Unlock();
        buf->SetCurrentLength(bytes);
        IMFSample* sample = nullptr;
        HRESULT hr = MFCreateSample(&sample);
        if (SUCCEEDED(hr)) hr = sample->AddBuffer(buf);
        if (SUCCEEDED(hr)) hr = sample->SetSampleTime(m_time);
        if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(m_duration);
        if (SUCCEEDED(hr)) hr = m_writer->WriteSample(m_stream, sample);
        release(sample);
        release(buf);
        m_time += m_duration;
        return SUCCEEDED(hr);
    }

    bool close(QString* error) override
    {
        HRESULT hr = m_writer ? m_writer->Finalize() : E_FAIL;
        shutdown();
        if (FAILED(hr) && error)
            *error = QStringLiteral("Media Foundation: falha ao finalizar o vídeo (0x%1)")
                         .arg(qulonglong(uint32_t(hr)), 8, 16, QLatin1Char('0'));
        return SUCCEEDED(hr);
    }

private:
    void shutdown()
    {
        release(m_writer);
        if (m_started)
            MFShutdown();
        m_started = false;
        if (m_com)
            CoUninitialize();
        m_com = false;
    }

    IMFSinkWriter* m_writer = nullptr;
    DWORD m_stream = 0;
    LONGLONG m_duration = 0, m_time = 0;
    int m_w = 0, m_h = 0;
    bool m_started = false, m_com = false;
};
#endif

} // namespace

QString extension(Format f)
{
    switch (f) {
    case Format::Mp4: return QStringLiteral("mp4");
    case Format::Gif: return QStringLiteral("gif");
    case Format::Avi: return QStringLiteral("avi");
    }
    return QString();
}

QString formatName(Format f)
{
    switch (f) {
    case Format::Mp4: return QStringLiteral("MP4 (H.264)");
    case Format::Gif: return QStringLiteral("GIF animado");
    case Format::Avi: return QStringLiteral("AVI (Motion JPEG)");
    }
    return QString();
}

Format formatForPath(const QString& path, Format fallback)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("gif"))
        return Format::Gif;
    if (ext == QLatin1String("avi"))
        return Format::Avi;
    if (ext == QLatin1String("mp4"))
        return Format::Mp4;
    return fallback;
}

bool mp4Available()
{
#ifdef _WIN32
    return true;
#else
    return !ffmpegPath().isEmpty();
#endif
}

Writer::Writer() = default;

Writer::~Writer()
{
    if (m_backend)
        close();
}

bool Writer::open(const QString& path, Format format, QSize size, double fps, QString* error)
{
    if (m_backend)
        close();
    m_frames = 0;
    if (size.width() < 2 || size.height() < 2 || fps <= 0) {
        if (error)
            *error = QStringLiteral("Tamanho ou velocidade inválidos");
        return false;
    }
    if (format == Format::Mp4)   // H.264 com 4:2:0 exige dimensões pares
        size = QSize(size.width() & ~1, size.height() & ~1);
    else if (format == Format::Gif)
        size = size.boundedTo(QSize(65535, 65535));
    std::unique_ptr<Backend> b;
    QString err;
    switch (format) {
    case Format::Gif: b = std::make_unique<GifBackend>(); break;
    case Format::Avi: b = std::make_unique<AviBackend>(); break;
    case Format::Mp4:
#ifdef _WIN32
        b = std::make_unique<MfBackend>();
        if (b->open(path, size, fps, &err)) {
            m_backend = std::move(b);
            m_size = size;
            return true;
        }
        if (ffmpegPath().isEmpty()) {   // sem o Media Foundation (ex.: Windows N sem o pacote de mídia)
            if (error)
                *error = err + QStringLiteral(". Use GIF ou AVI.");
            return false;
        }
#endif
        b = std::make_unique<FfmpegBackend>();
        break;
    }
    if (!b->open(path, size, fps, &err)) {
        if (error)
            *error = err;
        return false;
    }
    m_backend = std::move(b);
    m_size = size;
    return true;
}

bool Writer::addFrame(const QImage& frame)
{
    if (!m_backend || frame.isNull())
        return false;
    QImage img;
    if (frame.size() == m_size) {
        img = frame.convertToFormat(QImage::Format_RGB32);
    } else {
        img = QImage(m_size, QImage::Format_RGB32);
        img.fill(Qt::black);
        const QImage scaled = frame.scaled(m_size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter p(&img);
        p.drawImage(QPoint((m_size.width() - scaled.width()) / 2, (m_size.height() - scaled.height()) / 2), scaled);
    }
    if (!m_backend->add(img))
        return false;
    ++m_frames;
    return true;
}

bool Writer::close(QString* error)
{
    if (!m_backend)
        return false;
    QString err;
    const bool ok = m_backend->close(&err);
    m_backend.reset();
    if (!ok && error)
        *error = err;
    return ok;
}

bool Writer::isOpen() const
{
    return m_backend != nullptr;
}

int Writer::frameCount() const
{
    return m_frames;
}

QSize Writer::size() const
{
    return m_size;
}

} // namespace video
